/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "SsaTestSupport.hpp"

using namespace indigo;


TEST(Ir, SsaIfMerge)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "ssa.ifmerge");

    auto *fn = a.make<FuncDecl>(id(a, "choose"), a.resource());
    fn->parameters.emplace_back(id(a, "c"), type(a, "bool"));
    fn->returnType = type(a, "int");
    fn->body = a.make<BlockStmt>(a.resource());

    VarDeclData x(id(a, "x"));
    x.initializer = integer(a, "0");
    fn->body->statements.push_back(a.make<VarDeclStmt>(std::move(x)));

    auto *branch = a.make<IfStmt>(a.resource());
    auto *yes = a.make<BlockStmt>(a.resource());
    yes->statements.push_back(a.make<ExprStmt>(assign(a, "x", integer(a, "1"))));
    branch->branches.push_back({ref(a, "c"), yes});
    branch->elseBody = a.make<BlockStmt>(a.resource());
    branch->elseBody->statements.push_back(a.make<ExprStmt>(assign(a, "x", integer(a, "2"))));
    fn->body->statements.push_back(branch);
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

    bool foundMergeParameter = false;
    for (const auto &block : out.functions[0].blocks)
        foundMergeParameter |= !block.parameters.empty();
    EXPECT_TRUE(foundMergeParameter);
}
