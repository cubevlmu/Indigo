/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Arena.hpp>
#include <indigo/semantic/DatabaseModel.hpp>
#include <indigo/semantic/Diagnostic.hpp>
#include <indigo/semantic/Scope.hpp>
#include <indigo/semantic/Symbol.hpp>
#include <indigo/semantic/Types.hpp>

namespace indigo {

    enum class ConversionKind : u8
    {
        kWideningNumeric,
        kNullableWrap,
        kNullToNullable,
        kNullableWidening,
    };

    struct ImplicitConversion
    {
        ConversionKind kind = ConversionKind::kWideningNumeric;
        SemanticType* target = nullptr;
    };

    struct SourceUnit
    {
        std::pmr::string path;
        const AstModule* syntax = nullptr;
        ModuleSymbol* module = nullptr;

        SourceUnit(std::string_view path,
            const AstModule* syntax,
            ModuleSymbol* module,
            std::pmr::memory_resource* mr)
            : path(path, mr), syntax(syntax), module(module)
        {
        }
    };

    class SemanticContext final
    {
    public:
        SemanticContext();

        SemanticArena& arena() noexcept
        {
            return m_arena;
        }
        std::pmr::memory_resource* memory() noexcept
        {
            return m_arena.resource();
        }

        DiagnosticBag& diagnostics() noexcept
        {
            return m_diagnostics;
        }
        TypeRegistry& types() noexcept
        {
            return m_types;
        }

        Scope* compilationScope() noexcept
        {
            return m_compilationScope;
        }
        Scope* builtinScope() noexcept
        {
            return m_builtinScope;
        }

        SymbolId nextSymbolId() noexcept
        {
            return m_nextSymbolId++;
        }

        Scope* makeScope(ScopeKind kind, Scope* parent, Symbol* owner);

        ModuleSymbol* findModule(std::string_view qualifiedName) const;
        ModuleSymbol* getOrCreateModule(const AstModule& module);

        bool registerSource(std::string_view logicalPath,
            const AstModule& syntax,
            ModuleSymbol& module);

        const SourceUnit* findSource(std::string_view logicalPath) const;
        const SourceUnit* findSource(const AstModule* syntax) const;

        void bindDeclaration(const AstNode& node, Symbol& symbol);
        Symbol* symbolFor(const AstNode* node) const;

        void bindTypeSyntax(const TypeSyntax& syntax, SemanticType* type);
        SemanticType* typeFor(const TypeSyntax* syntax) const;

        void bindReference(const AstNode& node, Symbol& symbol);
        Symbol* referencedSymbol(const AstNode* node) const;

        void bindScope(const AstNode& node, Scope& scope);
        Scope* scopeFor(const AstNode* node) const;

        void bindExpressionType(const Expr& expression, SemanticType* type);
        SemanticType* expressionType(const Expr* expression) const;

        void bindImplicitConversion(const Expr& expression, ConversionKind kind, SemanticType* target);
        const ImplicitConversion* implicitConversion(const Expr* expression) const;

        void bindTableDatabaseInfo(TableSymbol& table, TableDatabaseInfo& info);
        TableDatabaseInfo* tableDatabaseInfo(const TableSymbol* table) const;

        const std::pmr::vector<ModuleSymbol*>& modules() const noexcept
        {
            return m_modules;
        }

        const std::pmr::vector<SourceUnit*>& sources() const noexcept
        {
            return m_sources;
        }

    private:
        SemanticArena m_arena;
        DiagnosticBag m_diagnostics;
        TypeRegistry m_types;

        Scope* m_compilationScope = nullptr;
        Scope* m_builtinScope = nullptr;
        SymbolId m_nextSymbolId = 1;

        std::pmr::vector<ModuleSymbol*> m_modules;
        std::pmr::vector<SourceUnit*> m_sources;

        std::pmr::unordered_map<const AstNode*, Symbol*> m_declarationSymbols;
        std::pmr::unordered_map<const TypeSyntax*, SemanticType*> m_syntaxTypes;
        std::pmr::unordered_map<const AstNode*, Symbol*> m_referenceSymbols;
        std::pmr::unordered_map<const AstNode*, Scope*> m_nodeScopes;
        std::pmr::unordered_map<const Expr*, SemanticType*> m_expressionTypes;
        std::pmr::unordered_map<const Expr*, ImplicitConversion> m_implicitConversions;
        std::pmr::unordered_map<const TableSymbol*, TableDatabaseInfo*> m_tableDatabaseInfos;
    };

} // namespace indigo
