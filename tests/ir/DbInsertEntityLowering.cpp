/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbInsertEntityLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "name", "string");
    f.field(*user, "age", "int");

    auto *fn = f.function("Save");
    fn->parameters.emplace_back(id(f.ast, "user"), type(f.ast, "User"));
    fn->body->statements.push_back(f.ast.make<InsertStmt>(ref(f.ast, "user")));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";

    const auto &plan = out.dbPlans.at(0);
    if (plan.kind != DbPlanKind::kInsert || plan.parameterTypes.size() != 1 ||
        plan.assignments.size() != 2)
        FAIL() << "Regression check 4 failed"; // auto id omitted
    std::size_t parameterFields = 0;
    for (const auto &expr : plan.expressions)
        if (expr.kind == DbExprKind::kParameterField)
            ++parameterFields;
    if (parameterFields != 2)
        FAIL() << "Regression check 5 failed";
    const auto *exec = firstInstruction(out.functions.at(0), Opcode::kDbExec);
    if (!exec || exec->operands.size() != 1 ||
        exec->operands[0] != out.functions[0].parameters[0].reg)
        FAIL() << "Regression check 6 failed";
    std::cout << "Db entity insert lowering passed\n";
}
