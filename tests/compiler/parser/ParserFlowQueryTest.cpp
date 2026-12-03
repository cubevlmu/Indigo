/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <gtest/gtest.h>

using namespace indigo;

TEST(ParserFlow, ControlFlow)
{
    EXPECT_TRUE(parses(R"(
func run(limit : int) : int {
    var x : int = 0
    if limit > 0 {
        x += 1
    } else {
        x = 2
    }
    while x < 10 {
        x++
    }
    for var i : int = 0; i < limit; i++ {
        if i == 5 {
            break
        }
        continue
    }
    return x
}
)"));
}
TEST(ParserFlow, TransactionThrow)
{
    EXPECT_TRUE(parses(R"(
func save(ok : bool) {
    transaction {
        if !ok {
            rollback
        }
    }
    if !ok {
        throw "failed"
    }
}
)"));
}
TEST(ParserQuery, JoinGroupOrderPaging)
{
    EXPECT_TRUE(parses(R"(
func q(minAge : int) {
    var a = from User u
        left join Profile p on p.userId == u.id
        where u.age >= minAge
        order u.age desc, u.name asc
        skip 10
        take 20
        select u
    var b = from Order o
        group by o.userId
        having count(o.id) > 5
        select {
            userId: o.userId
            total: sum(o.price)
        }
}
)"));
}
TEST(ParserQuery, ResultPrefixes)
{
    EXPECT_TRUE(parses(R"(
func q(id : int64) {
    var a = first from User u
        where u.id == id
        select u
    var b = single from User u
        where u.id == id
        select u
    var c = count from User u
        select u
    var d = exists from User u
        where u.id == id
        select u
}
)"));
}
