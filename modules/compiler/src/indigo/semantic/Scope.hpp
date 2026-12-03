/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/Common.hpp>

#include <memory_resource>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace indigo {

    class Symbol;
    class ModuleSymbol;

    enum class ScopeKind : u8
    {
        kCompilation,
        kBuiltin,
        kModule,
        kDatabase,
        kSchema,
        kType,
        kFunction,
        kBlock,
        kQuery,
        kExternNamespace,
    };

    struct StringHash
    {
        using is_transparent = void;

        std::size_t operator()(std::string_view value) const noexcept
        {
            return std::hash<std::string_view>{}(value);
        }

        std::size_t operator()(const std::pmr::string& value) const noexcept
        {
            return (*this)(std::string_view(value));
        }
    };

    struct StringEqual
    {
        using is_transparent = void;

        bool operator()(std::string_view a, std::string_view b) const noexcept
        {
            return a == b;
        }

        bool operator()(const std::pmr::string& a, std::string_view b) const noexcept
        {
            return std::string_view(a) == b;
        }

        bool operator()(std::string_view a, const std::pmr::string& b) const noexcept
        {
            return a == std::string_view(b);
        }

        bool operator()(const std::pmr::string& a, const std::pmr::string& b) const noexcept
        {
            return a == b;
        }
    };

    class Scope final
    {
    public:
        Scope(ScopeKind kind, Scope* parent, Symbol* owner, std::pmr::memory_resource* mr);

        ScopeKind kind() const noexcept
        {
            return m_kind;
        }
        Scope* parent() const noexcept
        {
            return m_parent;
        }
        Symbol* owner() const noexcept
        {
            return m_owner;
        }

        bool define(Symbol* symbol);
        Symbol* lookupLocal(std::string_view name) const;
        Symbol* lookupLexical(std::string_view name) const;

        void addImportedModule(ModuleSymbol* module);

        const std::pmr::vector<ModuleSymbol*>& importedModules() const noexcept
        {
            return m_importedModules;
        }

        const std::pmr::vector<Symbol*>& localSymbols() const noexcept
        {
            return m_localSymbols;
        }

    private:
        ScopeKind m_kind;
        Scope* m_parent;
        Symbol* m_owner;

        std::pmr::unordered_map<std::pmr::string, Symbol*, StringHash, StringEqual> m_symbols;

        std::pmr::vector<ModuleSymbol*> m_importedModules;
        std::pmr::vector<Symbol*> m_localSymbols;
        std::pmr::memory_resource* m_mr;
    };

} // namespace indigo
