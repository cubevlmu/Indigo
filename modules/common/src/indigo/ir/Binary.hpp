/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Module.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace indigo
{

    inline constexpr u8 FormatMajor = 1;
    inline constexpr u8 FormatMinor = 2;
    inline constexpr std::size_t HeaderSize = 32;
    inline constexpr std::size_t DirectoryEntrySize = 16;

    enum class SectionKind : u16
    {
        kStrings = 1,
        kTypes = 2,
        kConstants = 3,
        kGlobals = 4,
        kExterns = 5,
        kFunctionDefs = 6,
        kFunctionCode = 7,
        kDatabases = 8,
        kSchemas = 9,
        kTables = 10,
        kFields = 11,
        kDbPlans = 12,
        kDebug = 13,
        kContract = 14,
    };

    enum class SectionFlags : u16
    {
        kNone = 0,
        kCritical = 1u << 0,
    };

    enum class HeaderFlags : u8
    {
        kNone = 0,
        kHasDebug = 1u << 0,
    };

    struct WriteOptions final
    {
        bool includeDebug = false;
    };

    struct BinaryError final
    {
        std::size_t offset = 0;
        std::string message;
    };

    struct ReadResult final
    {
        Module module;
        std::vector<BinaryError> errors;

        bool ok() const noexcept
        {
            return errors.empty();
        }
    };

    std::vector<u8> serialize(const Module &module, const WriteOptions &options = {});
    ReadResult deserialize(std::span<const u8> bytes);
    std::vector<BinaryError> verify(std::span<const u8> bytes);
    u32 crc32(std::span<const u8> bytes) noexcept;

} // namespace indigo
