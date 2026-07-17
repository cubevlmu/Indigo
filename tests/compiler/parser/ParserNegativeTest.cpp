/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <gtest/gtest.h>

using namespace indigo;

TEST(ParserBad, MissingBrace)
{
    EXPECT_FALSE(parses("func f() {\nvar x = 1\n"));
}
TEST(ParserBad, BadFor)
{
    EXPECT_FALSE(parses("func f() {\nfor var i = 0 i < 10 i++ {\n}\n}\n"));
}
TEST(ParserBad, QueryMissingSelect)
{
    EXPECT_FALSE(parses("func f() {\nvar x = from User u\nwhere u.id > 0\n}\n"));
}
TEST(ParserBad, JoinMissingOn)
{
    EXPECT_FALSE(parses("func f() {\nvar x = from User u\njoin Post p\nselect u\n}\n"));
}
TEST(ParserBad, UpdateMissingSet)
{
    EXPECT_FALSE(parses("func f() {\nupdate User u\nwhere u.id == 1\n}\n"));
}
TEST(ParserBad, BadParameter)
{
    EXPECT_FALSE(parses("func f(a int) {\n}\n"));
}
