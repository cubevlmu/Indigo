/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


static CallExpr *call(AstArena &a, std::string_view name, Expr *arg)
{
    auto *c = a.make<CallExpr>(ref(a, name), a.resource());
    c->arguments.push_back(arg);
    return c;
}

TEST(Ir, DbGroupAggregateLowering)
{
    DatabaseFixture f;
    auto *order = f.table("Order");
    f.field(*order, "id", "int64", true, true);
    f.field(*order, "userId", "int64");
    f.field(*order, "price", "int64");

    auto *fn = f.function("Stats");
    FromClause from(q(f.ast, "Order"), id(f.ast, "o"));
    auto *query = f.ast.make<QueryExpr>(std::move(from), f.ast.resource());
    query->groupBy.push_back(f.member(ref(f.ast, "o"), "userId"));
    query->having = binary(f.ast,
                           BinaryOp::kGreater,
                           call(f.ast, "count", f.member(ref(f.ast, "o"), "id")),
                           integer(f.ast, "5"));
    auto *projection = f.ast.make<AnonymousObjectExpr>(f.ast.resource());
    projection->fields.emplace_back(id(f.ast, "userId"), f.member(ref(f.ast, "o"), "userId"));
    projection->fields.emplace_back(id(f.ast, "total"),
                                    call(f.ast, "sum", f.member(ref(f.ast, "o"), "price")));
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
    if (plan.groupBy.size() != 1 || !plan.having ||
        plan.projection.kind != DbProjectionKind::kRecord || plan.projection.fields.size() != 2)
        FAIL() << "Regression check 4 failed";
    std::size_t aggregates = 0;
    for (const auto &expr : plan.expressions)
        if (expr.kind == DbExprKind::kAggregate)
            ++aggregates;
    if (aggregates < 2)
        FAIL() << "Regression check 5 failed";
    std::cout << "Db group/aggregate lowering passed\n";
}
