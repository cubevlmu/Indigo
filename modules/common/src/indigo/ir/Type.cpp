/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Type.hpp"

namespace indigo {

    bool isReferenceType(const Type& type) noexcept 
    {
        switch (type.kind) {
        case TypeKind::kString:
        case TypeKind::kBytes:
        case TypeKind::kArray:
        case TypeKind::kStruct:
        case TypeKind::kTable:
        case TypeKind::kRecord:
            return true;
        default:
            return false;
        }
    }

    bool isNumericType(const Type& type) noexcept
    {
        switch (type.kind) {
        case TypeKind::kInt32:
        case TypeKind::kInt64:
        case TypeKind::kUInt32:
        case TypeKind::kUInt64:
        case TypeKind::kFloat32:
        case TypeKind::kFloat64:
        case TypeKind::kDecimal:
            return true;
        default:
            return false;
        }
    }

} // namespace indigo
