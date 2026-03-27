/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Sql.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace indigo {


    static std::string replaceAll(std::string value, std::string_view from, std::string_view to)
    {
        std::size_t pos = 0;
        while ((pos = value.find(from, pos)) != std::string::npos) {
            value.replace(pos, from.size(), to);
            pos += to.size();
        }
        return value;
    }

    class SqlCompiler final 
    {
    public:
        SqlCompiler(const Module& module, SqlDialect dialect, std::vector<SqlIssue>& issues)
            : m_module(module)
            , m_dialect(dialect)
            , m_issues(issues) 
        {
        }

        std::optional<SqlCommand> compile(DbPlanId id) 
        {
            if (!id.valid() || id.value >= m_module.dbPlans.size()) {
                issue(id, "SQL backend received an invalid DbPlanId");
                return std::nullopt;
            }
            const auto& plan = m_module.dbPlans[id.value];
            if (!plan.targetTable.valid() || plan.targetTable.value >= m_module.tables.size()) {
                issue(id, "DbPlan has no valid target/base table");
                return std::nullopt;
            }

            SqlCommand out;
            out.dialect = m_dialect;
            out.plan = id;
            out.resultMode = plan.resultMode;
            out.resultType = plan.resultType;
            out.database = m_module.tables[plan.targetTable.value].database;

            std::vector<Frame> frames;
            std::optional<std::string> sql;
            switch (plan.kind) {
            case DbPlanKind::kSelect:
                sql = selectCommand(id, frames, out.bindings);
                break;
            case DbPlanKind::kInsert:
                sql = insertCommand(id, frames, out.bindings);
                break;
            case DbPlanKind::kUpdate:
                sql = updateCommand(id, frames, out.bindings);
                break;
            case DbPlanKind::kDelete:
                sql = deleteCommand(id, frames, out.bindings);
                break;
            }
            if (!sql)
                return std::nullopt;
            out.sql = std::move(*sql);
            return out;
        }

        SqlSchemaScript compileSchema(DatabaseId database) const 
        {
            SqlSchemaScript out;
            out.dialect = m_dialect;
            out.database = database;
            if (!database.valid() || database.value >= m_module.databases.size()) {
                out.issues.push_back({ "invalid database id for schema generation",{} });
                return out;
            }

            const auto& db = m_module.databases[database.value];

            if (m_dialect == SqlDialect::kSQLite) {
                std::unordered_map<std::string, TableId> names;
                for (const auto& table : m_module.tables) {
                    if (table.database != database)
                        continue;
                    auto name = std::string(m_module.string(table.name));
                    if (auto [it, inserted] = names.emplace(name, table.id); !inserted) {
                        out.issues.push_back(
                            { "SQLite physical table-name collision across Indigo schemas: '" + name +
                                 "'",
                             {} });
                    }
                }
                if (!out.issues.empty())
                    return out;
            }
            else {
                for (auto sid : db.schemas) {
                    if (!sid.valid() || sid.value >= m_module.schemas.size())
                        continue;
                    out.statements.push_back("CREATE SCHEMA IF NOT EXISTS " +
                        quote(m_module.string(m_module.schemas[sid.value].name)) +
                        ";");
                }
            }

            std::vector<const TableDef*> ordered;
            for (const auto& table : m_module.tables)
                if (table.database == database) ordered.push_back(&table);
            if (m_dialect != SqlDialect::kSQLite) {
                std::vector<const TableDef*> sorted;
                std::unordered_set<u32> emitted;
                while (sorted.size() < ordered.size()) {
                    const auto before = sorted.size();
                    for (const auto* table : ordered) {
                        if (emitted.contains(table->id.value)) continue;
                        const auto ready = [&](const ForeignKeyDef& fk) {
                            return fk.referencedTable == table->id || emitted.contains(fk.referencedTable.value);
                            };
                        if (std::all_of(table->foreignKeys.begin(), table->foreignKeys.end(), ready)) {
                            emitted.insert(table->id.value);
                            sorted.push_back(table);
                        }
                    }
                    if (before == sorted.size()) {
                        out.issues.push_back({ "remote schema contains a cyclic or unresolved foreign-key dependency",{} });
                        return out;
                    }
                }
                ordered = std::move(sorted);
            }
            for (const auto* item : ordered) {
                const auto& table = *item;
                std::vector<std::string> parts;
                std::optional<FieldId> sqliteAutoPk;
                if (m_dialect == SqlDialect::kSQLite && table.primaryKey &&
                    table.primaryKey->fields.size() == 1) {
                    auto f = table.primaryKey->fields.front();
                    if (f.valid() && f.value < m_module.fields.size() &&
                        m_module.fields[f.value].autoIncrement)
                        sqliteAutoPk = f;
                }

                for (auto fid : table.fields) {
                    if (!fid.valid() || fid.value >= m_module.fields.size())
                        continue;
                    const auto& field = m_module.fields[fid.value];
                    std::string col = quote(m_module.string(field.name)) + " " + sqlType(field.type);
                    if (sqliteAutoPk && *sqliteAutoPk == fid) {
                        col = quote(m_module.string(field.name)) + " INTEGER PRIMARY KEY AUTOINCREMENT";
                    }
                    else {
                        if (m_dialect == SqlDialect::kPostgreSQL && field.autoIncrement) {
                            if (sqlType(field.type) == "NUMERIC(20, 0)") {
                                out.issues.push_back({ "PostgreSQL identity does not support uint64",{} });
                                return out;
                            }
                            col += " GENERATED BY DEFAULT AS IDENTITY";
                        }
                        if (!field.nullable)
                            col += " NOT NULL";
                        if (m_dialect == SqlDialect::kMySQL && field.autoIncrement)
                            col += " AUTO_INCREMENT";
                    }
                    if (field.defaultValue && field.defaultValue->value < m_module.constants.size()) {
                        col += " DEFAULT " +
                            constantLiteral(m_module.constants[field.defaultValue->value]);
                    }
                    parts.push_back(std::move(col));
                }

                if (table.primaryKey && !sqliteAutoPk) {
                    parts.push_back("PRIMARY KEY (" + fieldList(table.primaryKey->fields) + ")");
                }
                for (const auto& key : table.uniqueKeys) {
                    parts.push_back("UNIQUE (" + fieldList(key.fields) + ")");
                }
                for (const auto& fk : table.foreignKeys) {
                    if (!fk.referencedTable.valid() ||
                        fk.referencedTable.value >= m_module.tables.size())
                        continue;
                    parts.push_back("FOREIGN KEY (" + fieldList(fk.fields) + ") REFERENCES " +
                        tableName(m_module.tables[fk.referencedTable.value]) + " (" +
                        fieldList(fk.referencedFields) + ")");
                }

                if (m_dialect == SqlDialect::kMySQL) {
                    for (std::size_t ii = 0; ii < table.indexes.size(); ++ii) {
                        const auto& index = table.indexes[ii];
                        const auto name = quote("__indigo_idx_" + std::to_string(ii));
                        parts.push_back(std::string(index.unique ? "UNIQUE KEY " : "KEY ") + name +
                            " (" + fieldList(index.fields) + ")");
                    }
                }
                std::ostringstream create;
                create << "CREATE TABLE IF NOT EXISTS " << tableName(table) << " (";
                for (std::size_t i = 0; i < parts.size(); ++i) {
                    if (i)
                        create << ", ";
                    create << parts[i];
                }
                create << ")";
                if (m_dialect == SqlDialect::kMySQL) create << " ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";
                create << ";";
                out.statements.push_back(create.str());
                if (m_dialect == SqlDialect::kMySQL) continue;

                for (std::size_t ii = 0; ii < table.indexes.size(); ++ii) {
                    const auto& index = table.indexes[ii];
                    std::string indexName =
                        std::string(m_module.string(table.name)) + "__idx_" + std::to_string(ii);
                    std::string stmt = "CREATE ";
                    if (index.unique)
                        stmt += "UNIQUE ";
                    stmt += "INDEX IF NOT EXISTS " + quote(indexName) + " ON " + tableName(table) +
                        " (" + fieldList(index.fields) + ");";
                    out.statements.push_back(std::move(stmt));
                }
            }
            return out;
        }

    private:
        struct Frame final
        {
            DbPlanId id;
            const DbPlan* plan = nullptr;
            std::vector<std::string> aliases;
        };

        const Module& m_module;
        SqlDialect m_dialect;
        std::vector<SqlIssue>& m_issues;

        void issue(DbPlanId plan, std::string message)
        {
            m_issues.push_back({ std::move(message), plan });
        }

        std::string quote(std::string_view value) const
        {
            const char q = m_dialect == SqlDialect::kMySQL ? '`' : '"';
            std::string out;
            out.push_back(q);
            for (char c : value) {
                if (c == q)
                    out.push_back(q);
                out.push_back(c);
            }
            out.push_back(q);
            return out;
        }

        std::string aliasName(std::size_t depth, DbSourceId source) const
        {
            return "q" + std::to_string(depth) + "_t" + std::to_string(source.value);
        }

        std::string tableName(const TableDef& table) const
        {
            std::string base = quote(m_module.string(table.name));
            if (m_dialect != SqlDialect::kSQLite && table.schema.valid() &&
                table.schema.value < m_module.schemas.size()) {
                return quote(m_module.string(m_module.schemas[table.schema.value].name)) + "." + base;
            }
            return base;
        }

        std::string fieldList(const std::vector<FieldId>& fields) const
        {
            std::ostringstream out;
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (i)
                    out << ", ";
                if (fields[i].valid() && fields[i].value < m_module.fields.size())
                    out << quote(m_module.string(m_module.fields[fields[i].value].name));
                else
                    out << quote("$invalid");
            }
            return out.str();
        }

        TypeId unwrap(TypeId id) const
        {
            while (id.valid() && id.value < m_module.types.size() &&
                m_module.types[id.value].kind == TypeKind::kNullable) {
                id = m_module.types[id.value].element;
            }
            return id;
        }

        std::string sqlType(TypeId id) const
        {
            id = unwrap(id);
            if (!id.valid() || id.value >= m_module.types.size())
                return "BLOB";
            const auto& type = m_module.types[id.value];
            if (type.kind == TypeKind::kEnum && type.underlying.valid())
                return sqlType(type.underlying);
            if (m_dialect == SqlDialect::kSQLite) {
                switch (type.kind) {
                case TypeKind::kBool:
                case TypeKind::kChar:
                case TypeKind::kInt32:
                case TypeKind::kInt64:
                case TypeKind::kUInt32:
                case TypeKind::kUInt64:
                    return "INTEGER";
                case TypeKind::kFloat32:
                case TypeKind::kFloat64:
                    return "REAL";
                case TypeKind::kDecimal:
                    return "NUMERIC";
                case TypeKind::kString:
                case TypeKind::kDate:
                case TypeKind::kTime:
                case TypeKind::kDateTime:
                    return "TEXT";
                case TypeKind::kBytes:
                    return "BLOB";
                default:
                    return "BLOB";
                }
            }
            if (m_dialect == SqlDialect::kPostgreSQL) {
                switch (type.kind) {
                case TypeKind::kBool: return "BOOLEAN";
                case TypeKind::kChar:
                case TypeKind::kInt32: return "INTEGER";
                case TypeKind::kInt64:
                case TypeKind::kUInt32: return "BIGINT";
                case TypeKind::kUInt64: return "NUMERIC(20, 0)";
                case TypeKind::kFloat32: return "REAL";
                case TypeKind::kFloat64: return "DOUBLE PRECISION";
                case TypeKind::kDecimal: return "NUMERIC";
                case TypeKind::kString: return "TEXT";
                case TypeKind::kBytes: return "BYTEA";
                case TypeKind::kDate: return "DATE";
                case TypeKind::kTime: return "TIME";
                case TypeKind::kDateTime: return "TIMESTAMP";
                default: return "BYTEA";
                }
            }
            switch (type.kind) {
            case TypeKind::kBool:
                return "BOOLEAN";
            case TypeKind::kChar:
                return "INT UNSIGNED";
            case TypeKind::kInt32:
                return "INT";
            case TypeKind::kInt64:
                return "BIGINT";
            case TypeKind::kUInt32:
                return "INT UNSIGNED";
            case TypeKind::kUInt64:
                return "BIGINT UNSIGNED";
            case TypeKind::kFloat32:
                return "FLOAT";
            case TypeKind::kFloat64:
                return "DOUBLE";
            case TypeKind::kDecimal:
                return "DECIMAL(38, 18)";
            case TypeKind::kString:
                return "TEXT";
            case TypeKind::kBytes:
                return "LONGBLOB";
            case TypeKind::kDate:
                return "DATE";
            case TypeKind::kTime:
                return "TIME";
            case TypeKind::kDateTime:
                return "DATETIME(6)";
            default:
                return "LONGBLOB";
            }
        }

        std::string textLiteral(std::string_view text) const
        {
            if (m_dialect == SqlDialect::kPostgreSQL) {
                if (text.find('\0') != std::string_view::npos)
                    throw std::invalid_argument("PostgreSQL text does not support embedded NUL");
                return "E'" + replaceAll(replaceAll(std::string(text), "\\", "\\\\"), "'", "''") + "'";
            }
            // SQL source cannot contain NUL. MySQL also interprets backslashes in
            // quoted literals depending on sql_mode; a hex expression preserves bytes.
            if (text.find('\0') != std::string_view::npos ||
                (m_dialect == SqlDialect::kMySQL && text.find('\\') != std::string_view::npos)) {
                constexpr char digits[] = "0123456789ABCDEF";
                std::string hex;
                hex.reserve(text.size() * 2);
                for (const unsigned char byte : text) {
                    hex.push_back(digits[byte >> 4]);
                    hex.push_back(digits[byte & 15]);
                }
                return m_dialect == SqlDialect::kSQLite
                    ? "(CAST(X'" + hex + "' AS TEXT))"
                    : "(CONVERT(X'" + hex + "' USING utf8mb4))";
            }
            return "'" + replaceAll(std::string(text), "'", "''") + "'";
        }

        std::string constantLiteral(const Constant& c) const
        {
            if (std::holds_alternative<std::monostate>(c.value))
                return "NULL";
            if (auto* b = std::get_if<bool>(&c.value))
                return m_dialect != SqlDialect::kSQLite ? (*b ? "TRUE" : "FALSE") : (*b ? "1" : "0");
            if (auto* i = std::get_if<i64>(&c.value))
                return std::to_string(*i);
            if (auto* u = std::get_if<u64>(&c.value))
                return std::to_string(*u);
            if (auto* d = std::get_if<double>(&c.value)) {
                std::ostringstream out;
                out.precision(17);
                out << *d;
                return out.str();
            }
            if (auto* text = std::get_if<std::string>(&c.value)) {
                auto type = unwrap(c.type);
                if (type.valid() && type.value < m_module.types.size() &&
                    m_module.types[type.value].kind == TypeKind::kDecimal)
                    return *text;
                return textLiteral(*text);
            }
            if (auto* sid = std::get_if<StringId>(&c.value))
                return textLiteral(m_module.string(*sid));
            return "NULL";
        }

        std::string placeholder(std::size_t index, TypeId type) const
        {
            if (m_dialect != SqlDialect::kPostgreSQL) return "?";
            return "CAST($" + std::to_string(index) + " AS " + sqlType(type) + ")";
        }

        std::optional<std::string> expr(DbPlanId planId,
            DbExprId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[planId.value];
            if (!id.valid() || id.value >= plan.expressions.size()) {
                issue(planId, "SQL expression references an invalid DbExprId");
                return std::nullopt;
            }
            const auto& e = plan.expressions[id.value];
            auto child = [&](std::size_t i) -> std::optional<std::string> {
                if (i >= e.operands.size())
                    return std::nullopt;
                return expr(planId, e.operands[i], frames, binds);
                };

            switch (e.kind) {
            case DbExprKind::kParameter:
                binds.push_back({ e.reference, std::nullopt, e.type });
                return placeholder(binds.size(), e.type);
            case DbExprKind::kParameterField: {
                if (e.operands.size() != 1 || !e.operands[0].valid() ||
                    e.operands[0].value >= plan.expressions.size()) {
                    issue(planId, "parameter-field expression has no parameter operand");
                    return std::nullopt;
                }
                const auto& p = plan.expressions[e.operands[0].value];
                if (p.kind != DbExprKind::kParameter) {
                    issue(planId, "parameter-field operand is not a parameter");
                    return std::nullopt;
                }
                binds.push_back({ p.reference, FieldId{ e.reference }, e.type });
                return placeholder(binds.size(), e.type);
            }
            case DbExprKind::kConstant:
                if (e.reference >= m_module.constants.size()) {
                    issue(planId, "constant expression references an invalid constant");
                    return std::nullopt;
                }
                return constantLiteral(m_module.constants[e.reference]);
            case DbExprKind::kColumn: {
                if (frames.empty() || !e.source.valid() ||
                    e.source.value >= frames.back().aliases.size() ||
                    e.reference >= m_module.fields.size()) {
                    issue(planId, "column expression has invalid source/field");
                    return std::nullopt;
                }
                return frames.back().aliases[e.source.value] + "." +
                    quote(m_module.string(m_module.fields[e.reference].name));
            }
            case DbExprKind::kOuterColumn: {
                if (e.correlationDepth == 0 || frames.size() <= e.correlationDepth ||
                    e.reference >= m_module.fields.size()) {
                    issue(planId, "outer-column correlation depth/field is invalid");
                    return std::nullopt;
                }
                const auto& frame = frames[frames.size() - 1 - e.correlationDepth];
                if (!e.source.valid() || e.source.value >= frame.aliases.size()) {
                    issue(planId, "outer-column source is invalid for its ancestor plan");
                    return std::nullopt;
                }
                return frame.aliases[e.source.value] + "." +
                    quote(m_module.string(m_module.fields[e.reference].name));
            }
            case DbExprKind::kUnary: {
                auto a = child(0);
                if (!a)
                    return std::nullopt;
                switch (e.unary) {
                case DbUnaryOp::kNegate:
                    return "(-" + *a + ")";
                case DbUnaryOp::kLogicalNot:
                    return "(NOT " + *a + ")";
                case DbUnaryOp::kIsNull:
                    return "(" + *a + " IS NULL)";
                case DbUnaryOp::kIsNotNull:
                    return "(" + *a + " IS NOT NULL)";
                }
                break;
            }
            case DbExprKind::kBinary: {
                auto a = child(0), b = child(1);
                if (!a || !b)
                    return std::nullopt;
                static constexpr std::string_view ops[] = {
                    "+", "-", "*", "/", "%", "=", "<>", "<", "<=", ">", ">=", "AND", "OR" };
                const auto op = static_cast<std::size_t>(e.binary);
                if (op >= std::size(ops))
                    return std::nullopt;
                return "(" + *a + " " + std::string(ops[op]) + " " + *b + ")";
            }
            case DbExprKind::kAggregate: {
                static constexpr std::string_view names[] = { "COUNT", "SUM", "AVG", "MIN", "MAX" };
                const auto op = static_cast<std::size_t>(e.aggregate);
                if (op >= std::size(names))
                    return std::nullopt;
                std::string result(names[op]);
                result += "(";
                if (e.operands.empty())
                    result += "*";
                for (std::size_t i = 0; i < e.operands.size(); ++i) {
                    if (i)
                        result += ", ";
                    auto a = expr(planId, e.operands[i], frames, binds);
                    if (!a)
                        return std::nullopt;
                    result += *a;
                }
                result += ")";
                return result;
            }
            case DbExprKind::kConvert: {
                auto a = child(0);
                if (!a)
                    return std::nullopt;
                if (e.conversion == DbConversionOp::kNone ||
                    e.conversion == DbConversionOp::kNullableWrap)
                    return *a;
                return "CAST(" + *a + " AS " + sqlType(e.type) + ")";
            }
            case DbExprKind::kSubquery:
                return subqueryExpr(DbPlanId{ e.reference }, frames, binds);
            }
            issue(planId, "unsupported DbIR expression kind");
            return std::nullopt;
        }

        std::optional<std::string> projection(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[id.value];
            switch (plan.projection.kind) {
            case DbProjectionKind::kEntity:
                if (frames.empty() || !plan.projection.source.valid() ||
                    plan.projection.source.value >= frames.back().aliases.size())
                    return std::nullopt;
                return frames.back().aliases[plan.projection.source.value] + ".*";
            case DbProjectionKind::kScalar: {
                if (!plan.projection.scalar)
                    return std::nullopt;
                auto value = expr(id, *plan.projection.scalar, frames, binds);
                if (!value)
                    return std::nullopt;
                return *value + " AS " + quote("value");
            }
            case DbProjectionKind::kRecord: {
                std::string result;
                for (std::size_t i = 0; i < plan.projection.fields.size(); ++i) {
                    if (i)
                        result += ", ";
                    auto value = expr(id, plan.projection.fields[i].expression, frames, binds);
                    if (!value)
                        return std::nullopt;
                    result += *value + " AS " + quote(m_module.string(plan.projection.fields[i].name));
                }
                return result;
            }
            }
            return std::nullopt;
        }

        std::optional<std::string> ordinarySelect(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            if (!id.valid() || id.value >= m_module.dbPlans.size())
                return std::nullopt;
            const auto& plan = m_module.dbPlans[id.value];
            if (plan.kind != DbPlanKind::kSelect || plan.sources.empty()) {
                issue(id, "select SQL generation requires at least one source");
                return std::nullopt;
            }

            Frame frame;
            frame.id = id;
            frame.plan = &plan;
            const auto depth = frames.size();
            for (const auto& source : plan.sources)
                frame.aliases.push_back(aliasName(depth, source.id));
            frames.push_back(frame);

            auto cleanup = [&] { frames.pop_back(); };
            auto proj = projection(id, frames, binds);
            if (!proj) {
                cleanup();
                issue(id, "failed to compile query projection");
                return std::nullopt;
            }

            std::ostringstream sql;
            sql << "SELECT ";
            if (plan.distinct)
                sql << "DISTINCT ";
            sql << *proj;

            const auto& base = plan.sources.front();
            sql << " FROM " << tableName(m_module.tables[base.table.value]) << " AS "
                << frame.aliases[0];

            for (std::size_t i = 1; i < plan.sources.size(); ++i) {
                const auto& source = plan.sources[i];
                sql << (source.join == DbJoinKind::kLeft ? " LEFT JOIN " : " INNER JOIN ")
                    << tableName(m_module.tables[source.table.value]) << " AS " << frame.aliases[i];
                if (!source.on) {
                    cleanup();
                    issue(id, "join source is missing ON expression");
                    return std::nullopt;
                }
                auto on = expr(id, *source.on, frames, binds);
                if (!on) {
                    cleanup();
                    return std::nullopt;
                }
                sql << " ON " << *on;
            }

            if (plan.where) {
                auto w = expr(id, *plan.where, frames, binds);
                if (!w) {
                    cleanup();
                    return std::nullopt;
                }
                sql << " WHERE " << *w;
            }
            if (!plan.groupBy.empty()) {
                sql << " GROUP BY ";
                for (std::size_t i = 0; i < plan.groupBy.size(); ++i) {
                    if (i)
                        sql << ", ";
                    auto g = expr(id, plan.groupBy[i], frames, binds);
                    if (!g) {
                        cleanup();
                        return std::nullopt;
                    }
                    sql << *g;
                }
            }
            if (plan.having) {
                auto h = expr(id, *plan.having, frames, binds);
                if (!h) {
                    cleanup();
                    return std::nullopt;
                }
                sql << " HAVING " << *h;
            }
            if (!plan.orderBy.empty()) {
                sql << " ORDER BY ";
                for (std::size_t i = 0; i < plan.orderBy.size(); ++i) {
                    if (i)
                        sql << ", ";
                    auto o = expr(id, plan.orderBy[i].expression, frames, binds);
                    if (!o) {
                        cleanup();
                        return std::nullopt;
                    }
                    sql << *o
                        << (plan.orderBy[i].direction == DbOrderDirection::kDesc ? " DESC" : " ASC");
                }
            }

            if (plan.take) {
                auto take = expr(id, *plan.take, frames, binds);
                if (!take) {
                    cleanup();
                    return std::nullopt;
                }
                sql << " LIMIT " << *take;
                if (plan.skip) {
                    auto skip = expr(id, *plan.skip, frames, binds);
                    if (!skip) {
                        cleanup();
                        return std::nullopt;
                    }
                    sql << " OFFSET " << *skip;
                }
            }
            else if (plan.skip) {
                auto skip = expr(id, *plan.skip, frames, binds);
                if (!skip) {
                    cleanup();
                    return std::nullopt;
                }
                if (m_dialect == SqlDialect::kSQLite)
                    sql << " LIMIT -1 OFFSET " << *skip;
                else if (m_dialect == SqlDialect::kPostgreSQL)
                    sql << " OFFSET " << *skip;
                else
                    sql << " LIMIT 18446744073709551615 OFFSET " << *skip;
            }

            cleanup();
            return sql.str();
        }

        std::optional<std::string> selectCommand(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[id.value];
            auto inner = ordinarySelect(id, frames, binds);
            if (!inner)
                return std::nullopt;
            const auto q = quote("__indigo_result");
            switch (plan.resultMode) {
            case DbResultMode::kMany:
                return inner;
            case DbResultMode::kFirst:
                return "SELECT * FROM (" + *inner + ") AS " + q + " LIMIT 1";
            case DbResultMode::kSingle:
                return "SELECT * FROM (" + *inner + ") AS " + q + " LIMIT 2";
            case DbResultMode::kCount:
                return "SELECT COUNT(*) AS " + quote("value") + " FROM (" + *inner + ") AS " + q;
            case DbResultMode::kExists:
                return "SELECT EXISTS(" + *inner + ") AS " + quote("value");
            case DbResultMode::kAffectedRows:
                issue(id, "select plan unexpectedly uses affected-rows result mode");
                return std::nullopt;
            }
            return std::nullopt;
        }

        std::optional<std::string> subqueryExpr(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            if (!id.valid() || id.value >= m_module.dbPlans.size())
                return std::nullopt;
            const auto& plan = m_module.dbPlans[id.value];
            if (plan.kind != DbPlanKind::kSelect)
                return std::nullopt;
            auto inner = ordinarySelect(id, frames, binds);
            if (!inner)
                return std::nullopt;
            switch (plan.resultMode) {
            case DbResultMode::kExists:
                return "EXISTS(" + *inner + ")";
            case DbResultMode::kCount:
                return "(SELECT COUNT(*) FROM (" + *inner + ") AS " + quote("__indigo_count") + ")";
            case DbResultMode::kFirst:
                if (plan.projection.kind != DbProjectionKind::kScalar) {
                    issue(id, "nested first subquery must project exactly one scalar column");
                    return std::nullopt;
                }
                return "(SELECT " + quote("value") + " FROM (" + *inner + ") AS " +
                    quote("__indigo_first") + " LIMIT 1)";
            case DbResultMode::kSingle:
                issue(id,
                    "nested single subquery cannot preserve cardinality errors in portable SQL; use "
                    "first/count/exists");
                return std::nullopt;
            case DbResultMode::kMany:
                issue(id, "row-collection subquery cannot be used as a scalar SQL expression");
                return std::nullopt;
            case DbResultMode::kAffectedRows:
                return std::nullopt;
            }
            return std::nullopt;
        }

        std::optional<std::string> insertCommand(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[id.value];
            if (!plan.targetTable.valid() || plan.targetTable.value >= m_module.tables.size())
                return std::nullopt;
            std::ostringstream sql;
            sql << "INSERT INTO " << tableName(m_module.tables[plan.targetTable.value]);
            if (plan.assignments.empty() && m_dialect != SqlDialect::kMySQL)
                return sql.str() + " DEFAULT VALUES";
            sql << " (";
            for (std::size_t i = 0; i < plan.assignments.size(); ++i) {
                if (i)
                    sql << ", ";
                sql << quote(m_module.string(m_module.fields[plan.assignments[i].field.value].name));
            }
            sql << ") VALUES (";
            Frame frame{ id, &plan,{} };
            frames.push_back(frame);
            for (std::size_t i = 0; i < plan.assignments.size(); ++i) {
                if (i)
                    sql << ", ";
                auto value = expr(id, plan.assignments[i].value, frames, binds);
                if (!value) {
                    frames.pop_back();
                    return std::nullopt;
                }
                sql << *value;
            }
            frames.pop_back();
            sql << ")";
            return sql.str();
        }

        std::optional<std::string> updateCommand(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[id.value];
            if (plan.sources.empty())
                return std::nullopt;
            Frame frame;
            frame.id = id;
            frame.plan = &plan;
            for (const auto& s : plan.sources)
                frame.aliases.push_back(aliasName(frames.size(), s.id));
            frames.push_back(frame);
            std::ostringstream sql;
            sql << "UPDATE " << tableName(m_module.tables[plan.targetTable.value]) << " AS "
                << frame.aliases[0] << " SET ";
            for (std::size_t i = 0; i < plan.assignments.size(); ++i) {
                if (i)
                    sql << ", ";
                sql << quote(m_module.string(m_module.fields[plan.assignments[i].field.value].name))
                    << " = ";
                auto value = expr(id, plan.assignments[i].value, frames, binds);
                if (!value) {
                    frames.pop_back();
                    return std::nullopt;
                }
                sql << *value;
            }
            if (plan.where) {
                auto where = expr(id, *plan.where, frames, binds);
                if (!where) {
                    frames.pop_back();
                    return std::nullopt;
                }
                sql << " WHERE " << *where;
            }
            frames.pop_back();
            return sql.str();
        }

        std::optional<std::string> deleteCommand(DbPlanId id,
            std::vector<Frame>& frames,
            std::vector<SqlBind>& binds)
        {
            const auto& plan = m_module.dbPlans[id.value];
            if (plan.sources.empty())
                return std::nullopt;
            Frame frame;
            frame.id = id;
            frame.plan = &plan;
            for (const auto& s : plan.sources)
                frame.aliases.push_back(aliasName(frames.size(), s.id));
            frames.push_back(frame);
            std::ostringstream sql;
            if (m_dialect == SqlDialect::kMySQL) {
                sql << "DELETE " << frame.aliases[0] << " FROM "
                    << tableName(m_module.tables[plan.targetTable.value]) << " AS " << frame.aliases[0];
            }
            else {
                sql << "DELETE FROM " << tableName(m_module.tables[plan.targetTable.value]) << " AS "
                    << frame.aliases[0];
            }
            if (plan.where) {
                auto where = expr(id, *plan.where, frames, binds);
                if (!where) {
                    frames.pop_back();
                    return std::nullopt;
                }
                sql << " WHERE " << *where;
            }
            frames.pop_back();
            return sql.str();
        }
    };


    std::optional<SqlCommand>
        SqlGenerator::compile(DbPlanId plan)
        {
            m_issues.clear();
                SqlCompiler compiler(m_module, m_dialect, m_issues);
                try {
            return compiler.compile(plan);
        }
                catch (const std::invalid_argument& e) {
            m_issues.push_back({ e.what(), plan });
            return std::nullopt;
        }
    }

    SqlSchemaScript SqlGenerator::compileSchema(DatabaseId database) const
    {
        std::vector<SqlIssue> local;
        SqlCompiler compiler(m_module, m_dialect, local);
        try {
            return compiler.compileSchema(database);
        }
        catch (const std::invalid_argument& e) {
            return { m_dialect, database,{},{ { e.what(),{} } } };
        }
    }

} // namespace indigo
