/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Arena.hpp>
#include <indigo/Common.hpp>
#include <indigo/ir/Module.hpp>
#include <indigo/ir/Validator.hpp>
#include <indigo/ir/Lowering.hpp>
#include <indigo/semantic/Context.hpp>
#include <indigo/semantic/DeclarationCollector.hpp>
#include <indigo/semantic/ImportResolver.hpp>
#include <indigo/semantic/SymbolBinder.hpp>
#include <indigo/semantic/TypeResolver.hpp>
#include <indigo/semantic/ControlFlowChecker.hpp>
#include <indigo/semantic/TypeChecker.hpp>

#include <initializer_list>
#include <iostream>
#include <string_view>

namespace indigo {

inline Identifier id(AstArena &a, std::string_view s)
{
    return Identifier(s, a.resource());
}
inline QualifiedName q(AstArena &a, std::string_view s)
{
    QualifiedName n(a.resource());
    n.parts.emplace_back(s, a.resource());
    return n;
}
inline QualifiedName q(AstArena &a, std::initializer_list<std::string_view> parts)
{
    QualifiedName n(a.resource());
    for (auto part : parts)
        n.parts.emplace_back(part, a.resource());
    return n;
}
inline NamedTypeSyntax *type(AstArena &a, std::string_view s)
{
    return a.make<NamedTypeSyntax>(q(a, s));
}
inline IdentifierExpr *ref(AstArena &a, std::string_view s)
{
    return a.make<IdentifierExpr>(id(a, s));
}
inline LiteralExpr *integer(AstArena &a, std::string_view raw)
{
    return a.make<LiteralExpr>(LiteralKind::kInteger, raw, a.resource());
}
inline LiteralExpr *boolean(AstArena &a, bool v)
{
    return a.make<LiteralExpr>(LiteralKind::kBool, v ? "true" : "false", a.resource());
}
inline AssignmentExpr *assign(AstArena &a,
                                   std::string_view name,
                                   Expr *value,
                                   AssignmentOp op = AssignmentOp::kAssign)
{
    return a.make<AssignmentExpr>(op, ref(a, name), value);
}
inline BinaryExpr *binary(AstArena &a,
                               BinaryOp op,
                               Expr *left,
                               Expr *right)
{
    return a.make<BinaryExpr>(op, left, right);
}

inline bool prepare(AstModule &module,
                    SemanticContext &sem,
                    std::string_view path = "ssa.ind")
{
    DeclarationCollector collector(sem);
    collector.collect(module, path);
    ImportResolver imports(sem);
    imports.resolveAll();
    TypeResolver types(sem);
    types.resolveAll();
    SymbolBinder binder(sem);
    binder.bindAll();
    TypeChecker checker(sem);
    checker.checkAll();
    ControlFlowChecker flow(sem);
    flow.checkAll();
    if (sem.diagnostics().hasErrors()) {
        for (const auto &d : sem.diagnostics().all())
            std::cerr << d.message << '\n';
        return false;
    }
    return true;
}

inline bool lower(SemanticContext &sem,
                  Module &out,
                  std::vector<LoweringIssue> *issues = nullptr)
{
    LoweringContext context(out, sem);
    FunctionLowerer functions(context);
    if (!functions.declareFunctions())
        return false;
    const bool ok = functions.lowerFunctions();
    if (issues)
        *issues = functions.issues();
    if (!ok) {
        for (const auto &issue : functions.issues())
            std::cerr << issue.message << '\n';
    }
    return ok;
}

inline bool validate(const Module &module)
{
    const auto issues = Validator{}.validate(module);
    if (!issues.empty()) {
        for (const auto &issue : issues)
            std::cerr << issue.message << '\n';
        return false;
    }
    return true;
}

} // namespace indigo
