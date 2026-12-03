/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "SsaTestSupport.hpp"

using namespace indigo;


TEST(Ir, SsaWhile)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "ssa.loop");

    auto *fn = a.make<FuncDecl>(id(a, "count"), a.resource());
    fn->parameters.emplace_back(id(a, "n"), type(a, "int"));
    fn->returnType = type(a, "int");
    fn->body = a.make<BlockStmt>(a.resource());

    VarDeclData x(id(a, "x"));
    x.initializer = integer(a, "0");
    fn->body->statements.push_back(a.make<VarDeclStmt>(std::move(x)));

    auto *body = a.make<BlockStmt>(a.resource());
    body->statements.push_back(a.make<ExprStmt>(a.make<UnaryExpr>(
        UnaryOp::kIncrement, UnaryPosition::kPostfix, ref(a, "x"))));
    fn->body->statements.push_back(
        a.make<WhileStmt>(binary(a, BinaryOp::kLess, ref(a, "x"), ref(a, "n")), body));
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

    const auto &f = out.functions[0];
    if (f.blocks.size() < 4)
        FAIL() << "Regression check 4 failed";
    std::size_t parameterized = 0;
    for (const auto &block : f.blocks)
        parameterized += !block.parameters.empty();
    EXPECT_TRUE(parameterized >= 2);
}
