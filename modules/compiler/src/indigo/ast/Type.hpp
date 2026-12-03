/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Common.hpp>

namespace indigo {

  class NamedTypeSyntax final : public TypeSyntax
  {
  public:
    QualifiedName name;

    NamedTypeSyntax(QualifiedName name, SourceSpan span = {})
      : TypeSyntax(AstKind::kNamedTypeSyntax, span), name(std::move(name))
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class ArrayTypeSyntax final : public TypeSyntax
  {
  public:
    TypeSyntax* element = nullptr;

    explicit ArrayTypeSyntax(TypeSyntax* element, SourceSpan span = {})
      : TypeSyntax(AstKind::kArrayTypeSyntax, span), element(element)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

  class NullableTypeSyntax final : public TypeSyntax
  {
  public:
    TypeSyntax* inner = nullptr;

    explicit NullableTypeSyntax(TypeSyntax* inner, SourceSpan span = {})
      : TypeSyntax(AstKind::kNullableTypeSyntax, span), inner(inner)
    {
    }

    void accept(AstVisitor&) override;
    void accept(ConstAstVisitor&) const override;
  };

} // namespace indigo
