/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Arena.hpp>
#include <indigo/ast/Decl.hpp>

namespace indigo {

    struct FrontendDiagnostic
    {
        std::string message;
        SourceSpan span{};
    };

    struct ParseResult
    {
        AstModule* module = nullptr;
        std::vector<FrontendDiagnostic> diagnostics;

        bool ok() const noexcept
        {
            return module != nullptr && diagnostics.empty();
        }
    };

    ParseResult parseSource(std::string_view source, AstArena& arena);

} // namespace indigo
