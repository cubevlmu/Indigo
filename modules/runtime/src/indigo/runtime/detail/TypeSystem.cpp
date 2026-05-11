/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/detail/TypeSystem.hpp"
#include "indigo/runtime/detail/ValueOps.hpp"

#include <cmath>
#include <limits>
#include <type_traits>

namespace indigo {

    Value TypeSystem::constant(ConstantId id) const
    {
        if (!id.valid() || id.value >= m_module.constants.size())
            fail("invalid ConstantId");
        const auto& constant = m_module.constants[id.value];
        Value value;
        value.type = constant.type;
        std::visit(
            [&](const auto& payload) {
                using T = std::decay_t<decltype(payload)>;
                if constexpr (std::is_same_v<T, StringId>)
                    value.data = std::string(m_module.string(payload));
                else
                    value.data = payload;
            },
            constant.value);
        return convert(value, constant.type);
    }

    Value TypeSystem::defaultValue(TypeId typeId) const
    {
        const auto& t = typeOf(m_module, typeId);
        switch (t.kind) {
        case Kind::kBool:
            return Value::boolean(false, typeId);
        case Kind::kChar:
        case Kind::kUInt32:
        case Kind::kUInt64:
            return Value::unsignedInteger(0, typeId);
        case Kind::kInt32:
        case Kind::kInt64:
            return Value::integer(0, typeId);
        case Kind::kFloat32:
        case Kind::kFloat64:
            return Value::floating(0.0, typeId);
        case Kind::kDecimal:
            return Value::string("0", typeId);
        case Kind::kString:
            return Value::string("", typeId);
        case Kind::kBytes:
            return Value::bytes({}, typeId);
        case Kind::kEnum: {
            auto value = defaultValue(t.underlying);
            value.type = typeId;
            return value;
        }
        case Kind::kArray:
            return Value{ m_heap.makeArray(), typeId };
        default:
            return Value::null(typeId);
        }
    }

    Value TypeSystem::convert(const Value& source, TypeId target) const
    {
        const auto& original = typeOf(m_module, target);
        if (source.isNull()) {
            if (original.kind == Kind::kNull || original.kind == Kind::kUnit ||
                original.kind == Kind::kNullable)
                return Value::null(target);
            fail("null value used as non-nullable IR type");
        }
        const Kind kind = typeOf(m_module, baseType(m_module, target)).kind;
        Value out = source;
        out.type = target;
        if (kind == Kind::kBool) {
            if (auto p = std::get_if<bool>(&source.data))
                out.data = *p;
            else if (std::holds_alternative<i64>(source.data) ||
                std::holds_alternative<u64>(source.data))
                out.data = (std::holds_alternative<i64>(source.data) ? std::get<i64>(source.data) != 0
                    : std::get<u64>(source.data) != 0);
            else
                fail("cannot convert value to bool");
        }
        else if (isSigned(kind)) {
            i64 value = 0;
            if (auto p = std::get_if<double>(&source.data)) {
                if (!std::isfinite(*p) || *p < static_cast<double>(std::numeric_limits<i64>::min()) ||
                    *p >= 9223372036854775808.0)
                    fail("float to integer out of range");
                value = static_cast<i64>(*p);
            }
            else
                value = asSigned(source);
            if (kind == Kind::kInt32 &&
                (value < std::numeric_limits<i32>::min() || value > std::numeric_limits<i32>::max()))
                fail("i32 conversion overflow");
            out.data = value;
        }
        else if (isUnsigned(kind)) {
            u64 value = 0;
            if (auto p = std::get_if<double>(&source.data)) {
                if (!std::isfinite(*p) || *p < 0 || *p >= 18446744073709551616.0)
                    fail("float to unsigned integer out of range");
                value = static_cast<u64>(*p);
            }
            else
                value = asUnsigned(source);
            if ((kind == Kind::kUInt32 || kind == Kind::kChar) &&
                value > std::numeric_limits<u32>::max())
                fail("u32 conversion overflow");
            if (kind == Kind::kChar && (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)))
                fail("char value is not a Unicode scalar");
            out.data = value;
        }
        else if (isFloat(kind)) {
            double value = asFloat(source);
            if (kind == Kind::kFloat32)
                value = static_cast<float>(value);
            out.data = value;
        }
        else if (kind == Kind::kDecimal) {
            if (std::holds_alternative<std::string>(source.data))
                return out;
            if (std::holds_alternative<i64>(source.data) || std::holds_alternative<u64>(source.data)) {
                out.data = formatValue(source);
            }
            else if (std::holds_alternative<double>(source.data)) {
                out.data = formatValue(source);
            }
            else
                fail("unsupported decimal conversion");
        }
        else if (kind == Kind::kString || kind == Kind::kDate || kind == Kind::kTime ||
            kind == Kind::kDateTime) {
            if (!std::holds_alternative<std::string>(source.data))
                fail("expected text value");
        }
        else if (kind == Kind::kBytes) {
            if (!std::holds_alternative<Value::Bytes>(source.data))
                fail("expected byte array");
        }
        else if (kind == Kind::kArray) {
            if (!std::holds_alternative<std::shared_ptr<ArrayData>>(source.data))
                fail("expected array");
        }
        else if (kind == Kind::kTable) {
            auto obj = std::get_if<std::shared_ptr<ObjectData>>(&source.data);
            if (!obj || !*obj)
                fail("expected table entity");
            bool found = false;
            const auto actualType = baseType(m_module, target);
            for (const auto& table : m_module.tables) {
                if (table.entityType == actualType) {
                    found = true;
                    if ((*obj)->table != table.id)
                        fail("table entity has incorrect TableId");
                    break;
                }
            }
            if (!found)
                fail("table type has no matching SchemaIR table");
        }
        else if (kind == Kind::kRecord) {
            if (!std::holds_alternative<std::shared_ptr<RecordData>>(source.data))
                fail("expected record");
        }
        else {
            fail("conversion to this IR type is not yet implemented");
        }
        return out;
    }

    bool TypeSystem::accepts(const Value& value, TypeId type) const
    {
        try {
            (void)convert(value, type);
            return true;
        }
        catch (const RuntimeError&) {
            return false;
        }
    }

} // namespace indigo
