/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"

using namespace indigo;

TEST(Ir, IrValidatorNegative)
{
    Module m;
    Type unit;
    unit.kind = TypeKind::kUnit;
    auto u = m.addType(unit);
    auto f = createFunction(m, "bad", u);
    FunctionBuilder b(m, f);
    (void)b;
    auto issues = Validator{}.validate(m);
    EXPECT_FALSE(issues.empty());
}
