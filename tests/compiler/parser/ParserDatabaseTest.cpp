/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#include "support/FrontendTestSupport.hpp"
#include <gtest/gtest.h>

using namespace indigo;

TEST(ParserDb, SchemaConstraintsIndexes)
{
    EXPECT_TRUE(parses(R"(
database Main {
    schema App {
        table User {
            id : int64 primary auto
            email : string unique
            age : int = 0
            constraints {
                check(age >= 0)
            }
            indexes {
                index(age)
                unique(email)
            }
        }
        table UserRole {
            userId : int64
            roleId : int64
            constraints {
                primary(userId, roleId)
                foreign(userId) references User.id
            }
        }
    }
}
)"));
}
TEST(ParserDb, Crud)
{
    EXPECT_TRUE(parses(R"(
func mutate(id : int64, name : string) {
    insert new User {
        name: name
    }
    update User u
    where u.id == id
    set {
        u.name = name
    }
    delete User u
    where u.id == id
}
)"));
}
