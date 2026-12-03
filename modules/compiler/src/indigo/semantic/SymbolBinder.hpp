/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <indigo/Common.hpp>

#pragma once

#include <indigo/semantic/Context.hpp>
#include <indigo/semantic/TypeResolver.hpp>

#include <string_view>

namespace indigo {

  class SymbolBinder final
  {
  public:
    explicit SymbolBinder(SemanticContext& context) : m_context(context), m_typeResolver(context)
    {
    }

    bool bindAll();

  private:
    SemanticContext& m_context;
    TypeResolver m_typeResolver;

    void bindModuleFile(const AstModule& syntax, ModuleSymbol& module);
    void bindDeclaration(const Decl& declaration, ModuleSymbol& module);
    void bindFunction(const FuncDecl& declaration,
      FunctionSymbol& function,
      ModuleSymbol& module);

    void bindBlock(const BlockStmt& block,
      Scope& parent,
      FunctionSymbol* function,
      ModuleSymbol& module);
    void bindStatement(const Stmt& statement,
      Scope& scope,
      FunctionSymbol* function,
      ModuleSymbol& module);
    void bindExpression(const Expr* expression, Scope& scope, ModuleSymbol& module);
    void bindQuery(const QueryExpr& query, Scope& outer, ModuleSymbol& module);

    void bindLocal(const VarDeclStmt& statement,
      Scope& scope,
      FunctionSymbol* function,
      ModuleSymbol& module);
    void bindLocal(const ConstDeclStmt& statement,
      Scope& scope,
      FunctionSymbol* function,
      ModuleSymbol& module);

    Symbol* resolveName(std::string_view name,
      Scope& lexicalScope,
      ModuleSymbol& module,
      SourceSpan span,
      bool diagnose = true);
    Symbol* resolveQualified(const QualifiedName& name,
      Scope& lexicalScope,
      ModuleSymbol& module,
      SourceSpan span,
      bool diagnose = true);
    Symbol* resolveNestedVisible(std::string_view name,
      ModuleSymbol& module,
      SourceSpan span,
      bool diagnose);

    Symbol* lookupMember(Symbol* base, std::string_view member) const;
    Scope* memberScope(Symbol* symbol) const;
    Scope* memberScope(SemanticType* type) const;
    SemanticType* valueType(Symbol* symbol) const;

    TableSymbol* resolveTable(const QualifiedName& name,
      Scope& scope,
      ModuleSymbol& module,
      SourceSpan span);

    QueryAliasSymbol* defineQueryAlias(const Identifier& alias,
      TableSymbol& table,
      bool nullable,
      Scope& queryScope);

    bool parameterExists(FunctionSymbol* function, std::string_view name) const;
    Symbol* outerLocal(Scope& scope, std::string_view name) const;
  };

} // namespace indigo
