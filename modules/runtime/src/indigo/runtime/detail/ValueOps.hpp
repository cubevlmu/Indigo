/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Module.hpp>
#include <indigo/runtime/Error.hpp>
#include <indigo/runtime/Value.hpp>

namespace indigo 
{
    using Kind = TypeKind;
    using Op = Opcode;

    [[noreturn]] void fail(const std::string& message);
    const Type& typeOf(const Module& module, TypeId id);
    TypeId baseType(const Module& module, TypeId id);
    bool isSigned(Kind kind);
    bool isUnsigned(Kind kind);
    bool isFloat(Kind kind);
    i64 asSigned(const Value& value);
    u64 asUnsigned(const Value& value);
    double asFloat(const Value& value);
    bool asBool(const Value& value);
    std::size_t arrayIndex(const Value& value);
    std::shared_ptr<ArrayData> arrayOf(const Value& value);
    std::shared_ptr<ObjectData> objectOf(const Value& value);
    bool compareNumeric(const Value& left, const Value& right, Op op);
    bool equality(const Value& left, const Value& right);
    Value arithmetic(Op op, const Value& left, const Value& right, Kind target, TypeId type);
    bool boolCompare(Op op, bool equal);
} // namespace indigo
