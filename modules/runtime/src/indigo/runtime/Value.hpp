/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Id.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace indigo {

    struct ArrayData;
    struct ObjectData;
    struct RecordData;

    // A null/Unit value has a monostate payload. Type is the originating IR TypeId
    // where known, and can be unspecified for host-provided values.
    struct Value final
    {
        using Bytes = std::vector<u8>;
        using Payload = std::variant<std::monostate, bool, i64, u64, double, std::string, Bytes,
            std::shared_ptr<ArrayData>, std::shared_ptr<ObjectData>,
            std::shared_ptr<RecordData>>;
        TypeId type;
        Payload data;

        Value() = default;
        explicit Value(Payload value, TypeId typeId = {}) : type(typeId), data(std::move(value))
        {
        }

        static Value null(TypeId typeId = {})
        {
            return Value{ {}, typeId };
        }
        static Value boolean(bool v, TypeId id = {})
        {
            return Value{ v, id };
        }
        static Value integer(i64 v, TypeId id = {})
        {
            return Value{ v, id };
        }
        static Value unsignedInteger(u64 v, TypeId id = {})
        {
            return Value{ v, id };
        }
        static Value floating(double v, TypeId id = {})
        {
            return Value{ v, id };
        }
        static Value string(std::string v, TypeId id = {})
        {
            return Value{ std::move(v), id };
        }
        static Value bytes(Bytes v, TypeId id = {})
        {
            return Value{ std::move(v), id };
        }

        bool isNull() const noexcept
        {
            return std::holds_alternative<std::monostate>(data);
        }
    };

    struct ArrayData final
    {
        std::vector<Value> elements;
    };

    // Database entity, addressed by globally unique SchemaIR FieldId.
    struct ObjectData final
    {
        TableId table;
        std::unordered_map<u32, Value> fields;
    };

    // Anonymous DbIR record projection, addressed by field name.
    struct RecordData final
    {
        std::unordered_map<std::string, Value> fields;
    };

    std::string formatValue(const Value& value);

} // namespace indigo
