/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Builder.hpp>
#include <indigo/semantic/Context.hpp>

namespace indigo {

  struct LoweringIssue final
  {
    SourceSpan source{};
    std::string message;
  };

  class LoweringContext final
  {
  public:
    LoweringContext(Module& output, SemanticContext& semantic)
      : m_output(output), m_semantic(semantic)
    {
    }

    Module& output() noexcept
    {
      return m_output;
    }
    SemanticContext& semantic() noexcept
    {
      return m_semantic;
    }

    TypeId lowerType(SemanticType* type);
    DatabaseId databaseId(DatabaseSymbol* symbol) const;
    SchemaId schemaId(SchemaSymbol* symbol) const;
    TableId tableId(TableSymbol* symbol) const;
    FieldId fieldId(FieldSymbol* symbol) const;
    FunctionId functionId(FunctionSymbol* symbol) const;
    ExternId externId(FunctionSymbol* symbol) const;

    void bindDatabase(DatabaseSymbol* symbol, DatabaseId id);
    void bindSchema(SchemaSymbol* symbol, SchemaId id);
    void bindTable(TableSymbol* symbol, TableId id);
    void bindField(FieldSymbol* symbol, FieldId id);
    void bindFunction(FunctionSymbol* symbol, FunctionId id);
    void bindExtern(FunctionSymbol* symbol, ExternId id);

  private:
    Module& m_output;
    SemanticContext& m_semantic;
    std::unordered_map<SemanticType*, TypeId> m_types;
    std::unordered_map<DatabaseSymbol*, DatabaseId> m_databases;
    std::unordered_map<SchemaSymbol*, SchemaId> m_schemas;
    std::unordered_map<TableSymbol*, TableId> m_tables;
    std::unordered_map<FieldSymbol*, FieldId> m_fields;
    std::unordered_map<FunctionSymbol*, FunctionId> m_functions;
    std::unordered_map<FunctionSymbol*, ExternId> m_externs;
  };

  class SchemaLowerer final
  {
  public:
    explicit SchemaLowerer(LoweringContext& context) : m_context(context)
    {
    }
    bool lower();
    const std::vector<LoweringIssue>& issues() const noexcept
    {
      return m_issues;
    }

  private:
    LoweringContext& m_context;
    std::vector<LoweringIssue> m_issues;
  };

  // Declares module function/native signatures before constructing function SSA.
  class FunctionLowerer final
  {
  public:
    explicit FunctionLowerer(LoweringContext& context) : m_context(context)
    {
    }
    bool declareFunctions();
    bool lowerFunctions();
    const std::vector<LoweringIssue>& issues() const noexcept
    {
      return m_issues;
    }

  private:
    LoweringContext& m_context;
    std::vector<LoweringIssue> m_issues;
  };

} // namespace indigo
