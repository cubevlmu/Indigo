/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/Common.hpp"
#include "indigo/semantic/TypeChecker.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace indigo {



    static bool isNullLiteral(const Expr* expression)
    {
        if (!expression || expression->kind != AstKind::kLiteralExpr) {
            return false;
        }
        return static_cast<const LiteralExpr*>(expression)->literalKind ==
            LiteralKind::kNull;
    }

    static std::string normalizedIntegerText(std::string_view raw, int& base)
    {
        base = 10;
        std::size_t start = 0;
        if (raw.size() >= 2 && raw[0] == '0' && (raw[1] == 'x' || raw[1] == 'X')) {
            base = 16;
            start = 2;
        }
        else if (raw.size() >= 2 && raw[0] == '0' && (raw[1] == 'b' || raw[1] == 'B')) {
            base = 2;
            start = 2;
        }

        std::string out;
        out.reserve(raw.size() - start);
        for (std::size_t i = start; i < raw.size(); ++i) {
            if (raw[i] != '_') {
                out.push_back(raw[i]);
            }
        }
        return out;
    }

    static bool parseUnsignedInteger(std::string_view raw, u64& value)
    {
        int base = 10;
        std::string text = normalizedIntegerText(raw, base);
        if (text.empty()) {
            return false;
        }
        auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value, base);
        return ec == std::errc{} && ptr == text.data() + text.size();
    }

    ;
    bool TypeChecker::checkAll()
    {
        for (auto* module : m_context.modules()) {
            if (!module) {
                continue;
            }
            for (auto* syntax : module->declarations) {
                if (syntax) {
                    checkModuleFile(*syntax, *module);
                }
            }
        }
        return !m_context.diagnostics().hasErrors();
    }

    void TypeChecker::checkModuleFile(const AstModule& syntax, ModuleSymbol& module)
    {

        for (auto* declaration : syntax.declarations) {
            if (declaration) {
                checkDeclaration(*declaration, module);
            }
        }
    }

    void TypeChecker::checkDeclaration(const Decl& declaration, ModuleSymbol& module)
    {

        Symbol* symbol = m_context.symbolFor(&declaration);

        switch (declaration.kind) {
        case AstKind::kDatabaseDecl:
            checkDatabase(static_cast<const DatabaseDecl&>(declaration), module);
            break;

        case AstKind::kStructDecl:
            if (symbol && symbol->kind() == SymbolKind::kStruct) {
                checkStruct(static_cast<const StructDecl&>(declaration),
                    *static_cast<StructSymbol*>(symbol),
                    module);
            }
            break;

        case AstKind::kEnumDecl:
            if (symbol && symbol->kind() == SymbolKind::kEnum) {
                checkEnum(static_cast<const EnumDecl&>(declaration),
                    *static_cast<EnumSymbol*>(symbol),
                    module);
            }
            break;

        case AstKind::kFuncDecl:
            if (symbol && symbol->kind() == SymbolKind::kFunction) {
                checkFunction(static_cast<const FuncDecl&>(declaration),
                    *static_cast<FunctionSymbol*>(symbol),
                    module);
            }
            break;

        case AstKind::kGlobalVarDecl:
        case AstKind::kGlobalConstDecl:
            if (symbol && symbol->kind() == SymbolKind::kGlobalVariable) {
                checkGlobal(*static_cast<VariableSymbol*>(symbol), module);
            }
            break;

        default:
            break;
        }
    }

    void TypeChecker::checkDatabase(const DatabaseDecl& declaration, ModuleSymbol& module)
    {

        Symbol* dbBase = m_context.symbolFor(&declaration);
        auto* db = dbBase && dbBase->kind() == SymbolKind::kDatabase
            ? static_cast<DatabaseSymbol*>(dbBase)
            : nullptr;

        if (!db) {
            return;
        }

        for (auto* member : declaration.members) {
            if (!member) {
                continue;
            }

            if (member->kind == AstKind::kSchemaDecl) {
                const auto& schema = static_cast<const SchemaDecl&>(*member);
                for (auto* tableDecl : schema.tables) {
                    if (!tableDecl) {
                        continue;
                    }
                    Symbol* tableBase = m_context.symbolFor(tableDecl);
                    if (tableBase && tableBase->kind() == SymbolKind::kTable) {
                        checkTable(*tableDecl, *static_cast<TableSymbol*>(tableBase), module);
                    }
                }
            }
            else if (member->kind == AstKind::kTableDecl) {
                const auto& tableDecl = static_cast<const TableDecl&>(*member);
                Symbol* tableBase = m_context.symbolFor(&tableDecl);
                if (tableBase && tableBase->kind() == SymbolKind::kTable) {
                    checkTable(tableDecl, *static_cast<TableSymbol*>(tableBase), module);
                }
            }
        }
    }

    void TypeChecker::checkTable(const TableDecl& declaration,
        TableSymbol& table,
        ModuleSymbol& module)
    {

        (void)table;
        FlowState state;
        for (auto* syntax : declaration.fields) {
            if (!syntax || !syntax->defaultValue) {
                continue;
            }
            Symbol* base = m_context.symbolFor(syntax);
            auto* symbol =
                base && base->kind() == SymbolKind::kField ? static_cast<FieldSymbol*>(base) : nullptr;
            if (!symbol || !symbol->type) {
                continue;
            }

            SemanticType* source = checkExpression(syntax->defaultValue, module, state, symbol->type);
            if (source) {
                (void)requireConvertible(*syntax->defaultValue, source, symbol->type, syntax->span);
            }
        }

        for (auto* constraint : declaration.constraints) {
            if (!constraint || constraint->kind != AstKind::kCheckConstraint) {
                continue;
            }
            auto* check = static_cast<const CheckConstraint*>(constraint);
            (void)requireBoolean(check->expression, module, state);
        }
    }

    void TypeChecker::checkStruct(const StructDecl& declaration,
        StructSymbol& symbol,
        ModuleSymbol& module)
    {

        (void)symbol;

        FlowState state;
        for (auto* syntax : declaration.fields) {
            if (!syntax || !syntax->defaultValue) {
                continue;
            }
            Symbol* base = m_context.symbolFor(syntax);
            auto* field =
                base && base->kind() == SymbolKind::kField ? static_cast<FieldSymbol*>(base) : nullptr;
            if (!field || !field->type) {
                continue;
            }

            SemanticType* source = checkExpression(syntax->defaultValue, module, state, field->type);
            if (source) {
                (void)requireConvertible(*syntax->defaultValue, source, field->type, syntax->span);
            }
        }
    }

    void TypeChecker::checkEnum(const EnumDecl& declaration,
        EnumSymbol& symbol,
        ModuleSymbol& module)
    {

        FlowState state;
        SemanticType* baseType = declaration.baseType == EnumBaseType::kString
            ? m_context.types().primitive(SemanticTypeKind::kString)
            : m_context.types().canonicalInt();

        for (auto* member : declaration.members) {
            if (!member) {
                continue;
            }

            if (!member->value) {
                if (declaration.baseType == EnumBaseType::kString) {
                    m_context.diagnostics().error(DiagnosticCode::kMissingInitializer,
                        member->span,
                        "string-backed enum member '" +
                        std::string(member->name.text) +
                        "' requires an explicit value");
                }
                continue;
            }

            SemanticType* source = checkExpression(member->value, module, state, baseType);
            if (source) {
                (void)requireConvertible(*member->value, source, baseType, member->span);
            }
        }

        (void)symbol;
    }

    void TypeChecker::checkFunction(const FuncDecl& declaration,
        FunctionSymbol& function,
        ModuleSymbol& module)
    {

        if (!declaration.body) {
            return;
        }

        FlowState state;
        checkBlock(*declaration.body, &function, module, std::move(state));
    }

    void TypeChecker::checkGlobal(VariableSymbol& symbol, ModuleSymbol& module)
    {

        VisitState& state = m_globalStates[&symbol];
        if (state == VisitState::kDone) {
            return;
        }
        if (state == VisitState::kChecking) {
            m_context.diagnostics().error(DiagnosticCode::kCircularTypeInference,
                symbol.span(),
                "circular global type inference involving '" +
                std::string(symbol.name()) + "'");
            symbol.type = m_context.types().errorType();
            state = VisitState::kDone;
            return;
        }

        state = VisitState::kChecking;

        const Expr* initializer = nullptr;
        const TypeSyntax* explicitType = nullptr;

        if (symbol.declaration && symbol.declaration->kind == AstKind::kGlobalVarDecl) {
            const auto* syntax = static_cast<const GlobalVarDecl*>(symbol.declaration);
            initializer = syntax->declaration.initializer;
            explicitType = syntax->declaration.type;
        }
        else if (symbol.declaration && symbol.declaration->kind == AstKind::kGlobalConstDecl) {
            const auto* syntax = static_cast<const GlobalConstDecl*>(symbol.declaration);
            initializer = syntax->declaration.initializer;
            explicitType = syntax->declaration.type;
        }

        FlowState flow;

        if (!symbol.type && !initializer) {
            m_context.diagnostics().error(DiagnosticCode::kMissingInitializer,
                symbol.span(),
                "global '" + std::string(symbol.name()) +
                "' requires either an explicit type or an initializer");
            symbol.type = m_context.types().errorType();
            state = VisitState::kDone;
            return;
        }

        if (initializer) {
            SemanticType* source = checkExpression(initializer, module, flow, symbol.type);
            if (!symbol.type) {
                if (!source || isNoValue(source)) {
                    m_context.diagnostics().error(DiagnosticCode::kNotAValue,
                        initializer->span,
                        "initializer does not produce a value");
                    symbol.type = m_context.types().errorType();
                }
                else if (source->kind() == SemanticTypeKind::kNull) {
                    m_context.diagnostics().error(DiagnosticCode::kCannotInferNull,
                        initializer->span,
                        "cannot infer a global type from null");
                    symbol.type = m_context.types().errorType();
                }
                else {
                    symbol.type = source;
                }
            }
            else if (source) {
                (void)requireConvertible(*initializer, source, symbol.type, initializer->span);
            }
        }

        (void)explicitType;
        state = VisitState::kDone;
    }

    void TypeChecker::checkBlock(const BlockStmt& block,
        FunctionSymbol* function,
        ModuleSymbol& module,
        FlowState state)
    {

        for (auto* statement : block.statements) {
            if (statement) {
                checkStatement(*statement, function, module, state);
            }
        }
    }

    void TypeChecker::checkStatement(const Stmt& statement,
        FunctionSymbol* function,
        ModuleSymbol& module,
        FlowState& state)
    {

        switch (statement.kind) {
        case AstKind::kVarDeclStmt:
        case AstKind::kConstDeclStmt: {
            const Expr* initializer = nullptr;
            const TypeSyntax* explicitType = nullptr;
            Symbol* base = m_context.symbolFor(&statement);
            auto* symbol = base && base->kind() == SymbolKind::kLocalVariable
                ? static_cast<VariableSymbol*>(base)
                : nullptr;

            if (statement.kind == AstKind::kVarDeclStmt) {
                const auto& syntax = static_cast<const VarDeclStmt&>(statement);
                initializer = syntax.declaration.initializer;
                explicitType = syntax.declaration.type;
            }
            else {
                const auto& syntax = static_cast<const ConstDeclStmt&>(statement);
                initializer = syntax.declaration.initializer;
                explicitType = syntax.declaration.type;
            }

            if (!symbol) {
                break;
            }

            if (!symbol->type && !initializer) {
                m_context.diagnostics().error(
                    DiagnosticCode::kMissingInitializer,
                    statement.span,
                    "local '" + std::string(symbol->name()) +
                    "' requires either an explicit type or an initializer");
                symbol->type = m_context.types().errorType();
                break;
            }

            if (initializer) {
                SemanticType* source = checkExpression(initializer, module, state, symbol->type);
                if (!symbol->type) {
                    if (!source || isNoValue(source)) {
                        m_context.diagnostics().error(DiagnosticCode::kNotAValue,
                            initializer->span,
                            "initializer does not produce a value");
                        symbol->type = m_context.types().errorType();
                    }
                    else if (source->kind() == SemanticTypeKind::kNull) {
                        m_context.diagnostics().error(DiagnosticCode::kCannotInferNull,
                            initializer->span,
                            "cannot infer local type from null");
                        symbol->type = m_context.types().errorType();
                    }
                    else {
                        symbol->type = source;
                    }
                }
                else if (source) {
                    (void)requireConvertible(*initializer, source, symbol->type, initializer->span);
                }
            }

            (void)explicitType;
            break;
        }

        case AstKind::kExprStmt:
            (void)checkExpression(
                static_cast<const ExprStmt&>(statement).expression, module, state);
            break;

        case AstKind::kIfStmt: {
            const auto& syntax = static_cast<const IfStmt&>(statement);
            FlowState remaining = state;

            for (const auto& branch : syntax.branches) {
                (void)requireBoolean(branch.condition, module, remaining);

                FlowState thenState = remaining;
                deriveNarrowing(branch.condition, true, thenState);
                if (branch.body) {
                    checkBlock(*branch.body, function, module, std::move(thenState));
                }

                deriveNarrowing(branch.condition, false, remaining);
            }

            if (syntax.elseBody) {
                checkBlock(*syntax.elseBody, function, module, std::move(remaining));
            }
            break;
        }

        case AstKind::kForStmt: {
            const auto& syntax = static_cast<const ForStmt&>(statement);
            FlowState loopState = state;
            if (syntax.initializer) {
                checkStatement(*syntax.initializer, function, module, loopState);
            }
            if (syntax.condition) {
                (void)requireBoolean(syntax.condition, module, loopState);
            }
            if (syntax.iteration) {
                (void)checkExpression(syntax.iteration, module, loopState);
            }
            FlowState bodyState = loopState;
            deriveNarrowing(syntax.condition, true, bodyState);
            if (syntax.body) {
                checkBlock(*syntax.body, function, module, std::move(bodyState));
            }
            break;
        }

        case AstKind::kWhileStmt: {
            const auto& syntax = static_cast<const WhileStmt&>(statement);
            (void)requireBoolean(syntax.condition, module, state);
            FlowState bodyState = state;
            deriveNarrowing(syntax.condition, true, bodyState);
            if (syntax.body) {
                checkBlock(*syntax.body, function, module, std::move(bodyState));
            }
            break;
        }

        case AstKind::kReturnStmt: {
            const auto& syntax = static_cast<const ReturnStmt&>(statement);
            SemanticType* expected = function ? function->returnType : nullptr;

            if (!function) {
                break;
            }

            if (!expected && syntax.value) {
                (void)checkExpression(syntax.value, module, state);
                m_context.diagnostics().error(DiagnosticCode::kUnexpectedReturnValue,
                    syntax.span,
                    "function '" + std::string(function->name()) +
                    "' does not return a value");
            }
            else if (expected && !syntax.value) {
                m_context.diagnostics().error(DiagnosticCode::kMissingReturnValue,
                    syntax.span,
                    "function '" + std::string(function->name()) +
                    "' must return " + typeName(expected));
            }
            else if (expected && syntax.value) {
                SemanticType* source = checkExpression(syntax.value, module, state, expected);
                if (source && !requireConvertible(*syntax.value, source, expected, syntax.span)) {
                    m_context.diagnostics().error(DiagnosticCode::kReturnTypeMismatch,
                        syntax.span,
                        "return type mismatch: expected " +
                        typeName(expected) + ", got " + typeName(source));
                }
            }
            break;
        }

        case AstKind::kThrowStmt:
            if (SemanticType* thrown = checkExpression(
                static_cast<const ThrowStmt&>(statement).value, module, state);
                !thrown || isNoValue(thrown)) {
                m_context.diagnostics().error(
                    DiagnosticCode::kNotAValue, statement.span, "throw requires a value");
            }
            break;

        case AstKind::kInsertStmt: {
            const auto& syntax = static_cast<const InsertStmt&>(statement);
            SemanticType* value = checkExpression(syntax.value, module, state);
            SemanticType* base = unwrapNullable(value);
            if (value && !isError(value) && (!base || base->kind() != SemanticTypeKind::kTable)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidInsertValue,
                    syntax.span,
                    "insert requires a table entity, got " + typeName(value));
            }
            break;
        }

        case AstKind::kUpdateStmt: {
            const auto& syntax = static_cast<const UpdateStmt&>(statement);
            if (syntax.where) {
                (void)requireBoolean(syntax.where, module, state);
            }
            for (const auto& assignment : syntax.assignments) {
                SemanticType* target = assignmentTargetType(assignment.target, module, state);
                SemanticType* source = checkExpression(assignment.value, module, state, target);
                if (target && source) {
                    if (assignment.op == AssignmentOp::kAssign) {
                        (void)requireConvertible(*assignment.value, source, target, syntax.span);
                    }
                    else {
                        BinaryOp op = BinaryOp::kAdd;
                        if (assignment.op == AssignmentOp::kSubtractAssign)
                            op = BinaryOp::kSubtract;
                        if (assignment.op == AssignmentOp::kMultiplyAssign)
                            op = BinaryOp::kMultiply;
                        if (assignment.op == AssignmentOp::kDivideAssign)
                            op = BinaryOp::kDivide;
                        SemanticType* result = arithmeticResult(op, target, source);
                        if (!result) {
                            m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                                syntax.span,
                                "invalid compound update assignment");
                        }
                        else if (!isImplicitlyConvertible(result, target)) {
                            m_context.diagnostics().error(DiagnosticCode::kTypeMismatch,
                                syntax.span,
                                "compound update result " + typeName(result) +
                                " cannot be assigned to " +
                                typeName(target));
                        }
                    }
                }
            }
            break;
        }

        case AstKind::kDeleteStmt: {
            const auto& syntax = static_cast<const DeleteStmt&>(statement);
            if (syntax.where) {
                (void)requireBoolean(syntax.where, module, state);
            }
            break;
        }

        case AstKind::kTransactionStmt: {
            const auto& syntax = static_cast<const TransactionStmt&>(statement);
            if (syntax.body) {
                checkBlock(*syntax.body, function, module, state);
            }
            break;
        }

        case AstKind::kBlockStmt:
            checkBlock(static_cast<const BlockStmt&>(statement), function, module, state);
            break;

        default:
            break;
        }
    }

    SemanticType* TypeChecker::checkExpression(const Expr* expression,
        ModuleSymbol& module,
        FlowState& state,
        SemanticType* expected)
    {

        if (!expression) {
            return nullptr;
        }

        SemanticType* result = nullptr;

        switch (expression->kind) {
        case AstKind::kLiteralExpr:
            result = checkLiteral(static_cast<const LiteralExpr&>(*expression), expected);
            break;
        case AstKind::kStringLiteralExpr:
            result = m_context.types().primitive(SemanticTypeKind::kString);
            break;
        case AstKind::kIdentifierExpr:
            result =
                checkIdentifier(static_cast<const IdentifierExpr&>(*expression), module, state);
            break;
        case AstKind::kUnaryExpr:
            result =
                checkUnary(static_cast<const UnaryExpr&>(*expression), module, state, expected);
            break;
        case AstKind::kBinaryExpr:
            result = checkBinary(static_cast<const BinaryExpr&>(*expression), module, state);
            break;
        case AstKind::kAssignmentExpr:
            result =
                checkAssignment(static_cast<const AssignmentExpr&>(*expression), module, state);
            break;
        case AstKind::kCallExpr:
            result = checkCall(static_cast<const CallExpr&>(*expression), module, state);
            break;
        case AstKind::kMemberExpr:
            result = checkMember(static_cast<const MemberExpr&>(*expression), module, state);
            break;
        case AstKind::kIndexExpr:
            result = checkIndex(static_cast<const IndexExpr&>(*expression), module, state);
            break;
        case AstKind::kNewObjectExpr:
            result =
                checkNewObject(static_cast<const NewObjectExpr&>(*expression), module, state);
            break;
        case AstKind::kNewArrayExpr:
            result = checkNewArray(static_cast<const NewArrayExpr&>(*expression), module, state);
            break;
        case AstKind::kAnonymousObjectExpr:
            result = checkAnonymousObject(
                static_cast<const AnonymousObjectExpr&>(*expression), module, state);
            break;
        case AstKind::kQueryExpr:
            result = checkQuery(static_cast<const QueryExpr&>(*expression), module, state);
            break;
        default:
            break;
        }

        if (result) {
            recordType(*expression, result);
        }
        return result;
    }

    SemanticType* TypeChecker::checkLiteral(const LiteralExpr& expression, SemanticType* expected)
    {

        switch (expression.literalKind) {
        case LiteralKind::kInteger:
            if (expected) {
                SemanticType* direct = unwrapNullable(expected);
                if (direct && isInteger(direct) && integerLiteralFits(expression, direct)) {
                    return direct;
                }
            }
            return inferIntegerLiteral(expression);

        case LiteralKind::kFloat:
            if (expected) {
                SemanticType* direct = unwrapNullable(expected);
                if (direct && direct->kind() == SemanticTypeKind::kFloat32) {
                    return direct;
                }
            }
            return m_context.types().primitive(SemanticTypeKind::kFloat64);

        case LiteralKind::kChar:
            return m_context.types().primitive(SemanticTypeKind::kChar);

        case LiteralKind::kBool:
            return m_context.types().primitive(SemanticTypeKind::kBool);

        case LiteralKind::kNull:
            return m_context.types().nullType();
        }

        return m_context.types().errorType();
    }

    SemanticType* TypeChecker::checkIdentifier(const IdentifierExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        Symbol* symbol = m_context.referencedSymbol(&expression);
        if (!symbol) {
            return m_context.types().errorType();
        }

        SemanticType* type = symbolValueType(symbol, module, state);
        if (!type) {
            m_context.diagnostics().error(DiagnosticCode::kNotAValue,
                expression.span,
                "symbol '" + std::string(symbol->name()) +
                "' is not a value");
            return nullptr;
        }
        return type;
    }

    SemanticType* TypeChecker::checkUnary(const UnaryExpr& expression,
        ModuleSymbol& module,
        FlowState& state,
        SemanticType* expected)
    {

        if (expression.op == UnaryOp::kIncrement || expression.op == UnaryOp::kDecrement) {
            SemanticType* target = assignmentTargetType(expression.operand, module, state);
            if (!target) {
                return m_context.types().errorType();
            }
            if (!isNumeric(target) || isNullable(target)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "increment/decrement requires a non-null numeric target");
                return m_context.types().errorType();
            }
            clearNarrowingForTarget(expression.operand, state);
            return target;
        }

        SemanticType* operand = checkExpression(expression.operand, module, state, expected);
        if (!operand) {
            m_context.diagnostics().error(
                DiagnosticCode::kNotAValue, expression.span, "unary operator requires a value");
            return m_context.types().errorType();
        }

        if (expression.op == UnaryOp::kLogicalNot) {
            if (operand->kind() != SemanticTypeKind::kBool) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "operator ! requires bool, got " + typeName(operand));
                return m_context.types().errorType();
            }
            return operand;
        }

        if (!isNumeric(operand) || isNullable(operand)) {
            m_context.diagnostics().error(
                DiagnosticCode::kInvalidOperand,
                expression.span,
                "unary numeric operator requires a non-null numeric operand, got " + typeName(operand));
            return m_context.types().errorType();
        }

        return operand;
    }

    SemanticType* TypeChecker::checkBinary(const BinaryExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        if (expression.op == BinaryOp::kLogicalAnd) {
            SemanticType* left = checkExpression(expression.left, module, state);
            if (!left || left->kind() != SemanticTypeKind::kBool) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "left operand of && must be bool");
            }
            FlowState rightState = state;
            deriveNarrowing(expression.left, true, rightState);
            SemanticType* right = checkExpression(expression.right, module, rightState);
            if (!right || right->kind() != SemanticTypeKind::kBool) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "right operand of && must be bool");
            }
            return m_context.types().primitive(SemanticTypeKind::kBool);
        }

        if (expression.op == BinaryOp::kLogicalOr) {
            SemanticType* left = checkExpression(expression.left, module, state);
            if (!left || left->kind() != SemanticTypeKind::kBool) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "left operand of || must be bool");
            }
            FlowState rightState = state;
            deriveNarrowing(expression.left, false, rightState);
            SemanticType* right = checkExpression(expression.right, module, rightState);
            if (!right || right->kind() != SemanticTypeKind::kBool) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "right operand of || must be bool");
            }
            return m_context.types().primitive(SemanticTypeKind::kBool);
        }

        SemanticType* left = checkExpression(expression.left, module, state);
        SemanticType* right = checkExpression(expression.right, module, state);

        if (!left || !right) {
            m_context.diagnostics().error(
                DiagnosticCode::kNotAValue, expression.span, "binary operator requires two values");
            return m_context.types().errorType();
        }
        if (isError(left) || isError(right)) {
            return m_context.types().errorType();
        }

        switch (expression.op) {
        case BinaryOp::kEqual:
        case BinaryOp::kNotEqual:
            if (!equalityComparable(left, right)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "cannot compare " + typeName(left) + " and " +
                    typeName(right));
            }
            else if (isNumeric(unwrapNullable(left)) && isNumeric(unwrapNullable(right)) &&
                !isNullable(left) && !isNullable(right)) {
                if (SemanticType* common = commonNumericType(left, right)) {
                    recordConversion(*expression.left, left, common);
                    recordConversion(*expression.right, right, common);
                }
            }
            return m_context.types().primitive(SemanticTypeKind::kBool);

        case BinaryOp::kLess:
        case BinaryOp::kLessEqual:
        case BinaryOp::kGreater:
        case BinaryOp::kGreaterEqual:
            if (!relationalComparable(left, right)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "relational comparison is not defined for " +
                    typeName(left) + " and " + typeName(right));
            }
            else if (isNumeric(left) && isNumeric(right)) {
                if (SemanticType* common = commonNumericType(left, right)) {
                    recordConversion(*expression.left, left, common);
                    recordConversion(*expression.right, right, common);
                }
            }
            return m_context.types().primitive(SemanticTypeKind::kBool);

        default:
            break;
        }

        SemanticType* result = arithmeticResult(expression.op, left, right);
        if (!result) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                expression.span,
                "operator is not defined for " + typeName(left) + " and " +
                typeName(right));
            return m_context.types().errorType();
        }
        if (isNumeric(left) && isNumeric(right)) {
            recordConversion(*expression.left, left, result);
            recordConversion(*expression.right, right, result);
        }
        return result;
    }

    SemanticType* TypeChecker::checkAssignment(const AssignmentExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        SemanticType* target = assignmentTargetType(expression.target, module, state);
        if (!target) {
            return m_context.types().errorType();
        }

        SemanticType* source = checkExpression(expression.value, module, state, target);
        if (!source) {
            m_context.diagnostics().error(
                DiagnosticCode::kNotAValue, expression.span, "assignment requires a value");
            return m_context.types().errorType();
        }

        if (expression.op == AssignmentOp::kAssign) {
            if (!requireConvertible(*expression.value, source, target, expression.span)) {
                return m_context.types().errorType();
            }
        }
        else {
            BinaryOp op = BinaryOp::kAdd;
            if (expression.op == AssignmentOp::kSubtractAssign)
                op = BinaryOp::kSubtract;
            if (expression.op == AssignmentOp::kMultiplyAssign)
                op = BinaryOp::kMultiply;
            if (expression.op == AssignmentOp::kDivideAssign)
                op = BinaryOp::kDivide;

            SemanticType* result = arithmeticResult(op, target, source);
            if (!result) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                    expression.span,
                    "invalid operands for compound assignment");
                return m_context.types().errorType();
            }
            if (!isImplicitlyConvertible(result, target)) {
                m_context.diagnostics().error(DiagnosticCode::kTypeMismatch,
                    expression.span,
                    "compound assignment result " + typeName(result) +
                    " cannot be stored in " + typeName(target));
                return m_context.types().errorType();
            }
        }

        clearNarrowingForTarget(expression.target, state);
        return target;
    }

    SemanticType* TypeChecker::checkCall(const CallExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        Symbol* symbol = m_context.referencedSymbol(&expression);
        if (symbol) {
            if (symbol->kind() == SymbolKind::kFunction ||
                symbol->kind() == SymbolKind::kExternFunction) {
                return checkFunctionCall(
                    expression, *static_cast<FunctionSymbol*>(symbol), module, state);
            }
            if (symbol->kind() == SymbolKind::kBuiltin) {
                return checkBuiltinCall(
                    expression, *static_cast<BuiltinSymbol*>(symbol), module, state);
            }
        }

        if (expression.callee && expression.callee->kind == AstKind::kMemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(*expression.callee);
            SemanticType* objectType = checkExpression(member.object, module, state);
            SemanticType* baseType = unwrapNullable(objectType);
            if (baseType && baseType->kind() == SemanticTypeKind::kArray) {
                return checkArrayMethodCall(expression, member, objectType, module, state);
            }
        }

        m_context.diagnostics().error(
            DiagnosticCode::kNotCallable, expression.span, "expression is not callable");
        return m_context.types().errorType();
    }

    SemanticType* TypeChecker::checkMember(const MemberExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        Symbol* member = m_context.referencedSymbol(&expression);

        if (member && member->kind() == SymbolKind::kEnumMember) {
            return enumMemberType(*static_cast<EnumMemberSymbol*>(member));
        }

        if (member &&
            (member->kind() == SymbolKind::kFunction || member->kind() == SymbolKind::kExternFunction)) {
            m_context.diagnostics().error(
                DiagnosticCode::kNotAValue, expression.span, "functions are not first-class values");
            return nullptr;
        }

        SemanticType* objectType = checkExpression(expression.object, module, state);
        if (!objectType) {
            return m_context.types().errorType();
        }
        if (isError(objectType)) {
            return objectType;
        }

        bool liftedLeftJoin = false;
        if (isNullable(objectType)) {
            Symbol* objectSymbol = m_context.referencedSymbol(expression.object);
            if (m_queryDepth > 0 && objectSymbol && objectSymbol->kind() == SymbolKind::kQueryAlias) {
                liftedLeftJoin = true;
                objectType = unwrapNullable(objectType);
            }
            else {
                m_context.diagnostics().error(DiagnosticCode::kNullableMemberAccess,
                    expression.span,
                    "member access on nullable value requires a null check");
                return m_context.types().errorType();
            }
        }

        if (objectType->kind() == SemanticTypeKind::kArray && expression.member.text == "length") {
            return m_context.types().canonicalInt();
        }

        if (objectType->kind() == SemanticTypeKind::kRecord) {
            SemanticType* field = static_cast<RecordType*>(objectType)->fieldType(expression.member.text);
            if (!field) {
                m_context.diagnostics().error(DiagnosticCode::kUnknownMember,
                    expression.span,
                    "anonymous record has no field '" +
                    std::string(expression.member.text) + "'");
                return m_context.types().errorType();
            }
            return liftedLeftJoin ? makeNullable(field) : field;
        }

        FieldSymbol* field = member && member->kind() == SymbolKind::kField
            ? static_cast<FieldSymbol*>(member)
            : lookupField(objectType, expression.member.text);

        if (!field) {
            m_context.diagnostics().error(DiagnosticCode::kUnknownMember,
                expression.span,
                "type " + typeName(objectType) + " has no field '" +
                std::string(expression.member.text) + "'");
            return m_context.types().errorType();
        }

        if (!member) {
            m_context.bindReference(expression, *field);
        }

        return liftedLeftJoin ? makeNullable(field->type) : field->type;
    }

    SemanticType* TypeChecker::checkIndex(const IndexExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        SemanticType* object = checkExpression(expression.object, module, state);
        SemanticType* index = checkExpression(expression.index, module, state);

        if (!object || !index) {
            return m_context.types().errorType();
        }
        if (isNullable(object)) {
            m_context.diagnostics().error(DiagnosticCode::kNullableMemberAccess,
                expression.span,
                "indexing nullable value requires a null check");
            return m_context.types().errorType();
        }
        if (object->kind() != SemanticTypeKind::kArray) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidIndexTarget,
                expression.span,
                "index target must be an array, got " + typeName(object));
            return m_context.types().errorType();
        }
        if (!isInteger(index) || isNullable(index)) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidIndexType,
                expression.span,
                "array index must be an integer, got " + typeName(index));
            return m_context.types().errorType();
        }

        return static_cast<ArrayType*>(object)->element();
    }

    SemanticType* TypeChecker::checkNewObject(const NewObjectExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        Symbol* typeSymbol = m_context.referencedSymbol(&expression);
        SemanticType* type = typeFromTypeSymbol(typeSymbol);
        if (!type || (type->kind() != SemanticTypeKind::kStruct && type->kind() != SemanticTypeKind::kTable)) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                expression.span,
                "new object requires a struct or table type");
            return m_context.types().errorType();
        }

        Scope* members = nullptr;
        if (type->kind() == SemanticTypeKind::kStruct) {
            members = static_cast<StructType*>(type)->symbol()->memberScope;
        }
        else {
            members = static_cast<TableType*>(type)->symbol()->memberScope;
        }

        std::unordered_set<std::string> initialized;

        for (const auto& item : expression.fields) {
            const std::string name(item.name.text);
            if (!initialized.insert(name).second) {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateInitializerField,
                    item.name.span,
                    "field '" + name + "' is initialized more than once");
                continue;
            }

            Symbol* fieldBase = members ? members->lookupLocal(name) : nullptr;
            if (!fieldBase || fieldBase->kind() != SymbolKind::kField) {
                m_context.diagnostics().error(DiagnosticCode::kUnknownInitializerField,
                    item.name.span,
                    "type " + typeName(type) + " has no field '" + name +
                    "'");
                (void)checkExpression(item.value, module, state);
                continue;
            }

            auto* field = static_cast<FieldSymbol*>(fieldBase);
            SemanticType* source = checkExpression(item.value, module, state, field->type);
            if (source) {
                (void)requireConvertible(*item.value, source, field->type, item.name.span);
            }
        }

        auto checkRequired = [&](const std::pmr::vector<FieldSymbol*>& fields) {
            for (auto* field : fields) {
                if (!field || initialized.contains(std::string(field->name()))) {
                    continue;
                }
                const auto* syntax = field->declaration
                    ? static_cast<const FieldDecl*>(field->declaration)
                    : nullptr;
                if (!syntax) {
                    continue;
                }
                bool optional =
                    syntax->defaultValue != nullptr || syntax->autoIncrement || isNullable(field->type);
                if (!optional) {
                    m_context.diagnostics().error(DiagnosticCode::kMissingInitializerField,
                        expression.span,
                        "required field '" + std::string(field->name()) +
                        "' is missing from " + typeName(type) +
                        " initializer");
                }
            }
            };

        if (type->kind() == SemanticTypeKind::kStruct) {
            checkRequired(static_cast<StructType*>(type)->symbol()->fields);
        }
        else {
            checkRequired(static_cast<TableType*>(type)->symbol()->fields);
        }

        return type;
    }

    SemanticType* TypeChecker::checkNewArray(const NewArrayExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        Symbol* symbol = m_context.referencedSymbol(&expression);
        SemanticType* element = typeFromTypeSymbol(symbol);

        if (!element && symbol && symbol->kind() == SymbolKind::kBuiltin) {
            element = builtinType(symbol->name());
        }

        if (!element) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                expression.span,
                "array element does not name a type");
            element = m_context.types().errorType();
        }

        if (expression.initialLength) {
            SemanticType* length = checkExpression(expression.initialLength, module, state);
            if (!length || !isInteger(length) || isNullable(length)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidArrayLength,
                    expression.initialLength->span,
                    "array length must be a non-null integer");
            }
        }

        for (auto* value : expression.elements) {
            SemanticType* source = checkExpression(value, module, state, element);
            if (source) {
                (void)requireConvertible(*value, source, element, value->span);
            }
        }

        return m_context.types().array(element);
    }

    SemanticType* TypeChecker::checkAnonymousObject(const AnonymousObjectExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        auto* record = m_context.types().record();
        std::unordered_set<std::string> names;

        for (const auto& item : expression.fields) {
            const std::string name(item.name.text);
            if (!names.insert(name).second) {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateInitializerField,
                    item.name.span,
                    "anonymous record field '" + name + "' is duplicated");
                continue;
            }

            SemanticType* value = checkExpression(item.value, module, state);
            if (!value) {
                value = m_context.types().errorType();
            }
            record->addField(name, value);
        }

        return record;
    }

    SemanticType* TypeChecker::checkQuery(const QueryExpr& expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        ++m_queryDepth;
        FlowState queryState = state;

        for (const auto& join : expression.joins) {
            (void)requireBoolean(join.condition, module, queryState);
        }
        if (expression.where) {
            (void)requireBoolean(expression.where, module, queryState);
        }
        for (auto* group : expression.groupBy) {
            (void)checkExpression(group, module, queryState);
        }
        if (expression.having) {
            (void)requireBoolean(expression.having, module, queryState);
        }
        for (const auto& order : expression.orderBy) {
            (void)checkExpression(order.expression, module, queryState);
        }

        auto checkPage = [&](const Expr* page) {
            if (!page)
                return;
            SemanticType* type = checkExpression(page, module, queryState);
            if (!type || !isInteger(type) || isNullable(type)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidArrayLength,
                    page->span,
                    "skip/take requires a non-null integer");
            }
            };
        checkPage(expression.skip);
        checkPage(expression.take);

        SemanticType* projection = checkExpression(expression.projection, module, queryState);
        if (!projection) {
            projection = m_context.types().errorType();
        }

        --m_queryDepth;

        switch (expression.mode) {
        case QueryResultMode::kMany:
            return m_context.types().array(projection);
        case QueryResultMode::kFirst:
            return makeNullable(projection);
        case QueryResultMode::kSingle:
            return projection;
        case QueryResultMode::kCount:
            return m_context.types().canonicalInt();
        case QueryResultMode::kExists:
            return m_context.types().primitive(SemanticTypeKind::kBool);
        }

        return m_context.types().errorType();
    }

    SemanticType* TypeChecker::checkArrayMethodCall(const CallExpr& expression,
        const MemberExpr& member,
        SemanticType* object,
        ModuleSymbol& module,
        FlowState& state)
    {

        if (!object || isError(object)) {
            return m_context.types().errorType();
        }
        if (isNullable(object)) {
            m_context.diagnostics().error(DiagnosticCode::kNullableMemberAccess,
                member.span,
                "array method call on nullable value requires a null check");
            return m_context.types().errorType();
        }
        if (object->kind() != SemanticTypeKind::kArray) {
            return nullptr;
        }

        SemanticType* element = static_cast<ArrayType*>(object)->element();
        const std::string_view name = member.member.text;

        if (name == "append") {
            if (expression.arguments.size() != 1) {
                m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                    expression.span,
                    "array.append expects exactly one argument");
                return m_context.types().errorType();
            }
            SemanticType* source = checkExpression(expression.arguments[0], module, state, element);
            if (source) {
                (void)requireConvertible(
                    *expression.arguments[0], source, element, expression.arguments[0]->span);
            }
            return m_context.types().noValueType();
        }

        if (name == "removeAt") {
            if (expression.arguments.size() != 1) {
                m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                    expression.span,
                    "array.removeAt expects exactly one argument");
                return m_context.types().errorType();
            }
            SemanticType* index = checkExpression(expression.arguments[0], module, state);
            if (!index || !isInteger(index) || isNullable(index)) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidIndexType,
                    expression.arguments[0]->span,
                    "array.removeAt index must be a non-null integer");
            }
            return m_context.types().noValueType();
        }

        if (name == "clear") {
            if (!expression.arguments.empty()) {
                m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                    expression.span,
                    "array.clear expects no arguments");
                return m_context.types().errorType();
            }
            return m_context.types().noValueType();
        }

        if (name == "length") {
            m_context.diagnostics().error(DiagnosticCode::kNotCallable,
                expression.span,
                "array.length is a property, not a function");
            return m_context.types().errorType();
        }

        m_context.diagnostics().error(DiagnosticCode::kUnknownMember,
            expression.span,
            "array has no method '" + std::string(name) + "'");
        return m_context.types().errorType();
    }

    SemanticType* TypeChecker::checkBuiltinCall(const CallExpr& expression,
        BuiltinSymbol& builtin,
        ModuleSymbol& module,
        FlowState& state)
    {

        const std::string_view name = builtin.name();

        if (name == "count" || name == "sum" || name == "avg" || name == "min" || name == "max") {

            if (m_queryDepth == 0) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidBuiltinUsage,
                    expression.span,
                    "aggregate '" + std::string(name) +
                    "' is only valid inside a query");
            }
            if (expression.arguments.size() != 1) {
                m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                    expression.span,
                    "aggregate '" + std::string(name) +
                    "' expects one argument");
                return m_context.types().errorType();
            }

            SemanticType* argument = checkExpression(expression.arguments[0], module, state);
            if (!argument) {
                return m_context.types().errorType();
            }

            if (name == "count") {
                return m_context.types().canonicalInt();
            }
            if (name == "sum") {
                if (!isNumeric(argument) || isNullable(argument)) {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                        expression.span,
                        "sum requires a non-null numeric argument");
                    return m_context.types().errorType();
                }
                return argument;
            }
            if (name == "avg") {
                if (!isNumeric(argument) || isNullable(argument)) {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                        expression.span,
                        "avg requires a non-null numeric argument");
                    return m_context.types().errorType();
                }
                if (argument->kind() == SemanticTypeKind::kFloat32 || argument->kind() == SemanticTypeKind::kFloat64) {
                    return m_context.types().primitive(SemanticTypeKind::kFloat64);
                }
                return m_context.types().primitive(SemanticTypeKind::kDecimal);
            }

            if (isNumeric(argument) || argument->kind() == SemanticTypeKind::kChar ||
                argument->kind() == SemanticTypeKind::kDate || argument->kind() == SemanticTypeKind::kTime ||
                argument->kind() == SemanticTypeKind::kDateTime || argument->kind() == SemanticTypeKind::kString) {
                return argument;
            }

            m_context.diagnostics().error(DiagnosticCode::kInvalidOperand,
                expression.span,
                std::string(name) + " requires an ordered scalar argument");
            return m_context.types().errorType();
        }

        SemanticType* target = builtinType(name);
        if (!target) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidBuiltinUsage,
                expression.span,
                "unknown builtin '" + std::string(name) + "'");
            return m_context.types().errorType();
        }
        if (expression.arguments.size() != 1) {
            m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                expression.span,
                "type conversion '" + std::string(name) +
                "' expects one argument");
            return m_context.types().errorType();
        }

        SemanticType* source = checkExpression(expression.arguments[0], module, state);
        if (!source) {
            return m_context.types().errorType();
        }
        if (!isExplicitlyConvertible(source, target)) {
            m_context.diagnostics().error(DiagnosticCode::kInvalidConversion,
                expression.span,
                "cannot explicitly convert " + typeName(source) + " to " +
                typeName(target));
            return m_context.types().errorType();
        }
        return target;
    }

    SemanticType* TypeChecker::checkFunctionCall(const CallExpr& expression,
        FunctionSymbol& function,
        ModuleSymbol& module,
        FlowState& state)
    {

        if (expression.arguments.size() != function.parameters.size()) {
            m_context.diagnostics().error(DiagnosticCode::kArgumentCountMismatch,
                expression.span,
                "function '" + std::string(function.name()) + "' expects " +
                std::to_string(function.parameters.size()) +
                " arguments, got " +
                std::to_string(expression.arguments.size()));
        }

        const std::size_t count = std::min(expression.arguments.size(), function.parameters.size());

        for (std::size_t i = 0; i < count; ++i) {
            SemanticType* target = function.parameters[i]->type;
            SemanticType* source = checkExpression(expression.arguments[i], module, state, target);
            if (source && target) {
                (void)requireConvertible(
                    *expression.arguments[i], source, target, expression.arguments[i]->span);
            }
        }

        for (std::size_t i = count; i < expression.arguments.size(); ++i) {
            (void)checkExpression(expression.arguments[i], module, state);
        }

        return function.returnType ? function.returnType : m_context.types().noValueType();
    }

    SemanticType* TypeChecker::assignmentTargetType(const Expr* target,
        ModuleSymbol& module,
        FlowState& state,
        bool diagnose)
    {

        if (!target) {
            return nullptr;
        }

        if (target->kind == AstKind::kIdentifierExpr) {
            Symbol* symbol = m_context.referencedSymbol(target);
            if (!symbol) {
                return m_context.types().errorType();
            }

            if (symbol->kind() == SymbolKind::kGlobalVariable ||
                symbol->kind() == SymbolKind::kLocalVariable ||
                symbol->kind() == SymbolKind::kParameter) {
                auto* variable = static_cast<VariableSymbol*>(symbol);
                if (variable->isConst) {
                    if (diagnose) {
                        m_context.diagnostics().error(DiagnosticCode::kCannotAssignConst,
                            target->span,
                            "cannot assign to const '" +
                            std::string(variable->name()) + "'");
                    }
                    return nullptr;
                }
                return symbolValueType(variable, module, state);
            }

            if (diagnose) {
                m_context.diagnostics().error(DiagnosticCode::kInvalidAssignmentTarget,
                    target->span,
                    "symbol '" + std::string(symbol->name()) +
                    "' is not assignable");
            }
            return nullptr;
        }

        if (target->kind == AstKind::kMemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(*target);
            SemanticType* object = checkExpression(member.object, module, state);
            if (!object || isError(object)) {
                return m_context.types().errorType();
            }
            if (isNullable(object)) {
                if (diagnose) {
                    m_context.diagnostics().error(
                        DiagnosticCode::kNullableMemberAccess,
                        target->span,
                        "cannot assign through a nullable object without a null check");
                }
                return nullptr;
            }
            FieldSymbol* field = lookupField(object, member.member.text);
            if (!field) {
                if (diagnose) {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidAssignmentTarget,
                        target->span,
                        "member is not an assignable field");
                }
                return nullptr;
            }
            m_context.bindReference(member, *field);
            return field->type;
        }

        if (target->kind == AstKind::kIndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*target);
            SemanticType* object = checkExpression(index.object, module, state);
            SemanticType* indexType = checkExpression(index.index, module, state);
            if (!object || !indexType) {
                return nullptr;
            }
            if (object->kind() != SemanticTypeKind::kArray) {
                if (diagnose) {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidAssignmentTarget,
                        target->span,
                        "only array elements are assignable by index");
                }
                return nullptr;
            }
            if (!isInteger(indexType) || isNullable(indexType)) {
                if (diagnose) {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidIndexType,
                        index.index->span,
                        "array index must be a non-null integer");
                }
                return nullptr;
            }
            return static_cast<ArrayType*>(object)->element();
        }

        if (diagnose) {
            m_context.diagnostics().error(
                DiagnosticCode::kInvalidAssignmentTarget, target->span, "expression is not assignable");
        }
        return nullptr;
    }

    bool TypeChecker::requireConvertible(const Expr& expression,
        SemanticType* source,
        SemanticType* target,
        SourceSpan span)
    {

        if (!source || !target || isError(source) || isError(target)) {
            return true;
        }
        if (isNoValue(source)) {
            m_context.diagnostics().error(
                DiagnosticCode::kNotAValue, span, "expression does not produce a value");
            return false;
        }
        if (!isImplicitlyConvertible(source, target)) {
            m_context.diagnostics().error(DiagnosticCode::kTypeMismatch,
                span,
                "cannot implicitly convert " + typeName(source) + " to " +
                typeName(target));
            return false;
        }
        recordConversion(expression, source, target);
        return true;
    }

    bool TypeChecker::requireBoolean(const Expr* expression,
        ModuleSymbol& module,
        FlowState& state)
    {

        if (!expression) {
            return true;
        }
        SemanticType* type = checkExpression(expression, module, state);
        if (!type || type->kind() != SemanticTypeKind::kBool) {
            m_context.diagnostics().error(DiagnosticCode::kConditionNotBool,
                expression->span,
                "condition must be bool, got " + typeName(type));
            return false;
        }
        return true;
    }

    SemanticType* TypeChecker::symbolValueType(Symbol* symbol, ModuleSymbol& module, const FlowState& state)
    {

        if (!symbol) {
            return nullptr;
        }

        if (auto it = state.narrowed.find(symbol); it != state.narrowed.end()) {
            return it->second;
        }

        switch (symbol->kind()) {
        case SymbolKind::kGlobalVariable: {
            auto* variable = static_cast<VariableSymbol*>(symbol);
            if (!variable->type) {
                checkGlobal(*variable, module);
            }
            return variable->type;
        }
        case SymbolKind::kLocalVariable:
        case SymbolKind::kParameter:
            return static_cast<VariableSymbol*>(symbol)->type;
        case SymbolKind::kField:
            return static_cast<FieldSymbol*>(symbol)->type;
        case SymbolKind::kQueryAlias:
            return static_cast<QueryAliasSymbol*>(symbol)->type;
        case SymbolKind::kEnumMember:
            return enumMemberType(*static_cast<EnumMemberSymbol*>(symbol));
        default:
            return nullptr;
        }
    }

    SemanticType* TypeChecker::enumMemberType(EnumMemberSymbol& member) const
    {
        Scope* scope = member.declaringScope;
        Symbol* owner = scope ? scope->owner() : nullptr;
        if (owner && owner->kind() == SymbolKind::kEnum) {
            return static_cast<EnumSymbol*>(owner)->type;
        }
        return m_context.types().errorType();
    }

    SemanticType* TypeChecker::typeFromTypeSymbol(Symbol* symbol) const
    {
        if (!symbol) {
            return nullptr;
        }
        switch (symbol->kind()) {
        case SymbolKind::kStruct:
            return static_cast<StructSymbol*>(symbol)->type;
        case SymbolKind::kTable:
            return static_cast<TableSymbol*>(symbol)->type;
        case SymbolKind::kEnum:
            return static_cast<EnumSymbol*>(symbol)->type;
        case SymbolKind::kBuiltin:
            return builtinType(symbol->name());
        default:
            return nullptr;
        }
    }

    SemanticType* TypeChecker::builtinType(std::string_view name) const
    {
        if (name == "bool")
            return m_context.types().primitive(SemanticTypeKind::kBool);
        if (name == "char")
            return m_context.types().primitive(SemanticTypeKind::kChar);
        if (name == "int" || name == "int32")
            return m_context.types().primitive(SemanticTypeKind::kInt32);
        if (name == "int64")
            return m_context.types().primitive(SemanticTypeKind::kInt64);
        if (name == "uint" || name == "uint32")
            return m_context.types().primitive(SemanticTypeKind::kUInt32);
        if (name == "uint64")
            return m_context.types().primitive(SemanticTypeKind::kUInt64);
        if (name == "float32")
            return m_context.types().primitive(SemanticTypeKind::kFloat32);
        if (name == "float64")
            return m_context.types().primitive(SemanticTypeKind::kFloat64);
        if (name == "decimal")
            return m_context.types().primitive(SemanticTypeKind::kDecimal);
        if (name == "string")
            return m_context.types().primitive(SemanticTypeKind::kString);
        if (name == "bytes")
            return m_context.types().primitive(SemanticTypeKind::kBytes);
        if (name == "date")
            return m_context.types().primitive(SemanticTypeKind::kDate);
        if (name == "time")
            return m_context.types().primitive(SemanticTypeKind::kTime);
        if (name == "datetime")
            return m_context.types().primitive(SemanticTypeKind::kDateTime);
        return nullptr;
    }

    FieldSymbol* TypeChecker::lookupField(SemanticType* type, std::string_view name) const
    {
        type = unwrapNullable(type);
        if (!type) {
            return nullptr;
        }

        Scope* scope = nullptr;
        if (type->kind() == SemanticTypeKind::kStruct) {
            scope = static_cast<StructType*>(type)->symbol()->memberScope;
        }
        else if (type->kind() == SemanticTypeKind::kTable) {
            scope = static_cast<TableType*>(type)->symbol()->memberScope;
        }

        Symbol* symbol = scope ? scope->lookupLocal(name) : nullptr;
        return symbol && symbol->kind() == SymbolKind::kField ? static_cast<FieldSymbol*>(symbol)
            : nullptr;
    }

    bool TypeChecker::isNumeric(SemanticType* type) const
    {
        type = unwrapNullable(type);
        if (!type)
            return false;
        switch (type->kind()) {
        case SemanticTypeKind::kInt32:
        case SemanticTypeKind::kInt64:
        case SemanticTypeKind::kUInt32:
        case SemanticTypeKind::kUInt64:
        case SemanticTypeKind::kFloat32:
        case SemanticTypeKind::kFloat64:
        case SemanticTypeKind::kDecimal:
            return true;
        default:
            return false;
        }
    }

    bool TypeChecker::isInteger(SemanticType* type) const
    {
        type = unwrapNullable(type);
        if (!type)
            return false;
        return type->kind() == SemanticTypeKind::kInt32 || type->kind() == SemanticTypeKind::kInt64 ||
            type->kind() == SemanticTypeKind::kUInt32 || type->kind() == SemanticTypeKind::kUInt64;
    }

    bool TypeChecker::isSignedInteger(SemanticType* type) const
    {
        type = unwrapNullable(type);
        return type && (type->kind() == SemanticTypeKind::kInt32 || type->kind() == SemanticTypeKind::kInt64);
    }

    bool TypeChecker::isUnsignedInteger(SemanticType* type) const
    {
        type = unwrapNullable(type);
        return type && (type->kind() == SemanticTypeKind::kUInt32 || type->kind() == SemanticTypeKind::kUInt64);
    }

    bool TypeChecker::isImplicitlyConvertible(SemanticType* source, SemanticType* target) const
    {
        if (!source || !target)
            return false;
        if (source == target)
            return true;
        if (isError(source) || isError(target))
            return true;

        if (target->kind() == SemanticTypeKind::kNullable) {
            SemanticType* targetInner = static_cast<NullableType*>(target)->inner();
            if (source->kind() == SemanticTypeKind::kNull) {
                return true;
            }
            if (source->kind() == SemanticTypeKind::kNullable) {
                return isImplicitlyConvertible(static_cast<NullableType*>(source)->inner(),
                    targetInner);
            }
            return isImplicitlyConvertible(source, targetInner);
        }

        if (source->kind() == SemanticTypeKind::kNullable || source->kind() == SemanticTypeKind::kNull) {
            return false;
        }

        if (!isNumeric(source) || !isNumeric(target)) {
            return false;
        }

        switch (source->kind()) {
        case SemanticTypeKind::kInt32:
            return target->kind() == SemanticTypeKind::kInt64 || target->kind() == SemanticTypeKind::kFloat64 ||
                target->kind() == SemanticTypeKind::kDecimal;
        case SemanticTypeKind::kInt64:
            return target->kind() == SemanticTypeKind::kDecimal;
        case SemanticTypeKind::kUInt32:
            return target->kind() == SemanticTypeKind::kUInt64 || target->kind() == SemanticTypeKind::kFloat64 ||
                target->kind() == SemanticTypeKind::kDecimal;
        case SemanticTypeKind::kUInt64:
            return target->kind() == SemanticTypeKind::kDecimal;
        case SemanticTypeKind::kFloat32:
            return target->kind() == SemanticTypeKind::kFloat64;
        default:
            return false;
        }
    }

    bool TypeChecker::isExplicitlyConvertible(SemanticType* source, SemanticType* target) const
    {
        if (!source || !target)
            return false;
        if (source == target || isError(source) || isError(target))
            return true;
        if (isNumeric(source) && isNumeric(target) && !isNullable(source) && !isNullable(target)) {
            return true;
        }
        return false;
    }

    SemanticType* TypeChecker::commonNumericType(SemanticType* left, SemanticType* right) const
    {
        if (!left || !right || isNullable(left) || isNullable(right) || !isNumeric(left) ||
            !isNumeric(right)) {
            return nullptr;
        }

        if ((isSignedInteger(left) && isUnsignedInteger(right)) ||
            (isUnsignedInteger(left) && isSignedInteger(right))) {
            return nullptr;
        }

        if (left == right) {
            return left;
        }

        constexpr SemanticTypeKind candidates[] = {
            SemanticTypeKind::kInt32,
            SemanticTypeKind::kInt64,
            SemanticTypeKind::kUInt32,
            SemanticTypeKind::kUInt64,
            SemanticTypeKind::kFloat32,
            SemanticTypeKind::kFloat64,
            SemanticTypeKind::kDecimal,
        };

        for (SemanticTypeKind kind : candidates) {
            SemanticType* candidate = m_context.types().primitive(kind);
            if (isImplicitlyConvertible(left, candidate) && isImplicitlyConvertible(right, candidate)) {
                return candidate;
            }
        }

        return nullptr;
    }

    SemanticType* TypeChecker::arithmeticResult(BinaryOp op, SemanticType* left, SemanticType* right) const
    {

        if (op == BinaryOp::kAdd && left && right && left->kind() == SemanticTypeKind::kString &&
            right->kind() == SemanticTypeKind::kString) {
            return left;
        }

        if (op == BinaryOp::kModulo) {
            if (!isInteger(left) || !isInteger(right) || isNullable(left) || isNullable(right)) {
                return nullptr;
            }
            return commonNumericType(left, right);
        }

        if (op != BinaryOp::kAdd && op != BinaryOp::kSubtract &&
            op != BinaryOp::kMultiply && op != BinaryOp::kDivide) {
            return nullptr;
        }

        return commonNumericType(left, right);
    }

    bool TypeChecker::equalityComparable(SemanticType* left, SemanticType* right) const
    {
        if (!left || !right)
            return false;
        if (isError(left) || isError(right))
            return true;
        if (left == right)
            return true;

        if (left->kind() == SemanticTypeKind::kNull)
            return isNullable(right);
        if (right->kind() == SemanticTypeKind::kNull)
            return isNullable(left);

        SemanticType* l = unwrapNullable(left);
        SemanticType* r = unwrapNullable(right);
        if (!l || !r)
            return false;

        if (l == r)
            return true;
        if (isNumeric(l) && isNumeric(r))
            return commonNumericType(l, r) != nullptr;
        return false;
    }

    bool TypeChecker::relationalComparable(SemanticType* left, SemanticType* right) const
    {
        if (!left || !right || isNullable(left) || isNullable(right))
            return false;
        if (isNumeric(left) && isNumeric(right))
            return commonNumericType(left, right) != nullptr;
        if (left != right)
            return false;
        return left->kind() == SemanticTypeKind::kChar || left->kind() == SemanticTypeKind::kDate ||
            left->kind() == SemanticTypeKind::kTime || left->kind() == SemanticTypeKind::kDateTime;
    }

    SemanticType* TypeChecker::makeNullable(SemanticType* type)
    {
        if (!type || isError(type))
            return type;
        if (type->kind() == SemanticTypeKind::kNullable)
            return type;
        return m_context.types().nullable(type);
    }

    SemanticType* TypeChecker::unwrapNullable(SemanticType* type) const
    {
        if (type && type->kind() == SemanticTypeKind::kNullable) {
            return static_cast<NullableType*>(type)->inner();
        }
        return type;
    }

    bool TypeChecker::isNullable(SemanticType* type) const
    {
        return type && type->kind() == SemanticTypeKind::kNullable;
    }

    bool TypeChecker::isError(SemanticType* type) const
    {
        return type && type->kind() == SemanticTypeKind::kError;
    }

    bool TypeChecker::isNoValue(SemanticType* type) const
    {
        return type && type->kind() == SemanticTypeKind::kNoValue;
    }

    void TypeChecker::deriveNarrowing(const Expr* condition, bool truth, FlowState& state)
    {

        if (!condition)
            return;

        if (condition->kind == AstKind::kUnaryExpr) {
            const auto& unary = static_cast<const UnaryExpr&>(*condition);
            if (unary.op == UnaryOp::kLogicalNot) {
                deriveNarrowing(unary.operand, !truth, state);
            }
            return;
        }

        if (condition->kind != AstKind::kBinaryExpr) {
            return;
        }

        const auto& binary = static_cast<const BinaryExpr&>(*condition);

        if (binary.op == BinaryOp::kLogicalAnd && truth) {
            deriveNarrowing(binary.left, true, state);
            deriveNarrowing(binary.right, true, state);
            return;
        }
        if (binary.op == BinaryOp::kLogicalOr && !truth) {
            deriveNarrowing(binary.left, false, state);
            deriveNarrowing(binary.right, false, state);
            return;
        }

        if (binary.op != BinaryOp::kEqual && binary.op != BinaryOp::kNotEqual) {
            return;
        }

        const IdentifierExpr* identifier = nullptr;
        if (isNullLiteral(binary.left) && binary.right &&
            binary.right->kind == AstKind::kIdentifierExpr) {
            identifier = static_cast<const IdentifierExpr*>(binary.right);
        }
        else if (isNullLiteral(binary.right) && binary.left &&
            binary.left->kind == AstKind::kIdentifierExpr) {
            identifier = static_cast<const IdentifierExpr*>(binary.left);
        }

        if (!identifier) {
            return;
        }

        Symbol* symbol = m_context.referencedSymbol(identifier);
        if (!symbol) {
            return;
        }

        SemanticType* original = nullptr;
        switch (symbol->kind()) {
        case SymbolKind::kGlobalVariable:
        case SymbolKind::kLocalVariable:
        case SymbolKind::kParameter:
            original = static_cast<VariableSymbol*>(symbol)->type;
            break;
        case SymbolKind::kQueryAlias:
            original = static_cast<QueryAliasSymbol*>(symbol)->type;
            break;
        default:
            return;
        }

        if (!isNullable(original)) {
            return;
        }

        bool nonNullOnTruth = binary.op == BinaryOp::kNotEqual;
        bool nonNull = truth == nonNullOnTruth;
        if (nonNull) {
            state.narrowed[symbol] = unwrapNullable(original);
        }
        else {
            state.narrowed.erase(symbol);
        }
    }

    void TypeChecker::clearNarrowingForTarget(const Expr* target, FlowState& state)
    {

        if (!target || target->kind != AstKind::kIdentifierExpr) {
            return;
        }
        if (Symbol* symbol = m_context.referencedSymbol(target)) {
            state.narrowed.erase(symbol);
        }
    }

    std::string TypeChecker::typeName(SemanticType* type) const
    {
        if (!type)
            return "<no-value>";

        switch (type->kind()) {
        case SemanticTypeKind::kBool:
            return "bool";
        case SemanticTypeKind::kChar:
            return "char";
        case SemanticTypeKind::kInt32:
            return "int32";
        case SemanticTypeKind::kInt64:
            return "int64";
        case SemanticTypeKind::kUInt32:
            return "uint32";
        case SemanticTypeKind::kUInt64:
            return "uint64";
        case SemanticTypeKind::kFloat32:
            return "float32";
        case SemanticTypeKind::kFloat64:
            return "float64";
        case SemanticTypeKind::kDecimal:
            return "decimal";
        case SemanticTypeKind::kString:
            return "string";
        case SemanticTypeKind::kBytes:
            return "bytes";
        case SemanticTypeKind::kDate:
            return "date";
        case SemanticTypeKind::kTime:
            return "time";
        case SemanticTypeKind::kDateTime:
            return "datetime";
        case SemanticTypeKind::kNull:
            return "null";
        case SemanticTypeKind::kNoValue:
            return "<no-value>";
        case SemanticTypeKind::kError:
            return "<error>";
        case SemanticTypeKind::kNullable:
            return typeName(static_cast<NullableType*>(type)->inner()) + "?";
        case SemanticTypeKind::kArray:
            return typeName(static_cast<ArrayType*>(type)->element()) + "[]";
        case SemanticTypeKind::kStruct:
            return std::string(static_cast<StructType*>(type)->symbol()->name());
        case SemanticTypeKind::kTable:
            return std::string(static_cast<TableType*>(type)->symbol()->name());
        case SemanticTypeKind::kEnum:
            return std::string(static_cast<EnumType*>(type)->symbol()->name());
        case SemanticTypeKind::kRecord: {
            const auto& fields = static_cast<RecordType*>(type)->fields();
            std::string out = "{";
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (i)
                    out += ", ";
                out += fields[i].name;
                out += ": ";
                out += typeName(fields[i].type);
            }
            out += "}";
            return out;
        }
        }
        return "<unknown>";
    }

    bool TypeChecker::integerLiteralFits(const LiteralExpr& expression, SemanticType* target) const
    {

        u64 value = 0;
        if (!parseUnsignedInteger(expression.raw, value)) {
            return false;
        }

        target = unwrapNullable(target);
        if (!target)
            return false;

        switch (target->kind()) {
        case SemanticTypeKind::kInt32:
            return value <= static_cast<u64>(std::numeric_limits<i32>::max());
        case SemanticTypeKind::kInt64:
            return value <= static_cast<u64>(std::numeric_limits<i64>::max());
        case SemanticTypeKind::kUInt32:
            return value <= static_cast<u64>(std::numeric_limits<u32>::max());
        case SemanticTypeKind::kUInt64:
            return true;
        default:
            return false;
        }
    }

    SemanticType* TypeChecker::inferIntegerLiteral(const LiteralExpr& expression) const
    {

        u64 value = 0;
        if (!parseUnsignedInteger(expression.raw, value)) {
            m_context.diagnostics().error(DiagnosticCode::kIntegerLiteralOutOfRange,
                expression.span,
                "integer literal is out of range");
            return m_context.types().errorType();
        }

        if (value <= static_cast<u64>(std::numeric_limits<i32>::max())) {
            return m_context.types().primitive(SemanticTypeKind::kInt32);
        }
        if (value <= static_cast<u64>(std::numeric_limits<i64>::max())) {
            return m_context.types().primitive(SemanticTypeKind::kInt64);
        }
        return m_context.types().primitive(SemanticTypeKind::kUInt64);
    }

    void TypeChecker::recordType(const Expr& expression, SemanticType* type)
    {
        m_context.bindExpressionType(expression, type);
    }

    void TypeChecker::recordConversion(const Expr& expression, SemanticType* source, SemanticType* target)
    {

        if (!source || !target || source == target) {
            return;
        }

        ConversionKind kind = ConversionKind::kWideningNumeric;
        if (target->kind() == SemanticTypeKind::kNullable) {
            if (source->kind() == SemanticTypeKind::kNull) {
                kind = ConversionKind::kNullToNullable;
            }
            else if (source->kind() == SemanticTypeKind::kNullable) {
                kind = ConversionKind::kNullableWidening;
            }
            else {
                kind = ConversionKind::kNullableWrap;
            }
        }

        m_context.bindImplicitConversion(expression, kind, target);
    }

} // namespace indigo
