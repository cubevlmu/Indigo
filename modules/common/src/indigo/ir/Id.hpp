/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/Common.hpp>

#include <functional>
#include <limits>

namespace indigo {

    template <typename Tag> struct Id final
    {
        static constexpr u32 Invalid = std::numeric_limits<u32>::max();
        u32 value = Invalid;

        constexpr Id() noexcept = default;
        constexpr explicit Id(u32 value) noexcept : value(value)
        {
        }
        constexpr bool valid() const noexcept
        {
            return value != Invalid;
        }
        explicit constexpr operator bool() const noexcept
        {
            return valid();
        }
        auto operator<=>(const Id&) const = default;
    };

    struct StringTag;
    struct TypeTag;
    struct ConstantTag;
    struct FunctionTag;
    struct ExternTag;
    struct GlobalTag;
    struct BlockTag;
    struct RegisterTag;
    struct DatabaseTag;
    struct SchemaTag;
    struct TableTag;
    struct FieldTag;
    struct DbPlanTag;
    struct DbExprTag;
    struct DbSourceTag;

    using StringId = Id<StringTag>;
    using TypeId = Id<TypeTag>;
    using ConstantId = Id<ConstantTag>;
    using FunctionId = Id<FunctionTag>;
    using ExternId = Id<ExternTag>;
    using GlobalId = Id<GlobalTag>;
    using BlockId = Id<BlockTag>;
    using RegisterId = Id<RegisterTag>;
    using DatabaseId = Id<DatabaseTag>;
    using SchemaId = Id<SchemaTag>;
    using TableId = Id<TableTag>;
    using FieldId = Id<FieldTag>;
    using DbPlanId = Id<DbPlanTag>;
    using DbExprId = Id<DbExprTag>;
    using DbSourceId = Id<DbSourceTag>;

} // namespace indigo

namespace std {
    template <typename Tag> struct hash<indigo::Id<Tag>>
    {
        std::size_t operator()(indigo::Id<Tag> id) const noexcept
        {
        return std::hash<indigo::u32>{}(id.value);
        }
    };
} // namespace std
