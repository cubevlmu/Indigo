/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/database/sqlite/SQLite.hpp"

#if defined(INDIGO_USE_WINSQLITE3)
#include <winsqlite3.h>
#else
#include <sqlite3.h>
#endif
#include <algorithm>
#include <cstdint>
#include <list>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>

namespace indigo {
    struct SQLiteConnection::Handle final
    {
        using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
        struct CachedStatement {
            std::string sql;
            Statement statement;
        };
        std::list<CachedStatement> idle;
        sqlite3* db = nullptr;
        ~Handle()
        {
            idle.clear();
            if (db)
                sqlite3_close(db);
        }
    };

    SQLiteConnection::SQLiteConnection(const std::string& path) : m_handle(std::make_unique<Handle>())
    {
        // FULLMUTEX serializes sqlite3 internal access, but the Indigo VM itself is single-threaded.
        const int rc = sqlite3_open_v2(
            path.c_str(), &m_handle->db,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
        if (rc != SQLITE_OK) {
            const std::string message = m_handle->db ? sqlite3_errmsg(m_handle->db) : "out of memory";
            throw RuntimeError("SQLite open '" + path + "': " + message);
        }
        sqlite3_busy_timeout(m_handle->db, 5000);
        executeRaw("PRAGMA foreign_keys = ON;");
    }

    SQLiteConnection::~SQLiteConnection() = default;

    void SQLiteConnection::executeRaw(std::string_view sql)
    {
        const std::string owned(sql);
        char* error = nullptr;
        const auto rc = sqlite3_exec(m_handle->db, owned.c_str(), nullptr, nullptr, &error);
        if (rc != SQLITE_OK) {
            std::string detail = error ? error : sqlite3_errmsg(m_handle->db);
            if (error)
                sqlite3_free(error);
            throw RuntimeError("SQLite exec failed: " + detail + " [" + owned + "]");
        }
    }


    static void bind(sqlite3* db, sqlite3_stmt* statement, int index, const Value& value)
    {
        const int result = std::visit(
            [&](const auto& payload) -> int {
                using T = std::decay_t<decltype(payload)>;
                if constexpr (std::is_same_v<T, std::monostate>)
                    return sqlite3_bind_null(statement, index);
                else if constexpr (std::is_same_v<T, bool>)
                    return sqlite3_bind_int(statement, index, payload ? 1 : 0);
                else if constexpr (std::is_same_v<T, i64>)
                    return sqlite3_bind_int64(statement, index, payload);
                else if constexpr (std::is_same_v<T, u64>) {
                    if (payload > static_cast<u64>(std::numeric_limits<i64>::max()))
                        throw RuntimeError("SQLite INTEGER cannot represent unsigned 64-bit binding");
                    return sqlite3_bind_int64(statement, index, static_cast<i64>(payload));
                }
                else if constexpr (std::is_same_v<T, double>)
                    return sqlite3_bind_double(statement, index, payload);
                else if constexpr (std::is_same_v<T, std::string> || std::is_same_v<T, Value::Bytes>) {
                    if (payload.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
                        throw RuntimeError("SQLite parameter exceeds size limit");
                    if constexpr (std::is_same_v<T, std::string>)
                        return sqlite3_bind_text(statement, index, payload.data(),
                            static_cast<int>(payload.size()), SQLITE_TRANSIENT);
                    else
                        return sqlite3_bind_blob(statement, index,
                            payload.empty()
                            ? static_cast<const void*>("")
                            : static_cast<const void*>(payload.data()),
                            static_cast<int>(payload.size()), SQLITE_TRANSIENT);
                }
                else
                    throw RuntimeError(
                        "SQLite cannot bind an array/object/record as a scalar parameter");
            },
            value.data);
        if (result != SQLITE_OK)
            throw RuntimeError(std::string("SQLite bind failed: ") + sqlite3_errmsg(db));
    }

    class StatementControl final
    {
    public:
        StatementControl(sqlite3* db, const ExecutionControl* control) : m_db(db), m_control(control)
        {
            if (m_control) {
                m_control->check();
                sqlite3_busy_handler(db, busy, this);
            }
        }
        ~StatementControl()
        {
            if (m_control) {
                sqlite3_progress_handler(m_db, 0, nullptr, nullptr);
                sqlite3_busy_timeout(m_db, 5000);
            }
        }
        void watchRead(sqlite3_stmt* stmt)
        {
            if (m_control && sqlite3_stmt_readonly(stmt))
                sqlite3_progress_handler(m_db, 1000, progress, this);
        }
        void checkStopped() const
        {
            if (m_reason != StopReason::kNone) throw ExecutionStopped(m_reason);
        }
    private:
        bool stopping() noexcept
        {
            m_reason = m_control->reason();
            return m_reason != StopReason::kNone;
        }
        static int progress(void* opaque) noexcept
        {
            return static_cast<StatementControl*>(opaque)->stopping() ? 1 : 0;
        }
        static int busy(void* opaque, int attempt) noexcept
        {
            using namespace std::chrono_literals;
            auto& self = *static_cast<StatementControl*>(opaque);
            const auto now = ExecutionControl::Clock::now();
            if (attempt == 0) self.m_busyStart = now;
            if (self.stopping() || now - self.m_busyStart >= 5s) return 0;
            sqlite3_sleep(5);
            return self.stopping() ? 0 : 1;
        }
        sqlite3* m_db;
        const ExecutionControl* m_control;
        StopReason m_reason = StopReason::kNone;
        ExecutionControl::Clock::time_point m_busyStart{};
    };

    static Value column(sqlite3_stmt* statement, int idx)
    {
        switch (sqlite3_column_type(statement, idx)) {
        case SQLITE_NULL:
            return Value::null();
        case SQLITE_INTEGER:
            return Value::integer(sqlite3_column_int64(statement, idx));
        case SQLITE_FLOAT:
            return Value::floating(sqlite3_column_double(statement, idx));
        case SQLITE_TEXT: {
            const auto* data = reinterpret_cast<const char*>(sqlite3_column_text(statement, idx));
            const auto size = sqlite3_column_bytes(statement, idx);
            return Value::string(std::string(data ? data : "", static_cast<std::size_t>(size)));
        }
        case SQLITE_BLOB: {
            const auto* data = reinterpret_cast<const u8*>(sqlite3_column_blob(statement, idx));
            const auto size = static_cast<std::size_t>(sqlite3_column_bytes(statement, idx));
            return Value::bytes(data && size ? Value::Bytes(data, data + size) : Value::Bytes{});
        }
        default:
            throw RuntimeError("SQLite returned an unsupported column type");
        }
    }


    QueryResult SQLiteConnection::execute(const SqlCommand& command,
        std::span<const Value> boundValues)
    {
        return executeImpl(command, boundValues, nullptr);
    }

    QueryResult SQLiteConnection::executeControlled(const SqlCommand& command,
        std::span<const Value> boundValues,
        const ExecutionControl& control)
    {
        return executeImpl(command, boundValues, &control);
    }

    QueryResult SQLiteConnection::executeImpl(const SqlCommand& command,
        std::span<const Value> boundValues,
        const ExecutionControl* control)
    {
        StatementControl watch(m_handle->db, control);
        if (command.dialect != SqlDialect::kSQLite)
            throw RuntimeError("SQLite connection received SQL for a different dialect");
        if (boundValues.size() != command.bindings.size())
            throw RuntimeError("SQL placeholder count differs from provided bound values");
        if (command.sql.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw RuntimeError("SQL command exceeds SQLite prepare length limit");
        // Keep active statements out of the idle list. An interrupted or failed
        // execution finalizes its statement automatically during unwinding.
        std::list<Handle::CachedStatement> active;
        auto& idle = m_handle->idle;
        const auto cached = std::find_if(idle.begin(), idle.end(),
            [&](const auto& entry) { return entry.sql == command.sql; });
        if (cached != idle.end()) {
            active.splice(active.begin(), idle, cached);
        } else {
            sqlite3_stmt* prepared = nullptr;
            const int rc = sqlite3_prepare_v2(m_handle->db, command.sql.c_str(),
                static_cast<int>(command.sql.size() + 1), &prepared, nullptr);
            Handle::Statement statement(prepared, sqlite3_finalize);
            watch.checkStopped();
            if (rc != SQLITE_OK || !statement)
                throw RuntimeError(std::string("SQLite prepare failed: ") + sqlite3_errmsg(m_handle->db) +
                    " [" + command.sql + "]");
            active.push_back({command.sql, std::move(statement)});
        }
        auto* raw = active.front().statement.get();
        watch.watchRead(raw);
        if (sqlite3_bind_parameter_count(raw) != static_cast<int>(boundValues.size()))
            throw RuntimeError("SQLite prepared statement placeholder count mismatch");
        for (std::size_t i = 0; i < boundValues.size(); ++i)
            bind(m_handle->db, raw, static_cast<int>(i + 1), boundValues[i]);

        QueryResult out;
        // The first step can recompile cached SQL after a schema change.
        int step = sqlite3_step(raw);
        const int count = sqlite3_column_count(raw);
        for (int i = 0; i < count; ++i)
            out.columns.emplace_back(sqlite3_column_name(raw, i));
        while (step == SQLITE_ROW) {
            auto& row = out.rows.emplace_back();
            row.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i)
                row.push_back(column(raw, i));
            step = sqlite3_step(raw);
        }
        watch.checkStopped();
        if (step != SQLITE_DONE)
            throw RuntimeError(std::string("SQLite step failed: ") + sqlite3_errmsg(m_handle->db));
        out.affectedRows = static_cast<std::uint64_t>(sqlite3_changes(m_handle->db));
        if (sqlite3_reset(raw) == SQLITE_OK && sqlite3_clear_bindings(raw) == SQLITE_OK) {
            constexpr std::size_t cacheLimit = 16;
            idle.splice(idle.begin(), active);
            if (idle.size() > cacheLimit)
                idle.pop_back();
        }
        return out;
    }
} // namespace indigo
