/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/Common.hpp>

#include <filesystem>
#include <vector>

namespace indigo
{
    bool readFileBytes(const std::filesystem::path &path, std::vector<u8> &bytes);
}
