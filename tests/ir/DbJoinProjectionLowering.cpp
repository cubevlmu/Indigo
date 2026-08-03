/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbJoinProjectionLowering)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "name", "string");
    auto *profile = f.table("Profile");
    f.field(*profile, "id", "int64", true, true);
    f.field(*profile, "userId", "int64");

    auto *fn = f.function("Rows");
    FromClause from(q(f.ast, "User"), id(f.ast, "u"));
    auto *query = f.ast.make<QueryExpr>(std::move(from), f.ast.resource());
    query->joins.emplace_back(q(f.ast, "Profile"), id(f.ast, "p"));
    query->joins.back().kind = JoinKind::kLeft;
    query->joins.back().condition = binary(f.ast,
                                           BinaryOp::kEqual,
                                           f.member(ref(f.ast, "p"), "userId"),
                                           f.member(ref(f.ast, "u"), "id"));
    auto *projection = f.ast.make<AnonymousObjectExpr>(f.ast.resource());
    projection->fields.emplace_back(id(f.ast, "id"), f.member(ref(f.ast, "u"), "id"));
    projection->fields.emplace_back(id(f.ast, "name"), f.member(ref(f.ast, "u"), "name"));
    query->projection = projection;

    VarDeclData rows(id(f.ast, "rows"));
    rows.initializer = query;
    fn->body->statements.push_back(f.ast.make<VarDeclStmt>(std::move(rows)));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out))
        FAIL() << "Regression check 2 failed";
    if (!validate(out))
        FAIL() << "Regression check 3 failed";

    const auto &plan = out.dbPlans.at(0);
    if (plan.sources.size() != 2 || plan.sources[1].join != DbJoinKind::kLeft ||
        !plan.sources[1].on || plan.projection.kind != DbProjectionKind::kRecord ||
        plan.projection.fields.size() != 2)
        FAIL() << "Regression check 4 failed";
    std::cout << "Db join/record projection lowering passed\n";
}
