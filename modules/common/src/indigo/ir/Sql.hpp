/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Module.hpp>

#include <optional>
#include <string>
#include <vector>

namespace indigo {

    enum class SqlDialect : u8
    {
        kSQLite,
        kMySQL,
        kPostgreSQL,
    };

    struct SqlBind final
    {
        u32 parameterIndex = 0;
        std::optional<FieldId> field; // parameter-field extraction for entity inserts
        TypeId type;
    };

    struct SqlIssue final
    {
        std::string message;
        DbPlanId plan;
    };

    struct SqlCommand final
    {
        SqlDialect dialect = SqlDialect::kSQLite;
        DatabaseId database;
        DbPlanId plan;
        DbResultMode resultMode = DbResultMode::kMany;
        TypeId resultType;
        std::string sql;
        std::vector<SqlBind> bindings; // one item per placeholder, in SQL order
    };

    struct SqlSchemaScript final
    {
        SqlDialect dialect = SqlDialect::kSQLite;
        DatabaseId database;
        std::vector<std::string> statements;
        std::vector<SqlIssue> issues;

        bool ok() const noexcept
        {
            return issues.empty();
        }
    };

    class SqlGenerator final
    {
    public:
        SqlGenerator(const Module& module, SqlDialect dialect) : m_module(module), m_dialect(dialect)
        {
        }

        std::optional<SqlCommand> compile(DbPlanId plan);
        SqlSchemaScript compileSchema(DatabaseId database) const;
        const std::vector<SqlIssue>& issues() const noexcept
        {
            return m_issues;
        }

    private:
        const Module& m_module;
        SqlDialect m_dialect;
        std::vector<SqlIssue> m_issues;
    };

} // namespace indigo
