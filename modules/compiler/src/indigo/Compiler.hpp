/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace indigo
{
    struct Module;
}

namespace indigo
{
    bool compileFile(const std::filesystem::path& path, Module& module,
        std::ostream& diagnostics);
    bool compileFile(const std::filesystem::path& path, Module& module,
        std::ostream& diagnostics, std::vector<std::string>& sourcePaths);
}
