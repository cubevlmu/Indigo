/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/SemanticTestSupport.hpp"
#include <gtest/gtest.h>
using namespace indigo;

static void prep(Pipeline &p, AstModule &m)
{
    ASSERT_TRUE(p.collect(m));
    ASSERT_TRUE(p.imports());
    ASSERT_TRUE(p.types());
    ASSERT_TRUE(p.bind());
}
TEST(SemanticBinder, LocalReference)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    VarDeclData x(id(p.ast, "x"));
    x.initializer = intLiteral(p.ast, "1");
    auto *d = p.ast.make<VarDeclStmt>(std::move(x));
    auto *u = ref(p.ast, "x");
    f->body->statements.push_back(d);
    f->body->statements.push_back(p.ast.make<ExprStmt>(u));
    m->declarations.push_back(f);
    prep(p, *m);
    EXPECT_EQ(p.sem.referencedSymbol(u), p.sem.symbolFor(d));
}
TEST(SemanticBinder, ParameterShadowRejected)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->parameters.emplace_back(id(p.ast, "x"), ty(p.ast, "int"));
    VarDeclData x(id(p.ast, "x"));
    x.initializer = intLiteral(p.ast, "2");
    f->body->statements.push_back(p.ast.make<VarDeclStmt>(std::move(x)));
    m->declarations.push_back(f);
    p.collect(*m);
    p.imports();
    p.types();
    EXPECT_FALSE(p.bind());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kParameterShadowing));
}
TEST(SemanticTypesCheck, WidenIntToInt64)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->parameters.emplace_back(id(p.ast, "a"), ty(p.ast, "int"));
    f->parameters.emplace_back(id(p.ast, "b"), ty(p.ast, "int64"));
    f->returnType = ty(p.ast, "int64");
    auto *e = p.ast.make<BinaryExpr>(BinaryOp::kAdd, ref(p.ast, "a"), ref(p.ast, "b"));
    f->body->statements.push_back(p.ast.make<ReturnStmt>(e));
    m->declarations.push_back(f);
    prep(p, *m);
    ASSERT_TRUE(p.checkTypes());
    EXPECT_EQ(p.sem.expressionType(e)->kind(), SemanticTypeKind::kInt64);
}
TEST(SemanticTypesCheck, SignedUnsignedRejected)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    f->parameters.emplace_back(id(p.ast, "a"), ty(p.ast, "int"));
    f->parameters.emplace_back(id(p.ast, "b"), ty(p.ast, "uint"));
    auto *e = p.ast.make<BinaryExpr>(BinaryOp::kAdd, ref(p.ast, "a"), ref(p.ast, "b"));
    f->body->statements.push_back(p.ast.make<ExprStmt>(e));
    m->declarations.push_back(f);
    prep(p, *m);
    EXPECT_FALSE(p.checkTypes());
    EXPECT_TRUE(hasDiag(p.sem, DiagnosticCode::kInvalidOperand));
}
TEST(SemanticTypesCheck, IntegerDivisionType)
{
    Pipeline p;
    auto *m = module(p.ast);
    auto *f = func(p.ast, "f");
    auto *e = p.ast.make<BinaryExpr>(
        BinaryOp::kDivide, intLiteral(p.ast, "5"), intLiteral(p.ast, "2"));
    f->body->statements.push_back(p.ast.make<ExprStmt>(e));
    m->declarations.push_back(f);
    prep(p, *m);
    ASSERT_TRUE(p.checkTypes());
    EXPECT_EQ(p.sem.expressionType(e)->kind(), SemanticTypeKind::kInt32);
}
