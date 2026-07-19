/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/SemanticTestSupport.hpp"
#include <gtest/gtest.h>
using namespace indigo;

TEST(SemanticCollector, MergeDatabaseSchemaButNotTable)
{
    Pipeline p;
    auto *m1 = module(p.ast, {"app"});
    auto *d1 = p.ast.make<DatabaseDecl>(id(p.ast, "Main"), p.ast.resource());
    auto *s1 = p.ast.make<SchemaDecl>(id(p.ast, "App"), p.ast.resource());
    s1->tables.push_back(table(p.ast, "User"));
    d1->members.push_back(s1);
    m1->declarations.push_back(d1);
    ASSERT_TRUE(p.collect(*m1, "a.ind"));
    auto *m2 = module(p.ast, {"app"});
    auto *d2 = p.ast.make<DatabaseDecl>(id(p.ast, "Main"), p.ast.resource());
    auto *s2 = p.ast.make<SchemaDecl>(id(p.ast, "App"), p.ast.resource());
    s2->tables.push_back(table(p.ast, "Post"));
    d2->members.push_back(s2);
    m2->declarations.push_back(d2);
    EXPECT_TRUE(p.collect(*m2, "b.ind"));
    auto *ms = p.sem.findModule("app");
    ASSERT_NE(ms, nullptr);
    auto *db = dynamic_cast<DatabaseSymbol *>(ms->memberScope->lookupLocal("Main"));
    ASSERT_NE(db, nullptr);
    auto *sc = dynamic_cast<SchemaSymbol *>(db->memberScope->lookupLocal("App"));
    ASSERT_NE(sc, nullptr);
    EXPECT_NE(sc->memberScope->lookupLocal("User"), nullptr);
    EXPECT_NE(sc->memberScope->lookupLocal("Post"), nullptr);
}
TEST(SemanticCollector, DuplicateSymbol)
{
    Pipeline p;
    auto *m = module(p.ast);
    m->declarations.push_back(func(p.ast, "same"));
    m->declarations.push_back(func(p.ast, "same"));
    EXPECT_FALSE(p.collect(*m));
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kDuplicateSymbol));
}
TEST(SemanticTypes, IntUIntCanonical)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->parameters.emplace_back(id(p.ast, "a"), ty(p.ast, "int"));
    f->parameters.emplace_back(id(p.ast, "b"), ty(p.ast, "uint"));
    m->declarations.push_back(f);
    ASSERT_TRUE(p.collect(*m));
    ASSERT_TRUE(p.imports());
    ASSERT_TRUE(p.types());
    auto *fs = dynamic_cast<FunctionSymbol *>(p.sem.symbolFor(f));
    ASSERT_NE(fs, nullptr);
    EXPECT_EQ(fs->parameters[0]->type->kind(), SemanticTypeKind::kInt32);
    EXPECT_EQ(fs->parameters[1]->type->kind(), SemanticTypeKind::kUInt32);
}
TEST(SemanticTypes, UnknownType)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->parameters.emplace_back(id(p.ast, "x"), ty(p.ast, "Missing"));
    m->declarations.push_back(f);
    p.collect(*m);
    p.imports();
    EXPECT_FALSE(p.types());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kUnknownType));
}
