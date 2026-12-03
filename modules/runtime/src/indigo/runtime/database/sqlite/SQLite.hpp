/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/database/Connection.hpp>

namespace indigo {
  // Uses a single sqlite3 handle, owned by the connection; not thread-safe.
  // The sqlite3 type is intentionally not leaked into the public header.
  class SQLiteConnection final : public DatabaseConnection
  {
  public:
    explicit SQLiteConnection(const std::string& path);
    ~SQLiteConnection() override;
    SQLiteConnection(const SQLiteConnection&) = delete;
    SQLiteConnection& operator=(const SQLiteConnection&) = delete;

    SqlDialect dialect() const noexcept override
    {
      return SqlDialect::kSQLite;
    }
    void executeRaw(std::string_view sql) override;
    QueryResult execute(const SqlCommand& command, std::span<const Value> boundValues) override;

    QueryResult executeControlled(const SqlCommand& command, std::span<const Value> boundValues,
      const ExecutionControl& control) override;

  private:
    QueryResult executeImpl(const SqlCommand&, std::span<const Value>, const ExecutionControl*);
    struct Handle;
    std::unique_ptr<Handle> m_handle;
  };

} // namespace indigo
