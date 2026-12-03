/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"

using namespace indigo;

TEST(Ir, BinaryDebugStrip)
{
    Module m;
    Type i;
    i.kind = TypeKind::kInt32;
    auto t = m.addType(i);
    Constant c;
    c.type = t;
    c.value = indigo::i64{1};
    auto cid = m.addConstant(c);
    auto f = createFunction(m, "f", t);
    FunctionBuilder b(m, f);
    auto r = b.emit(b.function().entry, Opcode::kConst, t, {}, cid.value);
    b.function().blocks[0].instructions[0].source.begin.offset = 123;
    b.setReturn(b.function().entry, r);
    auto release = deserialize(serialize(m));
    if (!release.ok())
        FAIL() << "Regression check 1 failed";
    if (release.module.functions[0].blocks[0].instructions[0].source.begin.offset != 0)
        FAIL() << "Regression check 2 failed";
    auto debug = deserialize(serialize(m, {.includeDebug = true}));
    if (!debug.ok())
        FAIL() << "Regression check 3 failed";
    if (debug.module.functions[0].blocks[0].instructions[0].source.begin.offset != 123)
        FAIL() << "Regression check 4 failed";
}
