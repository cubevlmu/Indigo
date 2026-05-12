/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "indigo/runtime/detail/ValueOps.hpp"

#include <cmath>
#include <limits>

namespace indigo {

    [[noreturn]] void fail(const std::string& what)
    {
        throw RuntimeError(what);
    }

    const Type& typeOf(const Module& m, TypeId id)
    {
        if (!id.valid() || id.value >= m.types.size())
            fail("invalid runtime TypeId");
        return m.types[id.value];
    }

    TypeId baseType(const Module& m, TypeId id)
    {
        for (std::size_t depth = 0; depth <= m.types.size(); ++depth) {
            const auto& t = typeOf(m, id);
            if (t.kind == Kind::kNullable) {
                id = t.element;
                continue;
            }
            if (t.kind == Kind::kEnum) {
                id = t.underlying;
                continue;
            }
            return id;
        }
        fail("cyclic nullable/enum type definition");
    }

    bool isSigned(Kind k)
    {
        return k == Kind::kInt32 || k == Kind::kInt64;
    }
    bool isUnsigned(Kind k)
    {
        return k == Kind::kUInt32 || k == Kind::kUInt64 || k == Kind::kChar;
    }
    bool isFloat(Kind k)
    {
        return k == Kind::kFloat32 || k == Kind::kFloat64;
    }

    // Do not silently accept floats or unsigned values outside the signed range.
    i64 asSigned(const Value& v)
    {
        if (auto p = std::get_if<i64>(&v.data))
            return *p;
        if (auto p = std::get_if<u64>(&v.data)) {
            if (*p > static_cast<u64>(std::numeric_limits<i64>::max()))
                fail("signed integer conversion overflow");
            return static_cast<i64>(*p);
        }
        fail("expected signed/integer value");
    }

    u64 asUnsigned(const Value& v)
    {
        if (auto p = std::get_if<u64>(&v.data))
            return *p;
        if (auto p = std::get_if<i64>(&v.data)) {
            if (*p < 0)
                fail("negative number is not unsigned");
            return static_cast<u64>(*p);
        }
        fail("expected unsigned/integer value");
    }

    double asFloat(const Value& v)
    {
        if (auto p = std::get_if<double>(&v.data))
            return *p;
        if (auto p = std::get_if<i64>(&v.data))
            return static_cast<double>(*p);
        if (auto p = std::get_if<u64>(&v.data))
            return static_cast<double>(*p);
        fail("expected numeric value");
    }

    bool asBool(const Value& v)
    {
        if (auto p = std::get_if<bool>(&v.data))
            return *p;
        fail("expected boolean value");
    }

    std::size_t arrayIndex(const Value& v)
    {
        const auto n = asUnsigned(v);
        if (n > static_cast<u64>(std::numeric_limits<std::size_t>::max()))
            fail("array index overflow");
        return static_cast<std::size_t>(n);
    }

    std::shared_ptr<ArrayData> arrayOf(const Value& value)
    {
        if (auto p = std::get_if<std::shared_ptr<ArrayData>>(&value.data); p && *p)
            return *p;
        fail("array operation on a null or non-array value");
    }
    std::shared_ptr<ObjectData> objectOf(const Value& value)
    {
        if (auto p = std::get_if<std::shared_ptr<ObjectData>>(&value.data); p && *p)
            return *p;
        fail("field operation on a null or non-table value");
    }

    // Portable overflow checks, including MSVC (which has no __int128).
    i64 signedAdd(i64 a, i64 b)
    {
        if ((b > 0 && a > std::numeric_limits<i64>::max() - b) ||
            (b < 0 && a < std::numeric_limits<i64>::min() - b))
            fail("integer addition overflow");
        return a + b;
    }
    i64 signedSub(i64 a, i64 b)
    {
        if ((b < 0 && a > std::numeric_limits<i64>::max() + b) ||
            (b > 0 && a < std::numeric_limits<i64>::min() + b))
            fail("integer subtraction overflow");
        return a - b;
    }
    i64 signedMul(i64 a, i64 b)
    {
        if (a == 0 || b == 0)
            return 0;
        if (a == -1 && b == std::numeric_limits<i64>::min())
            fail("integer multiplication overflow");
        if (b == -1 && a == std::numeric_limits<i64>::min())
            fail("integer multiplication overflow");
        if (a > 0) {
            if ((b > 0 && a > std::numeric_limits<i64>::max() / b) ||
                (b < 0 && b < std::numeric_limits<i64>::min() / a))
                fail("integer multiplication overflow");
        }
        else {
            if ((b > 0 && a < std::numeric_limits<i64>::min() / b) ||
                (b < 0 && a < std::numeric_limits<i64>::max() / b))
                fail("integer multiplication overflow");
        }
        return a * b;
    }

    bool compareNumeric(const Value& a, const Value& b, Op op)
    {
        int cmp = 0;
        if (std::holds_alternative<double>(a.data) || std::holds_alternative<double>(b.data)) {
            const double x = asFloat(a), y = asFloat(b);
            if (std::isnan(x) || std::isnan(y))
                return op == Op::kCmpNe;
            cmp = x < y ? -1 : (x > y ? 1 : 0);
        }
        else if (std::holds_alternative<u64>(a.data) || std::holds_alternative<u64>(b.data)) {
            // Correctly compare signed / unsigned 64-bit integers without floating-point rounding.
            if (auto x = std::get_if<i64>(&a.data); x && *x < 0)
                cmp = -1;
            else if (auto y = std::get_if<i64>(&b.data); y && *y < 0)
                cmp = 1;
            else {
                const auto lhs = asUnsigned(a), rhs = asUnsigned(b);
                cmp = lhs < rhs ? -1 : (lhs > rhs ? 1 : 0);
            }
        }
        else {
            const auto x = asSigned(a), y = asSigned(b);
            cmp = x < y ? -1 : (x > y ? 1 : 0);
        }
        switch (op) {
        case Op::kCmpEq:
            return cmp == 0;
        case Op::kCmpNe:
            return cmp != 0;
        case Op::kCmpLt:
            return cmp < 0;
        case Op::kCmpLe:
            return cmp <= 0;
        case Op::kCmpGt:
            return cmp > 0;
        case Op::kCmpGe:
            return cmp >= 0;
        default:
            fail("invalid compare operator");
        }
    }

    bool equality(const Value& a, const Value& b)
    {
        if (a.isNull() || b.isNull())
            return a.isNull() && b.isNull();
        if (std::holds_alternative<i64>(a.data) || std::holds_alternative<u64>(a.data) ||
            std::holds_alternative<double>(a.data)) {
            if (std::holds_alternative<i64>(b.data) || std::holds_alternative<u64>(b.data) ||
                std::holds_alternative<double>(b.data))
                return compareNumeric(a, b, Op::kCmpEq);
            return false;
        }
        return a.data == b.data;
    }

    Value arithmetic(Op op, const Value& left, const Value& right, Kind target, TypeId type)
    {
        if (target == Kind::kString && op == Op::kAdd) {
            const auto* a = std::get_if<std::string>(&left.data);
            const auto* b = std::get_if<std::string>(&right.data);
            if (!a || !b)
                fail("string addition requires two strings");
            return Value::string(*a + *b, type);
        }
        if (isFloat(target)) {
            const double a = asFloat(left), b = asFloat(right);
            double result = 0;
            switch (op) {
            case Op::kAdd:
                result = a + b;
                break;
            case Op::kSub:
                result = a - b;
                break;
            case Op::kMul:
                result = a * b;
                break;
            case Op::kDiv:
                if (b == 0)
                    fail("division by zero");
                result = a / b;
                break;
            case Op::kRem:
                if (b == 0)
                    fail("division by zero");
                result = std::fmod(a, b);
                break;
            default:
                fail("unsupported arithmetic opcode");
            }
            if (target == Kind::kFloat32)
                result = static_cast<float>(result);
            return Value::floating(result, type);
        }
        if (isUnsigned(target)) {
            const u64 a = asUnsigned(left), b = asUnsigned(right);
            u64 result = 0;
            switch (op) {
            case Op::kAdd:
                if (a > std::numeric_limits<u64>::max() - b)
                    fail("unsigned addition overflow");
                result = a + b;
                break;
            case Op::kSub:
                if (a < b)
                    fail("unsigned subtraction underflow");
                result = a - b;
                break;
            case Op::kMul:
                if (b && a > std::numeric_limits<u64>::max() / b)
                    fail("unsigned multiplication overflow");
                result = a * b;
                break;
            case Op::kDiv:
                if (!b)
                    fail("division by zero");
                result = a / b;
                break;
            case Op::kRem:
                if (!b)
                    fail("division by zero");
                result = a % b;
                break;
            default:
                fail("unsupported arithmetic opcode");
            }
            if ((target == Kind::kUInt32 || target == Kind::kChar) &&
                result > std::numeric_limits<u32>::max())
                fail("u32 arithmetic overflow");
            return Value::unsignedInteger(result, type);
        }
        if (isSigned(target)) {
            const i64 a = asSigned(left), b = asSigned(right);
            i64 result = 0;
            switch (op) {
            case Op::kAdd:
                result = signedAdd(a, b);
                break;
            case Op::kSub:
                result = signedSub(a, b);
                break;
            case Op::kMul:
                result = signedMul(a, b);
                break;
            case Op::kDiv:
                if (!b)
                    fail("division by zero");
                if (a == std::numeric_limits<i64>::min() && b == -1)
                    fail("integer division overflow");
                result = a / b;
                break;
            case Op::kRem:
                if (!b)
                    fail("division by zero");
                if (a == std::numeric_limits<i64>::min() && b == -1)
                    fail("integer division overflow");
                result = a % b;
                break;
            default:
                fail("unsupported arithmetic opcode");
            }
            if (target == Kind::kInt32 &&
                (result < std::numeric_limits<i32>::min() || result > std::numeric_limits<i32>::max()))
                fail("i32 arithmetic overflow");
            return Value::integer(result, type);
        }
        fail("arithmetic on unsupported IR type");
    }

    bool boolCompare(Op op, bool eq)
    {
        return op == Op::kCmpEq ? eq : !eq;
    }

} // namespace indigo
