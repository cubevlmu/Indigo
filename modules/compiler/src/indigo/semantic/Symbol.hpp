/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Decl.hpp>
#include <indigo/ast/Node.hpp>
#include <indigo/semantic/Types.hpp>

#include <memory_resource>
#include <string>
#include <string_view>
#include <vector>

namespace indigo {

  class Scope;

  using SymbolId = u32;

  enum class SymbolKind : u8
  {
    kModule,
    kDatabase,
    kSchema,
    kTable,
    kStruct,
    kEnum,
    kFunction,
    kExternFunction,
    kExternNamespace,
    kGlobalVariable,
    kLocalVariable,
    kParameter,
    kField,
    kEnumMember,
    kQueryAlias,
    kBuiltin,
  };

  class Symbol
  {
  public:
    Symbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : m_id(id), m_kind(kind), m_name(name, mr), m_span(span)
    {
    }

    virtual ~Symbol() = default;

    SymbolId id() const noexcept
    {
      return m_id;
    }
    SymbolKind kind() const noexcept
    {
      return m_kind;
    }
    std::string_view name() const noexcept
    {
      return m_name;
    }
    SourceSpan span() const noexcept
    {
      return m_span;
    }

    Scope* declaringScope = nullptr;
    const AstNode* declaration = nullptr;

  private:
    SymbolId m_id;
    SymbolKind m_kind;
    std::pmr::string m_name;
    SourceSpan m_span;
  };

  struct PendingImport
  {
    const ImportDecl* declaration = nullptr;
    const AstModule* sourceModule = nullptr;
  };

  class ModuleSymbol final : public Symbol
  {
  public:
    ModuleSymbol(SymbolId id,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, SymbolKind::kModule, name, span, mr), parts(mr), declarations(mr),
      pendingImports(mr)
    {
    }

    Scope* memberScope = nullptr;
    std::pmr::vector<std::pmr::string> parts;
    std::pmr::vector<const AstModule*> declarations;
    std::pmr::vector<PendingImport> pendingImports;
  };

  class DatabaseSymbol final : public Symbol
  {
  public:
    DatabaseSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), declarations(mr)
    {
    }

    Scope* memberScope = nullptr;
    std::pmr::vector<const DatabaseDecl*> declarations;
  };

  class SchemaSymbol final : public Symbol
  {
  public:
    SchemaSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), declarations(mr)
    {
    }

    Scope* memberScope = nullptr;
    std::pmr::vector<const SchemaDecl*> declarations;
  };

  class TableSymbol final : public Symbol
  {
  public:
    TableSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), fields(mr)
    {
    }

    Scope* memberScope = nullptr;
    TableType* type = nullptr;
    std::pmr::vector<class FieldSymbol*> fields;
  };

  class StructSymbol final : public Symbol
  {
  public:
    StructSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), fields(mr)
    {
    }

    Scope* memberScope = nullptr;
    StructType* type = nullptr;
    std::pmr::vector<class FieldSymbol*> fields;
  };

  class EnumSymbol final : public Symbol
  {
  public:
    EnumSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), members(mr)
    {
    }

    Scope* memberScope = nullptr;
    EnumType* type = nullptr;
    EnumBaseType baseType = EnumBaseType::kInt;
    std::pmr::vector<class EnumMemberSymbol*> members;
  };

  class FunctionSymbol : public Symbol
  {
  public:
    FunctionSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), parameters(mr)
    {
    }

    Scope* functionScope = nullptr;
    SemanticType* returnType = nullptr;
    std::pmr::vector<class ParameterSymbol*> parameters;
    bool isInit = false;
  };

  class ExternFunctionSymbol final : public FunctionSymbol
  {
  public:
    using FunctionSymbol::FunctionSymbol;
  };

  class ExternNamespaceSymbol final : public Symbol
  {
  public:
    ExternNamespaceSymbol(SymbolId id,
      SymbolKind kind,
      std::string_view name,
      SourceSpan span,
      std::pmr::memory_resource* mr)
      : Symbol(id, kind, name, span, mr), functions(mr)
    {
    }

    Scope* memberScope = nullptr;
    std::pmr::vector<ExternFunctionSymbol*> functions;
  };

  class VariableSymbol : public Symbol
  {
  public:
    using Symbol::Symbol;
    SemanticType* type = nullptr;
    bool isConst = false;
    bool isGlobal = false;
  };

  class ParameterSymbol final : public VariableSymbol
  {
  public:
    using VariableSymbol::VariableSymbol;
    u32 index = 0;
  };

  class FieldSymbol final : public Symbol
  {
  public:
    using Symbol::Symbol;
    SemanticType* type = nullptr;
    u32 index = 0;
  };

  class EnumMemberSymbol final : public Symbol
  {
  public:
    using Symbol::Symbol;
    u32 ordinal = 0;
  };

  class QueryAliasSymbol final : public Symbol
  {
  public:
    using Symbol::Symbol;
    SemanticType* type = nullptr;
  };

  class BuiltinSymbol final : public Symbol
  {
  public:
    using Symbol::Symbol;
  };

} // namespace indigo
