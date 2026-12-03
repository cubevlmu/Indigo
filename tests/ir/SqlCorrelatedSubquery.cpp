/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include "indigo/ir/Sql.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, SqlCorrelatedSubquery)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    auto *post = f.table("Post");
    f.field(*post, "id", "int64", true, true);
    f.field(*post, "userId", "int64");

    auto *fn = f.function("UsersWithPosts");
    fn->returnType = f.ast.make<ArrayTypeSyntax>(type(f.ast, "User"));
    FromClause of(q(f.ast, "User"), id(f.ast, "u"));
    auto *outer = f.ast.make<QueryExpr>(std::move(of), f.ast.resource());
    FromClause inf(q(f.ast, "Post"), id(f.ast, "p"));
    auto *inner = f.ast.make<QueryExpr>(std::move(inf), f.ast.resource());
    inner->mode = QueryResultMode::kExists;
    inner->where = binary(f.ast,
                          BinaryOp::kEqual,
                          f.member(ref(f.ast, "p"), "userId"),
                          f.member(ref(f.ast, "u"), "id"));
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

    SqlGenerator gen(out, SqlDialect::kSQLite);
    auto cmd = gen.compile(DbPlanId{0});
    if (!cmd || !gen.issues().empty())
        FAIL() << "Regression check 3 failed";
    if (cmd->sql.find("EXISTS(SELECT") == std::string::npos)
        FAIL() << "Regression check 4 failed";
    if (cmd->sql.find("q1_t0.\"userId\" = q0_t0.\"id\"") == std::string::npos)
        FAIL() << "Regression check 5 failed";

    std::cout << "Correlated SQL generation passed\n";
}
