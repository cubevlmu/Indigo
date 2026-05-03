/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/runtime/database/sqlite/SQLite.hpp>
#ifdef INDIGO_HAS_MYSQL
#include <indigo/runtime/database/mysql/MySQL.hpp>
#endif
#ifdef INDIGO_HAS_POSTGRESQL
#include <indigo/runtime/database/postgresql/PostgreSQL.hpp>
#endif

namespace indigo {
    using Open = std::shared_ptr<DatabaseConnection>(*)(std::string_view);
    inline Open factory(std::string_view driver)
    {
        if (driver == "sqlite") return +[](std::string_view path) -> std::shared_ptr<DatabaseConnection> {
            return std::make_shared<SQLiteConnection>(std::string(path));
            };
#ifdef INDIGO_HAS_MYSQL
        if (driver == "mysql") return +[](std::string_view config) -> std::shared_ptr<DatabaseConnection> {
            return std::make_shared<MySQLConnection>(config);
            };
#endif
#ifdef INDIGO_HAS_POSTGRESQL
        if (driver == "postgresql") return +[](std::string_view config) -> std::shared_ptr<DatabaseConnection> {
            return std::make_shared<PostgreSQLConnection>(config);
            };
#endif
        return nullptr;
    }
} // namespace indigo
