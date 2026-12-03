/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/ControlFlowChecker.hpp"

namespace indigo
{

    bool asciiEqualsIgnoreCase(std::string_view a, std::string_view b)
    {
        if (a.size() != b.size())
        {
            return false;
        }

        for (std::size_t i = 0; i < a.size(); ++i)
        {
            const auto ca = static_cast<unsigned char>(a[i]);
            const auto cb = static_cast<unsigned char>(b[i]);
            if (std::tolower(ca) != std::tolower(cb))
            {
                return false;
            }
        }

        return true;
    }

    bool ControlFlowChecker::checkAll()
    {
        for (auto* module : m_context.modules())
        {
            if (!module)
            {
                continue;
            }

            for (auto* syntax : module->declarations)
            {
                if (syntax)
                {
                    checkModuleFile(*syntax, *module);
                }
            }
        }

        return !m_context.diagnostics().hasErrors();
    }

    void ControlFlowChecker::checkModuleFile(const AstModule& syntax, ModuleSymbol& module)
    {

        for (auto* declaration : syntax.declarations)
        {
            if (declaration)
            {
                checkDeclaration(*declaration, module);
            }
        }
    }

    void ControlFlowChecker::checkDeclaration(const Decl& declaration, ModuleSymbol& module)
    {

        (void)module;

        if (declaration.kind != AstKind::kFuncDecl)
        {
            return;
        }

        Symbol* base = m_context.symbolFor(&declaration);
        if (!base || base->kind() != SymbolKind::kFunction)
        {
            return;
        }

        checkFunction(static_cast<const FuncDecl&>(declaration),
            *static_cast<FunctionSymbol*>(base));
    }

    void ControlFlowChecker::checkFunction(const FuncDecl& declaration, FunctionSymbol& function)
    {

        if (!declaration.body)
        {
            return;
        }

        const FlowResult flow = analyzeBlock(*declaration.body, {});

        if (function.returnType && function.returnType->kind() != SemanticTypeKind::kNoValue &&
            function.returnType->kind() != SemanticTypeKind::kError && flow.canFallThrough)
        {

            m_context.diagnostics().error(DiagnosticCode::kMissingReturnPath,
                declaration.span,
                "not all control-flow paths in function '" +
                std::string(function.name()) + "' return a value");
        }
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeBlock(const BlockStmt& block,
        FlowContext context)
    {

        FlowResult result;

        for (auto* statement : block.statements)
        {
            if (!statement)
            {
                continue;
            }

            if (!result.canFallThrough)
            {
                m_context.diagnostics().warning(
                    DiagnosticCode::kUnreachableCode, statement->span, "unreachable statement");

                // Continue analyzing unreachable statements so context errors such as
                // an illegal nested transaction are still reported, but do not let
                // their exits affect reachable flow.
                (void)analyzeStatement(*statement, context);
                continue;
            }

            const FlowResult current = analyzeStatement(*statement, context);
            accumulateExits(result, current);
            result.canFallThrough = current.canFallThrough;
        }

        return result;
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeStatement(const Stmt& statement,
        FlowContext context)
    {

        switch (statement.kind)
        {
        case AstKind::kBlockStmt:
            return analyzeBlock(static_cast<const BlockStmt&>(statement), context);

        case AstKind::kIfStmt:
            return analyzeIf(static_cast<const IfStmt&>(statement), context);

        case AstKind::kForStmt:
            return analyzeFor(static_cast<const ForStmt&>(statement), context);

        case AstKind::kWhileStmt:
            return analyzeWhile(static_cast<const WhileStmt&>(statement), context);

        case AstKind::kTransactionStmt:
            return analyzeTransaction(static_cast<const TransactionStmt&>(statement), context);

        case AstKind::kReturnStmt:
        {
            FlowResult result;
            result.canFallThrough = false;
            result.mayReturn = true;
            return result;
        }

        case AstKind::kThrowStmt:
        {
            FlowResult result;
            result.canFallThrough = false;
            result.mayThrow = true;
            return result;
        }

        case AstKind::kBreakStmt:
        {
            if (context.loopDepth == 0)
            {
                m_context.diagnostics().error(DiagnosticCode::kBreakOutsideLoop,
                    statement.span,
                    "break is only valid inside a loop");
                return {};
            }

            FlowResult result;
            result.canFallThrough = false;
            result.mayBreak = true;
            return result;
        }

        case AstKind::kContinueStmt:
        {
            if (context.loopDepth == 0)
            {
                m_context.diagnostics().error(DiagnosticCode::kContinueOutsideLoop,
                    statement.span,
                    "continue is only valid inside a loop");
                return {};
            }

            FlowResult result;
            result.canFallThrough = false;
            result.mayContinue = true;
            return result;
        }

        case AstKind::kRollbackStmt:
        {
            if (context.transactionDepth == 0)
            {
                m_context.diagnostics().error(DiagnosticCode::kRollbackOutsideTransaction,
                    statement.span,
                    "rollback is only valid inside a transaction block");
                return {};
            }

            FlowResult result;
            result.canFallThrough = false;
            result.mayRollback = true;
            return result;
        }

        default:
            return {};
        }
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeIf(const IfStmt& statement,
        FlowContext context)
    {

        FlowResult combined;
        combined.canFallThrough = false;

        bool hasAlternative = false;

        for (const auto& branch : statement.branches)
        {
            FlowResult branchFlow;
            if (branch.body)
            {
                branchFlow = analyzeBlock(*branch.body, context);
            }

            if (!hasAlternative)
            {
                combined = branchFlow;
                hasAlternative = true;
            }
            else
            {
                combined = mergeAlternatives(combined, branchFlow);
            }
        }

        if (statement.elseBody)
        {
            const FlowResult elseFlow = analyzeBlock(*statement.elseBody, context);
            if (!hasAlternative)
            {
                combined = elseFlow;
                hasAlternative = true;
            }
            else
            {
                combined = mergeAlternatives(combined, elseFlow);
            }
        }
        else
        {
            // The condition(s) may all be false.
            FlowResult implicitElse;
            if (!hasAlternative)
            {
                combined = implicitElse;
            }
            else
            {
                combined = mergeAlternatives(combined, implicitElse);
            }
        }

        return combined;
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeFor(const ForStmt& statement,
        FlowContext context)
    {

        FlowResult result;

        if (statement.initializer)
        {
            const FlowResult init = analyzeStatement(*statement.initializer, context);
            accumulateExits(result, init);
            if (!init.canFallThrough)
            {
                result.canFallThrough = false;
                return result;
            }
        }

        FlowContext bodyContext = context;
        ++bodyContext.loopDepth;

        FlowResult body;
        if (statement.body)
        {
            body = analyzeBlock(*statement.body, bodyContext);
        }

        result.mayReturn = result.mayReturn || body.mayReturn;
        result.mayThrow = result.mayThrow || body.mayThrow;
        result.mayRollback = result.mayRollback || body.mayRollback;

        // break/continue are consumed by this loop.
        const bool conditionAlwaysTrue =
            statement.condition == nullptr || isStaticallyTrue(statement.condition);

        result.canFallThrough = !conditionAlwaysTrue || body.mayBreak;
        return result;
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeWhile(const WhileStmt& statement,
        FlowContext context)
    {

        FlowContext bodyContext = context;
        ++bodyContext.loopDepth;

        FlowResult body;
        if (statement.body)
        {
            body = analyzeBlock(*statement.body, bodyContext);
        }

        FlowResult result;
        result.mayReturn = body.mayReturn;
        result.mayThrow = body.mayThrow;
        result.mayRollback = body.mayRollback;

        // break is the only structured exit from a statically-true loop.
        result.canFallThrough = !isStaticallyTrue(statement.condition) || body.mayBreak;
        return result;
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::analyzeTransaction(
        const TransactionStmt& statement,
        FlowContext context)
    {

        if (context.transactionDepth != 0)
        {
            m_context.diagnostics().error(DiagnosticCode::kNestedTransaction,
                statement.span,
                "nested transactions are not supported in Indigo v0.1");
        }

        FlowContext bodyContext = context;
        ++bodyContext.transactionDepth;

        FlowResult body;
        if (statement.body)
        {
            body = analyzeBlock(*statement.body, bodyContext);
        }

        FlowResult result;
        result.mayReturn = body.mayReturn;
        result.mayThrow = body.mayThrow;
        result.mayBreak = body.mayBreak;
        result.mayContinue = body.mayContinue;

        // An explicit rollback exits this transaction and resumes after the
        // transaction statement. Normal block completion commits and also resumes.
        result.canFallThrough = body.canFallThrough || body.mayRollback;
        result.mayRollback = false;
        return result;
    }

    bool ControlFlowChecker::isStaticallyTrue(const Expr* expression) const
    {
        if (!expression || expression->kind != AstKind::kLiteralExpr)
        {
            return false;
        }

        const auto& literal = static_cast<const LiteralExpr&>(*expression);
        return literal.literalKind == LiteralKind::kBool &&
            asciiEqualsIgnoreCase(literal.raw, "true");
    }

    ControlFlowChecker::FlowResult ControlFlowChecker::mergeAlternatives(const FlowResult& left,
        const FlowResult& right)
    {

        FlowResult result;
        result.canFallThrough = left.canFallThrough || right.canFallThrough;
        result.mayReturn = left.mayReturn || right.mayReturn;
        result.mayThrow = left.mayThrow || right.mayThrow;
        result.mayBreak = left.mayBreak || right.mayBreak;
        result.mayContinue = left.mayContinue || right.mayContinue;
        result.mayRollback = left.mayRollback || right.mayRollback;
        return result;
    }

    void ControlFlowChecker::accumulateExits(FlowResult& into, const FlowResult& from)
    {

        into.mayReturn = into.mayReturn || from.mayReturn;
        into.mayThrow = into.mayThrow || from.mayThrow;
        into.mayBreak = into.mayBreak || from.mayBreak;
        into.mayContinue = into.mayContinue || from.mayContinue;
        into.mayRollback = into.mayRollback || from.mayRollback;
    }

} // namespace indigo
