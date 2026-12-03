/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <gtest/gtest.h>

using namespace indigo;


TEST(Lexer, KeywordsCaseInsensitive)
{
    for (auto [s, t] : {std::pair{"func", IndigoLexer::FUNC},
                        {"FuNc", IndigoLexer::FUNC},
                        {"DATABASE", IndigoLexer::DATABASE},
                        {"Select", IndigoLexer::SELECT}}) {
        auto v = lex(s);
        ASSERT_EQ(v.size(), 1u) << s;
        EXPECT_EQ(v[0].type, (std::size_t)t) << s;
        EXPECT_EQ(v[0].text, s);
    }
}
TEST(Lexer, KeywordPrefixesAreIdentifiers)
{
    auto v = lex("function selectValue nullValue");
    ASSERT_EQ(v.size(), 3u);
    for (auto &t : v)
        EXPECT_EQ(t.type, IndigoLexer::IDENTIFIER) << t.text;
}
TEST(Lexer, IntegerAndFloatForms)
{
    auto v = lex("0 1_000 0xff 0xCA_FE 0b1010 3.14 1e3 2E-4");
    ASSERT_EQ(v.size(), 8u);
    EXPECT_EQ(v[0].type, IndigoLexer::DECIMAL_INTEGER);
    EXPECT_EQ(v[2].type, IndigoLexer::HEX_INTEGER);
    EXPECT_EQ(v[4].type, IndigoLexer::BINARY_INTEGER);
    EXPECT_EQ(v[5].type, IndigoLexer::FLOAT_LITERAL);
    EXPECT_EQ(v[7].type, IndigoLexer::FLOAT_LITERAL);
}
TEST(Lexer, StringsCharsAndEscapes)
{
    auto v = lex("\"plain\" \"a\\n\" \"\\u4E2D\" '中'");
    ASSERT_EQ(v.size(), 4u);
    EXPECT_EQ(v[0].type, IndigoLexer::STRING_LITERAL);
    EXPECT_EQ(v[2].type, IndigoLexer::STRING_LITERAL);
    EXPECT_EQ(v[3].type, IndigoLexer::CHAR_LITERAL);
}
TEST(Lexer, CommentsHiddenNewlinesVisible)
{
    auto v = lex("a //x\n/*y*/b\r\nc\rd", true);
    bool line = false, block = false;
    int nl = 0;
    for (auto &t : v) {
        line |= t.type == IndigoLexer::LINE_COMMENT;
        block |= t.type == IndigoLexer::BLOCK_COMMENT;
        nl += t.type == IndigoLexer::NEWLINE;
    }
    EXPECT_TRUE(line);
    EXPECT_TRUE(block);
    EXPECT_EQ(nl, 3);
}
TEST(Lexer, LongestOperatorsWin)
{
    auto v = lex("++ -- += -= *= /= == != <= >= && ||");
    ASSERT_EQ(v.size(), 12u);
    EXPECT_EQ(v[0].type, IndigoLexer::PLUS_PLUS);
    EXPECT_EQ(v[6].type, IndigoLexer::EQUAL_EQUAL);
    EXPECT_EQ(v[11].type, IndigoLexer::OR_OR);
}
TEST(Lexer, NonAsciiDoesNotBecomeIdentifier)
{
    auto v = lex("变量");
    ASSERT_FALSE(v.empty());
    for (auto &t : v)
        EXPECT_NE(t.type, IndigoLexer::IDENTIFIER);
}
