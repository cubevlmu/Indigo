/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbQueryConversion)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "age", "int64");

    auto *fn = f.function("Adults");
    fn->parameters.emplace_back(id(f.ast, "minAge"), type(f.ast, "int"));
    FromClause from(q(f.ast, "User"), id(f.ast, "u"));
    auto *query = f.ast.make<QueryExpr>(std::move(from), f.ast.resource());
    query->where = binary(f.ast,
                          BinaryOp::kGreaterEqual,
                          f.member(ref(f.ast, "u"), "age"),
                          ref(f.ast, "minAge"));
    query->projection = ref(f.ast, "u");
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
    bool sawConvert = false;
    for (const auto &expr : plan.expressions)
        sawConvert |= expr.kind == DbExprKind::kConvert &&
                      expr.conversion == DbConversionOp::kSignExtend;
    if (!sawConvert || plan.parameterTypes.size() != 1)
        FAIL() << "Regression check 4 failed";
    if (out.types[plan.parameterTypes[0].value].kind != TypeKind::kInt32)
        FAIL() << "Regression check 5 failed";
    std::cout << "Db query conversion lowering passed\n";
}
