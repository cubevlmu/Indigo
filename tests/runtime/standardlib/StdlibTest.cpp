#include <gtest/gtest.h>
#include <cstdlib>

#include "indigo/Standardlib.hpp"
#include "TestSupport.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>

using namespace indigo;



TEST(Runtime, StandardLibrary)
{
    const auto *artifact = std::getenv("INDIGO_TEST_ARTIFACT");
    ASSERT_NE(artifact, nullptr);
    std::ifstream input(artifact, std::ios::binary);
    check(input.good(), "cannot read compiled source");
    const std::vector<u8> bytes{std::istreambuf_iterator<char>(input), {}};
    std::ostringstream output;
    auto vm = Runtime::load(bytes);
    expectError([&] { vm.initialize(); }, "unbound extern");
    bindStandardLibrary(vm, {&output});
    vm.bindExtern("HostTwice",
                  [](auto a) { return Value::integer(std::get<i64>(a[0].data) * 2); });
    vm.heap().setCollectionThreshold(1);
    vm.initialize();
    vm.initialize();
    check(output.str() == "init;",
          "init must run exactly once after successful initialization");
    expectError([&] { (void)vm.call("init"); }, "not host-callable");
    auto call = [&](std::string_view name, std::vector<Value> arguments = {}) {
        return vm.call(name, arguments);
    };
    check(std::get<i64>(call("NativeFree", {Value::integer(21)}).data) == 42,
          "free extern lowering");
    const std::string unicode = std::string("A中😀") + '\0' + "B";
    check(std::get<i64>(call("UnicodeLength", {Value::string(unicode)}).data) == 5,
          "Unicode scalar length");
    check(std::get<i64>(call("ByteLength", {Value::string(unicode)}).data) == 10,
          "UTF-8 byte length");
    check(std::get<std::string>(
              call("Slice", {Value::string(unicode), Value::integer(1), Value::integer(3)})
                  .data) == std::string("中😀") + '\0',
          "Unicode/NUL slice");
    check(
        std::get<std::string>(
            call("Slice", {Value::string(unicode), Value::integer(5), Value::integer(0)}).data)
            .empty(),
        "empty end slice");
    check(std::get<bool>(call("Contains", {Value::string(unicode),
                                           Value::string(std::string(1, '\0') + "B")})
                             .data),
          "contains preserves NUL");
    check(std::get<bool>(call("Prefix", {Value::string(unicode), Value::string("A中")}).data),
          "prefix");
    check(std::get<bool>(call("Suffix", {Value::string(unicode), Value::string("B")}).data),
          "suffix");
    check(std::get<std::string>(call("Upper", {Value::string("Hello中")}).data) == "HELLO中",
          "ASCII uppercase");
    check(std::get<std::string>(call("Lower", {Value::string("Hello中")}).data) == "hello中",
          "ASCII lowercase");
    check(std::get<std::string>(
              call("IntegerText", {Value::integer(std::numeric_limits<i64>::min())}).data) ==
              "-9223372036854775808",
          "integer formatting");
    check(std::get<std::string>(call("FloatText", {Value::floating(1.25)}).data) == "1.25",
          "float formatting");
    check(std::get<i64>(call("Absolute", {Value::integer(-7)}).data) == 7, "integer abs");
    check(
        std::get<i64>(
            call("Clamp", {Value::integer(42), Value::integer(0), Value::integer(10)}).data) ==
            10,
        "integer clamp");
    check(std::get<double>(call("FloatAbsolute", {Value::floating(-2.5)}).data) == 2.5,
          "float abs");
    check(std::get<double>(call("Root", {Value::floating(81)}).data) == 9, "sqrt");
    check(std::get<double>(call("Power", {Value::floating(2), Value::floating(8)}).data) == 256,
          "pow");
    check(std::get<double>(call("Floor", {Value::floating(-1.2)}).data) == -2, "floor");
    check(std::get<double>(call("Ceiling", {Value::floating(-1.2)}).data) == -1, "ceil");
    (void)call("Emit", {Value::string(unicode)});
    check(output.str() == "init;" + unicode + unicode + '\n',
          "native output preserves UTF-8 and NUL");
    expectError(
        [&] {
            (void)call("Slice", {Value::string("abc"), Value::integer(-1), Value::integer(2)});
        },
        "bounds");
    expectError(
        [&] {
            (void)call("Slice", {Value::string("abc"), Value::integer(2), Value::integer(2)});
        },
        "bounds");
    expectError(
        [&] { (void)call("UnicodeLength", {Value::string(std::string("\xc0\x80", 2))}); },
        "UTF-8");
    expectError(
        [&] { (void)call("Absolute", {Value::integer(std::numeric_limits<i32>::min())}); },
        "overflow");
    expectError([&] { (void)call("Root", {Value::floating(-1)}); }, "non-negative");
    expectError([&] { (void)call("Power", {Value::floating(1e308), Value::floating(2)}); },
                "finite");
    expectError(
        [&] { (void)call("Clamp", {Value::integer(0), Value::integer(2), Value::integer(1)}); },
        "lower bound");
    expectError([&] { (void)call("FailAssert"); }, "intentional test failure");
    check(std::get<i64>(call("VerifyRuntime").data) == 3,
          "VM remained usable after native failures");
    Runtime moved = std::move(vm);
    expectError([&] { (void)vm.module(); }, "moved from");
    check(std::get<i64>(moved.call("VerifyRuntime").data) == 3,
          "moving runtime invalidated service references");

    Module invalid;
    Type boolean;
    boolean.kind = TypeKind::kBool;
    Type string;
    string.kind = TypeKind::kString;
    const auto boolType = invalid.addType(boolean), stringType = invalid.addType(string);
    invalid.externs.push_back(
        {ExternId{0}, invalid.internString("Text.Length"), boolType, {stringType}});
    Runtime bad(std::move(invalid));
    expectError([&] { bindStandardLibrary(bad, {&output}); }, "signature mismatch");
    std::cout << "source extern, standard library and host lifecycle passed\n";
}
