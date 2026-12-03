/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Symbol.hpp>

namespace indigo {

    struct DatabaseKeyInfo
    {
        std::pmr::vector<FieldSymbol*> fields;

        explicit DatabaseKeyInfo(std::pmr::memory_resource* mr) : fields(mr)
        {
        }
    };

    struct DatabaseForeignKeyInfo
    {
        std::pmr::vector<FieldSymbol*> fields;
        TableSymbol* referencedTable = nullptr;
        std::pmr::vector<FieldSymbol*> referencedFields;
        const ForeignConstraint* syntax = nullptr;

        explicit DatabaseForeignKeyInfo(std::pmr::memory_resource* mr)
            : fields(mr), referencedFields(mr)
        {
        }
    };

    struct DatabaseIndexInfo
    {
        bool unique = false;
        std::pmr::vector<FieldSymbol*> fields;
        const IndexDecl* syntax = nullptr;

        explicit DatabaseIndexInfo(std::pmr::memory_resource* mr) : fields(mr)
        {
        }
    };

    struct TableDatabaseInfo
    {
        TableSymbol* table = nullptr;
        DatabaseKeyInfo* primaryKey = nullptr;
        std::pmr::vector<DatabaseKeyInfo*> uniqueKeys;
        std::pmr::vector<DatabaseForeignKeyInfo*> foreignKeys;
        std::pmr::vector<DatabaseIndexInfo*> indexes;
        FieldSymbol* autoIncrementField = nullptr;

        explicit TableDatabaseInfo(std::pmr::memory_resource* mr)
            : uniqueKeys(mr), foreignKeys(mr), indexes(mr)
        {
        }
    };

} // namespace indigo
