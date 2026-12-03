/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Node.hpp>

#include <memory_resource>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace indigo {

    struct Identifier
    {
        std::pmr::string text;
        SourceSpan span{};

        Identifier(std::string_view value, std::pmr::memory_resource* mr) : text(value, mr)
        {
        }
    };

    struct QualifiedName
    {
        std::pmr::vector<Identifier> parts;

        explicit QualifiedName(std::pmr::memory_resource* mr) : parts(mr)
        {
        }
    };

    struct NamedExpr
    {
        Identifier name;
        Expr* value = nullptr;

        NamedExpr(Identifier name, Expr* value) : name(std::move(name)), value(value)
        {
        }
    };

} // namespace indigo
