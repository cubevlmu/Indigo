/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Module.hpp"

#include <gtest/gtest.h>

using namespace indigo;

namespace indigo {

TEST(Binary, EmptyModuleRoundTrip)
{
    Module module;
    const auto bytes = serialize(module);
    const auto result = deserialize(bytes);

    ASSERT_TRUE(result.ok());
    EXPECT_EQ(bytes[5], 0u);
    EXPECT_TRUE(result.module.exports.empty());
    EXPECT_EQ(result.module.formatMajor, module.formatMajor);
    EXPECT_EQ(result.module.formatMinor, module.formatMinor);
}

TEST(Binary, DebugSpansCanBeStripped)
{
    Module module;
    Type type;
    type.kind = TypeKind::kUnit;
    const auto typeId = module.addType(type);
    const auto functionId = createFunction(module, "f", typeId);
    FunctionBuilder builder(module, functionId);
    Constant constant;
    Type boolean;
    boolean.kind = TypeKind::kBool;
    constant.type = module.addType(boolean);
    constant.value = true;
    const auto constantId = module.addConstant(constant);
    builder.emit(builder.function().entry, Opcode::kConst, constant.type, {}, constantId.value);
    builder.setReturn(builder.function().entry, std::nullopt);
    builder.function().blocks[0].instructions[0].source.begin.offset = 42;

    const auto release = deserialize(serialize(module));
    const auto debug =
        deserialize(serialize(module, WriteOptions{true}));

    ASSERT_TRUE(release.ok());
    ASSERT_TRUE(debug.ok());
    EXPECT_EQ(release.module.functions[0].blocks[0].instructions[0].source.begin.offset, 0u);
    EXPECT_EQ(debug.module.functions[0].blocks[0].instructions[0].source.begin.offset, 42u);
}

TEST(Binary, ContractRejectsInvalidExportsBeforeWriting)
{
    Module module;
    const auto unit = module.addType(Type{.kind = TypeKind::kUnit});
    const auto id = createFunction(module, "Ping", unit);
    FunctionBuilder builder(module, id);
    builder.setReturn(builder.function().entry);
    module.exports.push_back({module.internString("Api.Ping"), id, module.internString("Api"), {}});
    const auto original = module;
    EXPECT_NO_THROW((void)serialize(module));
    module.exports.front().function = FunctionId{42};
    EXPECT_THROW((void)serialize(module), std::invalid_argument);
    module = original;
    module.functions.front().isInit = true;
    EXPECT_THROW((void)serialize(module), std::invalid_argument);
    module = original;
    const auto duplicate = module.exports.front();
    module.exports.push_back(duplicate);
    EXPECT_THROW((void)serialize(module), std::invalid_argument);
    module = original;
    const auto array = module.addType(Type{.kind = TypeKind::kArray, .element = unit});
    FunctionBuilder(module, id).addParameter("items", array);
    EXPECT_THROW((void)serialize(module), std::invalid_argument);
}

TEST(Binary, ContractRejectsInvalidMetadataWithValidChecksum)
{
    Module module;
    const auto unit = module.addType(Type{.kind = TypeKind::kUnit});
    const auto id = createFunction(module, "Ping", unit);
    FunctionBuilder builder(module, id);
    builder.setReturn(builder.function().entry);
    module.exports.push_back({module.internString("Api.Ping"), id, module.internString("Api"), {2, 3, 4}});
    const auto valid = serialize(module);
    const auto decoded = deserialize(valid);
    ASSERT_TRUE(decoded.ok());
    ASSERT_EQ(decoded.module.exports.size(), 1u);
    EXPECT_EQ(decoded.module.exports.front().moduleVersion, (ModuleVersion{2, 3, 4}));

    const auto readU32 = [&](std::size_t offset) {
        u32 value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value |= static_cast<u32>(valid.at(offset + i)) << (8 * i);
        return value;
    };
    std::size_t entry = readU32(16);
    const auto kind = static_cast<u16>(SectionKind::kContract);
    while (entry < valid.size() && valid.at(entry) != kind)
        entry += DirectoryEntrySize;
    ASSERT_LT(entry, valid.size());
    const auto offset = readU32(entry + 4);
    const auto size = readU32(entry + 8);
    const auto reject = [&](std::size_t index, u8 byte, std::string_view message) {
        auto corrupt = valid;
        corrupt.at(index) = byte;
        const auto crc = crc32(std::span<const u8>(corrupt).subspan(HeaderSize));
        for (unsigned i = 0; i < 4; ++i)
            corrupt[20 + i] = static_cast<u8>(crc >> (8 * i));
        const auto errors = verify(corrupt);
        ASSERT_FALSE(errors.empty());
        EXPECT_NE(errors.front().message.find(message), std::string::npos) << errors.front().message;
    };
    reject(5, 0, "Contract presence");
    reject(entry + 2, 0, "must be critical");
    reject(entry + 12, 255, "export count");
    reject(offset, 2, "schema version");
    reject(offset + size - 1, 90, "invalid function reference");
}

TEST(Binary, VerifyRejectsCorruption)
{
    Module module;
    auto bytes = serialize(module);
    ASSERT_FALSE(bytes.empty());

    bytes[0] = 'X';
    EXPECT_FALSE(verify(bytes).empty());
}

} // namespace indigo
