/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include "indigo/ir/Sql.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, SqlCorrelatedCapture)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    auto *post = f.table("Post");
    f.field(*post, "id", "int64", true, true);
    f.field(*post, "userId", "int64");

    auto *fn = f.function("UsersWithRecentPosts");
    fn->parameters.emplace_back(id(f.ast, "minPostId"), type(f.ast, "int64"));
    fn->returnType = f.ast.make<ArrayTypeSyntax>(type(f.ast, "User"));

    FromClause of(q(f.ast, "User"), id(f.ast, "u"));
    auto *outer = f.ast.make<QueryExpr>(std::move(of), f.ast.resource());
    FromClause inf(q(f.ast, "Post"), id(f.ast, "p"));
    auto *inner = f.ast.make<QueryExpr>(std::move(inf), f.ast.resource());
    inner->mode = QueryResultMode::kExists;
    auto *correlated = binary(f.ast,
                              BinaryOp::kEqual,
                              f.member(ref(f.ast, "p"), "userId"),
                              f.member(ref(f.ast, "u"), "id"));
    auto *host = binary(f.ast,
                        BinaryOp::kGreaterEqual,
                        f.member(ref(f.ast, "p"), "id"),
                        ref(f.ast, "minPostId"));
    inner->where = binary(f.ast, BinaryOp::kLogicalAnd, correlated, host);
    inner->projection = ref(f.ast, "p");
    outer->where = inner;
    outer->projection = ref(f.ast, "u");
    fn->body->statements.push_back(f.ast.make<ReturnStmt>(outer));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out) || !validate(out))
        FAIL() << "Regression check 2 failed";
    if (out.dbPlans.size() != 2)
        FAIL() << "Regression check 3 failed";
    if (out.dbPlans[0].parameterTypes.size() != 1 || out.dbPlans[1].parameterTypes.size() != 1)
        FAIL() << "Regression check 4 failed";
    const auto *queryInst = firstInstruction(out.functions[0], Opcode::kDbQuery);
    if (!queryInst || queryInst->operands.size() != 1)
        FAIL() << "Regression check 5 failed";

    SqlGenerator gen(out, SqlDialect::kSQLite);
    auto cmd = gen.compile(DbPlanId{0});
    if (!cmd || !gen.issues().empty())
        FAIL() << "Regression check 6 failed";
    if (cmd->bindings.size() != 1 || cmd->bindings[0].parameterIndex != 0)
        FAIL() << "Regression check 7 failed";
    if (cmd->sql.find("q1_t0.\"id\" >= ?") == std::string::npos)
        FAIL() << "Regression check 8 failed";

    std::cout << "Correlated host capture passed\n";
}
