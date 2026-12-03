/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include "indigo/ir/Sql.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, SqlInsertBinding)
{
    DatabaseFixture f;
    auto *user = f.table("User");
    f.field(*user, "id", "int64", true, true);
    f.field(*user, "name", "string");
    f.field(*user, "age", "int");

    auto *fn = f.function("Save");
    fn->parameters.emplace_back(id(f.ast, "user"), type(f.ast, "User"));
    fn->body->statements.push_back(f.ast.make<InsertStmt>(ref(f.ast, "user")));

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
    if (cmd->sql.find("INSERT INTO \"User\" (\"name\", \"age\") VALUES (?, ?)") ==
        std::string::npos)
        FAIL() << "Regression check 4 failed";
    if (cmd->bindings.size() != 2)
        FAIL() << "Regression check 5 failed";
    if (cmd->bindings[0].parameterIndex != 0 || !cmd->bindings[0].field)
        FAIL() << "Regression check 6 failed";
    if (cmd->bindings[1].parameterIndex != 0 || !cmd->bindings[1].field)
        FAIL() << "Regression check 7 failed";
    const auto n0 = out.string(out.fields[cmd->bindings[0].field->value].name);
    const auto n1 = out.string(out.fields[cmd->bindings[1].field->value].name);
    if (n0 != "name" || n1 != "age")
        FAIL() << "Regression check 8 failed";

    std::cout << "Insert parameter-field binding passed\n";
}
