/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include <iostream>

using namespace indigo;

TEST(Ir, IrBlockArguments)
{
    Module m;
    Type bty;
    bty.kind = TypeKind::kBool;
    auto bt = m.addType(bty);
    Type i;
    i.kind = TypeKind::kInt32;
    auto it = m.addType(i);
    auto f = createFunction(m, "choose", it);
    FunctionBuilder x(m, f);
    auto cond = x.addParameter("c", bt);
    auto entry = x.function().entry;
    auto yes = x.makeBlock(), no = x.makeBlock(), merge = x.makeBlock();
    auto phi = x.addBlockParameter(merge, it);
    Constant ca{it, indigo::i64(1)}, cb{it, indigo::i64(2)};
    auto aid = m.addConstant(ca), bid = m.addConstant(cb);
    auto y = x.emit(yes, Opcode::kConst, it, {}, aid.value);
    auto n = x.emit(no, Opcode::kConst, it, {}, bid.value);
    x.setCondBranch(entry, cond, yes, {}, no, {});
    RegisterId ya[] = {y};
    RegisterId na[] = {n};
    x.setBranch(yes, merge, ya);
    x.setBranch(no, merge, na);
    x.setReturn(merge, phi);
    auto issues = Validator{}.validate(m);
    if (!issues.empty()) {
        for (auto &z : issues)
            std::cerr << z.message << '\n';
        FAIL() << "Regression check 1 failed";
    }
}
