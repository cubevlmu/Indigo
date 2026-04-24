/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>

#include <string_view>

namespace indigo {

  class TypeResolver final
  {
  public:
    explicit TypeResolver(SemanticContext& context) : m_context(context)
    {
    }

    bool resolveAll();

    SemanticType* resolve(const TypeSyntax* syntax,
      Scope& lexicalScope,
      ModuleSymbol& module);

  private:
    SemanticContext& m_context;

    void resolveModule(ModuleSymbol& module);
    void resolveSymbol(Symbol& symbol, ModuleSymbol& module);

    void resolveTable(TableSymbol& symbol, ModuleSymbol& module);
    void resolveStruct(StructSymbol& symbol, ModuleSymbol& module);
    void resolveFunction(FunctionSymbol& symbol, ModuleSymbol& module);
    void resolveGlobal(VariableSymbol& symbol, ModuleSymbol& module);

    SemanticType* resolveNamed(const NamedTypeSyntax& syntax,
      Scope& lexicalScope,
      ModuleSymbol& module);

    Symbol* resolveQualifiedSymbol(const QualifiedName& name,
      Scope& lexicalScope,
      ModuleSymbol& module,
      SourceSpan span);

    Symbol* lookupSimple(std::string_view name,
      Scope& lexicalScope,
      ModuleSymbol& module,
      SourceSpan span);

    static Scope* memberScope(Symbol* symbol);
    static SemanticType* typeFromSymbol(Symbol* symbol);
    SemanticType* builtinType(std::string_view name) const;
  };

} // namespace indigo
