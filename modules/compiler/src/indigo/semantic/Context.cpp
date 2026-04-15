/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/Context.hpp"

#include <filesystem>
#include <string>

namespace indigo
{

    std::string moduleName(const AstModule &module)
    {
        std::string out;

        for (std::size_t i = 0; i < module.name.parts.size(); ++i)
        {
            if (i != 0)
            {
                out.push_back('.');
            }
            out.append(module.name.parts[i].text);
        }

        if (out.empty())
        {
            out = "<anonymous>";
        }

        return out;
    }

    std::string normalizeLogicalPath(std::string_view path)
    {
        std::filesystem::path value{std::string(path)};
        return value.lexically_normal().generic_string();
    }

    SemanticContext::SemanticContext()
        : m_diagnostics(m_arena.resource()), m_types(m_arena.resource()), m_modules(m_arena.resource()),
          m_sources(m_arena.resource()), m_declarationSymbols(m_arena.resource()),
          m_syntaxTypes(m_arena.resource()), m_referenceSymbols(m_arena.resource()),
          m_nodeScopes(m_arena.resource()), m_expressionTypes(m_arena.resource()),
          m_implicitConversions(m_arena.resource()), m_tableDatabaseInfos(m_arena.resource())
          {

              m_compilationScope = makeScope(ScopeKind::kCompilation, nullptr, nullptr);

              m_builtinScope = makeScope(ScopeKind::kBuiltin, nullptr, nullptr);

              // Builtins participate in ordinary name binding at the lowest lookup
              // priority. Signatures/overload-free semantics are assigned by TypeChecker.
              constexpr std::string_view builtins[] = {
            "count", "sum", "avg", "min", "max", "bool", "char",
            "int", "int32", "int64", "uint", "uint32", "uint64", "float32",
            "float64", "decimal", "string", "bytes", "date", "time", "datetime"};

              for (auto name : builtins)
              {
            auto *symbol = m_arena.make<BuiltinSymbol>(
                nextSymbolId(), SymbolKind::kBuiltin, name, SourceSpan{}, m_arena.resource());
            (void)m_builtinScope->define(symbol);
        }
          }

    Scope *SemanticContext::makeScope(ScopeKind kind, Scope *parent, Symbol *owner)
    {

        return m_arena.make<Scope>(kind, parent, owner, m_arena.resource());
    }

    ModuleSymbol *SemanticContext::findModule(std::string_view qualifiedName) const
    {

        for (auto *module : m_modules)
        {
            if (module->name() == qualifiedName)
            {
                return module;
            }
        }
        return nullptr;
    }

    ModuleSymbol *SemanticContext::getOrCreateModule(const AstModule &module)
    {

        const std::string name = moduleName(module);

        if (auto *existing = findModule(name))
        {
            existing->declarations.push_back(&module);
            bindDeclaration(module, *existing);
            return existing;
        }

        auto *symbol =
            m_arena.make<ModuleSymbol>(nextSymbolId(), name, module.span, m_arena.resource());

        symbol->declaration = &module;
        symbol->declarations.push_back(&module);

        for (const auto &part : module.name.parts)
        {
            symbol->parts.emplace_back(part.text);
        }

        symbol->memberScope = makeScope(ScopeKind::kModule, m_compilationScope, symbol);

        m_modules.push_back(symbol);
        bindDeclaration(module, *symbol);
        return symbol;
    }

    bool SemanticContext::registerSource(std::string_view logicalPath,
                                         const AstModule &syntax,
                                         ModuleSymbol &module)
    {

        const std::string normalized = normalizeLogicalPath(logicalPath);

        for (auto *source : m_sources)
        {
            if (std::string_view(source->path) == std::string_view(normalized))
            {
                if (source->syntax == &syntax)
                {
                    return true;
                }

                m_diagnostics.error(DiagnosticCode::kSourcePathConflict,
                                    syntax.span,
                                    "multiple source units use logical path '" + normalized + "'");
                return false;
            }
        }

        auto *source = m_arena.make<SourceUnit>(normalized, &syntax, &module, m_arena.resource());

        m_sources.push_back(source);
        return true;
    }

    const SourceUnit *SemanticContext::findSource(std::string_view logicalPath) const
    {

        const std::string normalized = normalizeLogicalPath(logicalPath);

        for (auto *source : m_sources)
        {
            if (std::string_view(source->path) == std::string_view(normalized))
            {
                return source;
            }
        }
        return nullptr;
    }

    const SourceUnit *SemanticContext::findSource(const AstModule *syntax) const
    {

        for (auto *source : m_sources)
        {
            if (source->syntax == syntax)
            {
                return source;
            }
        }
        return nullptr;
    }

    void SemanticContext::bindDeclaration(const AstNode &node, Symbol &symbol)
    {

        m_declarationSymbols[&node] = &symbol;
    }

    Symbol *SemanticContext::symbolFor(const AstNode *node) const
    {

        if (!node)
        {
            return nullptr;
        }

        if (auto it = m_declarationSymbols.find(node); it != m_declarationSymbols.end())
        {
            return it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindTypeSyntax(const TypeSyntax &syntax, SemanticType *type)
    {

        m_syntaxTypes[&syntax] = type;
    }

    SemanticType *SemanticContext::typeFor(const TypeSyntax *syntax) const
    {

        if (!syntax)
        {
            return nullptr;
        }

        if (auto it = m_syntaxTypes.find(syntax); it != m_syntaxTypes.end())
        {
            return it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindReference(const AstNode &node, Symbol &symbol)
    {

        m_referenceSymbols[&node] = &symbol;
    }

    Symbol *SemanticContext::referencedSymbol(const AstNode *node) const
    {

        if (!node)
        {
            return nullptr;
        }

        if (auto it = m_referenceSymbols.find(node); it != m_referenceSymbols.end())
        {
            return it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindScope(const AstNode &node, Scope &scope)
    {

        m_nodeScopes[&node] = &scope;
    }

    Scope *SemanticContext::scopeFor(const AstNode *node) const
    {

        if (!node)
        {
            return nullptr;
        }

        if (auto it = m_nodeScopes.find(node); it != m_nodeScopes.end())
        {
            return it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindExpressionType(const Expr &expression, SemanticType *type)
    {

        m_expressionTypes[&expression] = type;
    }

    SemanticType *SemanticContext::expressionType(const Expr *expression) const
    {

        if (!expression)
        {
            return nullptr;
        }

        if (auto it = m_expressionTypes.find(expression); it != m_expressionTypes.end())
        {
            return it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindImplicitConversion(const Expr &expression,
                                                 ConversionKind kind,
                                                 SemanticType *target)
    {

        m_implicitConversions[&expression] = ImplicitConversion{kind, target};
    }

    const ImplicitConversion *SemanticContext::implicitConversion(const Expr *expression) const
    {

        if (!expression)
        {
            return nullptr;
        }

        if (auto it = m_implicitConversions.find(expression); it != m_implicitConversions.end())
        {
            return &it->second;
        }

        return nullptr;
    }

    void SemanticContext::bindTableDatabaseInfo(TableSymbol &table, TableDatabaseInfo &info)
    {

        m_tableDatabaseInfos[&table] = &info;
    }

    TableDatabaseInfo *SemanticContext::tableDatabaseInfo(const TableSymbol *table) const
    {

        if (!table)
        {
            return nullptr;
        }

        if (auto it = m_tableDatabaseInfos.find(table); it != m_tableDatabaseInfos.end())
        {
            return it->second;
        }

        return nullptr;
    }

} // namespace indigo
