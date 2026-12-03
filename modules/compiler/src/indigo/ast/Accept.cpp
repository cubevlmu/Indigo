/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ast/Decl.hpp"
#include "indigo/ast/Expr.hpp"
#include "indigo/ast/Stmt.hpp"
#include "indigo/ast/Type.hpp"
#include "indigo/ast/Visitor.hpp"

namespace indigo {

#define INDIGO_DEFINE_ACCEPT(Name)                                                                 \
    void Name::accept(AstVisitor &visitor)            \
    {                                                       \
        visitor.visit(*this);                                                                      \
    }                                                                                              \
    void Name::accept(ConstAstVisitor &visitor) const \
    {                                            \
        visitor.visit(*this);                                                                      \
    }

    INDIGO_AST_NODE_LIST(INDIGO_DEFINE_ACCEPT)

#undef INDIGO_DEFINE_ACCEPT

} // namespace indigo
