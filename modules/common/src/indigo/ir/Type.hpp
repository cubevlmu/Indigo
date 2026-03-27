/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Id.hpp>

#include <vector>

namespace indigo {

    enum class TypeKind : u8
    {
        kUnit,
        kBool,
        kChar,
        kInt32,
        kInt64,
        kUInt32,
        kUInt64,
        kFloat32,
        kFloat64,
        kDecimal,
        kString,
        kBytes,
        kDate,
        kTime,
        kDateTime,
        kNullable,
        kArray,
        kStruct,
        kTable,
        kEnum,
        kRecord,
        kNull,
    };

    struct RecordField final 
    {
        StringId name;
        TypeId type;
    };

    struct Type final 
    {
        TypeKind kind = TypeKind::kUnit;
        TypeId element;                  // Nullable / Array
        TypeId underlying;               // Enum backing type
        StringId name;                   // Named aggregate type, optional for primitives
        u32 sourceSymbolId = 0;          // Debug/provenance only; not semantic identity.
        std::vector<RecordField> fields; // Record only.
    };

    bool isReferenceType(const Type& type) noexcept;
    bool isNumericType(const Type& type) noexcept;

} // namespace indigo
