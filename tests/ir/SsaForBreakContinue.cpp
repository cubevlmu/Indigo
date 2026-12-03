/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "SsaTestSupport.hpp"

using namespace indigo;


TEST(Ir, SsaForBreakContinue)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "ssa.forloop");

    auto *fn = a.make<FuncDecl>(id(a, "sum"), a.resource());
    fn->parameters.emplace_back(id(a, "n"), type(a, "int"));
    fn->returnType = type(a, "int");
    fn->body = a.make<BlockStmt>(a.resource());

    VarDeclData total(id(a, "total"));
    total.initializer = integer(a, "0");
    fn->body->statements.push_back(a.make<VarDeclStmt>(std::move(total)));

    auto *loop = a.make<ForStmt>();
    VarDeclData i(id(a, "i"));
    i.initializer = integer(a, "0");
    loop->initializer = a.make<VarDeclStmt>(std::move(i));
    loop->condition = binary(a, BinaryOp::kLess, ref(a, "i"), ref(a, "n"));
    loop->iteration =
        a.make<UnaryExpr>(UnaryOp::kIncrement, UnaryPosition::kPostfix, ref(a, "i"));
    loop->body = a.make<BlockStmt>(a.resource());

    auto *continueIf = a.make<IfStmt>(a.resource());
    auto *continueBody = a.make<BlockStmt>(a.resource());
    continueBody->statements.push_back(a.make<ContinueStmt>());
    continueIf->branches.push_back(
        {binary(a, BinaryOp::kEqual, ref(a, "i"), integer(a, "2")), continueBody});
    loop->body->statements.push_back(continueIf);
    loop->body->statements.push_back(
        a.make<ExprStmt>(assign(a, "total", ref(a, "i"), AssignmentOp::kAddAssign)));

    auto *breakIf = a.make<IfStmt>(a.resource());
    auto *breakBody = a.make<BlockStmt>(a.resource());
    breakBody->statements.push_back(a.make<BreakStmt>());
    breakIf->branches.push_back(
        {binary(a, BinaryOp::kGreater, ref(a, "total"), integer(a, "100")), breakBody});
    loop->body->statements.push_back(breakIf);

    fn->body->statements.push_back(loop);
    fn->body->statements.push_back(a.make<ReturnStmt>(ref(a, "total")));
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
    if (f.blocks.size() < 8)
        FAIL() << "Regression check 4 failed";
}
