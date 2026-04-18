/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>

namespace indigo {

  class DeclarationCollector final
  {
  public:
    explicit DeclarationCollector(SemanticContext& context) : m_context(context)
    {
    }

    bool collect(const AstModule& module);
    bool collect(const AstModule& module, std::string_view logicalPath);

  private:
    SemanticContext& m_context;

    void collectModule(AstModule const& module, ModuleSymbol& symbol);
    void collectDecl(const Decl& decl, Scope& scope, ModuleSymbol& module);

    void collectDatabase(const DatabaseDecl& decl, Scope& scope, ModuleSymbol& module);

    void collectSchema(const SchemaDecl& decl, Scope& scope, ModuleSymbol& module);

    void collectTable(const TableDecl& decl, Scope& scope);

    void collectStruct(const StructDecl& decl, Scope& scope);

    void collectEnum(const EnumDecl& decl, Scope& scope);

    void collectFunction(const FuncDecl& decl, Scope& scope);

    void collectExternFunction(const ExternFuncDecl& decl,
      Scope& scope,
      ExternNamespaceSymbol* parentNamespace = nullptr);

    void collectExternNamespace(const ExternNamespaceDecl& decl, Scope& scope);

    void collectGlobalVar(const GlobalVarDecl& decl, Scope& scope);

    void collectGlobalConst(const GlobalConstDecl& decl, Scope& scope);

    void collectFields(const std::pmr::vector<FieldDecl*>& fields,
      Scope& memberScope,
      std::pmr::vector<FieldSymbol*>& out,
      DiagnosticCode duplicateCode);

    Symbol* defineOrDiagnose(Scope& scope,
      Symbol* symbol,
      DiagnosticCode duplicateCode,
      std::string_view noun);

    static std::string qualifiedModuleName(const AstModule& module);
  };

} // namespace indigo
