/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Sql.hpp>
#include <indigo/runtime/Execution.hpp>
#include <indigo/runtime/Value.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace indigo {

    struct QueryResult final
    {
        std::vector<std::string> columns;
        std::vector<std::vector<Value>> rows;
        std::uint64_t affectedRows = 0;
    };

    // Driver interface is intentionally independent of the VM and of the SQL backend.
    // SQL construction lives in SqlGenerator, not in a database driver.
    class DatabaseConnection
    {
    public:
        virtual ~DatabaseConnection() = default;
        virtual SqlDialect dialect() const noexcept = 0;
        virtual void executeRaw(std::string_view sql) = 0; // trusted DDL/transaction SQL only
        virtual QueryResult execute(const SqlCommand& command,
            std::span<const Value> boundValues) = 0;
        virtual QueryResult executeControlled(const SqlCommand& command,
            std::span<const Value> boundValues,
            const ExecutionControl& control)
        {
            control.check();
            return execute(command, boundValues);
        }
    };

} // namespace indigo
