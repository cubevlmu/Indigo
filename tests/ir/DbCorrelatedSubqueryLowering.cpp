/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbCorrelatedSubqueryLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    auto *post = f.table("Post");
    f.field(*post, "id", "int64", true, true);
    f.field(*post, "userId", "int64");

    auto *fn = f.function("UsersWithPosts");
    fn->returnType = f.ast.make<ArrayTypeSyntax>(type(f.ast, "User"));

    FromClause outerFrom(q(f.ast, "User"), id(f.ast, "u"));
    auto *outer = f.ast.make<QueryExpr>(std::move(outerFrom), f.ast.resource());

    FromClause innerFrom(q(f.ast, "Post"), id(f.ast, "p"));
    auto *inner = f.ast.make<QueryExpr>(std::move(innerFrom), f.ast.resource());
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
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";
    if (out.dbPlans.size() != 2)
        FAIL() << "Regression check 4 failed";

    const auto &root = out.dbPlans[0];
    const auto &child = out.dbPlans[1];
    if (!root.where || root.expressions[root.where->value].kind != DbExprKind::kSubquery)
        FAIL() << "Regression check 5 failed";
    if (child.resultMode != DbResultMode::kExists || !child.where)
        FAIL() << "Regression check 6 failed";

    bool foundOuter = false;
    for (const auto &e : child.expressions) {
        if (e.kind == DbExprKind::kOuterColumn) {
            foundOuter = true;
            if (e.correlationDepth != 1)
                FAIL() << "Regression check 7 failed";
        }
    }
    if (!foundOuter)
        FAIL() << "Regression check 8 failed";

    std::cout << "Correlated subquery lowering passed\n";
}
