#include <gtest/gtest.h>

#include <indigo/runtime/database/sqlite/SQLite.hpp>

using namespace indigo;

TEST(SQLiteStatement, ReuseAfterConstraintFailureAndSchemaChange)
{
    SQLiteConnection db(":memory:");
    db.executeRaw("CREATE TABLE items (id INTEGER PRIMARY KEY)");
    SqlCommand insert;
    insert.sql = "INSERT INTO items(id) VALUES (?)";
    insert.bindings.resize(1);
    const Value first[]{Value::integer(1)};
    const Value second[]{Value::integer(2)};
    ASSERT_EQ(db.execute(insert, first).affectedRows, 1u);
    EXPECT_THROW(db.execute(insert, first), RuntimeError);
    ASSERT_EQ(db.execute(insert, second).affectedRows, 1u);

    SqlCommand select;
    select.sql = "SELECT * FROM items ORDER BY id";
    ASSERT_EQ(db.execute(select, {}).columns.size(), 1u);
    db.executeRaw("ALTER TABLE items ADD COLUMN label TEXT DEFAULT 'updated'");
    const auto result = db.execute(select, {});
    ASSERT_EQ(result.columns, (std::vector<std::string>{"id", "label"}));
    ASSERT_EQ(result.rows.size(), 2u);
    EXPECT_EQ(std::get<i64>(result.rows[1].at(0).data), 2);
    EXPECT_EQ(std::get<std::string>(result.rows[1].at(1).data), "updated");
}
