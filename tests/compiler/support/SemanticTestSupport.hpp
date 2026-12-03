/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#pragma once
#include <indigo/ast/Arena.hpp>
#include <indigo/ast/Common.hpp>
#include <indigo/ast/Decl.hpp>
#include <indigo/ast/Expr.hpp>
#include <indigo/ast/Node.hpp>
#include <indigo/ast/Type.hpp>
#include <indigo/semantic/Context.hpp>
#include <indigo/semantic/DeclarationCollector.hpp>
#include <indigo/semantic/Diagnostic.hpp>
#include <indigo/semantic/ImportResolver.hpp>
#include <indigo/semantic/SymbolBinder.hpp>
#include <indigo/semantic/TypeResolver.hpp>
#include <indigo/semantic/ControlFlowChecker.hpp>
#include <indigo/semantic/TypeChecker.hpp>
#include <indigo/semantic/DatabaseSemanticChecker.hpp>
#include <initializer_list>
#include <string_view>
namespace indigo {
inline Identifier id(AstArena &a, std::string_view v)
{
    return {v, a.resource()};
}
inline QualifiedName qn(AstArena &a, std::initializer_list<std::string_view> ps)
{
    QualifiedName q(a.resource());
    for (auto p : ps)
        q.parts.emplace_back(p, a.resource());
    return q;
}
inline NamedTypeSyntax *ty(AstArena &a, std::string_view n)
{
    return a.make<NamedTypeSyntax>(qn(a, {n}));
}
inline IdentifierExpr *ref(AstArena &a, std::string_view n)
{
    return a.make<IdentifierExpr>(id(a, n));
}
inline LiteralExpr *intLiteral(AstArena &a, std::string_view r)
{
    return a.make<LiteralExpr>(LiteralKind::kInteger, r, a.resource());
}
inline LiteralExpr *boolean(AstArena &a, bool v)
{
    return a.make<LiteralExpr>(LiteralKind::kBool, v ? "true" : "false", a.resource());
}
inline LiteralExpr *nullv(AstArena &a)
{
    return a.make<LiteralExpr>(LiteralKind::kNull, "null", a.resource());
}
inline MemberExpr *member(AstArena &a, Expr *o, std::string_view n)
{
    return a.make<MemberExpr>(o, id(a, n));
}
inline AstModule *module(AstArena &a, std::initializer_list<std::string_view> n = {"test"})
{
    auto *m = a.make<AstModule>(a.resource());
    m->name = qn(a, n);
    return m;
}
inline FuncDecl *func(AstArena &a, std::string_view n)
{
    auto *f = a.make<FuncDecl>(id(a, n), a.resource());
    f->body = a.make<BlockStmt>(a.resource());
    return f;
}
inline TableDecl *table(AstArena &a, std::string_view n)
{
    return a.make<TableDecl>(id(a, n), a.resource());
}
inline FieldDecl *field(AstArena &a,
                             TableDecl &t,
                             std::string_view n,
                             std::string_view type)
{
    auto *f = a.make<FieldDecl>(id(a, n), a.resource());
    f->type = ty(a, type);
    t.fields.push_back(f);
    return f;
}
inline bool hasDiag(SemanticContext &s, DiagnosticCode c)
{
    for (auto &d : s.diagnostics().all())
        if (d.code == c)
            return true;
    return false;
}
struct Pipeline
{
    AstArena ast;
    SemanticContext sem;
    bool collect(AstModule &m, std::string_view p = "test.ind")
    {
        return DeclarationCollector(sem).collect(m, p);
    }
    bool imports()
    {
        return ImportResolver(sem).resolveAll();
    }
    bool types()
    {
        return TypeResolver(sem).resolveAll();
    }
    bool bind()
    {
        return SymbolBinder(sem).bindAll();
    }
    bool checkTypes()
    {
        return TypeChecker(sem).checkAll();
    }
    bool flow()
    {
        return ControlFlowChecker(sem).checkAll();
    }
    bool db()
    {
        return DatabaseSemanticChecker(sem).checkAll();
    }
    bool all(AstModule &m)
    {
        collect(m);
        imports();
        types();
        bind();
        checkTypes();
        flow();
        db();
        return !sem.diagnostics().hasErrors();
    }
};
} // namespace indigo
