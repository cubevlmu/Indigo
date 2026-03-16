/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/Common.hpp>

namespace indigo
{
    
    struct SourcePosition
    {
        u32 offset = 0;
        u32 line = 1;
        u32 column = 1;
    };

    struct SourceSpan
    {
        SourcePosition begin{};
        SourcePosition end{};
    };

} // namespace indigo
