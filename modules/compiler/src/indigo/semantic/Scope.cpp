/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/Scope.hpp"
#include "indigo/semantic/Symbol.hpp"

namespace indigo
{

    Scope::Scope(ScopeKind kind, Scope* parent, Symbol* owner, std::pmr::memory_resource* mr)
        : m_kind(kind), m_parent(parent), m_owner(owner), m_symbols(mr), m_importedModules(mr),
          m_localSymbols(mr), m_mr(mr)
          {
          }

    bool Scope::define(Symbol *symbol)
    {
        if (!symbol)
        {
            return false;
        }

        const std::string_view key = symbol->name();
        if (lookupLocal(key))
        {
            return false;
        }

        std::pmr::string owned(key, m_mr);
        m_symbols.emplace(std::move(owned), symbol);
        m_localSymbols.push_back(symbol);
        symbol->declaringScope = this;
        return true;
    }

    Symbol *Scope::lookupLocal(std::string_view name) const
    {
        if (auto it = m_symbols.find(name); it != m_symbols.end())
        {
            return it->second;
        }
        return nullptr;
    }

    Symbol *Scope::lookupLexical(std::string_view name) const
    {
        for (auto *scope = this; scope != nullptr; scope = scope->m_parent)
        {
            if (auto *symbol = scope->lookupLocal(name))
            {
                return symbol;
            }
        }
        return nullptr;
    }

    void Scope::addImportedModule(ModuleSymbol *module)
    {
        if (!module)
        {
            return;
        }

        for (auto *existing : m_importedModules)
        {
            if (existing == module)
            {
                return;
            }
        }

        m_importedModules.push_back(module);
    }

} // namespace indigo
