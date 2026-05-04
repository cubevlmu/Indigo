/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */
#pragma once

#include <indigo/runtime/database/Connection.hpp>

namespace indigo {

  class MySQLConnection final : public DatabaseConnection
  {
  public:
    // Reads the named group from the MySQL client option file at optionFile.
    explicit MySQLConnection(std::string_view optionFile);
    ~MySQLConnection() override;
    SqlDialect dialect() const noexcept override
    {
      return SqlDialect::kMySQL;
    }
    void executeRaw(std::string_view sql) override;
    QueryResult execute(const SqlCommand& command, std::span<const Value> parameters) override;

  private:
    struct Handle;
    std::unique_ptr<Handle> m_handle;
  };
  
} // namespace indigo
