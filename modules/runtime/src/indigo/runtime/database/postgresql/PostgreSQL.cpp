/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/database/postgresql/PostgreSQL.hpp"
#include <libpq-fe.h>

#include <charconv>
#include <limits>
#include <type_traits>

namespace indigo {

    using Result = std::unique_ptr<PGresult, decltype(&PQclear)>;

    [[noreturn]] static void fail(PGresult* result)
    {
        const char* state = result ? PQresultErrorField(result, PG_DIAG_SQLSTATE) : nullptr;
        throw RuntimeError(std::string("PostgreSQL execution failed") + (state ? " (SQLSTATE " + std::string(state) + ")" : ""));
    }

    template<class T> T number(std::string_view text)
    {
        T result{};
        const auto [last, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
        if (ec != std::errc{} || last != text.data() + text.size())
            throw RuntimeError("invalid PostgreSQL numeric result");
        return result;
    }

    static std::string floating(double value)
    {
        char buffer[64];
        const auto [last, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value);
        if (ec != std::errc{}) throw RuntimeError("invalid PostgreSQL floating parameter");
        return { buffer, last };
    }

    static Value decode(PGresult* r, int row, int col)
    {
        if (PQgetisnull(r, row, col)) return Value::null();
        const auto* data = PQgetvalue(r, row, col);
        const std::string_view text(data, static_cast<std::size_t>(PQgetlength(r, row, col)));
        switch (PQftype(r, col)) {
        case 16: return Value::boolean(text == "t");
        case 17: { // bytea in text result format
            std::size_t length{};
            std::unique_ptr<unsigned char, decltype(&PQfreemem)> bytes(
                PQunescapeBytea(reinterpret_cast<const unsigned char*>(data), &length), PQfreemem);
            if (!bytes) throw RuntimeError("invalid PostgreSQL bytea result");
            return Value::bytes(Value::Bytes(bytes.get(), bytes.get() + length));
        }
        case 20: case 21: case 23: return Value::integer(number<i64>(text));
        case 700: case 701: return Value::floating(number<double>(text));
        case 1700: {
            // PostgreSQL has no unsigned bigint. A NUMERIC(20,0) carrying a uint64
            // should reach the VM as an integer; values with a scale remain text.
            u64 result{};
            const auto [last, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
            if (ec == std::errc{} && last == text.data() + text.size())
                return Value::unsignedInteger(result);
            return Value::string(std::string(text));
        }
        case 18: case 19: case 25: case 1042: case 1043: case 1082: case 1083: case 1114: case 1184:
            return Value::string(std::string(text));
        default: throw RuntimeError("unsupported PostgreSQL result type OID " + std::to_string(PQftype(r, col)));
        }
    }


    struct PostgreSQLConnection::Handle
    {
        std::unique_ptr<PGconn, decltype(&PQfinish)> db{ nullptr, PQfinish };
    };

    PostgreSQLConnection::PostgreSQLConnection(std::string_view info) : m_handle(std::make_unique<Handle>())
    {
        if (info.find('\0') != std::string_view::npos) throw RuntimeError("invalid PostgreSQL connection settings");
        auto owned = std::string(info);
        m_handle->db.reset(PQconnectdb(owned.c_str()));
        if (!m_handle->db || PQstatus(m_handle->db.get()) != CONNECTION_OK)
            throw RuntimeError("PostgreSQL connection failed; check the host-side connection settings");
        if (PQsetClientEncoding(m_handle->db.get(), "UTF8") != 0)
            throw RuntimeError("cannot set PostgreSQL client encoding");
        executeRaw("SET DateStyle TO ISO, YMD");
        executeRaw("SET TimeZone TO 'UTC'");
    }
    PostgreSQLConnection::~PostgreSQLConnection() = default;

    void PostgreSQLConnection::executeRaw(std::string_view sql)
    {
        const std::string owned(sql);
        const Result result(PQexec(m_handle->db.get(), owned.c_str()), PQclear);
        if (!result || PQresultStatus(result.get()) != PGRES_COMMAND_OK) fail(result.get());
        if (sql == "COMMIT" && std::string_view(PQcmdStatus(result.get())) != "COMMIT")
            throw RuntimeError("PostgreSQL did not commit the transaction");
    }

    QueryResult PostgreSQLConnection::execute(const SqlCommand& command, std::span<const Value> params)
    {
        if (command.dialect != dialect() || params.size() != command.bindings.size() || params.size() > 65535)
            throw RuntimeError("invalid PostgreSQL command or parameter count");
        std::vector<std::string> texts(params.size());
        std::vector<const char*> values(params.size());
        std::vector<int> lengths(params.size()), formats(params.size());
        for (std::size_t i = 0; i < params.size(); ++i) {
            std::visit([&](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, std::monostate>) return;
                else if constexpr (std::is_same_v<T, Value::Bytes>) {
                    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
                        throw RuntimeError("PostgreSQL binary parameter exceeds size limit");
                    values[i] = value.empty() ? "" : reinterpret_cast<const char*>(value.data());
                    formats[i] = 1;
                    lengths[i] = static_cast<int>(value.size());
                    return;
                }
                else if constexpr (std::is_same_v<T, std::string>) {
                    if (value.find('\0') != std::string::npos)
                        throw RuntimeError("PostgreSQL text does not support embedded NUL");
                    texts[i] = value;
                }
                else if constexpr (std::is_same_v<T, bool>) texts[i] = value ? "true" : "false";
                else if constexpr (std::is_same_v<T, i64> || std::is_same_v<T, u64>) texts[i] = std::to_string(value);
                else if constexpr (std::is_same_v<T, double>) texts[i] = floating(value);
                else throw RuntimeError("PostgreSQL parameter must be scalar");
                values[i] = texts[i].c_str();
                }, params[i].data);
        }
        const Result result(PQexecParams(m_handle->db.get(), command.sql.c_str(), static_cast<int>(params.size()),
            nullptr, values.data(), lengths.data(), formats.data(), 0), PQclear);
        if (!result) fail(nullptr);
        const auto status = PQresultStatus(result.get());
        QueryResult out;
        if (status == PGRES_COMMAND_OK) {
            const std::string_view count(PQcmdTuples(result.get()));
            if (!count.empty()) out.affectedRows = number<u64>(count);
            return out;
        }
        if (status != PGRES_TUPLES_OK) fail(result.get());
        for (int col = 0; col < PQnfields(result.get()); ++col) out.columns.emplace_back(PQfname(result.get(), col));
        for (int row = 0; row < PQntuples(result.get()); ++row) {
            auto& valuesOut = out.rows.emplace_back();
            valuesOut.reserve(out.columns.size());
            for (int col = 0; col < PQnfields(result.get()); ++col)
                valuesOut.push_back(decode(result.get(), row, col));
        }
        return out;
    }
} // namespace indigo
