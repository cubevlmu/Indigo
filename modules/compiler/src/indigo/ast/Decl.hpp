/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Stmt.hpp>

namespace indigo {

  class Attribute final : public AstNode
  {
  public:
    Identifier name;
    std::pmr::vector<Expr*> arguments;

    Attribute(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : AstNode(AstKind::kAttribute, span), name(std::move(name)), arguments(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class ImportDecl final : public Decl
  {
  public:
    std::pmr::string path;

    ImportDecl(std::string_view path, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kImportDecl, span), path(path, mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class FieldDecl final : public AstNode
  {
  public:
    Identifier name;
    TypeSyntax* type = nullptr;
    Expr* defaultValue = nullptr;

    bool primary = false;
    bool autoIncrement = false;
    bool notNull = false;
    bool unique = false;

    std::pmr::vector<Attribute*> attributes;

    FieldDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : AstNode(AstKind::kFieldDecl, span), name(std::move(name)), attributes(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class EnumMemberDecl final : public AstNode
  {
  public:
    Identifier name;
    Expr* value = nullptr;

    EnumMemberDecl(Identifier name, SourceSpan span = {})
      : AstNode(AstKind::kEnumMemberDecl, span), name(std::move(name))
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class TableConstraint : public AstNode
  {
  protected:
    using AstNode::AstNode;
  };

  class PrimaryConstraint final : public TableConstraint
  {
  public:
    std::pmr::vector<Identifier> fields;

    explicit PrimaryConstraint(std::pmr::memory_resource* mr, SourceSpan span = {})
      : TableConstraint(AstKind::kPrimaryConstraint, span), fields(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class ForeignConstraint final : public TableConstraint
  {
  public:
    std::pmr::vector<Identifier> fields;
    QualifiedName referencedTable;
    Identifier referencedField;

    ForeignConstraint(QualifiedName referencedTable,
      Identifier referencedField,
      std::pmr::memory_resource* mr,
      SourceSpan span = {})
      : TableConstraint(AstKind::kForeignConstraint, span), fields(mr),
      referencedTable(std::move(referencedTable)), referencedField(std::move(referencedField))
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class CheckConstraint final : public TableConstraint
  {
  public:
    Expr* expression = nullptr;

    explicit CheckConstraint(Expr* expression, SourceSpan span = {})
      : TableConstraint(AstKind::kCheckConstraint, span), expression(expression)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class IndexDecl final : public AstNode
  {
  public:
    bool unique = false;
    std::pmr::vector<Identifier> fields;

    explicit IndexDecl(std::pmr::memory_resource* mr, SourceSpan span = {})
      : AstNode(AstKind::kIndexDecl, span), fields(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class TableDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<FieldDecl*> fields;
    std::pmr::vector<TableConstraint*> constraints;
    std::pmr::vector<IndexDecl*> indexes;

    TableDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kTableDecl, span), name(std::move(name)), attributes(mr), fields(mr),
      constraints(mr), indexes(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class SchemaDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<TableDecl*> tables;

    SchemaDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kSchemaDecl, span), name(std::move(name)), attributes(mr), tables(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class DatabaseDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<Decl*> members; // SchemaDecl or direct TableDecl.

    DatabaseDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kDatabaseDecl, span), name(std::move(name)), attributes(mr), members(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class StructDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<FieldDecl*> fields;

    StructDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kStructDecl, span), name(std::move(name)), attributes(mr), fields(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  enum class EnumBaseType : u8
  {
    kInt,
    kString,
  };

  class EnumDecl final : public Decl
  {
  public:
    Identifier name;
    EnumBaseType baseType = EnumBaseType::kInt;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<EnumMemberDecl*> members;

    EnumDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kEnumDecl, span), name(std::move(name)), attributes(mr), members(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  struct ParameterDecl
  {
    Identifier name;
    TypeSyntax* type = nullptr;

    ParameterDecl(Identifier name, TypeSyntax* type) : name(std::move(name)), type(type)
    {
    }
  };

  class FuncDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<ParameterDecl> parameters;
    TypeSyntax* returnType = nullptr; // nullptr => no return value.
    BlockStmt* body = nullptr;

    FuncDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kFuncDecl, span), name(std::move(name)), attributes(mr), parameters(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class ExternFuncDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<ParameterDecl> parameters;
    TypeSyntax* returnType = nullptr;

    ExternFuncDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kExternFuncDecl, span), name(std::move(name)), attributes(mr), parameters(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class ExternNamespaceDecl final : public Decl
  {
  public:
    Identifier name;
    std::pmr::vector<Attribute*> attributes;
    std::pmr::vector<ExternFuncDecl*> functions;

    ExternNamespaceDecl(Identifier name, std::pmr::memory_resource* mr, SourceSpan span = {})
      : Decl(AstKind::kExternNamespaceDecl, span), name(std::move(name)), attributes(mr), functions(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class GlobalVarDecl final : public Decl
  {
  public:
    VarDeclData declaration;
    std::pmr::vector<Attribute*> attributes;

    GlobalVarDecl(VarDeclData declaration, SourceSpan span = {})
      : Decl(AstKind::kGlobalVarDecl, span), declaration(std::move(declaration)),
      attributes(this->declaration.name.text.get_allocator().resource())
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class GlobalConstDecl final : public Decl
  {
  public:
    ConstDeclData declaration;
    std::pmr::vector<Attribute*> attributes;

    GlobalConstDecl(ConstDeclData declaration, SourceSpan span = {})
      : Decl(AstKind::kGlobalConstDecl, span), declaration(std::move(declaration)),
      attributes(this->declaration.name.text.get_allocator().resource())
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class AstModule final : public AstNode
  {
  public:
    QualifiedName name;
    std::pmr::vector<ImportDecl*> imports;
    std::pmr::vector<Decl*> declarations;

    explicit AstModule(std::pmr::memory_resource* mr, SourceSpan span = {})
      : AstNode(AstKind::kModule, span), name(mr), imports(mr), declarations(mr)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

} // namespace indigo
