/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/ImportResolver.hpp"
#include <filesystem>

namespace indigo
{

    std::string stripOptionalQuotes(std::string_view value)
    {
        if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
            (value.front() == '\'' && value.back() == '\'')))
        {
            return std::string(value.substr(1, value.size() - 2));
        }
        return std::string(value);
    }

    bool ImportResolver::resolveAll()
    {
        for (auto* module : m_context.modules())
        {
            if (module)
            {
                resolveModule(*module);
            }
        }

        for (auto* module : m_context.modules())
        {
            if (module)
            {
                validateVisibleNameConflicts(*module);
            }
        }

        return !m_context.diagnostics().hasErrors();
    }

    void ImportResolver::resolveModule(ModuleSymbol& module)
    {
        for (const auto& pending : module.pendingImports)
        {
            if (!pending.declaration || !pending.sourceModule)
            {
                continue;
            }

            const auto* target = resolveImportTarget(pending);
            if (!target)
            {
                m_context.diagnostics().error(DiagnosticCode::kImportNotFound,
                    pending.declaration->span,
                    "import target not found: '" +
                    std::string(pending.declaration->path) + "'");
                continue;
            }

            if (target->module == &module)
            {
                m_context.diagnostics().error(DiagnosticCode::kSelfImport,
                    pending.declaration->span,
                    "module '" + std::string(module.name()) +
                    "' cannot import itself");
                continue;
            }

            module.memberScope->addImportedModule(target->module);
        }
    }

    const SourceUnit* ImportResolver::resolveImportTarget(const PendingImport& import) const
    {

        const auto* importer = m_context.findSource(import.sourceModule);
        if (!importer)
        {
            return nullptr;
        }

        const std::string targetPath = normalizeImportPath(importer->path, import.declaration->path);

        return m_context.findSource(targetPath);
    }

    void ImportResolver::validateVisibleNameConflicts(ModuleSymbol& module)
    {

        std::unordered_map<std::string, Symbol*> visible;

        for (auto* symbol : module.memberScope->localSymbols())
        {
            if (symbol)
            {
                visible.emplace(std::string(symbol->name()), symbol);
            }
        }

        for (auto* importedModule : module.memberScope->importedModules())
        {
            if (!importedModule || !importedModule->memberScope)
            {
                continue;
            }

            for (auto* symbol : importedModule->memberScope->localSymbols())
            {
                if (!symbol)
                {
                    continue;
                }

                const std::string name(symbol->name());

                if (auto it = visible.find(name); it != visible.end())
                {
                    m_context.diagnostics().error(DiagnosticCode::kImportNameConflict,
                        symbol->span(),
                        "imported name '" + name + "' conflicts in module '" +
                        std::string(module.name()) + "'");
                    continue;
                }

                visible.emplace(name, symbol);
            }
        }
    }

    std::string ImportResolver::normalizeImportPath(std::string_view importerPath,
        std::string_view importPath)
    {

        const std::filesystem::path importer{ std::string(importerPath) };

        const std::filesystem::path requested{ stripOptionalQuotes(importPath) };

        std::filesystem::path combined;

        if (requested.is_absolute())
        {
            combined = requested;
        }
        else
        {
            combined = importer.parent_path() / requested;
        }

        return combined.lexically_normal().generic_string();
    }

} // namespace indigo
