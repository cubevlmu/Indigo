/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "indigo/frontend/Frontend.hpp"
#include <gtest/gtest.h>
using namespace indigo;
TEST(AstBuilderAcceptance, ModuleImportFunction)
{
    AstArena a;
    auto r = parseSource(R"(
module app.main
import "models/user.ind"
func Add(a : int, b : int) : int {
    return a + b
}
)",
                                   a);
    ASSERT_TRUE(r.ok());
    ASSERT_NE(r.module, nullptr);
    EXPECT_EQ(r.module->name.parts.size(), 2u);
    EXPECT_EQ(r.module->imports.size(), 1u);
    ASSERT_EQ(r.module->declarations.size(), 1u);
    EXPECT_EQ(r.module->declarations[0]->kind, AstKind::kFuncDecl);
}
TEST(AstBuilderAcceptance, QueryAst)
{
    AstArena a;
    auto r = parseSource(R"(
func list(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        order u.age desc
        select u
}
)",
                                   a);
    ASSERT_TRUE(r.ok());
    auto *f = dynamic_cast<FuncDecl *>(r.module->declarations[0]);
    ASSERT_NE(f, nullptr);
    auto *ret = dynamic_cast<ReturnStmt *>(f->body->statements[0]);
    ASSERT_NE(ret, nullptr);
    auto *q = dynamic_cast<QueryExpr *>(ret->value);
    ASSERT_NE(q, nullptr);
    EXPECT_EQ(q->from.alias.text, "u");
    EXPECT_NE(q->where, nullptr);
}
TEST(AstBuilderAcceptance, StringEscapeDecode)
{
    AstArena a;
    auto r = parseSource("const S : string = \"a\\n\\u4E2D\"\n", a);
    ASSERT_TRUE(r.ok());
    auto *d = dynamic_cast<GlobalConstDecl *>(r.module->declarations[0]);
    ASSERT_NE(d, nullptr);
    auto *s = dynamic_cast<StringLiteralExpr *>(d->declaration.initializer);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(std::string(s->value), std::string("a\n中"));
}
