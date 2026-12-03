/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "SsaTestSupport.hpp"

using namespace indigo;


TEST(Ir, SsaShortCircuit)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "ssa.bool");

    auto *fn = a.make<FuncDecl>(id(a, "both"), a.resource());
    fn->parameters.emplace_back(id(a, "a"), type(a, "bool"));
    fn->parameters.emplace_back(id(a, "b"), type(a, "bool"));
    fn->returnType = type(a, "bool");
    fn->body = a.make<BlockStmt>(a.resource());
    fn->body->statements.push_back(
        a.make<ReturnStmt>(binary(a, BinaryOp::kLogicalAnd, ref(a, "a"), ref(a, "b"))));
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
    bool hasCond = false;
    bool hasValueMerge = false;
    for (const auto &block : f.blocks) {
        hasCond |= std::holds_alternative<CondBranchTerminator>(block.terminator);
        hasValueMerge |= !block.parameters.empty();
    }
    EXPECT_TRUE(hasCond && hasValueMerge);
}
