/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/SemanticTestSupport.hpp"
#include <gtest/gtest.h>
using namespace indigo;

static void beforeFlow(Pipeline &p, AstModule &m)
{
    ASSERT_TRUE(p.collect(m));
    ASSERT_TRUE(p.imports());
    ASSERT_TRUE(p.types());
    ASSERT_TRUE(p.bind());
    ASSERT_TRUE(p.checkTypes());
}
TEST(SemanticFlow, MissingReturn)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->returnType = ty(p.ast, "int");
    auto *s = p.ast.make<IfStmt>(p.ast.resource());
    s->branches.push_back({boolean(p.ast, true), p.ast.make<BlockStmt>(p.ast.resource())});
    s->branches[0].body->statements.push_back(p.ast.make<ReturnStmt>(intLiteral(p.ast, "1")));
    f->body->statements.push_back(s);
    m->declarations.push_back(f);
    beforeFlow(p, *m);
    EXPECT_FALSE(p.flow());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kMissingReturnPath));
}
TEST(SemanticFlow, BreakOutsideLoop)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->body->statements.push_back(p.ast.make<BreakStmt>());
    m->declarations.push_back(f);
    beforeFlow(p, *m);
    EXPECT_FALSE(p.flow());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kBreakOutsideLoop));
}
TEST(SemanticFlow, NestedTransaction)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    auto *ib = p.ast.make<BlockStmt>(p.ast.resource());
    auto *inner = p.ast.make<TransactionStmt>(ib);
    auto *ob = p.ast.make<BlockStmt>(p.ast.resource());
    ob->statements.push_back(inner);
    f->body->statements.push_back(p.ast.make<TransactionStmt>(ob));
    m->declarations.push_back(f);
    beforeFlow(p, *m);
    EXPECT_FALSE(p.flow());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kNestedTransaction));
}
TEST(SemanticDb, ValidAutoPk)
{
    Pipeline p;
    auto *m = module(p.ast, {"db"});
    auto *d = p.ast.make<DatabaseDecl>(id(p.ast, "Main"), p.ast.resource());
    auto *s = p.ast.make<SchemaDecl>(id(p.ast, "App"), p.ast.resource());
    auto *t = table(p.ast, "User");
    auto *f = field(p.ast, *t, "id", "int64");
    f->primary = true;
    f->autoIncrement = true;
    s->tables.push_back(t);
    d->members.push_back(s);
    m->declarations.push_back(d);
    EXPECT_TRUE(p.all(*m));
}
TEST(SemanticDb, AutoStringRejected)
{
    Pipeline p;
    auto *m = module(p.ast, {"db"});
    auto *d = p.ast.make<DatabaseDecl>(id(p.ast, "Main"), p.ast.resource());
    auto *s = p.ast.make<SchemaDecl>(id(p.ast, "App"), p.ast.resource());
    auto *t = table(p.ast, "User");
    auto *f = field(p.ast, *t, "id", "string");
    f->primary = true;
    f->autoIncrement = true;
    s->tables.push_back(t);
    d->members.push_back(s);
    m->declarations.push_back(d);
    EXPECT_FALSE(p.all(*m));
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kInvalidAutoIncrement));
}
