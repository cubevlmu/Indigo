/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/SourceSpan.hpp>

namespace indigo {


  enum class AstKind : u16
  {
    // Declarations
    kModule,
    kImportDecl,
    kDatabaseDecl,
    kSchemaDecl,
    kTableDecl,
    kStructDecl,
    kEnumDecl,
    kExternFuncDecl,
    kExternNamespaceDecl,
    kFuncDecl,
    kGlobalVarDecl,
    kGlobalConstDecl,

    // Statements
    kBlockStmt,
    kVarDeclStmt,
    kConstDeclStmt,
    kExprStmt,
    kIfStmt,
    kForStmt,
    kWhileStmt,
    kBreakStmt,
    kContinueStmt,
    kReturnStmt,
    kThrowStmt,
    kInsertStmt,
    kUpdateStmt,
    kDeleteStmt,
    kTransactionStmt,
    kRollbackStmt,

    // Expressions
    kLiteralExpr,
    kStringLiteralExpr,
    kIdentifierExpr,
    kUnaryExpr,
    kBinaryExpr,
    kAssignmentExpr,
    kCallExpr,
    kMemberExpr,
    kIndexExpr,
    kNewObjectExpr,
    kNewArrayExpr,
    kAnonymousObjectExpr,
    kQueryExpr,

    // Types
    kNamedTypeSyntax,
    kArrayTypeSyntax,
    kNullableTypeSyntax,

    // Metadata / schema helpers
    kAttribute,
    kFieldDecl,
    kEnumMemberDecl,
    kPrimaryConstraint,
    kForeignConstraint,
    kCheckConstraint,
    kIndexDecl,
  };

  class AstVisitor;
  class ConstAstVisitor;

  class AstNode
  {
  public:
    AstKind kind;
    SourceSpan span;

    explicit AstNode(AstKind kind, SourceSpan span = {}) : kind(kind), span(span)
    {
    }

    virtual ~AstNode() = default;
    virtual void accept(AstVisitor& visitor) = 0;
    virtual void accept(ConstAstVisitor& visitor) const = 0;
  };

  class Decl : public AstNode
  {
  protected:
    using AstNode::AstNode;
  };

  class Stmt : public AstNode
  {
  protected:
    using AstNode::AstNode;
  };

  class Expr : public AstNode
  {
  protected:
    using AstNode::AstNode;
  };

  class TypeSyntax : public AstNode
  {
  protected:
    using AstNode::AstNode;
  };

} // namespace indigo
