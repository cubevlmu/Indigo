/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "indigo/frontend/Frontend.hpp"
#include "indigo/semantic/Context.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeResolver.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/TypeChecker.hpp"
#include "indigo/semantic/DatabaseSemanticChecker.hpp"
#include <gtest/gtest.h>
using namespace indigo;
TEST(SourceSemanticAcceptance, ValidProgram)
{
    AstArena a;
    auto p = parseSource(R"(
module app
database Main {
    schema App {
        table User {
            id : int64 primary auto
            age : int = 0
        }
    }
}
func Adults(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        select u
}
)",
                                   a);
    ASSERT_TRUE(p.ok());
    SemanticContext s;
    EXPECT_TRUE(DeclarationCollector(s).collect(*p.module, "app.ind"));
    EXPECT_TRUE(ImportResolver(s).resolveAll());
    EXPECT_TRUE(TypeResolver(s).resolveAll());
    EXPECT_TRUE(SymbolBinder(s).bindAll());
    EXPECT_TRUE(TypeChecker(s).checkAll());
    EXPECT_TRUE(ControlFlowChecker(s).checkAll());
    EXPECT_TRUE(DatabaseSemanticChecker(s).checkAll());
    EXPECT_FALSE(s.diagnostics().hasErrors());
}
