/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Validator.hpp"
#include "indigo/ir/Lowering.hpp"
#include "indigo/semantic/Context.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeResolver.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/TypeChecker.hpp"
using namespace indigo;
static Identifier id(AstArena &a, const char *s)
{
    return Identifier(s, a.resource());
}
static QualifiedName q(AstArena &a, const char *s)
{
    QualifiedName n(a.resource());
    n.parts.emplace_back(s, a.resource());
    return n;
}
TEST(Ir, FunctionDeclarationLowering)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "demo");
    auto *fn = a.make<FuncDecl>(id(a, "identity"), a.resource());
    fn->parameters.emplace_back(id(a, "x"), a.make<NamedTypeSyntax>(q(a, "int")));
    fn->returnType = a.make<NamedTypeSyntax>(q(a, "int"));
    fn->body = a.make<BlockStmt>(a.resource());
    auto *ref = a.make<IdentifierExpr>(id(a, "x"));
    fn->body->statements.push_back(a.make<ReturnStmt>(ref));
    m->declarations.push_back(fn);
    SemanticContext sem;
    DeclarationCollector(sem).collect(*m, "demo.ind");
    ImportResolver(sem).resolveAll();
    TypeResolver(sem).resolveAll();
    SymbolBinder(sem).bindAll();
    TypeChecker(sem).checkAll();
    ControlFlowChecker(sem).checkAll();
    if (sem.diagnostics().hasErrors())
        FAIL() << "Regression check 1 failed";
    Module out;
    LoweringContext lc(out, sem);
    FunctionLowerer fl(lc);
    if (!fl.declareFunctions())
        FAIL() << "Regression check 2 failed";
    if (!fl.lowerFunctions())
        FAIL() << "Regression check 3 failed";
    if (out.functions.size() != 1)
        FAIL() << "Regression check 4 failed";
    auto issues = Validator{}.validate(out);
    EXPECT_TRUE(issues.empty());
}
