/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <gtest/gtest.h>

using namespace indigo;

TEST(ParserDecl, Empty)
{
    EXPECT_TRUE(parses(""));
}
TEST(ParserDecl, ModuleImportsStructEnumExtern)
{
    EXPECT_TRUE(parses(R"(
module app.main
import "models/user.ind"
struct S {
    id : int64
    name : string
}
enum E : string {
    A = "a"
    B = "b"
}
extern func log(message : string)
extern namespace crypto {
    func hash(data : bytes) : bytes
}
func init() {
}
)"));
}
TEST(ParserDecl, GlobalsAndFunctions)
{
    EXPECT_TRUE(parses(R"(
module app
var counter : int = 0
const Max : int = 100
func Add(a : int, b : int) : int {
    return a + b
}
)"));
}
TEST(ParserDecl, CompositeTypes)
{
    EXPECT_TRUE(parses(R"(
struct Holder {
    a : User?
    b : User[]
    c : User?[]
    d : User[]?
    e : User?[]?
}
)"));
}
