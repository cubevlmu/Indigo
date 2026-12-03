/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "SsaTestSupport.hpp"

using namespace indigo;


TEST(Ir, SsaArithmetic)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "ssa.arithmetic");

    auto *fn = a.make<FuncDecl>(id(a, "calc"), a.resource());
    fn->parameters.emplace_back(id(a, "a"), type(a, "int"));
    fn->parameters.emplace_back(id(a, "b"), type(a, "int"));
    fn->returnType = type(a, "int");
    fn->body = a.make<BlockStmt>(a.resource());

    VarDeclData x(id(a, "x"));
    x.initializer = binary(a, BinaryOp::kAdd, ref(a, "a"), ref(a, "b"));
    fn->body->statements.push_back(a.make<VarDeclStmt>(std::move(x)));
    fn->body->statements.push_back(
        a.make<ExprStmt>(assign(a, "x", integer(a, "1"), AssignmentOp::kAddAssign)));
    fn->body->statements.push_back(a.make<ReturnStmt>(ref(a, "x")));
    m->declarations.push_back(fn);

    SemanticContext sem;
    if (!prepare(*m, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lower(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";
    if (out.functions.size() != 1)
        FAIL() << "Regression check 4 failed";

    std::size_t adds = 0;
    for (const auto &block : out.functions[0].blocks)
        for (const auto &inst : block.instructions)
            adds += inst.opcode == Opcode::kAdd;
    EXPECT_TRUE(adds >= 2);
}
