/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Id.hpp>

#include <optional>
#include <vector>

namespace indigo {

    struct FieldDef final
    {
        FieldId id;
        TableId table;
        StringId name;
        TypeId type;
        bool nullable = false;
        bool primary = false;
        bool autoIncrement = false;
        bool unique = false;
        std::optional<ConstantId> defaultValue;
    };

    struct KeyDef final
    {
        std::vector<FieldId> fields;
    };

    struct ForeignKeyDef final
    {
        std::vector<FieldId> fields;
        TableId referencedTable;
        std::vector<FieldId> referencedFields;
    };

    struct IndexDef final
    {
        bool unique = false;
        std::vector<FieldId> fields;
    };

    struct TableDef final
    {
        TableId id;
        DatabaseId database;
        SchemaId schema;
        StringId name;
        TypeId entityType;
        std::vector<FieldId> fields;
        std::optional<KeyDef> primaryKey;
        std::vector<KeyDef> uniqueKeys;
        std::vector<ForeignKeyDef> foreignKeys;
        std::vector<IndexDef> indexes;
    };

    struct SchemaDef final
    {
        SchemaId id;
        DatabaseId database;
        StringId name;
        std::vector<TableId> tables;
    };

    struct DatabaseDef final
    {
        DatabaseId id;
        StringId name;
        std::vector<SchemaId> schemas;
        std::vector<TableId> directTables;
    };

} // namespace indigo
