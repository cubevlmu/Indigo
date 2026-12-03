/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Expr.hpp>
#include <indigo/ast/Type.hpp>

namespace indigo
{

    struct VarDeclData
    {
        Identifier name;
        TypeSyntax* type = nullptr;
        Expr* initializer = nullptr;

        explicit VarDeclData(Identifier name) : name(std::move(name))
        {
        }
    };

    struct ConstDeclData
    {
        Identifier name;
        TypeSyntax* type = nullptr;
        Expr* initializer = nullptr;

        explicit ConstDeclData(Identifier name) : name(std::move(name))
        {
        }
    };

    class BlockStmt final : public Stmt
    {
    public:
        std::pmr::vector<Stmt*> statements;

        explicit BlockStmt(std::pmr::memory_resource* mr, SourceSpan span = {})
            : Stmt(AstKind::kBlockStmt, span), statements(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class VarDeclStmt final : public Stmt
    {
    public:
        VarDeclData declaration;

        VarDeclStmt(VarDeclData declaration, SourceSpan span = {})
            : Stmt(AstKind::kVarDeclStmt, span), declaration(std::move(declaration))
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class ConstDeclStmt final : public Stmt
    {
    public:
        ConstDeclData declaration;

        ConstDeclStmt(ConstDeclData declaration, SourceSpan span = {})
            : Stmt(AstKind::kConstDeclStmt, span), declaration(std::move(declaration))
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class ExprStmt final : public Stmt
    {
    public:
        Expr* expression = nullptr;

        explicit ExprStmt(Expr* expression, SourceSpan span = {})
            : Stmt(AstKind::kExprStmt, span), expression(expression)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class IfStmt final : public Stmt
    {
    public:
        struct Branch
        {
            Expr* condition = nullptr;
            BlockStmt* body = nullptr;
        };

        std::pmr::vector<Branch> branches;
        BlockStmt* elseBody = nullptr;

        explicit IfStmt(std::pmr::memory_resource* mr, SourceSpan span = {})
            : Stmt(AstKind::kIfStmt, span), branches(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class ForStmt final : public Stmt
    {
    public:
        Stmt* initializer = nullptr;
        Expr* condition = nullptr;
        Expr* iteration = nullptr;
        BlockStmt* body = nullptr;

        explicit ForStmt(SourceSpan span = {}) : Stmt(AstKind::kForStmt, span)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class WhileStmt final : public Stmt
    {
    public:
        Expr* condition = nullptr;
        BlockStmt* body = nullptr;

        WhileStmt(Expr* condition, BlockStmt* body, SourceSpan span = {})
            : Stmt(AstKind::kWhileStmt, span), condition(condition), body(body)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

#define INDIGO_SIMPLE_STMT(Name, KindValue)                                     \
    class Name final : public Stmt                                              \
    {                                                                           \
    public:                                                                     \
        explicit Name(SourceSpan span = {}) : Stmt(AstKind::k##KindValue, span) \
        {                                                                       \
        }                                                                       \
        void accept(AstVisitor &) override;                                     \
        void accept(ConstAstVisitor &) const override;                          \
    };

    INDIGO_SIMPLE_STMT(BreakStmt, BreakStmt)
        INDIGO_SIMPLE_STMT(ContinueStmt, ContinueStmt)
        INDIGO_SIMPLE_STMT(RollbackStmt, RollbackStmt)

#undef INDIGO_SIMPLE_STMT

        class ReturnStmt final : public Stmt
    {
    public:
        Expr* value = nullptr;

        explicit ReturnStmt(Expr* value = nullptr, SourceSpan span = {})
            : Stmt(AstKind::kReturnStmt, span), value(value)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class ThrowStmt final : public Stmt
    {
    public:
        Expr* value = nullptr;

        explicit ThrowStmt(Expr* value, SourceSpan span = {})
            : Stmt(AstKind::kThrowStmt, span), value(value)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class InsertStmt final : public Stmt
    {
    public:
        Expr* value = nullptr;

        explicit InsertStmt(Expr* value, SourceSpan span = {})
            : Stmt(AstKind::kInsertStmt, span), value(value)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    struct UpdateAssignment
    {
        Expr* target = nullptr;
        AssignmentOp op = AssignmentOp::kAssign;
        Expr* value = nullptr;
    };

    class UpdateStmt final : public Stmt
    {
    public:
        QualifiedName table;
        Identifier alias;
        Expr* where = nullptr;
        std::pmr::vector<UpdateAssignment> assignments;

        UpdateStmt(QualifiedName table,
            Identifier alias,
            std::pmr::memory_resource* mr,
            SourceSpan span = {})
            : Stmt(AstKind::kUpdateStmt, span), table(std::move(table)), alias(std::move(alias)),
            assignments(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class DeleteStmt final : public Stmt
    {
    public:
        QualifiedName table;
        Identifier alias;
        Expr* where = nullptr;

        DeleteStmt(QualifiedName table, Identifier alias, SourceSpan span = {})
            : Stmt(AstKind::kDeleteStmt, span), table(std::move(table)), alias(std::move(alias))
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class TransactionStmt final : public Stmt
    {
    public:
        BlockStmt* body = nullptr;

        explicit TransactionStmt(BlockStmt* body, SourceSpan span = {})
            : Stmt(AstKind::kTransactionStmt, span), body(body)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

} // namespace indigo
