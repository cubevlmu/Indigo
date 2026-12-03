/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/SsaLowering.hpp"
#include "indigo/frontend/SourceText.hpp"
#include "indigo/ir/DbLowering.hpp"
#include <algorithm>
#include <unordered_set>

namespace indigo {


    using VarMap = std::unordered_map<VariableSymbol*, RegisterId>;
    using VarSet = std::unordered_set<VariableSymbol*>;

    struct SsaLoweringFlow final
    {
        BlockId block;
        VarMap values;
        VarSet known;
        bool reachable = true;
    };

    struct LoopFrame final
    {
        BlockId breakTarget;
        BlockId continueTarget;
        std::vector<VariableSymbol*> carried;
    };

    struct TransactionFrame final
    {
        DatabaseId database;
        BlockId exitTarget;
        std::vector<VariableSymbol*> carried;
        std::size_t loopDepthAtEntry = 0;
    };

    static bool hasTerminator(const Function& fn, BlockId block)
    {
        return block.valid() && block.value < fn.blocks.size() &&
            !std::holds_alternative<std::monostate>(fn.blocks[block.value].terminator);
    }

    static std::vector<VariableSymbol*> sortedInitialized(const SsaLoweringFlow& flow)
    {
        std::vector<VariableSymbol*> out;
        out.reserve(flow.values.size());
        for (const auto& [symbol, reg] : flow.values) {
            if (symbol && reg.valid())
                out.push_back(symbol);
        }
        std::sort(out.begin(), out.end(), [](auto* a, auto* b) { return a->id() < b->id(); });
        return out;
    }

    static std::vector<VariableSymbol*> sortedKnown(const VarSet& known)
    {
        std::vector<VariableSymbol*> out(known.begin(), known.end());
        std::sort(out.begin(), out.end(), [](auto* a, auto* b) { return a->id() < b->id(); });
        return out;
    }

    class Lowerer final
    {
    public:
        Lowerer(LoweringContext& context, std::vector<LoweringIssue>& issues,
            const FuncDecl& syntax, FunctionSymbol& symbol, FunctionId function)
            : m_context(context), m_issues(issues), m_syntax(syntax), m_symbol(symbol),
            m_builder(context.output(), function)
        {
        }

        bool run()
        {
            SsaLoweringFlow flow;
            flow.block = m_builder.function().entry;

            const auto count =
                std::min(m_symbol.parameters.size(), m_builder.function().parameters.size());
            for (std::size_t i = 0; i < count; ++i) {
                auto* parameter = m_symbol.parameters[i];
                flow.known.insert(parameter);
                flow.values[parameter] = m_builder.function().parameters[i].reg;
            }

            if (!m_syntax.body) {
                m_builder.setUnreachable(flow.block);
                return m_issues.empty();
            }

            flow = lowerBlock(*m_syntax.body, std::move(flow), true);
            if (flow.reachable && !hasTerminator(m_builder.function(), flow.block)) {
                const auto returnKind =
                    m_context.output().types.at(m_builder.function().returnType.value).kind;
                if (returnKind == TypeKind::kUnit)
                    m_builder.setReturn(flow.block);
                else
                    m_builder.setUnreachable(flow.block);
            }
            return m_issues.empty();
        }

    private:
        LoweringContext& m_context;
        std::vector<LoweringIssue>& m_issues;
        const FuncDecl& m_syntax;
        FunctionSymbol& m_symbol;
        FunctionBuilder m_builder;
        std::vector<LoopFrame> m_loops;
        std::vector<TransactionFrame> m_transactions;

        void issue(SourceSpan source, std::string message)
        {
            m_issues.push_back({ source, std::move(message) });
        }

        TypeId exprType(const Expr& expr)
        {
            return m_context.lowerType(m_context.semantic().expressionType(&expr));
        }

        RegisterId emitConst(SsaLoweringFlow& flow, TypeId type, ConstantPayload value,
            SourceSpan source = {})
        {
            Constant c;
            c.type = type;
            c.value = std::move(value);
            auto id = m_context.output().addConstant(std::move(c));
            return m_builder.emit(flow.block, Opcode::kConst, type, {}, id.value, ConversionOp::kNone,
                source);
        }

        RegisterId boolConst(SsaLoweringFlow& flow, bool value, SourceSpan source = {})
        {
            auto* boolType = m_context.semantic().types().primitive(SemanticTypeKind::kBool);
            return emitConst(flow, m_context.lowerType(boolType), value, source);
        }

        std::optional<ConstantPayload> literalPayload(const LiteralExpr& literal,
            SemanticType* semanticType)
        {
            std::string raw(literal.raw);
            raw.erase(std::remove(raw.begin(), raw.end(), '_'), raw.end());
            try {
                switch (literal.literalKind) {
                case LiteralKind::kBool:
                    return ConstantPayload{ raw == "true" || raw == "TRUE" || raw == "True" };
                case LiteralKind::kNull:
                    return ConstantPayload{ std::monostate{} };
                case LiteralKind::kInteger: {
                    int base = 10;
                    std::size_t offset = 0;
                    if (raw.starts_with("0x") || raw.starts_with("0X")) {
                        base = 16;
                        offset = 2;
                    }
                    else if (raw.starts_with("0b") || raw.starts_with("0B")) {
                        base = 2;
                        offset = 2;
                    }
                    if (semanticType && (semanticType->kind() == SemanticTypeKind::kUInt32 ||
                        semanticType->kind() == SemanticTypeKind::kUInt64)) {
                        return ConstantPayload{
                            static_cast<u64>(std::stoull(raw.substr(offset), nullptr, base)) };
                    }
                    return ConstantPayload{
                        static_cast<i64>(std::stoll(raw.substr(offset), nullptr, base)) };
                }
                case LiteralKind::kFloat:
                    if (semanticType && semanticType->kind() == SemanticTypeKind::kDecimal)
                        return ConstantPayload{ raw };
                    return ConstantPayload{ std::stod(raw) };
                case LiteralKind::kChar:
                    return ConstantPayload{ static_cast<u64>(characterScalar(literal.raw)) };
                }
            }
            catch (...) {
                return std::nullopt;
            }
            return std::nullopt;
        }

        ConversionOp conversionOp(SemanticType* source, SemanticType* target,
            ConversionKind kind) const
        {
            if (!source || !target)
                return ConversionOp::kNone;
            using K = SemanticTypeKind;
            if (kind == ConversionKind::kNullableWrap ||
                kind == ConversionKind::kNullToNullable ||
                kind == ConversionKind::kNullableWidening)
                return ConversionOp::kNullableWrap;

            const auto s = source->kind();
            const auto t = target->kind();
            if ((s == K::kInt32 && t == K::kInt64))
                return ConversionOp::kSignExtend;
            if ((s == K::kUInt32 && t == K::kUInt64))
                return ConversionOp::kZeroExtend;
            if (s == K::kFloat32 && t == K::kFloat64)
                return ConversionOp::kFloatExtend;
            if ((s == K::kInt32 || s == K::kUInt32) && t == K::kFloat64)
                return ConversionOp::kIntToFloat;
            if ((s == K::kInt32 || s == K::kInt64 || s == K::kUInt32 || s == K::kUInt64) &&
                t == K::kDecimal)
                return ConversionOp::kIntToDecimal;
            return ConversionOp::kNone;
        }

        RegisterId applyImplicitConversion(const Expr& expression, RegisterId value,
            SsaLoweringFlow& flow)
        {
            const auto* conversion = m_context.semantic().implicitConversion(&expression);
            if (!conversion || !conversion->target)
                return value;
            auto* sourceType = m_context.semantic().expressionType(&expression);
            auto target = m_context.lowerType(conversion->target);
            return m_builder.emit(
                flow.block, Opcode::kConvert, target, std::span<const RegisterId>(&value, 1), 0,
                conversionOp(sourceType, conversion->target, conversion->kind), expression.span);
        }

        SsaLoweringFlow lowerBlock(const BlockStmt& block, SsaLoweringFlow flow, bool preserveLocals)
        {
            const VarSet entryKnown = flow.known;
            for (auto* statement : block.statements) {
                if (!statement || !flow.reachable)
                    break;
                flow = lowerStatement(*statement, std::move(flow));
            }
            if (!preserveLocals) {
                for (auto it = flow.values.begin(); it != flow.values.end();) {
                    if (!entryKnown.contains(it->first))
                        it = flow.values.erase(it);
                    else
                        ++it;
                }
                flow.known = entryKnown;
            }
            return flow;
        }

        SsaLoweringFlow lowerStatement(const Stmt& statement, SsaLoweringFlow flow)
        {
            switch (statement.kind) {
            case AstKind::kVarDeclStmt:
            case AstKind::kConstDeclStmt:
                return lowerLocal(statement, std::move(flow));
            case AstKind::kExprStmt: {
                const auto& s = static_cast<const ExprStmt&>(statement);
                if (s.expression)
                    (void)lowerExpr(*s.expression, flow);
                return flow;
            }
            case AstKind::kIfStmt:
                return lowerIf(static_cast<const IfStmt&>(statement), std::move(flow));
            case AstKind::kWhileStmt:
                return lowerWhile(static_cast<const WhileStmt&>(statement), std::move(flow));
            case AstKind::kForStmt:
                return lowerFor(static_cast<const ForStmt&>(statement), std::move(flow));
            case AstKind::kReturnStmt: {
                const auto& s = static_cast<const ReturnStmt&>(statement);
                if (s.value) {
                    auto value = lowerExpr(*s.value, flow);
                    if (value) {
                        commitEscapingTransactions(flow, 0, statement.span);
                        m_builder.setReturn(flow.block, *value);
                    }
                    else
                        m_builder.setUnreachable(flow.block);
                }
                else {
                    commitEscapingTransactions(flow, 0, statement.span);
                    m_builder.setReturn(flow.block);
                }
                flow.reachable = false;
                return flow;
            }
            case AstKind::kThrowStmt: {
                const auto& s = static_cast<const ThrowStmt&>(statement);
                if (s.value) {
                    auto value = lowerExpr(*s.value, flow);
                    if (value) {
                        rollbackEscapingTransactions(flow, 0, statement.span);
                        m_builder.setThrow(flow.block, *value);
                    }
                    else
                        m_builder.setUnreachable(flow.block);
                }
                else
                    m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }
            case AstKind::kBreakStmt:
                return lowerBreak(statement, std::move(flow));
            case AstKind::kContinueStmt:
                return lowerContinue(statement, std::move(flow));
            case AstKind::kBlockStmt:
                return lowerBlock(static_cast<const BlockStmt&>(statement), std::move(flow),
                    false);
            case AstKind::kTransactionStmt:
                return lowerTransaction(static_cast<const TransactionStmt&>(statement),
                    std::move(flow));
            case AstKind::kRollbackStmt:
                return lowerRollback(statement, std::move(flow));
            case AstKind::kInsertStmt:
                return lowerInsert(static_cast<const InsertStmt&>(statement), std::move(flow));
            case AstKind::kUpdateStmt:
                return lowerUpdate(static_cast<const UpdateStmt&>(statement), std::move(flow));
            case AstKind::kDeleteStmt:
                return lowerDelete(static_cast<const DeleteStmt&>(statement), std::move(flow));
            default:
                issue(statement.span, "statement kind is not supported by SSA lowering");
                return flow;
            }
        }

        void commitEscapingTransactions(SsaLoweringFlow& flow, std::size_t keepCount, SourceSpan source)
        {
            if (m_transactions.size() <= keepCount)
                return;
            for (std::size_t i = m_transactions.size(); i > keepCount; --i) {
                m_builder.emitVoid(flow.block, Opcode::kTxCommit, {}, 0, source);
            }
        }

        void rollbackEscapingTransactions(SsaLoweringFlow& flow, std::size_t keepCount, SourceSpan source)
        {
            if (m_transactions.size() <= keepCount)
                return;
            for (std::size_t i = m_transactions.size(); i > keepCount; --i) {
                m_builder.emitVoid(flow.block, Opcode::kTxRollback, {}, 0, source);
            }
        }

        void commitTransactionsCrossedByLoopJump(SsaLoweringFlow& flow, SourceSpan source)
        {
            if (m_transactions.empty())
                return;
            const auto currentLoopDepth = m_loops.size();
            std::size_t keep = m_transactions.size();
            while (keep > 0 && m_transactions[keep - 1].loopDepthAtEntry >= currentLoopDepth) {
                --keep;
            }
            commitEscapingTransactions(flow, keep, source);
        }

        std::optional<RegisterId> lowerQuery(const QueryExpr& query, SsaLoweringFlow& flow)
        {
            DbAstLowerer db(m_context, m_issues);
            auto lowered = db.lowerQuery(
                query, [&](const Expr& value) { return lowerExprCore(value, flow); });
            if (!lowered)
                return std::nullopt;
            return m_builder.emit(flow.block, Opcode::kDbQuery, exprType(query), lowered->arguments,
                lowered->plan.value, ConversionOp::kNone, query.span);
        }

        SsaLoweringFlow lowerInsert(const InsertStmt& statement, SsaLoweringFlow flow)
        {
            DbAstLowerer db(m_context, m_issues);
            auto lowered = db.lowerInsert(
                statement, [&](const Expr& value) { return lowerExprCore(value, flow); });
            if (lowered) {
                m_builder.emitVoid(flow.block, Opcode::kDbExec, lowered->arguments, lowered->plan.value,
                    statement.span);
            }
            return flow;
        }

        SsaLoweringFlow lowerUpdate(const UpdateStmt& statement, SsaLoweringFlow flow)
        {
            DbAstLowerer db(m_context, m_issues);
            auto lowered = db.lowerUpdate(
                statement, [&](const Expr& value) { return lowerExprCore(value, flow); });
            if (lowered) {
                m_builder.emitVoid(flow.block, Opcode::kDbExec, lowered->arguments, lowered->plan.value,
                    statement.span);
            }
            return flow;
        }

        SsaLoweringFlow lowerDelete(const DeleteStmt& statement, SsaLoweringFlow flow)
        {
            DbAstLowerer db(m_context, m_issues);
            auto lowered = db.lowerDelete(
                statement, [&](const Expr& value) { return lowerExprCore(value, flow); });
            if (lowered) {
                m_builder.emitVoid(flow.block, Opcode::kDbExec, lowered->arguments, lowered->plan.value,
                    statement.span);
            }
            return flow;
        }

        SsaLoweringFlow lowerRollback(const Stmt& statement, SsaLoweringFlow flow)
        {
            if (m_transactions.empty()) {
                issue(statement.span, "rollback reached IR lowering outside transaction");
                m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }
            const auto& tx = m_transactions.back();
            m_builder.emitVoid(flow.block, Opcode::kTxRollback, {}, 0, statement.span);
            auto args = argsFor(tx.carried, flow, statement.span);
            m_builder.setBranch(flow.block, tx.exitTarget, args);
            flow.reachable = false;
            return flow;
        }

        SsaLoweringFlow lowerTransaction(const TransactionStmt& statement, SsaLoweringFlow flow)
        {
            if (!statement.body)
                return flow;
            DbAstLowerer db(m_context, m_issues);
            bool conflict = false;
            bool foundAny = false;
            auto database = db.inferTransactionDatabase(*statement.body, conflict, foundAny);
            if (conflict) {
                issue(statement.span,
                    "transaction spans multiple logical databases; v0.1 requires one database");
                m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }
            if (!foundAny || !database) {
                issue(statement.span,
                    "transaction database cannot be inferred because the block has no database "
                    "operation");
                m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }

            const VarSet visibleAfter = flow.known;
            const auto carried = sortedInitialized(flow);
            const auto exit = m_builder.makeBlock();
            SsaLoweringFlow exitFlow{ exit,{}, visibleAfter, true };
            for (auto* symbol : carried) {
                exitFlow.values[symbol] =
                    m_builder.addBlockParameter(exit, m_context.lowerType(symbol->type));
            }

            m_builder.emitVoid(flow.block, Opcode::kTxBegin, {}, database->value, statement.span);
            m_transactions.push_back({ *database, exit, carried, m_loops.size() });
            SsaLoweringFlow bodyFlow = lowerBlock(*statement.body, std::move(flow), false);
            m_transactions.pop_back();

            if (bodyFlow.reachable) {
                m_builder.emitVoid(bodyFlow.block, Opcode::kTxCommit, {}, 0, statement.span);
                auto args = argsFor(carried, bodyFlow, statement.span);
                m_builder.setBranch(bodyFlow.block, exit, args);
            }
            return exitFlow;
        }

        SsaLoweringFlow lowerLocal(const Stmt& statement, SsaLoweringFlow flow)
        {
            auto* base = m_context.semantic().symbolFor(&statement);
            auto* symbol = base && base->kind() == SymbolKind::kLocalVariable
                ? static_cast<VariableSymbol*>(base)
                : nullptr;
            if (!symbol) {
                issue(statement.span, "local declaration has no bound VariableSymbol");
                return flow;
            }
            flow.known.insert(symbol);

            const Expr* initializer = nullptr;
            if (statement.kind == AstKind::kVarDeclStmt)
                initializer = static_cast<const VarDeclStmt&>(statement).declaration.initializer;
            else
                initializer =
                static_cast<const ConstDeclStmt&>(statement).declaration.initializer;

            if (initializer) {
                if (auto value = lowerExpr(*initializer, flow))
                    flow.values[symbol] = *value;
            }
            return flow;
        }

        SsaLoweringFlow lowerBreak(const Stmt& statement, SsaLoweringFlow flow)
        {
            if (m_loops.empty()) {
                issue(statement.span, "break reached IR lowering outside a loop");
                m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }
            const auto& loop = m_loops.back();
            commitTransactionsCrossedByLoopJump(flow, statement.span);
            auto args = argsFor(loop.carried, flow, statement.span);
            m_builder.setBranch(flow.block, loop.breakTarget, args);
            flow.reachable = false;
            return flow;
        }

        SsaLoweringFlow lowerContinue(const Stmt& statement, SsaLoweringFlow flow)
        {
            if (m_loops.empty()) {
                issue(statement.span, "continue reached IR lowering outside a loop");
                m_builder.setUnreachable(flow.block);
                flow.reachable = false;
                return flow;
            }
            const auto& loop = m_loops.back();
            commitTransactionsCrossedByLoopJump(flow, statement.span);
            auto args = argsFor(loop.carried, flow, statement.span);
            m_builder.setBranch(flow.block, loop.continueTarget, args);
            flow.reachable = false;
            return flow;
        }

        std::vector<RegisterId>
            argsFor(const std::vector<VariableSymbol*>& symbols, const SsaLoweringFlow& flow,
                SourceSpan source)
        {
            std::vector<RegisterId> args;
            args.reserve(symbols.size());
            for (auto* symbol : symbols) {
                auto it = flow.values.find(symbol);
                if (it == flow.values.end()) {
                    issue(source, "SSA edge is missing a live variable value for '" +
                        std::string(symbol->name()) + "'");
                    args.push_back({});
                }
                else
                    args.push_back(it->second);
            }
            return args;
        }

        SsaLoweringFlow lowerIf(const IfStmt& statement, SsaLoweringFlow flow)
        {
            const VarSet visible = flow.known;
            std::vector<SsaLoweringFlow> incoming;
            SsaLoweringFlow remaining = flow;

            for (const auto& branch : statement.branches) {
                if (!remaining.reachable || !branch.condition)
                    continue;
                auto condition = lowerExpr(*branch.condition, remaining);
                if (!condition) {
                    m_builder.setUnreachable(remaining.block);
                    remaining.reachable = false;
                    break;
                }

                const auto trueBlock = m_builder.makeBlock();
                const auto falseBlock = m_builder.makeBlock();
                m_builder.setCondBranch(remaining.block, *condition, trueBlock, {}, falseBlock, {});

                SsaLoweringFlow trueFlow{ trueBlock, remaining.values, remaining.known, true };
                if (branch.body)
                    trueFlow = lowerBlock(*branch.body, std::move(trueFlow), false);
                if (trueFlow.reachable)
                    incoming.push_back(std::move(trueFlow));

                remaining.block = falseBlock;
                remaining.reachable = true;
            }

            if (remaining.reachable) {
                if (statement.elseBody)
                    remaining = lowerBlock(*statement.elseBody, std::move(remaining), false);
                if (remaining.reachable)
                    incoming.push_back(std::move(remaining));
            }

            return mergeFlows(incoming, visible, statement.span);
        }

        SsaLoweringFlow lowerWhile(const WhileStmt& statement, SsaLoweringFlow flow)
        {
            const VarSet visibleAfter = flow.known;
            const auto carried = sortedInitialized(flow);

            const auto header = m_builder.makeBlock();
            const auto body = m_builder.makeBlock();
            const auto exit = m_builder.makeBlock();

            auto entryArgs = argsFor(carried, flow, statement.span);
            m_builder.setBranch(flow.block, header, entryArgs);

            SsaLoweringFlow headerFlow{ header, flow.values, flow.known, true };
            for (auto* symbol : carried) {
                auto type = m_context.lowerType(symbol->type);
                headerFlow.values[symbol] = m_builder.addBlockParameter(header, type);
            }

            RegisterId condition;
            if (statement.condition) {
                auto value = lowerExpr(*statement.condition, headerFlow);
                if (!value) {
                    m_builder.setUnreachable(headerFlow.block);
                    return SsaLoweringFlow{ exit,{}, visibleAfter, true };
                }
                condition = *value;
            }
            else {
                condition = boolConst(headerFlow, true, statement.span);
            }

            std::vector<RegisterId> bodyArgs;
            const auto exitArgs = argsFor(carried, headerFlow, statement.span);
            m_builder.setCondBranch(headerFlow.block, condition, body, bodyArgs, exit, exitArgs);

            SsaLoweringFlow exitFlow{ exit,{}, visibleAfter, true };
            for (auto* symbol : carried) {
                exitFlow.values[symbol] =
                    m_builder.addBlockParameter(exit, m_context.lowerType(symbol->type));
            }

            SsaLoweringFlow bodyFlow{ body, headerFlow.values, headerFlow.known, true };
            m_loops.push_back({ exit, header, carried });
            if (statement.body)
                bodyFlow = lowerBlock(*statement.body, std::move(bodyFlow), false);
            m_loops.pop_back();

            if (bodyFlow.reachable) {
                auto backArgs = argsFor(carried, bodyFlow, statement.span);
                m_builder.setBranch(bodyFlow.block, header, backArgs);
            }

            return exitFlow;
        }

        SsaLoweringFlow lowerFor(const ForStmt& statement, SsaLoweringFlow flow)
        {
            const VarSet outerVisible = flow.known;
            if (statement.initializer)
                flow = lowerStatement(*statement.initializer, std::move(flow));
            if (!flow.reachable)
                return flow;

            const auto carried = sortedInitialized(flow);
            const auto header = m_builder.makeBlock();
            const auto body = m_builder.makeBlock();
            const auto iteration = m_builder.makeBlock();
            const auto exit = m_builder.makeBlock();

            auto initArgs = argsFor(carried, flow, statement.span);
            m_builder.setBranch(flow.block, header, initArgs);

            SsaLoweringFlow headerFlow{ header, flow.values, flow.known, true };
            for (auto* symbol : carried) {
                headerFlow.values[symbol] =
                    m_builder.addBlockParameter(header, m_context.lowerType(symbol->type));
            }

            RegisterId condition;
            if (statement.condition) {
                auto value = lowerExpr(*statement.condition, headerFlow);
                if (!value) {
                    m_builder.setUnreachable(headerFlow.block);
                    return SsaLoweringFlow{ exit,{}, outerVisible, true };
                }
                condition = *value;
            }
            else
                condition = boolConst(headerFlow, true, statement.span);

            auto falseArgs = argsFor(carried, headerFlow, statement.span);
            m_builder.setCondBranch(headerFlow.block, condition, body, {}, exit, falseArgs);

            SsaLoweringFlow exitFlow{ exit,{}, outerVisible, true };
            for (auto* symbol : carried) {
                exitFlow.values[symbol] =
                    m_builder.addBlockParameter(exit, m_context.lowerType(symbol->type));
            }

            SsaLoweringFlow iterationFlow{ iteration,{}, headerFlow.known, true };
            for (auto* symbol : carried) {
                iterationFlow.values[symbol] =
                    m_builder.addBlockParameter(iteration, m_context.lowerType(symbol->type));
            }

            SsaLoweringFlow bodyFlow{ body, headerFlow.values, headerFlow.known, true };
            m_loops.push_back({ exit, iteration, carried });
            if (statement.body)
                bodyFlow = lowerBlock(*statement.body, std::move(bodyFlow), false);
            m_loops.pop_back();

            if (bodyFlow.reachable) {
                auto args = argsFor(carried, bodyFlow, statement.span);
                m_builder.setBranch(bodyFlow.block, iteration, args);
            }

            if (iterationFlow.reachable) {
                if (statement.iteration)
                    (void)lowerExpr(*statement.iteration, iterationFlow);
                if (iterationFlow.reachable) {
                    auto args = argsFor(carried, iterationFlow, statement.span);
                    m_builder.setBranch(iterationFlow.block, header, args);
                }
            }

            for (auto it = exitFlow.values.begin(); it != exitFlow.values.end();) {
                if (!outerVisible.contains(it->first))
                    it = exitFlow.values.erase(it);
                else
                    ++it;
            }
            exitFlow.known = outerVisible;
            return exitFlow;
        }

        SsaLoweringFlow mergeFlows(const std::vector<SsaLoweringFlow>& candidates, const VarSet& visible,
            SourceSpan source)
        {
            std::vector<const SsaLoweringFlow*> incoming;
            for (const auto& flow : candidates)
                if (flow.reachable)
                    incoming.push_back(&flow);

            if (incoming.empty())
                return SsaLoweringFlow{ {},{}, visible, false };
            if (incoming.size() == 1) {
                SsaLoweringFlow result = *incoming.front();
                result.known = visible;
                for (auto it = result.values.begin(); it != result.values.end();) {
                    if (!visible.contains(it->first))
                        it = result.values.erase(it);
                    else
                        ++it;
                }
                return result;
            }

            const auto merge = m_builder.makeBlock();
            SsaLoweringFlow result{ merge,{}, visible, true };
            std::vector<VariableSymbol*> params;

            for (auto* symbol : sortedKnown(visible)) {
                bool allPresent = true;
                RegisterId first;
                bool firstSet = false;
                bool same = true;
                for (auto* flow : incoming) {
                    auto it = flow->values.find(symbol);
                    if (it == flow->values.end()) {
                        allPresent = false;
                        break;
                    }
                    if (!firstSet) {
                        first = it->second;
                        firstSet = true;
                    }
                    else if (it->second != first)
                        same = false;
                }
                if (!allPresent)
                    continue;
                if (same)
                    result.values[symbol] = first;
                else {
                    params.push_back(symbol);
                    result.values[symbol] =
                        m_builder.addBlockParameter(merge, m_context.lowerType(symbol->type));
                }
            }

            for (auto* flow : incoming) {
                if (hasTerminator(m_builder.function(), flow->block)) {
                    issue(source, "SSA merge predecessor already has a terminator");
                    continue;
                }
                auto args = argsFor(params, *flow, source);
                m_builder.setBranch(flow->block, merge, args);
            }
            return result;
        }

        std::pair<SsaLoweringFlow, RegisterId>
            mergeValueFlows(SsaLoweringFlow a, RegisterId aValue, SsaLoweringFlow b, RegisterId bValue, const VarSet& visible,
                TypeId resultType, SourceSpan source)
        {
            const auto merge = m_builder.makeBlock();
            SsaLoweringFlow result{ merge,{}, visible, true };
            std::vector<VariableSymbol*> params;

            for (auto* symbol : sortedKnown(visible)) {
                auto ia = a.values.find(symbol);
                auto ib = b.values.find(symbol);
                if (ia == a.values.end() || ib == b.values.end())
                    continue;
                if (ia->second == ib->second)
                    result.values[symbol] = ia->second;
                else {
                    params.push_back(symbol);
                    result.values[symbol] =
                        m_builder.addBlockParameter(merge, m_context.lowerType(symbol->type));
                }
            }
            auto resultReg = m_builder.addBlockParameter(merge, resultType);

            auto aa = argsFor(params, a, source);
            aa.push_back(aValue);
            auto ba = argsFor(params, b, source);
            ba.push_back(bValue);
            m_builder.setBranch(a.block, merge, aa);
            m_builder.setBranch(b.block, merge, ba);
            return { std::move(result), resultReg };
        }

        std::optional<RegisterId> lowerExpr(const Expr& expression, SsaLoweringFlow& flow)
        {
            auto result = lowerExprCore(expression, flow);
            if (!result)
                return std::nullopt;
            return applyImplicitConversion(expression, *result, flow);
        }

        std::optional<RegisterId> lowerExprCore(const Expr& expression, SsaLoweringFlow& flow)
        {
            switch (expression.kind) {
            case AstKind::kLiteralExpr: {
                const auto& literal = static_cast<const LiteralExpr&>(expression);
                auto* st = m_context.semantic().expressionType(&expression);
                auto payload = literalPayload(literal, st);
                if (!payload) {
                    issue(expression.span, "failed to lower literal constant");
                    return std::nullopt;
                }
                return emitConst(flow, m_context.lowerType(st), std::move(*payload), expression.span);
            }
            case AstKind::kStringLiteralExpr: {
                const auto& string = static_cast<const StringLiteralExpr&>(expression);
                return emitConst(flow, exprType(expression), std::string(string.value),
                    expression.span);
            }
            case AstKind::kIdentifierExpr:
                return lowerIdentifier(expression, flow);
            case AstKind::kUnaryExpr:
                return lowerUnary(static_cast<const UnaryExpr&>(expression), flow);
            case AstKind::kBinaryExpr:
                return lowerBinary(static_cast<const BinaryExpr&>(expression), flow);
            case AstKind::kAssignmentExpr:
                return lowerAssignment(static_cast<const AssignmentExpr&>(expression), flow);
            case AstKind::kCallExpr:
                return lowerCall(static_cast<const CallExpr&>(expression), flow);
            case AstKind::kIndexExpr: {
                const auto& e = static_cast<const IndexExpr&>(expression);
                auto object = lowerExpr(*e.object, flow);
                auto index = e.index ? lowerExpr(*e.index, flow) : std::nullopt;
                if (!object || !index)
                    return std::nullopt;
                RegisterId operands[]{ *object, *index };
                return m_builder.emit(flow.block, Opcode::kArrayGet, exprType(expression), operands, 0,
                    ConversionOp::kNone, expression.span);
            }
            case AstKind::kMemberExpr: {
                const auto& e = static_cast<const MemberExpr&>(expression);
                auto* objectType = e.object ? m_context.semantic().expressionType(e.object) : nullptr;
                if (objectType && objectType->kind() == SemanticTypeKind::kArray &&
                    e.member.text == "length") {
                    auto object = lowerExpr(*e.object, flow);
                    if (!object)
                        return std::nullopt;
                    return m_builder.emit(flow.block, Opcode::kArrayLength, exprType(expression),
                        std::span<const RegisterId>(&*object, 1), 0,
                        ConversionOp::kNone, expression.span);
                }
                auto* fieldBase = m_context.semantic().referencedSymbol(&expression);
                auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                    ? static_cast<FieldSymbol*>(fieldBase)
                    : nullptr;
                if (field && e.object) {
                    auto fieldId = m_context.fieldId(field);
                    if (fieldId.valid()) {
                        auto object = lowerExpr(*e.object, flow);
                        if (!object)
                            return std::nullopt;
                        return m_builder.emit(flow.block, Opcode::kGetField, exprType(expression),
                            std::span<const RegisterId>(&*object, 1), fieldId.value,
                            ConversionOp::kNone, expression.span);
                    }
                }
                issue(expression.span,
                    "struct field lowering is deferred until StructIR member IDs are introduced");
                return std::nullopt;
            }
            case AstKind::kNewArrayExpr: {
                const auto& e = static_cast<const NewArrayExpr&>(expression);
                if (e.initialLength && !e.elements.empty()) {
                    issue(expression.span,
                        "array creation cannot combine an explicit length with initializer elements");
                    return std::nullopt;
                }
                auto indexType = m_context.lowerType(m_context.semantic().types().canonicalInt());
                auto length = e.initialLength
                    ? lowerExpr(*e.initialLength, flow)
                    : std::optional<RegisterId>(emitConst(
                        flow, indexType, static_cast<i64>(e.elements.size()), e.span));
                if (!length)
                    return std::nullopt;
                auto result = m_builder.emit(flow.block, Opcode::kNewArray, exprType(expression),
                    std::span<const RegisterId>(&*length, 1), 0,
                    ConversionOp::kNone, expression.span);
                for (std::size_t i = 0; i < e.elements.size(); ++i) {
                    auto value = e.elements[i] ? lowerExpr(*e.elements[i], flow) : std::nullopt;
                    if (!value) {
                        issue(expression.span, "failed to lower array initializer element");
                        return std::nullopt;
                    }
                    auto index = emitConst(flow, indexType, static_cast<i64>(i), e.elements[i]->span);
                    RegisterId operands[]{ result, index, *value };
                    m_builder.emitVoid(flow.block, Opcode::kArraySet, operands, 0, e.elements[i]->span);
                }
                return result;
            }
            case AstKind::kNewObjectExpr: {
                const auto& object = static_cast<const NewObjectExpr&>(expression);
                auto* semType = m_context.semantic().expressionType(&expression);
                if (!semType || semType->kind() != SemanticTypeKind::kTable) {
                    issue(expression.span,
                        "struct object construction is deferred until StructIR member IDs are "
                        "introduced");
                    return std::nullopt;
                }
                auto* table = static_cast<TableType*>(semType)->symbol();
                auto tid = m_context.tableId(table);
                if (!tid.valid()) {
                    issue(expression.span, "table object has no SchemaIR TableId");
                    return std::nullopt;
                }
                auto result = m_builder.emit(flow.block, Opcode::kNewObject, exprType(expression), {},
                    tid.value, ConversionOp::kNone, expression.span);
                for (const auto& item : object.fields) {
                    auto* base = table->memberScope->lookupLocal(item.name.text);
                    auto* field = base && base->kind() == SymbolKind::kField
                        ? static_cast<FieldSymbol*>(base)
                        : nullptr;
                    auto fid = field ? m_context.fieldId(field) : FieldId{};
                    auto value = item.value ? lowerExpr(*item.value, flow) : std::nullopt;
                    if (!field || !fid.valid() || !value) {
                        issue(item.name.span, "failed to lower table object initializer field");
                        return std::nullopt;
                    }
                    RegisterId operands[]{ result, *value };
                    m_builder.emitVoid(flow.block, Opcode::kSetField, operands, fid.value,
                        item.name.span);
                }
                return result;
            }
            case AstKind::kAnonymousObjectExpr:
                issue(expression.span,
                    "anonymous runtime object construction is not required outside DbIR projection");
                return std::nullopt;
            case AstKind::kQueryExpr:
                return lowerQuery(static_cast<const QueryExpr&>(expression), flow);
            default:
                issue(expression.span, "expression kind is not supported by SSA lowering");
                return std::nullopt;
            }
        }

        std::optional<RegisterId> lowerIdentifier(const Expr& expression,
            SsaLoweringFlow& flow)
        {
            auto* symbol = m_context.semantic().referencedSymbol(&expression);
            if (!symbol) {
                issue(expression.span, "identifier has no bound symbol");
                return std::nullopt;
            }
            if (symbol->kind() == SymbolKind::kParameter ||
                symbol->kind() == SymbolKind::kLocalVariable) {
                auto* variable = static_cast<VariableSymbol*>(symbol);
                auto it = flow.values.find(variable);
                if (it == flow.values.end()) {
                    issue(expression.span, "variable '" + std::string(variable->name()) +
                        "' has no SSA value; definite assignment is required");
                    return std::nullopt;
                }
                return it->second;
            }
            issue(expression.span, "identifier symbol kind is not yet lowerable as a function value");
            return std::nullopt;
        }

        std::optional<RegisterId> lowerUnary(const UnaryExpr& expression,
            SsaLoweringFlow& flow)
        {
            if (expression.op == UnaryOp::kIncrement ||
                expression.op == UnaryOp::kDecrement) {
                if (!expression.operand || expression.operand->kind != AstKind::kIdentifierExpr) {
                    issue(expression.span,
                        "v0.2 SSA increment/decrement currently requires a local identifier target");
                    return std::nullopt;
                }
                auto* symbol = m_context.semantic().referencedSymbol(expression.operand);
                auto* variable = symbol && (symbol->kind() == SymbolKind::kLocalVariable ||
                    symbol->kind() == SymbolKind::kParameter)
                    ? static_cast<VariableSymbol*>(symbol)
                    : nullptr;
                if (!variable || !flow.values.contains(variable)) {
                    issue(expression.span, "increment/decrement target has no SSA value");
                    return std::nullopt;
                }
                auto old = flow.values[variable];
                auto type = m_builder.function().registerTypes.at(old.value);
                ConstantPayload one = i64{ 1 };
                const auto kind = variable->type ? variable->type->kind() : SemanticTypeKind::kInt32;
                if (kind == SemanticTypeKind::kUInt32 || kind == SemanticTypeKind::kUInt64)
                    one = u64{ 1 };
                else if (kind == SemanticTypeKind::kFloat32 || kind == SemanticTypeKind::kFloat64)
                    one = 1.0;
                auto oneReg = emitConst(flow, type, std::move(one), expression.span);
                RegisterId operands[]{ old, oneReg };
                auto next = m_builder.emit(
                    flow.block, expression.op == UnaryOp::kIncrement ? Opcode::kAdd : Opcode::kSub,
                    type, operands, 0, ConversionOp::kNone, expression.span);
                flow.values[variable] = next;
                return expression.position == UnaryPosition::kPostfix ? old : next;
            }

            if (!expression.operand)
                return std::nullopt;
            auto operand = lowerExpr(*expression.operand, flow);
            if (!operand)
                return std::nullopt;
            if (expression.op == UnaryOp::kPositive)
                return *operand;
            const auto op =
                expression.op == UnaryOp::kNegative ? Opcode::kNeg : Opcode::kLogicalNot;
            return m_builder.emit(flow.block, op, exprType(expression),
                std::span<const RegisterId>(&*operand, 1), 0, ConversionOp::kNone,
                expression.span);
        }

        std::optional<RegisterId> lowerBinary(const BinaryExpr& expression,
            SsaLoweringFlow& flow)
        {
            if (!expression.left || !expression.right)
                return std::nullopt;
            if (expression.op == BinaryOp::kLogicalAnd ||
                expression.op == BinaryOp::kLogicalOr)
                return lowerShortCircuit(expression, flow);

            auto left = lowerExpr(*expression.left, flow);
            auto right = lowerExpr(*expression.right, flow);
            if (!left || !right)
                return std::nullopt;

            Opcode op = Opcode::kAdd;
            switch (expression.op) {
            case BinaryOp::kAdd:
                op = Opcode::kAdd;
                break;
            case BinaryOp::kSubtract:
                op = Opcode::kSub;
                break;
            case BinaryOp::kMultiply:
                op = Opcode::kMul;
                break;
            case BinaryOp::kDivide:
                op = Opcode::kDiv;
                break;
            case BinaryOp::kModulo:
                op = Opcode::kRem;
                break;
            case BinaryOp::kEqual:
                op = Opcode::kCmpEq;
                break;
            case BinaryOp::kNotEqual:
                op = Opcode::kCmpNe;
                break;
            case BinaryOp::kLess:
                op = Opcode::kCmpLt;
                break;
            case BinaryOp::kLessEqual:
                op = Opcode::kCmpLe;
                break;
            case BinaryOp::kGreater:
                op = Opcode::kCmpGt;
                break;
            case BinaryOp::kGreaterEqual:
                op = Opcode::kCmpGe;
                break;
            case BinaryOp::kLogicalAnd:
            case BinaryOp::kLogicalOr:
                break;
            }
            RegisterId operands[]{ *left, *right };
            return m_builder.emit(flow.block, op, exprType(expression), operands, 0,
                ConversionOp::kNone, expression.span);
        }

        std::optional<RegisterId> lowerShortCircuit(const BinaryExpr& expression,
            SsaLoweringFlow& flow)
        {
            const VarSet visible = flow.known;
            auto left = lowerExpr(*expression.left, flow);
            if (!left)
                return std::nullopt;

            const auto rhsBlock = m_builder.makeBlock();
            const auto shortBlock = m_builder.makeBlock();

            if (expression.op == BinaryOp::kLogicalAnd) {
                m_builder.setCondBranch(flow.block, *left, rhsBlock, {}, shortBlock, {});
            }
            else {
                m_builder.setCondBranch(flow.block, *left, shortBlock, {}, rhsBlock, {});
            }

            SsaLoweringFlow shortFlow{ shortBlock, flow.values, flow.known, true };
            auto shortValue =
                boolConst(shortFlow, expression.op == BinaryOp::kLogicalOr, expression.span);

            SsaLoweringFlow rhsFlow{ rhsBlock, flow.values, flow.known, true };
            auto rhs = lowerExpr(*expression.right, rhsFlow);
            if (!rhs)
                return std::nullopt;

            auto [merged, result] =
                mergeValueFlows(std::move(shortFlow), shortValue, std::move(rhsFlow), *rhs, visible,
                    exprType(expression), expression.span);
            flow = std::move(merged);
            return result;
        }

        std::optional<RegisterId> lowerAssignment(const AssignmentExpr& expression,
            SsaLoweringFlow& flow)
        {
            if (!expression.target || !expression.value)
                return std::nullopt;
            if (expression.target->kind == AstKind::kIdentifierExpr) {
                auto* symbol = m_context.semantic().referencedSymbol(expression.target);
                auto* variable = symbol && (symbol->kind() == SymbolKind::kLocalVariable ||
                    symbol->kind() == SymbolKind::kParameter)
                    ? static_cast<VariableSymbol*>(symbol)
                    : nullptr;
                if (!variable) {
                    issue(expression.span, "assignment target is not a local/parameter SSA variable");
                    return std::nullopt;
                }

                std::optional<RegisterId> current;
                if (expression.op != AssignmentOp::kAssign) {
                    auto it = flow.values.find(variable);
                    if (it == flow.values.end()) {
                        issue(expression.span, "compound assignment target has no SSA value");
                        return std::nullopt;
                    }
                    current = it->second;
                }
                auto rhs = lowerExpr(*expression.value, flow);
                if (!rhs)
                    return std::nullopt;
                RegisterId result = *rhs;
                if (current) {
                    Opcode op = Opcode::kAdd;
                    switch (expression.op) {
                    case AssignmentOp::kAddAssign:
                        op = Opcode::kAdd;
                        break;
                    case AssignmentOp::kSubtractAssign:
                        op = Opcode::kSub;
                        break;
                    case AssignmentOp::kMultiplyAssign:
                        op = Opcode::kMul;
                        break;
                    case AssignmentOp::kDivideAssign:
                        op = Opcode::kDiv;
                        break;
                    case AssignmentOp::kAssign:
                        break;
                    }
                    RegisterId operands[]{ *current, *rhs };
                    result = m_builder.emit(flow.block, op, exprType(expression), operands, 0,
                        ConversionOp::kNone, expression.span);
                }
                flow.known.insert(variable);
                flow.values[variable] = result;
                return result;
            }

            if (expression.target->kind == AstKind::kIndexExpr) {
                const auto& target = static_cast<const IndexExpr&>(*expression.target);
                auto object = lowerExpr(*target.object, flow);
                auto index = lowerExpr(*target.index, flow);
                std::optional<RegisterId> current;
                if (object && index && expression.op != AssignmentOp::kAssign) {
                    RegisterId operands[]{ *object, *index };
                    // Assignment targets are checked as lvalues, so their expression
                    // type need not be recorded. The assignment result has the element type.
                    current =
                        m_builder.emit(flow.block, Opcode::kArrayGet, exprType(expression),
                            operands, 0, ConversionOp::kNone, target.span);
                }
                auto value = lowerExpr(*expression.value, flow);
                if (!object || !index || !value)
                    return std::nullopt;
                auto result = *value;
                if (current) {
                    auto op = Opcode::kAdd;
                    if (expression.op == AssignmentOp::kSubtractAssign)
                        op = Opcode::kSub;
                    if (expression.op == AssignmentOp::kMultiplyAssign)
                        op = Opcode::kMul;
                    if (expression.op == AssignmentOp::kDivideAssign)
                        op = Opcode::kDiv;
                    RegisterId operands[]{ *current, *value };
                    result = m_builder.emit(flow.block, op, exprType(expression), operands, 0,
                        ConversionOp::kNone, expression.span);
                }
                RegisterId operands[]{ *object, *index, result };
                m_builder.emitVoid(flow.block, Opcode::kArraySet, operands, 0, expression.span);
                return result;
            }

            if (expression.target->kind == AstKind::kMemberExpr) {
                const auto& target = static_cast<const MemberExpr&>(*expression.target);
                auto* fieldBase = m_context.semantic().referencedSymbol(expression.target);
                auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                    ? static_cast<FieldSymbol*>(fieldBase)
                    : nullptr;
                auto fid = field ? m_context.fieldId(field) : FieldId{};
                if (field && fid.valid() && target.object) {
                    auto object = lowerExpr(*target.object, flow);
                    if (!object)
                        return std::nullopt;
                    std::optional<RegisterId> current;
                    if (expression.op != AssignmentOp::kAssign) {
                        current = m_builder.emit(flow.block, Opcode::kGetField,
                            m_context.lowerType(field->type),
                            std::span<const RegisterId>(&*object, 1), fid.value,
                            ConversionOp::kNone, expression.span);
                    }
                    auto rhs = lowerExpr(*expression.value, flow);
                    if (!rhs)
                        return std::nullopt;
                    RegisterId result = *rhs;
                    if (current) {
                        Opcode op = Opcode::kAdd;
                        if (expression.op == AssignmentOp::kSubtractAssign)
                            op = Opcode::kSub;
                        if (expression.op == AssignmentOp::kMultiplyAssign)
                            op = Opcode::kMul;
                        if (expression.op == AssignmentOp::kDivideAssign)
                            op = Opcode::kDiv;
                        RegisterId ops[]{ *current, *rhs };
                        result = m_builder.emit(flow.block, op, m_context.lowerType(field->type), ops,
                            0, ConversionOp::kNone, expression.span);
                    }
                    RegisterId ops[]{ *object, result };
                    m_builder.emitVoid(flow.block, Opcode::kSetField, ops, fid.value, expression.span);
                    return result;
                }
            }

            issue(expression.span, "global/struct-field assignment lowering is deferred");
            return std::nullopt;
        }

        std::optional<RegisterId> lowerCall(const CallExpr& expression, SsaLoweringFlow& flow)
        {
            // Array member calls evaluate the receiver before arguments.
            if (expression.callee && expression.callee->kind == AstKind::kMemberExpr) {
                const auto& member = static_cast<const MemberExpr&>(*expression.callee);
                auto* objectType =
                    member.object ? m_context.semantic().expressionType(member.object) : nullptr;
                if (objectType && objectType->kind() == SemanticTypeKind::kArray) {
                    auto object = lowerExpr(*member.object, flow);
                    if (!object)
                        return std::nullopt;
                    std::vector<RegisterId> operands{ *object };
                    for (auto* argument : expression.arguments) {
                        if (!argument)
                            continue;
                        auto reg = lowerExpr(*argument, flow);
                        if (!reg)
                            return std::nullopt;
                        operands.push_back(*reg);
                    }
                    if (member.member.text == "append") {
                        m_builder.emitVoid(flow.block, Opcode::kArrayAppend, operands, 0,
                            expression.span);
                        return std::nullopt;
                    }
                    if (member.member.text == "removeAt") {
                        m_builder.emitVoid(flow.block, Opcode::kArrayRemoveAt, operands, 0,
                            expression.span);
                        return std::nullopt;
                    }
                    if (member.member.text == "clear") {
                        m_builder.emitVoid(flow.block, Opcode::kArrayClear, operands, 0,
                            expression.span);
                        return std::nullopt;
                    }
                }
            }

            auto* callee = m_context.semantic().referencedSymbol(&expression);
            std::vector<RegisterId> args;
            args.reserve(expression.arguments.size());
            for (auto* argument : expression.arguments) {
                if (!argument)
                    continue;
                auto reg = lowerExpr(*argument, flow);
                if (!reg)
                    return std::nullopt;
                args.push_back(*reg);
            }

            if (callee && callee->kind() == SymbolKind::kFunction) {
                auto id = m_context.functionId(static_cast<FunctionSymbol*>(callee));
                if (!id.valid()) {
                    issue(expression.span, "call target does not have an IR FunctionId");
                    return std::nullopt;
                }
                auto* type = m_context.semantic().expressionType(&expression);
                if (!type || type->kind() == SemanticTypeKind::kNoValue) {
                    m_builder.emitVoid(flow.block, Opcode::kCall, args, id.value, expression.span);
                    return std::nullopt;
                }
                return m_builder.emit(flow.block, Opcode::kCall, m_context.lowerType(type), args,
                    id.value, ConversionOp::kNone, expression.span);
            }

            if (callee && callee->kind() == SymbolKind::kExternFunction) {
                const auto id = m_context.externId(static_cast<FunctionSymbol*>(callee));
                if (!id.valid()) {
                    issue(expression.span, "native call target has no ExternId");
                    return std::nullopt;
                }
                auto* type = m_context.semantic().expressionType(&expression);
                if (!type || type->kind() == SemanticTypeKind::kNoValue) {
                    m_builder.emitVoid(flow.block, Opcode::kCallExtern, args, id.value, expression.span);
                    return std::nullopt;
                }
                return m_builder.emit(flow.block, Opcode::kCallExtern, exprType(expression), args,
                    id.value, ConversionOp::kNone, expression.span);
            }

            if (callee && callee->kind() == SymbolKind::kBuiltin) {
                const auto name = callee->name();
                if (name == "count" || name == "sum" || name == "avg" || name == "min" ||
                    name == "max") {
                    issue(expression.span, "aggregate builtin lowering belongs to DbIR");
                    return std::nullopt;
                }
                if (args.size() != 1) {
                    issue(expression.span, "conversion builtin requires one lowered argument");
                    return std::nullopt;
                }
                auto target = exprType(expression);
                auto* sourceSemantic =
                    expression.arguments.empty()
                    ? nullptr
                    : m_context.semantic().expressionType(expression.arguments[0]);
                auto* targetSemantic = m_context.semantic().expressionType(&expression);
                auto op = explicitConversionOp(sourceSemantic, targetSemantic);
                return m_builder.emit(flow.block, Opcode::kConvert, target,
                    std::span<const RegisterId>(&args[0], 1), 0, op, expression.span);
            }

            issue(expression.span,
                "extern/member call lowering is deferred until runtime linkage/member IDs are "
                "finalized");
            return std::nullopt;
        }

        ConversionOp explicitConversionOp(SemanticType* source,
            SemanticType* target) const
        {
            if (!source || !target)
                return ConversionOp::kNone;
            using K = SemanticTypeKind;
            const auto s = source->kind();
            const auto t = target->kind();
            if (s == t)
                return ConversionOp::kNone;
            if ((s == K::kInt32 && t == K::kInt64))
                return ConversionOp::kSignExtend;
            if ((s == K::kUInt32 && t == K::kUInt64))
                return ConversionOp::kZeroExtend;
            if (s == K::kFloat32 && t == K::kFloat64)
                return ConversionOp::kFloatExtend;
            if ((s == K::kInt32 || s == K::kInt64 || s == K::kUInt32 || s == K::kUInt64) &&
                (t == K::kFloat32 || t == K::kFloat64))
                return ConversionOp::kIntToFloat;
            if ((s == K::kFloat32 || s == K::kFloat64) &&
                (t == K::kInt32 || t == K::kInt64 || t == K::kUInt32 || t == K::kUInt64))
                return ConversionOp::kFloatToInt;
            if ((s == K::kInt32 || s == K::kInt64 || s == K::kUInt32 || s == K::kUInt64) &&
                t == K::kDecimal)
                return ConversionOp::kIntToDecimal;
            if (s == K::kDecimal &&
                (t == K::kInt32 || t == K::kInt64 || t == K::kUInt32 || t == K::kUInt64))
                return ConversionOp::kDecimalToInt;
            if (s == K::kFloat64 && t == K::kFloat32)
                return ConversionOp::kFloatTruncate;
            if (s == K::kInt64 && t == K::kInt32)
                return ConversionOp::kTruncate;
            if (s == K::kUInt64 && t == K::kUInt32)
                return ConversionOp::kTruncate;
            return ConversionOp::kNone;
        }
    };


    bool SsaFunctionLowerer::lower(const FuncDecl& declaration, FunctionSymbol& symbol,
        FunctionId function)
    {
        Lowerer lowerer(m_context, m_issues, declaration, symbol, function);
        return lowerer.run();
    }

} // namespace indigo
