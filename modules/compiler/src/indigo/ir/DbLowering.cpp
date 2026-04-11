/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "indigo/ir/DbLowering.hpp"
#include "indigo/Common.hpp"
#include "indigo/frontend/SourceText.hpp"

#include "indigo/ir/DbBuilder.hpp"

namespace indigo {

    static SemanticType* unwrapNullable(SemanticType* type)
    {
        if (type && type->kind() == SemanticTypeKind::kNullable)
            return static_cast<NullableType*>(type)->inner();
        return type;
    }

    static TableSymbol* tableFromType(SemanticType* type)
    {
        type = unwrapNullable(type);
        return type && type->kind() == SemanticTypeKind::kTable
            ? static_cast<TableType*>(type)->symbol()
            : nullptr;
    }

    static DatabaseSymbol* databaseForTable(TableSymbol* table)
    {
        if (!table)
            return nullptr;
        for (Scope* scope = table->declaringScope; scope != nullptr;
            scope = scope->parent()) {
            auto* owner = scope->owner();
            if (owner && owner->kind() == SymbolKind::kDatabase)
                return static_cast<DatabaseSymbol*>(owner);
        }
        return nullptr;
    }

    static DbResultMode resultMode(QueryResultMode mode)
    {
        switch (mode) {
        case QueryResultMode::kMany:
            return DbResultMode::kMany;
        case QueryResultMode::kFirst:
            return DbResultMode::kFirst;
        case QueryResultMode::kSingle:
            return DbResultMode::kSingle;
        case QueryResultMode::kCount:
            return DbResultMode::kCount;
        case QueryResultMode::kExists:
            return DbResultMode::kExists;
        }
        return DbResultMode::kMany;
    }

    static DbBinaryOp binaryOp(BinaryOp op)
    {
        switch (op) {
        case BinaryOp::kAdd:
            return DbBinaryOp::kAdd;
        case BinaryOp::kSubtract:
            return DbBinaryOp::kSub;
        case BinaryOp::kMultiply:
            return DbBinaryOp::kMul;
        case BinaryOp::kDivide:
            return DbBinaryOp::kDiv;
        case BinaryOp::kModulo:
            return DbBinaryOp::kRem;
        case BinaryOp::kEqual:
            return DbBinaryOp::kEq;
        case BinaryOp::kNotEqual:
            return DbBinaryOp::kNe;
        case BinaryOp::kLess:
            return DbBinaryOp::kLt;
        case BinaryOp::kLessEqual:
            return DbBinaryOp::kLe;
        case BinaryOp::kGreater:
            return DbBinaryOp::kGt;
        case BinaryOp::kGreaterEqual:
            return DbBinaryOp::kGe;
        case BinaryOp::kLogicalAnd:
            return DbBinaryOp::kAnd;
        case BinaryOp::kLogicalOr:
            return DbBinaryOp::kOr;
        }
        return DbBinaryOp::kEq;
    }

    static DbConversionOp conversionOp(SemanticType* source,
        SemanticType* target,
        ConversionKind kind)
    {
        using K = SemanticTypeKind;
        if (!source || !target)
            return DbConversionOp::kNone;
        if (kind == ConversionKind::kNullableWrap ||
            kind == ConversionKind::kNullToNullable ||
            kind == ConversionKind::kNullableWidening)
            return DbConversionOp::kNullableWrap;
        if (source->kind() == K::kInt32 && target->kind() == K::kInt64)
            return DbConversionOp::kSignExtend;
        if (source->kind() == K::kUInt32 && target->kind() == K::kUInt64)
            return DbConversionOp::kZeroExtend;
        if (source->kind() == K::kFloat32 && target->kind() == K::kFloat64)
            return DbConversionOp::kFloatExtend;
        if ((source->kind() == K::kInt32 || source->kind() == K::kUInt32) &&
            target->kind() == K::kFloat64)
            return DbConversionOp::kIntToFloat;
        if ((source->kind() == K::kInt32 || source->kind() == K::kInt64 ||
            source->kind() == K::kUInt32 || source->kind() == K::kUInt64) &&
            target->kind() == K::kDecimal)
            return DbConversionOp::kIntToDecimal;
        return DbConversionOp::kNone;
    }

    static bool isNullLiteral(const Expr* expr)
    {
        if (!expr || expr->kind != AstKind::kLiteralExpr)
            return false;
        return static_cast<const LiteralExpr*>(expr)->literalKind == LiteralKind::kNull;
    }

    struct CaptureState final
    {
        DbPlanBuilder* parameterOwner = nullptr;
        DbAstLowerer::Capture capture;
        std::vector<RegisterId> arguments;
        std::unordered_map<const Symbol*, u32> symbolParameters;
        std::vector<DbPlanId> nestedPlans;
    };

    struct CorrelatedSource final
    {
        u32 depth = 1;
        DbSourceId source;
    };

    struct PlanState final
    {
        DbPlanBuilder* builder = nullptr;
        CaptureState* captures = nullptr;
        DatabaseId database;
        std::unordered_map<const QueryAliasSymbol*, DbSourceId> sources;
        std::unordered_map<const QueryAliasSymbol*, CorrelatedSource> outerSources;
    };


    void DbAstLowerer::issue(SourceSpan source, std::string message)
    {
        m_issues.push_back({ source, std::move(message) });
    }



    class ExpressionLowerer final
    {
    public:
        using SubqueryLowerer =
            std::function<std::optional<DbExprId>(const QueryExpr&, PlanState&)>;

        ExpressionLowerer(LoweringContext& context,
            std::vector<LoweringIssue>& issues,
            PlanState& state,
            SubqueryLowerer subqueryLowerer = {})
            : m_context(context), m_issues(issues), m_state(state),
            m_subqueryLowerer(std::move(subqueryLowerer))
        {
        }

        std::optional<DbExprId> lower(const Expr* expression)
        {
            if (!expression)
                return std::nullopt;
            auto value = core(*expression);
            if (!value)
                return std::nullopt;
            const auto* conversion = m_context.semantic().implicitConversion(expression);
            if (!conversion || !conversion->target)
                return value;
            auto op = conversionOp(
                m_context.semantic().expressionType(expression), conversion->target, conversion->kind);
            return m_state.builder->convert(op, *value, m_context.lowerType(conversion->target));
        }

    private:
        LoweringContext& m_context;
        std::vector<LoweringIssue>& m_issues;
        PlanState& m_state;
        SubqueryLowerer m_subqueryLowerer;

        void issue(SourceSpan source, std::string message)
        {
            m_issues.push_back({ source, std::move(message) });
        }

        std::optional<DbExprId> capture(const Expr& expression,
            const Symbol* symbol = nullptr)
        {
            if (symbol) {
                if (auto it = m_state.captures->symbolParameters.find(symbol);
                    it != m_state.captures->symbolParameters.end()) {
                    const auto index = it->second;
                    const auto type = m_state.captures->parameterOwner->plan().parameterTypes[index];
                    return m_state.builder->parameter(index, type);
                }
            }

            auto reg = m_state.captures->capture(expression);
            if (!reg) {
                issue(expression.span, "failed to capture host value for DbIR parameter");
                return std::nullopt;
            }
            auto* semType = m_context.semantic().expressionType(&expression);
            auto type = m_context.lowerType(semType);
            auto index = m_state.captures->parameterOwner->addParameter(type);
            m_state.captures->arguments.push_back(*reg);
            if (symbol)
                m_state.captures->symbolParameters.emplace(symbol, index);
            return m_state.builder->parameter(index, type);
        }

        std::optional<ConstantId> constant(const Expr& expression)
        {
            Constant c;
            c.type = m_context.lowerType(m_context.semantic().expressionType(&expression));
            try {
                if (expression.kind == AstKind::kStringLiteralExpr) {
                    c.value =
                        std::string(static_cast<const StringLiteralExpr&>(expression).value);
                }
                else if (expression.kind == AstKind::kLiteralExpr) {
                    const auto& lit = static_cast<const LiteralExpr&>(expression);
                    std::string raw(lit.raw);
                    std::erase(raw, '_');
                    switch (lit.literalKind) {
                    case LiteralKind::kBool:
                        c.value = (raw == "true" || raw == "TRUE" || raw == "True");
                        break;
                    case LiteralKind::kNull:
                        c.value = std::monostate{};
                        break;
                    case LiteralKind::kInteger: {
                        int base = 10;
                        std::size_t off = 0;
                        if (raw.starts_with("0x") || raw.starts_with("0X")) {
                            base = 16;
                            off = 2;
                        }
                        else if (raw.starts_with("0b") || raw.starts_with("0B")) {
                            base = 2;
                            off = 2;
                        }
                        auto* type = m_context.semantic().expressionType(&expression);
                        if (type && (type->kind() == SemanticTypeKind::kUInt32 ||
                            type->kind() == SemanticTypeKind::kUInt64)) {
                            c.value = static_cast<u64>(std::stoull(raw.substr(off), nullptr, base));
                        }
                        else {
                            c.value = static_cast<i64>(std::stoll(raw.substr(off), nullptr, base));
                        }
                        break;
                    }
                    case LiteralKind::kFloat: {
                        auto* type = m_context.semantic().expressionType(&expression);
                        if (type && type->kind() == SemanticTypeKind::kDecimal)
                            c.value = raw;
                        else
                            c.value = std::stod(raw);
                        break;
                    }
                    case LiteralKind::kChar:
                        c.value = static_cast<u64>(characterScalar(lit.raw));
                        break;
                    }
                }
                else {
                    return std::nullopt;
                }
            }
            catch (...) {
                return std::nullopt;
            }
            return m_context.output().addConstant(std::move(c));
        }

        std::optional<DbExprId> core(const Expr& expression)
        {
            auto& sem = m_context.semantic();
            switch (expression.kind) {
            case AstKind::kLiteralExpr:
            case AstKind::kStringLiteralExpr: {
                auto id = constant(expression);
                if (!id) {
                    issue(expression.span, "failed to lower DbIR constant");
                    return std::nullopt;
                }
                return m_state.builder->constant(*id,
                    m_context.lowerType(sem.expressionType(&expression)));
            }
            case AstKind::kIdentifierExpr: {
                auto* symbol = sem.referencedSymbol(&expression);
                if (!symbol) {
                    issue(expression.span, "DbIR identifier has no bound symbol");
                    return std::nullopt;
                }
                if (symbol->kind() == SymbolKind::kQueryAlias) {
                    issue(expression.span,
                        "query alias is only valid as an entity projection or field base");
                    return std::nullopt;
                }
                if (symbol->kind() == SymbolKind::kParameter ||
                    symbol->kind() == SymbolKind::kLocalVariable) {
                    return capture(expression, symbol);
                }
                issue(expression.span,
                    "DbIR capture currently supports local variables and parameters only");
                return std::nullopt;
            }
            case AstKind::kMemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(expression);
                auto* fieldBase = sem.referencedSymbol(&expression);
                auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                    ? static_cast<FieldSymbol*>(fieldBase)
                    : nullptr;
                auto* objectSymbol = member.object ? sem.referencedSymbol(member.object) : nullptr;
                auto* alias = objectSymbol && objectSymbol->kind() == SymbolKind::kQueryAlias
                    ? static_cast<QueryAliasSymbol*>(objectSymbol)
                    : nullptr;
                if (field && alias) {
                    auto fieldId = m_context.fieldId(field);
                    if (!fieldId.valid()) {
                        issue(expression.span, "query field has no SchemaIR FieldId");
                        return std::nullopt;
                    }
                    if (auto it = m_state.sources.find(alias); it != m_state.sources.end()) {
                        return m_state.builder->column(
                            it->second, fieldId, m_context.lowerType(sem.expressionType(&expression)));
                    }
                    if (auto it = m_state.outerSources.find(alias); it != m_state.outerSources.end()) {
                        return m_state.builder->outerColumn(
                            it->second.depth,
                            it->second.source,
                            fieldId,
                            m_context.lowerType(sem.expressionType(&expression)));
                    }
                    issue(expression.span, "query alias has no local or correlated DbIR source");
                    return std::nullopt;
                }
                return capture(expression);
            }
            case AstKind::kUnaryExpr: {
                const auto& unary = static_cast<const UnaryExpr&>(expression);
                auto operand = lower(unary.operand);
                if (!operand)
                    return std::nullopt;
                DbUnaryOp op;
                switch (unary.op) {
                case UnaryOp::kNegative:
                    op = DbUnaryOp::kNegate;
                    break;
                case UnaryOp::kLogicalNot:
                    op = DbUnaryOp::kLogicalNot;
                    break;
                default:
                    issue(expression.span, "unsupported unary operator in DbIR expression");
                    return std::nullopt;
                }
                return m_state.builder->unary(
                    op, *operand, m_context.lowerType(sem.expressionType(&expression)));
            }
            case AstKind::kBinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(expression);
                if ((binary.op == BinaryOp::kEqual || binary.op == BinaryOp::kNotEqual) &&
                    (isNullLiteral(binary.left) || isNullLiteral(binary.right))) {
                    const auto* other = isNullLiteral(binary.left) ? binary.right : binary.left;
                    auto value = lower(other);
                    if (!value)
                        return std::nullopt;
                    return m_state.builder->unary(
                        binary.op == BinaryOp::kEqual ? DbUnaryOp::kIsNull : DbUnaryOp::kIsNotNull,
                        *value,
                        m_context.lowerType(sem.expressionType(&expression)));
                }
                auto left = lower(binary.left);
                auto right = lower(binary.right);
                if (!left || !right)
                    return std::nullopt;
                return m_state.builder->binary(binaryOp(binary.op),
                    *left,
                    *right,
                    m_context.lowerType(sem.expressionType(&expression)));
            }
            case AstKind::kCallExpr: {
                const auto& call = static_cast<const CallExpr&>(expression);
                auto* symbol = call.callee ? sem.referencedSymbol(call.callee) : nullptr;
                auto* builtin = symbol && symbol->kind() == SymbolKind::kBuiltin
                    ? static_cast<BuiltinSymbol*>(symbol)
                    : nullptr;
                if (!builtin) {
                    issue(expression.span, "only aggregate builtin calls are SQL-lowerable in DbIR");
                    return std::nullopt;
                }
                DbAggregateOp op;
                if (builtin->name() == "count")
                    op = DbAggregateOp::kCount;
                else if (builtin->name() == "sum")
                    op = DbAggregateOp::kSum;
                else if (builtin->name() == "avg")
                    op = DbAggregateOp::kAvg;
                else if (builtin->name() == "min")
                    op = DbAggregateOp::kMin;
                else if (builtin->name() == "max")
                    op = DbAggregateOp::kMax;
                else {
                    issue(expression.span, "builtin is not a DbIR aggregate");
                    return std::nullopt;
                }
                std::vector<DbExprId> args;
                for (auto* arg : call.arguments) {
                    auto lowered = lower(arg);
                    if (!lowered)
                        return std::nullopt;
                    args.push_back(*lowered);
                }
                return m_state.builder->aggregate(
                    op, args, m_context.lowerType(sem.expressionType(&expression)));
            }
            case AstKind::kQueryExpr:
                if (!m_subqueryLowerer) {
                    issue(expression.span, "nested query lowering callback is unavailable");
                    return std::nullopt;
                }
                return m_subqueryLowerer(static_cast<const QueryExpr&>(expression), m_state);
            default:
                issue(expression.span, "expression kind is not supported by DbIR lowering");
                return std::nullopt;
            }
        }
    };

    static QueryAliasSymbol* aliasInScope(SemanticContext& sem,
        const AstNode& owner,
        std::string_view name)
    {
        auto* scope = sem.scopeFor(&owner);
        if (!scope)
            return nullptr;
        auto* symbol = scope->lookupLocal(name);
        return symbol && symbol->kind() == SymbolKind::kQueryAlias
            ? static_cast<QueryAliasSymbol*>(symbol)
            : nullptr;
    }

    static std::optional<DatabaseId> databaseIdForTable(LoweringContext& context,
        TableSymbol* table)
    {
        auto* database = databaseForTable(table);
        if (!database)
            return std::nullopt;
        auto id = context.databaseId(database);
        return id.valid() ? std::optional<DatabaseId>(id) : std::nullopt;
    }


    std::optional<LoweredDbOperation>
        DbAstLowerer::lowerQuery(const QueryExpr& query,
            Capture capture)
    {
        auto& sem = m_context.semantic();

        auto resolveBase = [&](const QueryExpr& q)
            ->std::optional<
            std::
            tuple<QueryAliasSymbol*, TableSymbol*, TableId, DatabaseId>> {
            auto* alias = aliasInScope(sem, q, q.from.alias.text);
            auto* table = alias ? tableFromType(alias->type) : nullptr;
            auto tableId = table ? m_context.tableId(table) : TableId{};
            auto database = table ? databaseIdForTable(m_context, table) : std::nullopt;
            if (!alias || !table || !tableId.valid() || !database) {
                issue(q.span,
                    "query base alias is "
                    "unresolved or missing "
                    "SchemaIR identity");
                return std::nullopt;
            }
            return std::tuple{ alias, table, tableId, *database };
        };

        auto rootBase = resolveBase(query);
        if (!rootBase)
            return std::nullopt;
        auto [rootAlias, rootTable, rootTableId, rootDatabase] = *rootBase;

        auto rootPlanId = createDbPlan(m_context.output(),
            DbPlanKind::kSelect,
            resultMode(query.mode),
            m_context.lowerType(sem.expressionType(&query)));
        DbPlanBuilder rootBuilder(m_context.output(), rootPlanId);
        rootBuilder.plan().targetTable = rootTableId;
        rootBuilder.plan().distinct = query.distinct;

        CaptureState captures;
        captures.parameterOwner = &rootBuilder;
        captures.capture = std::move(capture);

        PlanState rootState;
        rootState.builder = &rootBuilder;
        rootState.captures = &captures;
        rootState.database = rootDatabase;
        rootState.sources.emplace(rootAlias, rootBuilder.addSource(rootTableId, DbJoinKind::kBase));

        std::function<bool(const QueryExpr&, PlanState&)> populate;

        populate = [&](const QueryExpr& q, PlanState& state) -> bool {
            auto lowerSubquery = [&](const QueryExpr& nested,
                PlanState& parent) -> std::optional<DbExprId> {
                    if (nested.mode == QueryResultMode::kMany) {
                        issue(nested.span,
                            "a nested SQL "
                            "subquery must be "
                            "first/single/count/"
                            "exists, not a row "
                            "collection");
                        return std::nullopt;
                    }

                    auto base = resolveBase(nested);
                    if (!base)
                        return std::nullopt;
                    auto [alias, table, tableId, database] = *base;
                    if (database != parent.database) {
                        issue(nested.span,
                            "a "
                            "correlated/nested "
                            "subquery cannot "
                            "cross logical "
                            "databases");
                        return std::nullopt;
                    }

                    auto planId = createDbPlan(m_context.output(),
                        DbPlanKind::kSelect,
                        resultMode(nested.mode),
                        m_context.lowerType(sem.expressionType(&nested)));
                    DbPlanBuilder childBuilder(m_context.output(), planId);
                    childBuilder.plan().targetTable = tableId;
                    childBuilder.plan().distinct = nested.distinct;

                    PlanState child;
                    child.builder = &childBuilder;
                    child.captures = parent.captures;
                    child.database = database;
                    child.sources.emplace(alias, childBuilder.addSource(tableId, DbJoinKind::kBase));

                    for (const auto& [outerAlias, source] : parent.sources) {
                        child.outerSources.emplace(outerAlias, CorrelatedSource{ 1, source });
                    }
                    for (const auto& [outerAlias, source] : parent.outerSources) {
                        child.outerSources.emplace(outerAlias,
                            CorrelatedSource{ source.depth + 1, source.source });
                    }

                    if (!populate(nested, child))
                        return std::nullopt;
                    parent.captures->nestedPlans.push_back(planId);
                    return parent.builder->subquery(planId,
                        m_context.lowerType(sem.expressionType(&nested)));
                };

            ExpressionLowerer expr(m_context, m_issues, state, lowerSubquery);

            // The base source is installed
            // before this helper is called.
            // Add joins.
            for (const auto& join : q.joins) {
                auto* alias = aliasInScope(sem, q, join.alias.text);
                auto* table = alias ? tableFromType(alias->type) : nullptr;
                auto tid = table ? m_context.tableId(table) : TableId{};
                auto joinDb = table ? databaseIdForTable(m_context, table) : std::nullopt;
                if (!alias || !table || !tid.valid() || !joinDb || *joinDb != state.database) {
                    issue(q.span,
                        "join source is "
                        "unresolved or "
                        "crosses logical "
                        "databases");
                    return false;
                }
                auto sid = state.builder->addSource(
                    tid, join.kind == JoinKind::kLeft ? DbJoinKind::kLeft : DbJoinKind::kInner);
                state.sources.emplace(alias, sid);
                auto on = expr.lower(join.condition);
                if (!on)
                    return false;
                state.builder->plan().sources[sid.value].on = *on;
            }

            if (q.where) {
                auto value = expr.lower(q.where);
                if (!value)
                    return false;
                state.builder->plan().where = *value;
            }
            for (auto* group : q.groupBy) {
                auto value = expr.lower(group);
                if (!value)
                    return false;
                state.builder->plan().groupBy.push_back(*value);
            }
            if (q.having) {
                auto value = expr.lower(q.having);
                if (!value)
                    return false;
                state.builder->plan().having = *value;
            }
            for (const auto& order : q.orderBy) {
                auto value = expr.lower(order.expression);
                if (!value)
                    return false;
                state.builder->plan().orderBy.push_back(
                    { *value,
                     order.direction == OrderDirection::kDescending ? DbOrderDirection::kDesc
                                                                         : DbOrderDirection::kAsc });
            }
            if (q.skip) {
                auto value = expr.lower(q.skip);
                if (!value)
                    return false;
                state.builder->plan().skip = *value;
            }
            if (q.take) {
                auto value = expr.lower(q.take);
                if (!value)
                    return false;
                state.builder->plan().take = *value;
            }

            if (!q.projection) {
                issue(q.span,
                    "query has no "
                    "projection");
                return false;
            }

            if (q.projection->kind == AstKind::kIdentifierExpr) {
                auto* symbol = sem.referencedSymbol(q.projection);
                auto* alias = symbol && symbol->kind() == SymbolKind::kQueryAlias
                    ? static_cast<QueryAliasSymbol*>(symbol)
                    : nullptr;
                if (alias) {
                    auto it = state.sources.find(alias);
                    if (it == state.sources.end()) {
                        issue(q.projection->span,
                            "entity "
                            "projection "
                            "alias has no "
                            "local source");
                        return false;
                    }
                    state.builder->plan().projection.kind = DbProjectionKind::kEntity;
                    state.builder->plan().projection.source = it->second;
                }
                else {
                    auto scalar = expr.lower(q.projection);
                    if (!scalar)
                        return false;
                    state.builder->plan().projection.kind = DbProjectionKind::kScalar;
                    state.builder->plan().projection.scalar = *scalar;
                }
            }
            else if (q.projection->kind == AstKind::kAnonymousObjectExpr ||
                q.projection->kind == AstKind::kNewObjectExpr) {
                state.builder->plan().projection.kind = DbProjectionKind::kRecord;
                auto appendFields = [&](const auto& fields) -> bool {
                    for (const auto& field : fields) {
                        auto value = expr.lower(field.value);
                        if (!value)
                            return false;
                        state.builder->plan().projection.fields.push_back(
                            { m_context.output().internString(field.name.text), *value });
                    }
                    return true;
                    };
                if (q.projection->kind == AstKind::kAnonymousObjectExpr) {
                    if (!appendFields(
                        static_cast<const AnonymousObjectExpr*>(q.projection)->fields))
                        return false;
                }
                else {
                    if (!appendFields(static_cast<const NewObjectExpr*>(q.projection)->fields))
                        return false;
                }
            }
            else {
                auto scalar = expr.lower(q.projection);
                if (!scalar)
                    return false;
                state.builder->plan().projection.kind = DbProjectionKind::kScalar;
                state.builder->plan().projection.scalar = *scalar;
            }
            return true;
            };

        if (!populate(query, rootState))
            return std::nullopt;

        // Every nested plan in one SQL
        // statement uses the same runtime
        // parameter signature as the root.
        // This keeps Function IR DbQuery
        // operands flat while still allowing
        // arbitrary host captures inside
        // correlated subqueries.
        for (auto id : captures.nestedPlans) {
            m_context.output().dbPlans.at(id.value).parameterTypes = rootBuilder.plan().parameterTypes;
        }

        return LoweredDbOperation{
            rootPlanId, rootDatabase, rootBuilder.plan().resultType, std::move(captures.arguments) };
    }

    std::optional<LoweredDbOperation> DbAstLowerer::lowerInsert(const InsertStmt& statement,
        Capture capture)
    {
        auto& sem = m_context.semantic();
        auto* table = tableFromType(sem.expressionType(statement.value));
        if (!table) {
            issue(statement.span,
                "insert value does not "
                "resolve to a table entity");
            return std::nullopt;
        }
        auto tid = m_context.tableId(table);
        auto database = databaseIdForTable(m_context, table);
        if (!tid.valid() || !database) {
            issue(statement.span,
                "insert target is missing "
                "SchemaIR identity");
            return std::nullopt;
        }
        auto* i32 = sem.types().canonicalInt();
        auto planId = createDbPlan(m_context.output(),
            DbPlanKind::kInsert,
            DbResultMode::kAffectedRows,
            m_context.lowerType(i32));
        DbPlanBuilder builder(m_context.output(), planId);
        builder.plan().targetTable = tid;

        CaptureState captures;
        captures.parameterOwner = &builder;
        captures.capture = std::move(capture);
        PlanState state;
        state.builder = &builder;
        state.captures = &captures;
        state.database = *database;
        ExpressionLowerer expr(m_context, m_issues, state);

        if (statement.value && statement.value->kind == AstKind::kNewObjectExpr) {
            const auto& object = static_cast<const NewObjectExpr&>(*statement.value);
            for (const auto& item : object.fields) {
                auto* fieldBase = table->memberScope->lookupLocal(item.name.text);
                auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                    ? static_cast<FieldSymbol*>(fieldBase)
                    : nullptr;
                if (!field) {
                    issue(item.name.span,
                        "insert initializer "
                        "field has no bound "
                        "table field");
                    return std::nullopt;
                }
                auto value = expr.lower(item.value);
                if (!value)
                    return std::nullopt;
                builder.plan().assignments.push_back({ m_context.fieldId(field), *value });
            }
        }
        else if (statement.value) {
            auto reg = captures.capture(*statement.value);
            if (!reg) {
                issue(statement.span,
                    "failed to capture "
                    "insert entity");
                return std::nullopt;
            }
            auto paramIndex =
                builder.addParameter(m_context.lowerType(sem.expressionType(statement.value)));
            captures.arguments.push_back(*reg);
            for (auto* field : table->fields) {
                if (!field)
                    continue;
                const auto* syntax = field->declaration
                    ? static_cast<const FieldDecl*>(field->declaration)
                    : nullptr;
                if (syntax && syntax->autoIncrement)
                    continue;
                auto fid = m_context.fieldId(field);
                auto value = builder.parameterField(paramIndex, fid, m_context.lowerType(field->type));
                builder.plan().assignments.push_back({ fid, value });
            }
        }

        return LoweredDbOperation{
            planId, *database, builder.plan().resultType, std::move(captures.arguments) };
    }

    std::optional<LoweredDbOperation> DbAstLowerer::lowerUpdate(const UpdateStmt& statement,
        Capture capture)
    {
        auto& sem = m_context.semantic();
        auto* alias = aliasInScope(sem, statement, statement.alias.text);
        auto* table = alias ? tableFromType(alias->type) : nullptr;
        auto tid = table ? m_context.tableId(table) : TableId{};
        auto database = table ? databaseIdForTable(m_context, table) : std::nullopt;
        if (!alias || !table || !tid.valid() || !database) {
            issue(statement.span,
                "update target has no "
                "resolved table identity");
            return std::nullopt;
        }

        auto planId = createDbPlan(m_context.output(),
            DbPlanKind::kUpdate,
            DbResultMode::kAffectedRows,
            m_context.lowerType(sem.types().canonicalInt()));
        DbPlanBuilder builder(m_context.output(), planId);
        builder.plan().targetTable = tid;
        CaptureState captures;
        captures.parameterOwner = &builder;
        captures.capture = std::move(capture);
        PlanState state;
        state.builder = &builder;
        state.captures = &captures;
        state.database = *database;
        state.sources.emplace(alias, builder.addSource(tid, DbJoinKind::kBase));
        ExpressionLowerer expr(m_context, m_issues, state);

        if (statement.where) {
            auto where = expr.lower(statement.where);
            if (!where)
                return std::nullopt;
            builder.plan().where = *where;
        }
        for (const auto& assignment : statement.assignments) {
            auto* fieldBase = assignment.target ? sem.referencedSymbol(assignment.target) : nullptr;
            auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                ? static_cast<FieldSymbol*>(fieldBase)
                : nullptr;
            if (!field) {
                issue(statement.span,
                    "update assignment "
                    "target has no bound "
                    "field");
                return std::nullopt;
            }
            auto rhs = expr.lower(assignment.value);
            if (!rhs)
                return std::nullopt;
            if (assignment.op != AssignmentOp::kAssign) {
                auto current = builder.column(state.sources.at(alias),
                    m_context.fieldId(field),
                    m_context.lowerType(field->type));
                DbBinaryOp op = DbBinaryOp::kAdd;
                if (assignment.op == AssignmentOp::kSubtractAssign)
                    op = DbBinaryOp::kSub;
                if (assignment.op == AssignmentOp::kMultiplyAssign)
                    op = DbBinaryOp::kMul;
                if (assignment.op == AssignmentOp::kDivideAssign)
                    op = DbBinaryOp::kDiv;
                rhs = builder.binary(op, current, *rhs, m_context.lowerType(field->type));
            }
            builder.plan().assignments.push_back({ m_context.fieldId(field), *rhs });
        }

        return LoweredDbOperation{
            planId, *database, builder.plan().resultType, std::move(captures.arguments) };
    }

    std::optional<LoweredDbOperation> DbAstLowerer::lowerDelete(const DeleteStmt& statement,
        Capture capture)
    {
        auto& sem = m_context.semantic();
        auto* alias = aliasInScope(sem, statement, statement.alias.text);
        auto* table = alias ? tableFromType(alias->type) : nullptr;
        auto tid = table ? m_context.tableId(table) : TableId{};
        auto database = table ? databaseIdForTable(m_context, table) : std::nullopt;
        if (!alias || !table || !tid.valid() || !database) {
            issue(statement.span,
                "delete target has no "
                "resolved table identity");
            return std::nullopt;
        }

        auto planId = createDbPlan(m_context.output(),
            DbPlanKind::kDelete,
            DbResultMode::kAffectedRows,
            m_context.lowerType(sem.types().canonicalInt()));
        DbPlanBuilder builder(m_context.output(), planId);
        builder.plan().targetTable = tid;
        CaptureState captures;
        captures.parameterOwner = &builder;
        captures.capture = std::move(capture);
        PlanState state;
        state.builder = &builder;
        state.captures = &captures;
        state.database = *database;
        state.sources.emplace(alias, builder.addSource(tid, DbJoinKind::kBase));
        ExpressionLowerer expr(m_context, m_issues, state);
        if (statement.where) {
            auto where = expr.lower(statement.where);
            if (!where)
                return std::nullopt;
            builder.plan().where = *where;
        }

        return LoweredDbOperation{
            planId, *database, builder.plan().resultType, std::move(captures.arguments) };
    }

    std::optional<DatabaseId> DbAstLowerer::inferTransactionDatabase(const BlockStmt& block,
        bool& conflict,
        bool& foundAny) const
    {
        conflict = false;
        foundAny = false;
        std::optional<DatabaseId> found;
        auto& sem = m_context.semantic();

        auto addTable = [&](TableSymbol* table) {
            if (!table || conflict)
                return;
            auto id = databaseIdForTable(m_context, table);
            if (!id)
                return;
            foundAny = true;
            if (!found)
                found = *id;
            else if (*found != *id)
                conflict = true;
            };

        std::function<void(const Expr*)> scanExpr;
        std::function<void(const Stmt*)> scanStmt;
        std::function<void(const BlockStmt*)> scanBlock;

        scanExpr = [&](const Expr* expr) {
            if (!expr || conflict)
                return;
            switch (expr->kind) {
            case AstKind::kQueryExpr: {
                const auto& q = static_cast<const QueryExpr&>(*expr);
                if (auto* a = aliasInScope(sem, q, q.from.alias.text))
                    addTable(tableFromType(a->type));
                for (const auto& j : q.joins)
                    if (auto* a = aliasInScope(sem, q, j.alias.text))
                        addTable(tableFromType(a->type));
                break;
            }
            case AstKind::kUnaryExpr:
                scanExpr(static_cast<const UnaryExpr*>(expr)->operand);
                break;
            case AstKind::kBinaryExpr: {
                auto* e = static_cast<const BinaryExpr*>(expr);
                scanExpr(e->left);
                scanExpr(e->right);
                break;
            }
            case AstKind::kAssignmentExpr: {
                auto* e = static_cast<const AssignmentExpr*>(expr);
                scanExpr(e->target);
                scanExpr(e->value);
                break;
            }
            case AstKind::kCallExpr: {
                auto* e = static_cast<const CallExpr*>(expr);
                scanExpr(e->callee);
                for (auto* a : e->arguments)
                    scanExpr(a);
                break;
            }
            case AstKind::kMemberExpr:
                scanExpr(static_cast<const MemberExpr*>(expr)->object);
                break;
            case AstKind::kIndexExpr: {
                auto* e = static_cast<const IndexExpr*>(expr);
                scanExpr(e->object);
                scanExpr(e->index);
                break;
            }
            case AstKind::kNewObjectExpr:
                for (const auto& f : static_cast<const NewObjectExpr*>(expr)->fields)
                    scanExpr(f.value);
                break;
            case AstKind::kNewArrayExpr: {
                auto* e = static_cast<const NewArrayExpr*>(expr);
                scanExpr(e->initialLength);
                for (auto* v : e->elements)
                    scanExpr(v);
                break;
            }
            case AstKind::kAnonymousObjectExpr:
                for (const auto& f : static_cast<const AnonymousObjectExpr*>(expr)->fields)
                    scanExpr(f.value);
                break;
            default:
                break;
            }
            };

        scanBlock = [&](const BlockStmt* body) {
            if (!body)
                return;
            for (auto* stmt : body->statements)
                scanStmt(stmt);
            };

        scanStmt = [&](const Stmt* stmt) {
            if (!stmt || conflict)
                return;
            switch (stmt->kind) {
            case AstKind::kInsertStmt: {
                auto* e = static_cast<const InsertStmt*>(stmt);
                addTable(tableFromType(sem.expressionType(e->value)));
                scanExpr(e->value);
                break;
            }
            case AstKind::kUpdateStmt: {
                auto* e = static_cast<const UpdateStmt*>(stmt);
                if (auto* a = aliasInScope(sem, *e, e->alias.text))
                    addTable(tableFromType(a->type));
                scanExpr(e->where);
                for (const auto& x : e->assignments)
                    scanExpr(x.value);
                break;
            }
            case AstKind::kDeleteStmt: {
                auto* e = static_cast<const DeleteStmt*>(stmt);
                if (auto* a = aliasInScope(sem, *e, e->alias.text))
                    addTable(tableFromType(a->type));
                scanExpr(e->where);
                break;
            }
            case AstKind::kExprStmt:
                scanExpr(static_cast<const ExprStmt*>(stmt)->expression);
                break;
            case AstKind::kVarDeclStmt:
                scanExpr(static_cast<const VarDeclStmt*>(stmt)->declaration.initializer);
                break;
            case AstKind::kConstDeclStmt:
                scanExpr(static_cast<const ConstDeclStmt*>(stmt)->declaration.initializer);
                break;
            case AstKind::kReturnStmt:
                scanExpr(static_cast<const ReturnStmt*>(stmt)->value);
                break;
            case AstKind::kThrowStmt:
                scanExpr(static_cast<const ThrowStmt*>(stmt)->value);
                break;
            case AstKind::kIfStmt: {
                auto* e = static_cast<const IfStmt*>(stmt);
                for (const auto& b : e->branches) {
                    scanExpr(b.condition);
                    scanBlock(b.body);
                }
                scanBlock(e->elseBody);
                break;
            }
            case AstKind::kWhileStmt: {
                auto* e = static_cast<const WhileStmt*>(stmt);
                scanExpr(e->condition);
                scanBlock(e->body);
                break;
            }
            case AstKind::kForStmt: {
                auto* e = static_cast<const ForStmt*>(stmt);
                scanStmt(e->initializer);
                scanExpr(e->condition);
                scanExpr(e->iteration);
                scanBlock(e->body);
                break;
            }
            case AstKind::kBlockStmt:
                scanBlock(static_cast<const BlockStmt*>(stmt));
                break;
            case AstKind::kTransactionStmt:
                scanBlock(static_cast<const TransactionStmt*>(stmt)->body);
                break;
            default:
                break;
            }
            };

        scanBlock(&block);
        if (conflict)
            return std::nullopt;
        return found;
    }

} // namespace indigo
