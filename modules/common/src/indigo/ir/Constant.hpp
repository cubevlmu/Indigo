/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Id.hpp>
#include <string>
#include <variant>

namespace indigo
{

    using ConstantPayload = std::variant<std::monostate, bool, i64, u64, double, std::string, StringId>;

    struct Constant final
    {
        TypeId type;
        ConstantPayload value;
    };

} // namespace indigo
