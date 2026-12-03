/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Common.hpp>

namespace indigo {

    enum class LiteralKind : u8
    {
        kInteger,
        kFloat,
        kChar,
        kBool,
        kNull,
    };

    enum class UnaryOp : u8
    {
        kPositive,
        kNegative,
        kLogicalNot,
        kIncrement,
        kDecrement,
    };

    enum class UnaryPosition : u8
    {
        kPrefix,
        kPostfix,
    };

    enum class BinaryOp : u8
    {
        kAdd,
        kSubtract,
        kMultiply,
        kDivide,
        kModulo,

        kEqual,
        kNotEqual,
        kLess,
        kLessEqual,
        kGreater,
        kGreaterEqual,

        kLogicalAnd,
        kLogicalOr,
    };

    enum class AssignmentOp : u8
    {
        kAssign,
        kAddAssign,
        kSubtractAssign,
        kMultiplyAssign,
        kDivideAssign,
    };

    enum class QueryResultMode : u8
    {
        kMany,
        kFirst,
        kSingle,
        kCount,
        kExists,
    };

    enum class JoinKind : u8
    {
        kInner,
        kLeft,
    };

    enum class OrderDirection : u8
    {
        kAscending,
        kDescending,
    };

    class LiteralExpr final : public Expr
    {
    public:
        LiteralKind literalKind;
        std::pmr::string raw;

        LiteralExpr(LiteralKind literalKind,
            std::string_view raw,
            std::pmr::memory_resource* mr,
            SourceSpan span = {})
            : Expr(AstKind::kLiteralExpr, span), literalKind(literalKind), raw(raw, mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class StringLiteralExpr final : public Expr
    {
    public:
        std::pmr::string raw;
        std::pmr::string value;

        StringLiteralExpr(std::string_view raw,
            std::string_view decoded,
            std::pmr::memory_resource* mr,
            SourceSpan span = {})
            : Expr(AstKind::kStringLiteralExpr, span), raw(raw, mr), value(decoded, mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class IdentifierExpr final : public Expr
    {
    public:
        Identifier name;

        explicit IdentifierExpr(Identifier name, SourceSpan span = {})
            : Expr(AstKind::kIdentifierExpr, span), name(std::move(name))
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class UnaryExpr final : public Expr
    {
    public:
        UnaryOp op;
        UnaryPosition position;
        Expr* operand = nullptr;

        UnaryExpr(UnaryOp op, UnaryPosition position, Expr* operand, SourceSpan span = {})
            : Expr(AstKind::kUnaryExpr, span), op(op), position(position), operand(operand)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class BinaryExpr final : public Expr
    {
    public:
        BinaryOp op;
        Expr* left = nullptr;
        Expr* right = nullptr;

        BinaryExpr(BinaryOp op, Expr* left, Expr* right, SourceSpan span = {})
            : Expr(AstKind::kBinaryExpr, span), op(op), left(left), right(right)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class AssignmentExpr final : public Expr
    {
    public:
        AssignmentOp op;
        Expr* target = nullptr;
        Expr* value = nullptr;

        AssignmentExpr(AssignmentOp op, Expr* target, Expr* value, SourceSpan span = {})
            : Expr(AstKind::kAssignmentExpr, span), op(op), target(target), value(value)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class CallExpr final : public Expr
    {
    public:
        Expr* callee = nullptr;
        std::pmr::vector<Expr*> arguments;

        CallExpr(Expr* callee, std::pmr::memory_resource* mr, SourceSpan span = {})
            : Expr(AstKind::kCallExpr, span), callee(callee), arguments(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class MemberExpr final : public Expr
    {
    public:
        Expr* object = nullptr;
        Identifier member;

        MemberExpr(Expr* object, Identifier member, SourceSpan span = {})
            : Expr(AstKind::kMemberExpr, span), object(object), member(std::move(member))
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class IndexExpr final : public Expr
    {
    public:
        Expr* object = nullptr;
        Expr* index = nullptr;

        IndexExpr(Expr* object, Expr* index, SourceSpan span = {})
            : Expr(AstKind::kIndexExpr, span), object(object), index(index)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class NewObjectExpr final : public Expr
    {
    public:
        QualifiedName typeName;
        std::pmr::vector<NamedExpr> fields;

        NewObjectExpr(QualifiedName typeName, std::pmr::memory_resource* mr, SourceSpan span = {})
            : Expr(AstKind::kNewObjectExpr, span), typeName(std::move(typeName)), fields(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class NewArrayExpr final : public Expr
    {
    public:
        QualifiedName elementType;
        Expr* initialLength = nullptr;
        std::pmr::vector<Expr*> elements;

        NewArrayExpr(QualifiedName elementType, std::pmr::memory_resource* mr, SourceSpan span = {})
            : Expr(AstKind::kNewArrayExpr, span), elementType(std::move(elementType)), elements(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    class AnonymousObjectExpr final : public Expr
    {
    public:
        std::pmr::vector<NamedExpr> fields;

        explicit AnonymousObjectExpr(std::pmr::memory_resource* mr, SourceSpan span = {})
            : Expr(AstKind::kAnonymousObjectExpr, span), fields(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

    struct FromClause
    {
        QualifiedName source;
        Identifier alias;

        FromClause(QualifiedName source, Identifier alias)
            : source(std::move(source)), alias(std::move(alias))
        {
        }
    };

    struct JoinClause
    {
        JoinKind kind = JoinKind::kInner;
        QualifiedName source;
        Identifier alias;
        Expr* condition = nullptr;

        JoinClause(QualifiedName source, Identifier alias)
            : source(std::move(source)), alias(std::move(alias))
        {
        }
    };

    struct OrderItem
    {
        Expr* expression = nullptr;
        OrderDirection direction = OrderDirection::kAscending;
    };

    class QueryExpr final : public Expr
    {
    public:
        QueryResultMode mode = QueryResultMode::kMany;

        FromClause from;
        std::pmr::vector<JoinClause> joins;

        Expr* where = nullptr;

        std::pmr::vector<Expr*> groupBy;
        Expr* having = nullptr;

        std::pmr::vector<OrderItem> orderBy;

        Expr* skip = nullptr;
        Expr* take = nullptr;

        bool distinct = false;
        Expr* projection = nullptr;

        QueryExpr(FromClause from, std::pmr::memory_resource* mr, SourceSpan span = {})
            : Expr(AstKind::kQueryExpr, span), from(std::move(from)), joins(mr), groupBy(mr),
            orderBy(mr)
        {
        }

        void accept(AstVisitor&) override;
        void accept(ConstAstVisitor&) const override;
    };

} // namespace indigo
