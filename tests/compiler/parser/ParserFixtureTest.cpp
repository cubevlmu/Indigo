/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace indigo;
#ifndef INDIGO_TEST_FIXTURE_DIR
#error INDIGO_TEST_FIXTURE_DIR missing
#endif

static std::string readAll(const std::filesystem::path &p)
{
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}
static std::vector<std::filesystem::path> files(const char *c)
{
    std::vector<std::filesystem::path> v;
    for (auto &e :
         std::filesystem::directory_iterator(std::filesystem::path(INDIGO_TEST_FIXTURE_DIR) / c))
        if (e.path().extension() == ".ind")
            v.push_back(e.path());
    return v;
}
TEST(ParserCorpus, Valid)
{
    for (auto &p : files("valid"))
        EXPECT_EQ(parse(readAll(p)).syntaxErrors, 0u) << p.string();
}
TEST(ParserCorpus, SyntaxInvalid)
{
    for (auto &p : files("syntax_invalid"))
        EXPECT_GT(parse(readAll(p)).syntaxErrors, 0u) << p.string();
}
