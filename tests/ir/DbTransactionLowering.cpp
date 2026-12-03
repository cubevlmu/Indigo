/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbTransactionLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "name", "string");

    auto *fn = f.function("Tx");
    fn->parameters.emplace_back(id(f.ast, "id"), type(f.ast, "int64"));

    auto *body = f.ast.make<BlockStmt>(f.ast.resource());
    auto *del = f.ast.make<DeleteStmt>(q(f.ast, "User"), id(f.ast, "u"));
    del->where =
        binary(f.ast, BinaryOp::kEqual, f.member(ref(f.ast, "u"), "id"), ref(f.ast, "id"));
    body->statements.push_back(del);
    body->statements.push_back(f.ast.make<RollbackStmt>());
    fn->body->statements.push_back(f.ast.make<TransactionStmt>(body));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";

    const auto &irfn = out.functions.at(0);
    if (instructionCount(irfn, Opcode::kTxBegin) != 1)
        FAIL() << "Regression check 4 failed";
    if (instructionCount(irfn, Opcode::kTxRollback) != 1)
        FAIL() << "Regression check 5 failed";
    if (instructionCount(irfn, Opcode::kTxCommit) != 0)
        FAIL() << "Regression check 6 failed";
    if (instructionCount(irfn, Opcode::kDbExec) != 1)
        FAIL() << "Regression check 7 failed";

    std::cout << "transaction rollback lowering passed\n";
}
