#include <gtest/gtest.h>

#include <indigo/FileIO.hpp>
#include <indigo/runtime/Error.hpp>
#include <indigo/runtime/Runtime.hpp>
#include <indigo/runtime/database/Drivers.hpp>
#include <cstdlib>

using namespace indigo;


TEST(Runtime, DatabaseBackend)
{
    const auto *backendName = std::getenv("INDIGO_TEST_BACKEND");
    const auto *artifact = std::getenv("INDIGO_TEST_ARTIFACT");
    ASSERT_NE(backendName, nullptr);
    ASSERT_NE(artifact, nullptr);
    const std::string_view driver(backendName);
    const char *settings = driver == "postgresql" ? std::getenv("INDIGO_TEST_POSTGRESQL") :
                           driver == "mysql" ? std::getenv("INDIGO_TEST_MYSQL") : ":memory:";
    if (!settings || !*settings) {
        GTEST_SKIP() << "missing dedicated backend settings";
    }
    const auto open = factory(driver);
    ASSERT_NE(open, nullptr);
    std::vector<u8> module;
    ASSERT_TRUE(readFileBytes(artifact, module));
    auto load = [&] {
        auto vm = Runtime::load(module);
        vm.bindDatabase("Main", open(settings));
        vm.applySchema("Main");
        vm.initialize();
        return vm;
    };
    auto vm = load();
    const Value::Bytes bytes{0, 255, 17};
    const Value parameters[]{Value::bytes(bytes)};
    const auto count = [&] { return std::get<i64>(vm.call("ReadTotal").data); };
    ASSERT_EQ(count(), 0) << "expected an empty dedicated test database";
    EXPECT_EQ(std::get<i64>(vm.call("Exercise", parameters).data), 1);
    EXPECT_EQ(std::get<Value::Bytes>(vm.call("ReadPayload").data), bytes);
    EXPECT_TRUE(vm.call("ReadScore").isNull());
    EXPECT_THROW(vm.call("FailWrite", parameters), RuntimeError);
    EXPECT_EQ(count(), 1);
    vm.call("ClearRow");
    EXPECT_EQ(count(), 0);
    vm.call("Savepoint", parameters);
    EXPECT_EQ(count(), 1);
    EXPECT_EQ(std::get<Value::Bytes>(vm.call("ReadPayload").data), bytes);
    vm.call("ClearRow");
    vm = load();
    EXPECT_EQ(count(), 0);
}
