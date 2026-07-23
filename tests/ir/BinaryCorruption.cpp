/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"

using namespace indigo;


static void put32(std::vector<indigo::u8> &b, std::size_t off, indigo::u32 v)
{
    for (unsigned i = 0; i < 4; ++i)
        b[off + i] = static_cast<indigo::u8>(v >> (i * 8));
}

TEST(Ir, BinaryCorruption)
{
    Module m;
    Type unit;
    unit.kind = TypeKind::kUnit;
    auto u = m.addType(unit);
    auto fid = createFunction(m, "f", u);
    FunctionBuilder fb(m, fid);
    fb.setReturn(fb.function().entry, std::nullopt);
    auto bytes = serialize(m);

    auto badMagic = bytes;
    badMagic[0] = 'X';
    if (verify(badMagic).empty())
        FAIL() << "Regression check 1 failed";
    auto truncated = std::vector<indigo::u8>(bytes.begin(), bytes.end() - 1);
    if (verify(truncated).empty())
        FAIL() << "Regression check 2 failed";
    auto badCrc = bytes;
    badCrc[HeaderSize] ^= 0x01;
    if (verify(badCrc).empty())
        FAIL() << "Regression check 3 failed";

    // First directory entry is Strings and critical. Turn it into an unknown critical section.
    auto unknown = bytes;
    indigo::u32 dir = 0;
    for (unsigned i = 0; i < 4; ++i)
        dir |= static_cast<indigo::u32>(unknown[16 + i]) << (i * 8);
    unknown[dir] = 0xfe;
    unknown[dir + 1] = 0x7f;
    put32(unknown, 20, crc32(std::span<const indigo::u8>(unknown).subspan(HeaderSize)));
    auto errors = verify(unknown);
    if (errors.empty())
        FAIL() << "Regression check 4 failed";
    bool found = false;
    for (auto &e : errors)
        if (e.message.find("unknown critical section") != std::string::npos)
            found = true;
    if (!found)
        FAIL() << "Regression check 5 failed";
}
