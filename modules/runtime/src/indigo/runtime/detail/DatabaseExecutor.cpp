/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/detail/DatabaseExecutor.hpp"
#include "indigo/runtime/detail/ValueOps.hpp"
#include <algorithm>

namespace indigo {

    void DatabaseExecutor::bind(std::string_view name, std::shared_ptr<DatabaseConnection> conn)
    {
        if (!conn)
            fail("database connection must not be null");
        for (const auto& db : m_module.databases) {
            if (m_module.string(db.name) == name) {
                if (!m_transactions.empty())
                    fail("cannot rebind a connection during an active transaction");
                m_connections[db.id.value] = std::move(conn);
                m_sqlCache.clear();
                return;
            }
        }
        fail("unknown logical Indigo database: " + std::string(name));
    }

    DatabaseConnection& DatabaseExecutor::connection(DatabaseId id) const
    {
        if (!id.valid() || id.value >= m_module.databases.size())
            fail("database ID out of range");
        if (auto it = m_connections.find(id.value); it != m_connections.end() && it->second)
            return *it->second;
        fail("unbound Indigo database: " +
            std::string(m_module.string(m_module.databases[id.value].name)));
    }

    const SqlCommand& DatabaseExecutor::command(DbPlanId plan, SqlDialect dialect)
    {
        const std::uint64_t key = (static_cast<std::uint64_t>(dialect) << 32u) | plan.value;
        if (const auto it = m_sqlCache.find(key); it != m_sqlCache.end())
            return it->second;
        SqlGenerator generator(m_module, dialect);
        auto compiled = generator.compile(plan);
        if (!compiled) {
            const auto& issues = generator.issues();
            fail("SQL compilation failed: " +
                (issues.empty() ? std::string("unknown error") : issues.front().message));
        }
        return m_sqlCache.emplace(key, std::move(*compiled)).first->second;
    }

    void DatabaseExecutor::applySchema(std::string_view name)
    {
        if (!m_transactions.empty())
            fail("cannot apply schema during an active transaction");
        for (const auto& db : m_module.databases) {
            if (m_module.string(db.name) != name)
                continue;
            auto& conn = connection(db.id);
            SqlGenerator generator(m_module, conn.dialect());
            auto schema = generator.compileSchema(db.id);
            if (!schema.ok())
                fail("schema SQL generation failed: " + schema.issues.front().message);
            // SQLite and PostgreSQL support transactional DDL.
            if (conn.dialect() != SqlDialect::kMySQL && !schema.statements.empty()) {
                conn.executeRaw("BEGIN TRANSACTION");
                try {
                    for (const auto& statement : schema.statements)
                        conn.executeRaw(statement);
                    conn.executeRaw("COMMIT");
                }
                catch (...) {
                    try {
                        conn.executeRaw("ROLLBACK");
                    }
                    catch (...) {
                    }
                    throw;
                }
            }
            else {
                // Some other SQL dialects implicitly commit DDL; no atomicity is promised.
                for (const auto& statement : schema.statements)
                    conn.executeRaw(statement);
            }
            return;
        }
        fail("unknown logical Indigo database: " + std::string(name));
    }

    Value DatabaseExecutor::execute(DbPlanId planId, std::span<const Value> params,
        const ExecutionControl* control)
    {
        if (!planId.valid() || planId.value >= m_module.dbPlans.size())
            fail("DbPlanId out of range");
        const auto& plan = m_module.dbPlans[planId.value];
        if (plan.targetTable.value >= m_module.tables.size())
            fail("invalid DbPlan target table");
        const auto database = m_module.tables[plan.targetTable.value].database;
        auto& conn = connection(database);
        const auto& sql = command(planId, conn.dialect());
        if (params.size() != plan.parameterTypes.size())
            fail("DbPlan parameter count mismatch");
        std::vector<Value> binds;
        binds.reserve(sql.bindings.size());
        for (const auto& binding : sql.bindings) {
            if (binding.parameterIndex >= params.size())
                fail("SQL parameter index out of range");
            auto value = params[binding.parameterIndex];
            if (binding.field) {
                const auto obj = objectOf(value);
                if (binding.field->value >= m_module.fields.size())
                    fail("invalid SQL field binding");
                if (obj->table != m_module.fields[binding.field->value].table)
                    fail("SQL field binding has incorrect entity table");
                const auto field = obj->fields.find(binding.field->value);
                if (field == obj->fields.end())
                    fail("SQL entity field missing in binding");
                value = field->second;
            }
            binds.push_back(m_types.convert(value, binding.type));
        }
        const auto result = control ? conn.executeControlled(sql, binds, *control)
            : conn.execute(sql, binds);
        if (plan.kind != DbPlanKind::kSelect)
            return Value::integer(static_cast<i64>(result.affectedRows), plan.resultType);
        if (plan.resultMode == DbResultMode::kCount ||
            plan.resultMode == DbResultMode::kExists) {
            if (result.rows.size() != 1 || result.rows[0].size() != 1)
                fail("aggregate query returned an invalid row shape");
            return m_types.convert(result.rows[0][0], plan.resultType);
        }
        if (plan.resultMode == DbResultMode::kSingle && result.rows.size() != 1)
            fail("single query expected exactly one row, got " + std::to_string(result.rows.size()));

        TypeId itemType = plan.resultType;
        if (plan.resultMode == DbResultMode::kMany) {
            const auto& array = typeOf(m_module, itemType);
            if (array.kind != Kind::kArray)
                fail("Many result type is not array");
            itemType = array.element;
        }

        auto decodeRow = [&](const std::vector<Value>& row) -> Value {
            if (row.size() != result.columns.size())
                fail("query row shape mismatch");
            if (plan.projection.kind == DbProjectionKind::kScalar) {
                if (row.size() != 1)
                    fail("scalar query did not return one column");
                return m_types.convert(row[0], itemType);
            }
            if (plan.projection.kind == DbProjectionKind::kRecord) {
                auto record = m_heap.makeRecord();
                const auto& rt = typeOf(m_module, baseType(m_module, itemType));
                const auto addField = [&](StringId field, TypeId type) {
                    const std::string name(m_module.string(field));
                    const auto it = std::find(result.columns.begin(), result.columns.end(), name);
                    if (it == result.columns.end())
                        fail("record query missing column '" + name + "'");
                    record->fields.emplace(
                        name,
                        m_types.convert(row[std::distance(result.columns.begin(), it)], type));
                    };
                if (rt.kind == Kind::kStruct) {
                    // INDI v1 stores named projection aliases and their types in the
                    // query plan. Only anonymous record types carry a field table.
                    for (const auto& field : plan.projection.fields)
                        addField(field.name, plan.expressions.at(field.expression.value).type);
                }
                else {
                    for (const auto& field : rt.fields)
                        addField(field.name, field.type);
                }
                return Value{ std::move(record), itemType };
            }
            if (plan.projection.source.value >= plan.sources.size())
                fail("invalid entity projection source");
            const auto tableId = plan.sources[plan.projection.source.value].table;
            const auto& table = m_module.tables.at(tableId.value);
            if (typeOf(m_module, itemType).kind == Kind::kNullable) {
                // A LEFT JOIN null-extends every column of an absent entity. A
                // non-nullable schema field distinguishes that row from a real entity.
                bool hasMarker = false;
                for (const auto fid : table.fields) {
                    const auto& field = m_module.fields.at(fid.value);
                    if (field.nullable)
                        continue;
                    const std::string name(m_module.string(field.name));
                    const auto column = std::find(result.columns.begin(), result.columns.end(), name);
                    if (column == result.columns.end())
                        fail("entity query missing column '" + name + "'");
                    hasMarker = true;
                    if (row[std::distance(result.columns.begin(), column)].isNull())
                        return Value::null(itemType);
                }
                if (!hasMarker &&
                    std::all_of(row.begin(), row.end(), [](const Value& v) { return v.isNull(); }))
                    fail("nullable entity with only nullable fields has no join presence marker");
            }
            auto object = m_heap.makeObject();
            object->table = tableId;
            for (const auto fid : table.fields) {
                const auto& field = m_module.fields.at(fid.value);
                const std::string name(m_module.string(field.name));
                const auto it = std::find(result.columns.begin(), result.columns.end(), name);
                if (it == result.columns.end())
                    fail("entity query missing column '" + name + "'");
                object->fields.emplace(
                    fid.value,
                    m_types.convert(row[std::distance(result.columns.begin(), it)], field.type));
            }
            return Value{ std::move(object), itemType };
            };

        if (plan.resultMode == DbResultMode::kMany) {
            auto array = m_heap.makeArray();
            array->elements.reserve(result.rows.size());
            for (const auto& row : result.rows)
                array->elements.push_back(decodeRow(row));
            return Value{ std::move(array), plan.resultType };
        }
        if (result.rows.empty())
            return Value::null(plan.resultType);
        auto value = decodeRow(result.rows.front());
        value.type = plan.resultType;
        return value;
    }

    void DatabaseExecutor::begin(DatabaseId id)
    {
        (void)connection(id);
        m_transactions.begin(m_connections.at(id.value));
    }

} // namespace indigo
