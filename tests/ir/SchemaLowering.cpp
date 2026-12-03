/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Arena.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Lowering.hpp"
#include "indigo/semantic/Context.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeResolver.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/TypeChecker.hpp"
#include "indigo/semantic/DatabaseSemanticChecker.hpp"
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
TEST(Ir, SchemaLowering)
{
    AstArena a;
    auto *m = a.make<AstModule>(a.resource());
    m->name = q(a, "demo");
    auto *db = a.make<DatabaseDecl>(id(a, "Main"), a.resource());
    auto *sc = a.make<SchemaDecl>(id(a, "App"), a.resource());
    auto *t = a.make<TableDecl>(id(a, "User"), a.resource());
    auto *f = a.make<FieldDecl>(id(a, "id"), a.resource());
    f->type = a.make<NamedTypeSyntax>(q(a, "int64"));
    f->primary = true;
    f->autoIncrement = true;
    t->fields.push_back(f);
    sc->tables.push_back(t);
    db->members.push_back(sc);
    m->declarations.push_back(db);
    SemanticContext sem;
    DeclarationCollector(sem).collect(*m, "demo.ind");
    ImportResolver(sem).resolveAll();
    TypeResolver(sem).resolveAll();
    SymbolBinder(sem).bindAll();
    TypeChecker(sem).checkAll();
    ControlFlowChecker(sem).checkAll();
    DatabaseSemanticChecker(sem).checkAll();
    if (sem.diagnostics().hasErrors())
        FAIL() << "Regression check 2 failed";
    Module out;
    LoweringContext lc(out, sem);
    SchemaLowerer sl(lc);
    if (!sl.lower())
        FAIL() << "Regression check 3 failed";
    if (out.tables.size() != 1 || out.fields.size() != 1)
        FAIL() << "Regression check 4 failed";
    if (!out.tables[0].primaryKey || !out.fields[0].autoIncrement)
        FAIL() << "Regression check 5 failed";
}
