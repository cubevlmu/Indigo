/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"

using namespace indigo;

static indigo::u16 readU16(const std::vector<indigo::u8> &b, std::size_t o)
{
    return static_cast<indigo::u16>(b[o]) | (static_cast<indigo::u16>(b[o + 1]) << 8);
}
static indigo::u32 readU32(const std::vector<indigo::u8> &b, std::size_t o)
{
    indigo::u32 v = 0;
    for (unsigned i = 0; i < 4; ++i)
        v |= static_cast<indigo::u32>(b[o + i]) << (i * 8);
    return v;
}
TEST(Ir, BinaryLayout)
{
    Module m;
    Type u;
    u.kind = TypeKind::kUnit;
    auto ut = m.addType(u);
    auto f = createFunction(m, "f", ut);
    FunctionBuilder fb(m, f);
    fb.setReturn(fb.function().entry, std::nullopt);
    auto b = serialize(m);
    if (b.size() < HeaderSize)
        FAIL() << "Regression check 1 failed";
    if (b[0] != 'I' || b[1] != 'N' || b[2] != 'D' || b[3] != 'I')
        FAIL() << "Regression check 2 failed";
    if (b[4] != 1 || b[5] != 0 || b[6] != 1)
        FAIL() << "Regression check 3 failed";
    if (readU16(b, 8) != 32)
        FAIL() << "Regression check 4 failed";
    auto count = readU16(b, 10);
    if (count != 12)
        FAIL() << "Regression check 5 failed";
    if (readU32(b, 12) != b.size())
        FAIL() << "Regression check 6 failed";
    auto dir = readU32(b, 16);
    if ((dir & 3u) != 0)
        FAIL() << "Regression check 7 failed";
    if (dir + static_cast<indigo::u32>(count) * 16u != b.size())
        FAIL() << "Regression check 8 failed";
    for (indigo::u16 i = 0; i < count; ++i) {
        auto off = dir + i * 16u;
        auto secOff = readU32(b, off + 4);
        auto secSize = readU32(b, off + 8);
        if ((secOff & 3u) != 0)
            FAIL() << "Regression check 9 failed";
        if (static_cast<indigo::u64>(secOff) + secSize > dir)
            FAIL() << "Regression check 10 failed";
    }
}
