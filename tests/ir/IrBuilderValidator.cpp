/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Printer.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include <iostream>

using namespace indigo;

TEST(Ir, IrBuilderValidator)
{
    Module m;
    Type unit;
    unit.kind = TypeKind::kUnit;
    auto unitTy = m.addType(unit);
    Type i32;
    i32.kind = TypeKind::kInt32;
    auto i32Ty = m.addType(i32);
    auto fid = createFunction(m, "Add", i32Ty);
    FunctionBuilder b(m, fid);
    auto a = b.addParameter("a", i32Ty);
    auto c = b.addParameter("b", i32Ty);
    auto entry = b.function().entry;
    RegisterId ops[] = {a, c};
    auto sum = b.emit(entry, Opcode::kAdd, i32Ty, ops);
    b.setReturn(entry, sum);
    auto issues = Validator{}.validate(m);
    if (!issues.empty()) {
        for (auto &x : issues)
            std::cerr << x.message << '\n';
        FAIL() << "Regression check 1 failed";
    }
    auto text = TextPrinter{}.print(m);
    if (text.find("Add") == std::string::npos || text.find("ret %2") == std::string::npos)
        FAIL() << "Regression check 2 failed";
}
