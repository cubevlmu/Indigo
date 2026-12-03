/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbCrudLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "name", "string");
    f.field(*user, "age", "int");

    auto *fn = f.function("Mutate");
    fn->parameters.emplace_back(id(f.ast, "id"), type(f.ast, "int64"));
    fn->parameters.emplace_back(id(f.ast, "name"), type(f.ast, "string"));

    auto *object = f.ast.make<NewObjectExpr>(q(f.ast, "User"), f.ast.resource());
    object->fields.emplace_back(id(f.ast, "name"), ref(f.ast, "name"));
    object->fields.emplace_back(id(f.ast, "age"), integer(f.ast, "18"));
    fn->body->statements.push_back(f.ast.make<InsertStmt>(object));

    auto *update = f.ast.make<UpdateStmt>(q(f.ast, "User"), id(f.ast, "u"), f.ast.resource());
    update->where =
        binary(f.ast, BinaryOp::kEqual, f.member(ref(f.ast, "u"), "id"), ref(f.ast, "id"));
    update->assignments.push_back(
        {f.member(ref(f.ast, "u"), "name"), AssignmentOp::kAssign, ref(f.ast, "name")});
    fn->body->statements.push_back(update);

    auto *del = f.ast.make<DeleteStmt>(q(f.ast, "User"), id(f.ast, "u"));
    del->where =
        binary(f.ast, BinaryOp::kEqual, f.member(ref(f.ast, "u"), "id"), ref(f.ast, "id"));
    fn->body->statements.push_back(del);

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";

    if (out.dbPlans.size() != 3)
        FAIL() << "Regression check 4 failed";
    if (out.dbPlans[0].kind != DbPlanKind::kInsert || out.dbPlans[0].assignments.size() != 2)
        FAIL() << "Regression check 5 failed";
    if (out.dbPlans[1].kind != DbPlanKind::kUpdate || out.dbPlans[1].assignments.size() != 1 ||
        !out.dbPlans[1].where)
        FAIL() << "Regression check 6 failed";
    if (out.dbPlans[2].kind != DbPlanKind::kDelete || !out.dbPlans[2].where)
        FAIL() << "Regression check 7 failed";
    if (instructionCount(out.functions[0], Opcode::kDbExec) != 3)
        FAIL() << "Regression check 8 failed";

    std::cout << "Db CRUD lowering passed\n";
}
