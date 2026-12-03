/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include <indigo/Common.hpp>

#pragma once

namespace indigo {

#define INDIGO_AST_NODE_LIST(X)                                                                    \
    X(AstModule)                                                                                      \
    X(ImportDecl)                                                                                  \
    X(DatabaseDecl)                                                                                \
    X(SchemaDecl)                                                                                  \
    X(TableDecl)                                                                                   \
    X(StructDecl)                                                                                  \
    X(EnumDecl)                                                                                    \
    X(ExternFuncDecl)                                                                              \
    X(ExternNamespaceDecl)                                                                         \
    X(FuncDecl)                                                                                    \
    X(GlobalVarDecl)                                                                               \
    X(GlobalConstDecl)                                                                             \
    X(BlockStmt)                                                                                   \
    X(VarDeclStmt)                                                                                 \
    X(ConstDeclStmt)                                                                               \
    X(ExprStmt)                                                                                    \
    X(IfStmt)                                                                                      \
    X(ForStmt)                                                                                     \
    X(WhileStmt)                                                                                   \
    X(BreakStmt)                                                                                   \
    X(ContinueStmt)                                                                                \
    X(ReturnStmt)                                                                                  \
    X(ThrowStmt)                                                                                   \
    X(InsertStmt)                                                                                  \
    X(UpdateStmt)                                                                                  \
    X(DeleteStmt)                                                                                  \
    X(TransactionStmt)                                                                             \
    X(RollbackStmt)                                                                                \
    X(LiteralExpr)                                                                                 \
    X(StringLiteralExpr)                                                                           \
    X(IdentifierExpr)                                                                              \
    X(UnaryExpr)                                                                                   \
    X(BinaryExpr)                                                                                  \
    X(AssignmentExpr)                                                                              \
    X(CallExpr)                                                                                    \
    X(MemberExpr)                                                                                  \
    X(IndexExpr)                                                                                   \
    X(NewObjectExpr)                                                                               \
    X(NewArrayExpr)                                                                                \
    X(AnonymousObjectExpr)                                                                         \
    X(QueryExpr)                                                                                   \
    X(NamedTypeSyntax)                                                                             \
    X(ArrayTypeSyntax)                                                                             \
    X(NullableTypeSyntax)                                                                          \
    X(Attribute)                                                                                   \
    X(FieldDecl)                                                                                   \
    X(EnumMemberDecl)                                                                              \
    X(PrimaryConstraint)                                                                           \
    X(ForeignConstraint)                                                                           \
    X(CheckConstraint)                                                                             \
    X(IndexDecl)

#define INDIGO_FORWARD_DECLARE(Name) class Name;
    INDIGO_AST_NODE_LIST(INDIGO_FORWARD_DECLARE)
#undef INDIGO_FORWARD_DECLARE

        class AstVisitor
    {
    public:
        virtual ~AstVisitor() = default;

#define INDIGO_VISIT_DECL(Name) virtual void visit(Name &node) = 0;
        INDIGO_AST_NODE_LIST(INDIGO_VISIT_DECL)
#undef INDIGO_VISIT_DECL
    };

    class ConstAstVisitor
    {
    public:
        virtual ~ConstAstVisitor() = default;

#define INDIGO_VISIT_DECL(Name) virtual void visit(const Name &node) = 0;
        INDIGO_AST_NODE_LIST(INDIGO_VISIT_DECL)
#undef INDIGO_VISIT_DECL
    };

} // namespace indigo
