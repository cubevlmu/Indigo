/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Arena.hpp>
#include <indigo/semantic/DatabaseSemanticChecker.hpp>
#include <indigo/Common.hpp>
#include "SsaTestSupport.hpp"

namespace indigo {

struct DatabaseFixture final
{
    AstArena ast;
    AstModule *module = nullptr;
    DatabaseDecl *database = nullptr;
    SchemaDecl *schema = nullptr;

    DatabaseFixture(std::string_view moduleName = "dbtest")
    {
        module = ast.make<AstModule>(ast.resource());
        module->name = q(ast, moduleName);
        database = ast.make<DatabaseDecl>(id(ast, "Main"), ast.resource());
        schema = ast.make<SchemaDecl>(id(ast, "App"), ast.resource());
        database->members.push_back(schema);
        module->declarations.push_back(database);
    }

    TableDecl *table(std::string_view name)
    {
        auto *t = ast.make<TableDecl>(id(ast, name), ast.resource());
        schema->tables.push_back(t);
        return t;
    }

    FieldDecl *field(TableDecl &table,
                          std::string_view name,
                          std::string_view typeName,
                          bool primary = false,
                          bool autoIncrement = false)
    {
        auto *f = ast.make<FieldDecl>(id(ast, name), ast.resource());
        f->type = type(ast, typeName);
        f->primary = primary;
        f->autoIncrement = autoIncrement;
        table.fields.push_back(f);
        return f;
    }

    MemberExpr *member(Expr *object, std::string_view name)
    {
        return ast.make<MemberExpr>(object, id(ast, name));
    }

    FuncDecl *function(std::string_view name)
    {
        auto *f = ast.make<FuncDecl>(id(ast, name), ast.resource());
        f->body = ast.make<BlockStmt>(ast.resource());
        module->declarations.push_back(f);
        return f;
    }
};

inline bool prepareDatabase(AstModule &module,
                            SemanticContext &sem,
                            std::string_view path = "dbtest.ind")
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
    DatabaseSemanticChecker db(sem);
    db.checkAll();
    if (sem.diagnostics().hasErrors()) {
        for (const auto &d : sem.diagnostics().all())
            std::cerr << d.message << '\n';
        return false;
    }
    return true;
}

inline bool lowerDatabase(SemanticContext &sem,
                          Module &out,
                          std::vector<LoweringIssue> *issues = nullptr)
{
    LoweringContext context(out, sem);
    SchemaLowerer schema(context);
    if (!schema.lower()) {
        if (issues)
            *issues = schema.issues();
        return false;
    }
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

inline const Instruction *firstInstruction(const Function &fn, Opcode opcode)
{
    for (const auto &block : fn.blocks)
        for (const auto &inst : block.instructions)
            if (inst.opcode == opcode)
                return &inst;
    return nullptr;
}

inline std::size_t instructionCount(const Function &fn, Opcode opcode)
{
    std::size_t count = 0;
    for (const auto &block : fn.blocks)
        for (const auto &inst : block.instructions)
            if (inst.opcode == opcode)
                ++count;
    return count;
}

} // namespace indigo
