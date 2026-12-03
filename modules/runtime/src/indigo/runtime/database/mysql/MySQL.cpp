/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/database/mysql/MySQL.hpp"
#include <mysql/mysql.h>

#include <charconv>
#include <filesystem>
#include <limits>
#include <mutex>
#include <type_traits>

namespace indigo {

    using Stmt = std::unique_ptr<MYSQL_STMT, decltype(&mysql_stmt_close)>;
    using Metadata = std::unique_ptr<MYSQL_RES, decltype(&mysql_free_result)>;
    using Indicator = std::remove_pointer_t<decltype(MYSQL_BIND{}.is_null) > ;

    static bool initializeThread() noexcept
    {
        struct ThreadState
        {
            bool ready = mysql_thread_init() == 0;
            ~ThreadState()
            {
                if (ready)
                    mysql_thread_end();
            }
        };
        thread_local ThreadState state;
        return state.ready;
    }
    static void requireThread()
    {
        if (!initializeThread()) throw RuntimeError("MySQL thread initialization failed");
    }
    static void closeConnection(MYSQL* db) noexcept
    {
        (void)initializeThread();
        mysql_close(db);
    }

    [[noreturn]] static void fail(MYSQL_STMT* stmt)
    {
        throw RuntimeError("MySQL statement failed (code " + std::to_string(mysql_stmt_errno(stmt)) + ")");
    }
    static unsigned long length(std::size_t size)
    {
        if (size > (std::numeric_limits<unsigned long>::max)()) throw RuntimeError("MySQL value exceeds size limit");
        return static_cast<unsigned long>(size);
    }
    template<class T> T number(std::string_view text)
    {
        T result{};
        const auto [last, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
        if (ec != std::errc{} || last != text.data() + text.size()) throw RuntimeError("invalid MySQL numeric result");
        return result;
    }
    static bool binaryColumn(const MYSQL_FIELD& field)
    {
        return field.charsetnr == 63 && (field.type == MYSQL_TYPE_BLOB || field.type == MYSQL_TYPE_TINY_BLOB ||
            field.type == MYSQL_TYPE_LONG_BLOB || field.type == MYSQL_TYPE_MEDIUM_BLOB ||
            field.type == MYSQL_TYPE_STRING || field.type == MYSQL_TYPE_VAR_STRING || field.type == MYSQL_TYPE_VARCHAR);
    }
    static Value decode(const MYSQL_FIELD& field, const std::string& text)
    {
        if (binaryColumn(field)) return Value::bytes(Value::Bytes(text.begin(), text.end()));
        switch (field.type) {
        case MYSQL_TYPE_TINY: case MYSQL_TYPE_SHORT: case MYSQL_TYPE_INT24: case MYSQL_TYPE_LONG: case MYSQL_TYPE_LONGLONG:
            if (field.flags & UNSIGNED_FLAG) return Value::unsignedInteger(number<u64>(text));
            return Value::integer(number<i64>(text));
        case MYSQL_TYPE_FLOAT: case MYSQL_TYPE_DOUBLE: return Value::floating(number<double>(text));
        case MYSQL_TYPE_NULL: return Value::null();
        default: return Value::string(text);
        }
    }


    struct MySQLConnection::Handle
    {
        std::unique_ptr<MYSQL, decltype(&closeConnection)> db{ nullptr, closeConnection };
    };

    MySQLConnection::MySQLConnection(std::string_view optionFile) : m_handle(std::make_unique<Handle>())
    {
        if (optionFile.empty() || optionFile.find('\0') != std::string_view::npos)
            throw RuntimeError("invalid MySQL option file");
        const std::string file(optionFile);
        // Reject a missing option file rather than silently connecting with client defaults.
        if (!std::filesystem::is_regular_file(file)) throw RuntimeError("MySQL option file is not readable");
        static std::once_flag init;
        std::call_once(init, [] {
            if (mysql_library_init(0, nullptr, nullptr) != 0) throw RuntimeError("MySQL client initialization failed");
            });
        requireThread();
        m_handle->db.reset(mysql_init(nullptr));
        auto* db = m_handle->db.get();
        unsigned int timeout = 5;
        if (!db || mysql_options(db, MYSQL_READ_DEFAULT_FILE, file.c_str()) ||
            mysql_options(db, MYSQL_READ_DEFAULT_GROUP, "indigo") ||
            mysql_options(db, MYSQL_SET_CHARSET_NAME, "utf8mb4") ||
            mysql_options(db, MYSQL_OPT_CONNECT_TIMEOUT, &timeout) ||
            !mysql_real_connect(db, nullptr, nullptr, nullptr, nullptr, 0, nullptr, CLIENT_FOUND_ROWS))
            throw RuntimeError("MySQL connection failed; check the host-side option file");
    }
    MySQLConnection::~MySQLConnection() = default;

    void MySQLConnection::executeRaw(std::string_view sql)
    {
        requireThread();
        auto* db = m_handle->db.get();
        if (mysql_real_query(db, sql.data(), length(sql.size())) != 0)
            throw RuntimeError("MySQL execution failed (code " + std::to_string(mysql_errno(db)) + ")");
        if (mysql_field_count(db)) {
            Metadata rows(mysql_store_result(db), mysql_free_result);
            if (!rows) throw RuntimeError("MySQL could not read command results");
        }
    }

    QueryResult MySQLConnection::execute(const SqlCommand& command, std::span<const Value> parameters)
    {
        requireThread();
        if (command.dialect != dialect() || parameters.size() != command.bindings.size())
            throw RuntimeError("invalid MySQL command or parameter count");
        Stmt stmt(mysql_stmt_init(m_handle->db.get()), mysql_stmt_close);
        if (!stmt) throw RuntimeError("MySQL could not allocate statement");
        if (mysql_stmt_prepare(stmt.get(), command.sql.data(), length(command.sql.size())) != 0) fail(stmt.get());
        if (mysql_stmt_param_count(stmt.get()) != parameters.size()) throw RuntimeError("MySQL placeholder count mismatch");

        std::vector<MYSQL_BIND> input(parameters.size());
        // Buffers must remain at stable addresses through execute.
        auto booleans = std::make_unique<signed char[]>(parameters.size());
        for (std::size_t i = 0; i < parameters.size(); ++i) {
            auto& bind = input[i];
            std::visit([&](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, std::monostate>) bind.buffer_type = MYSQL_TYPE_NULL;
                else if constexpr (std::is_same_v<T, bool>) {
                    bind.buffer_type = MYSQL_TYPE_TINY;
                    booleans[i] = value;
                    bind.buffer = &booleans[i];
                }
                else if constexpr (std::is_same_v<T, i64> || std::is_same_v<T, u64> || std::is_same_v<T, double>) {
                    bind.buffer_type = std::is_same_v<T, double> ? MYSQL_TYPE_DOUBLE : MYSQL_TYPE_LONGLONG;
                    bind.buffer = const_cast<T*>(&value);
                    bind.is_unsigned = std::is_same_v<T, u64>;
                }
                else if constexpr (std::is_same_v<T, std::string> || std::is_same_v<T, Value::Bytes>) {
                    bind.buffer_type = std::is_same_v<T, std::string> ? MYSQL_TYPE_STRING : MYSQL_TYPE_BLOB;
                    bind.buffer = value.empty() ? static_cast<void*>(booleans.get()) : const_cast<typename T::value_type*>(value.data());
                    bind.buffer_length = length(value.size());
                }
                else throw RuntimeError("MySQL parameter must be scalar");
                }, parameters[i].data);
        }
        if ((!input.empty() && mysql_stmt_bind_param(stmt.get(), input.data())) || mysql_stmt_execute(stmt.get()))
            fail(stmt.get());

        QueryResult result;
        const auto count = mysql_stmt_field_count(stmt.get());
        if (!count) {
            result.affectedRows = mysql_stmt_affected_rows(stmt.get());
            return result;
        }
        Metadata metadata(mysql_stmt_result_metadata(stmt.get()), mysql_free_result);
        if (!metadata) fail(stmt.get());
        const auto* fields = mysql_fetch_fields(metadata.get());
        if (!fields) fail(stmt.get());
        std::vector<MYSQL_BIND> output(count);
        std::vector<unsigned long> lengths(count);
        auto nulls = std::make_unique<Indicator[]>(count);
        for (unsigned i = 0; i < count; ++i) {
            result.columns.emplace_back(fields[i].name, fields[i].name_length);
            output[i].buffer_type = binaryColumn(fields[i]) ? MYSQL_TYPE_BLOB : MYSQL_TYPE_STRING;
            output[i].length = &lengths[i];
            output[i].is_null = &nulls[i];
        }
        if (mysql_stmt_bind_result(stmt.get(), output.data())) fail(stmt.get());
        for (;;) {
            const int fetched = mysql_stmt_fetch(stmt.get());
            if (fetched == MYSQL_NO_DATA) break;
            if (fetched != 0 && fetched != MYSQL_DATA_TRUNCATED) fail(stmt.get());
            auto& row = result.rows.emplace_back();
            row.reserve(count);
            for (unsigned i = 0; i < count; ++i) {
                if (nulls[i]) { row.push_back(Value::null()); continue; }
                std::string bytes(lengths[i], '\0');
                if (!bytes.empty()) {
                    MYSQL_BIND column{};
                    column.buffer_type = output[i].buffer_type;
                    column.buffer = bytes.data();
                    column.buffer_length = lengths[i];
                    if (mysql_stmt_fetch_column(stmt.get(), &column, i, 0)) fail(stmt.get());
                }
                row.push_back(decode(fields[i], bytes));
            }
        }
        return result;
    }
} // namespace indigo
