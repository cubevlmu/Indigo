/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/FileIO.hpp"

#include <fstream>
#include <iterator>

namespace indigo
{
    bool readFileBytes(const std::filesystem::path &path, std::vector<u8> &bytes)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input)
            return false;
        bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        return !input.bad();
    }
}
