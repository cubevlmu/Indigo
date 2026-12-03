/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbQueryLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "age", "int");
    f.field(*user, "name", "string");

    auto *fn = f.function("Adults");
    fn->parameters.emplace_back(id(f.ast, "minAge"), type(f.ast, "int"));
    fn->returnType = f.ast.make<ArrayTypeSyntax>(type(f.ast, "User"));

    FromClause from(q(f.ast, "User"), id(f.ast, "u"));
    auto *query = f.ast.make<QueryExpr>(std::move(from), f.ast.resource());
    query->where = binary(f.ast,
                          BinaryOp::kGreaterEqual,
                          f.member(ref(f.ast, "u"), "age"),
                          ref(f.ast, "minAge"));
    query->orderBy.push_back({f.member(ref(f.ast, "u"), "age"), OrderDirection::kDescending});
    query->projection = ref(f.ast, "u");
    fn->body->statements.push_back(f.ast.make<ReturnStmt>(query));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";

    if (out.dbPlans.size() != 1)
        FAIL() << "Regression check 4 failed";
    const auto &plan = out.dbPlans[0];
    if (plan.kind != DbPlanKind::kSelect || plan.resultMode != DbResultMode::kMany ||
        plan.sources.size() != 1 || plan.parameterTypes.size() != 1 || !plan.where ||
        plan.orderBy.size() != 1 || plan.projection.kind != DbProjectionKind::kEntity)
        FAIL() << "Regression check 5 failed";

    if (out.functions.size() != 1)
        FAIL() << "Regression check 6 failed";
    const auto *inst = firstInstruction(out.functions[0], Opcode::kDbQuery);
    if (!inst || inst->reference != 0 || inst->operands.size() != 1)
        FAIL() << "Regression check 7 failed";
    if (inst->operands[0] != out.functions[0].parameters[0].reg)
        FAIL() << "Regression check 8 failed";

    std::cout << "Db query lowering passed\n";
}
