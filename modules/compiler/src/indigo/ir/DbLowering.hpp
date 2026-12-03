/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Lowering.hpp>

namespace indigo {

    struct LoweredDbOperation final
    {
        DbPlanId plan;
        DatabaseId database;
        TypeId resultType;
        std::vector<RegisterId> arguments;
    };

    class DbAstLowerer final
    {
    public:
        using Capture = std::function<std::optional<RegisterId>(const Expr&)>;

        DbAstLowerer(LoweringContext& context, std::vector<LoweringIssue>& issues)
            : m_context(context), m_issues(issues)
        {
        }

        std::optional<LoweredDbOperation> lowerQuery(const QueryExpr& query,
            Capture capture);

        std::optional<LoweredDbOperation> lowerInsert(const InsertStmt& statement,
            Capture capture);

        std::optional<LoweredDbOperation> lowerUpdate(const UpdateStmt& statement,
            Capture capture);

        std::optional<LoweredDbOperation> lowerDelete(const DeleteStmt& statement,
            Capture capture);

        // transaction { ... } has no source-level database operand. v0.1 infers it
        // from enclosed DB operations and rejects cross-logical-database blocks.
        std::optional<DatabaseId> inferTransactionDatabase(const BlockStmt& block,
            bool& conflict,
            bool& foundAny) const;

    private:
        LoweringContext& m_context;
        std::vector<LoweringIssue>& m_issues;

        void issue(SourceSpan source, std::string message);
    };

} // namespace indigo
