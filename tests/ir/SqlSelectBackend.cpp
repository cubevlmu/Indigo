/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include "indigo/ir/Sql.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, SqlSelectBackend)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "age", "int");

    auto *fn = f.function("Adults");
    fn->parameters.emplace_back(id(f.ast, "minAge"), type(f.ast, "int"));
    fn->returnType = f.ast.make<ArrayTypeSyntax>(type(f.ast, "User"));

    FromClause from(q(f.ast, "User"), id(f.ast, "u"));
    auto *query = f.ast.make<QueryExpr>(std::move(from), f.ast.resource());
    query->where = binary(f.ast,
                          BinaryOp::kGreaterEqual,
                          f.member(ref(f.ast, "u"), "age"),
                          ref(f.ast, "minAge"));
    query->orderBy.push_back({f.member(ref(f.ast, "u"), "age"), OrderDirection::kDescending});
    query->projection = ref(f.ast, "u");
    fn->body->statements.push_back(f.ast.make<ReturnStmt>(query));

    SemanticContext sem;
    if (!prepareDatabase(*f.module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    if (!lowerDatabase(sem, out) || !validate(out))
        FAIL() << "Regression check 2 failed";

    SqlGenerator sqlite(out, SqlDialect::kSQLite);
    auto sq = sqlite.compile(DbPlanId{0});
    if (!sq || !sqlite.issues().empty())
        FAIL() << "Regression check 3 failed";
    if (sq->sql.find("FROM \"User\" AS q0_t0") == std::string::npos)
        FAIL() << "Regression check 4 failed";
    if (sq->sql.find("q0_t0.\"age\" >= ?") == std::string::npos)
        FAIL() << "Regression check 5 failed";
    if (sq->sql.find("ORDER BY q0_t0.\"age\" DESC") == std::string::npos)
        FAIL() << "Regression check 6 failed";
    if (sq->bindings.size() != 1 || sq->bindings[0].parameterIndex != 0)
        FAIL() << "Regression check 7 failed";

    SqlGenerator mysql(out, SqlDialect::kMySQL);
    auto my = mysql.compile(DbPlanId{0});
    if (!my || !mysql.issues().empty())
        FAIL() << "Regression check 8 failed";
    if (my->sql.find("FROM `App`.`User` AS q0_t0") == std::string::npos)
        FAIL() << "Regression check 9 failed";
    if (my->bindings.size() != 1)
        FAIL() << "Regression check 10 failed";

    std::cout << "SQLite/MySQL select SQL backend passed\n";
}
