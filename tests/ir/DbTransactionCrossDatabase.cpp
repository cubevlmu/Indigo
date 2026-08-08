/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "DbLoweringTestSupport.hpp"
#include "indigo/Common.hpp"
#include <iostream>

using namespace indigo;


TEST(Ir, DbTransactionCrossDatabase)
{
    AstArena a;
    auto *module = a.make<AstModule>(a.resource());
    module->name = q(a, "crossdb");

    auto makeDb = [&](std::string_view dbName, std::string_view tableName) {
        auto *db = a.make<DatabaseDecl>(id(a, dbName), a.resource());
        auto *schema = a.make<SchemaDecl>(id(a, "App"), a.resource());
        auto *table = a.make<TableDecl>(id(a, tableName), a.resource());
        auto *field = a.make<FieldDecl>(id(a, "id"), a.resource());
        field->type = type(a, "int64");
        field->primary = true;
        field->autoIncrement = true;
        table->fields.push_back(field);
        schema->tables.push_back(table);
        db->members.push_back(schema);
        module->declarations.push_back(db);
    };
    makeDb("Main", "User");
    makeDb("Audit", "AuditLog");

    auto *fn = a.make<FuncDecl>(id(a, "Run"), a.resource());
    fn->body = a.make<BlockStmt>(a.resource());
    auto *txBody = a.make<BlockStmt>(a.resource());
    txBody->statements.push_back(
        a.make<DeleteStmt>(q(a, {"Main", "App", "User"}), id(a, "u")));
    txBody->statements.push_back(
        a.make<DeleteStmt>(q(a, {"Audit", "App", "AuditLog"}), id(a, "l")));
    fn->body->statements.push_back(a.make<TransactionStmt>(txBody));
    module->declarations.push_back(fn);

    SemanticContext sem;
    if (!prepareDatabase(*module, sem))
        FAIL() << "Regression check 1 failed";
    Module out;
    std::vector<LoweringIssue> issues;
    if (lowerDatabase(sem, out, &issues))
        FAIL() << "Regression check 2 failed";
    bool found = false;
    for (const auto &issue : issues)
        found |= issue.message.find("multiple logical databases") != std::string::npos;
    if (!found)
        FAIL() << "Regression check 3 failed";
    std::cout << "cross-database transaction rejection passed\n";
}
