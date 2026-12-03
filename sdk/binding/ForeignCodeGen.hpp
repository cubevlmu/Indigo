/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#pragma once

#include <indigo/ir/Module.hpp>
#include <string>

namespace indigo {
    
    enum class Language
    { 
        kJava, 
        kGo 
    };

    std::string generateForeign(const Module& module, Language language);
}
