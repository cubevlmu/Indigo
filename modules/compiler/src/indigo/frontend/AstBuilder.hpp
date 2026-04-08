/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Arena.hpp>
#include <indigo/ast/Decl.hpp>
#include <indigo/ast/Expr.hpp>
#include <indigo/ast/Stmt.hpp>
#include <indigo/ast/Type.hpp>

#include "IndigoParserBaseVisitor.h"

namespace indigo {

class AstBuilder final : public IndigoParserBaseVisitor
{
  public:
    explicit AstBuilder(AstArena &arena, std::string_view source = {});

    AstModule *build(IndigoParser::CompilationUnitContext *root);
    SourceSpan tokenSpan(const antlr4::Token *token) const;

    std::any visitCompilationUnit(IndigoParser::CompilationUnitContext *ctx) override;
    std::any visitDatabaseDecl(IndigoParser::DatabaseDeclContext *ctx) override;
    std::any visitSchemaDecl(IndigoParser::SchemaDeclContext *ctx) override;
    std::any visitTableDecl(IndigoParser::TableDeclContext *ctx) override;
    std::any visitStructDecl(IndigoParser::StructDeclContext *ctx) override;
    std::any visitEnumDecl(IndigoParser::EnumDeclContext *ctx) override;
    std::any visitFunctionDecl(IndigoParser::FunctionDeclContext *ctx) override;
    std::any visitExternDecl(IndigoParser::ExternDeclContext *ctx) override;

    std::any visitIfStmt(IndigoParser::IfStmtContext *ctx) override;
    std::any visitForStmt(IndigoParser::ForStmtContext *ctx) override;
    std::any visitWhileStmt(IndigoParser::WhileStmtContext *ctx) override;
    std::any visitTransactionStmt(IndigoParser::TransactionStmtContext *ctx) override;

    std::any visitQueryExpression(IndigoParser::QueryExpressionContext *ctx) override;
    std::any visitAssignmentExpression(IndigoParser::AssignmentExpressionContext *ctx) override;
    std::any visitLogicalOrExpression(IndigoParser::LogicalOrExpressionContext *ctx) override;
    std::any visitPrimaryExpression(IndigoParser::PrimaryExpressionContext *ctx) override;

  private:
    AstArena &m_arena;
    std::vector<SourcePosition> m_positions;

    SourceSpan span(const antlr4::ParserRuleContext *ctx) const;

    Identifier identifier(const antlr4::Token *token) const;

    QualifiedName qualifiedName(IndigoParser::QualifiedNameContext *ctx) const;

    std::string decodeStringLiteral(std::string_view raw) const;

    u32 decodeCharLiteral(std::string_view raw) const;

    TypeSyntax *type(IndigoParser::TypeRefContext *ctx);
    VarDeclData variable(IndigoParser::VarDeclContext *ctx);
    ConstDeclData constant(IndigoParser::ConstDeclContext *ctx);
    BlockStmt *block(IndigoParser::BlockContext *ctx);
    Stmt *statement(IndigoParser::StatementContext *ctx);
    Expr *expression(antlr4::ParserRuleContext *ctx);
    Expr *assignable(IndigoParser::AssignableExpressionContext *ctx);
    Expr *primary(IndigoParser::PrimaryExpressionContext *ctx);
    Expr *query(IndigoParser::QueryExpressionContext *ctx);
    Decl *declaration(IndigoParser::TopLevelDeclContext *ctx);
    ExternFuncDecl *externFunction(IndigoParser::FunctionSignatureContext *ctx);
    void attributes(IndigoParser::AttributesContext *ctx, std::pmr::vector<Attribute *> &out);
    void decorate(Decl *decl, IndigoParser::AttributesContext *ctx);
    void fields(const std::vector<IndigoParser::ObjectInitializerEntryContext *> &entries,
                std::pmr::vector<NamedExpr> &out);

    // The implementation is intentionally split across small build helpers.
    // Parser contexts never escape AstBuilder.
};

} // namespace indigo
