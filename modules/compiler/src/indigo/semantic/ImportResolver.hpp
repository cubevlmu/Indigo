/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>

namespace indigo {

  class ImportResolver final
  {
  public:
    explicit ImportResolver(SemanticContext& context) : m_context(context)
    {
    }

    bool resolveAll();

  private:
    SemanticContext& m_context;

    void resolveModule(ModuleSymbol& module);

    const SourceUnit* resolveImportTarget(const PendingImport& import) const;

    void validateVisibleNameConflicts(ModuleSymbol& module);

    static std::string normalizeImportPath(std::string_view importerPath,
      std::string_view importPath);
  };

} // namespace indigo
