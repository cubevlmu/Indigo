/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */


#include "indigo/semantic/Types.hpp"

#include <array>
#include <memory>
#include <memory_resource>

namespace indigo
{

    constexpr std::array kPrimitiveKinds{
        SemanticTypeKind::kBool,
        SemanticTypeKind::kChar,
        SemanticTypeKind::kInt32,
        SemanticTypeKind::kInt64,
        SemanticTypeKind::kUInt32,
        SemanticTypeKind::kUInt64,
        SemanticTypeKind::kFloat32,
        SemanticTypeKind::kFloat64,
        SemanticTypeKind::kDecimal,
        SemanticTypeKind::kString,
        SemanticTypeKind::kBytes,
        SemanticTypeKind::kDate,
        SemanticTypeKind::kTime,
        SemanticTypeKind::kDateTime,
    };

    template <typename T, typename... Args>
    T* arenaMake(std::pmr::memory_resource* mr, Args &&...args)
    {
        std::pmr::polymorphic_allocator<T> alloc(mr);
        T* ptr = alloc.allocate(1);
        std::construct_at(ptr, std::forward<Args>(args)...);
        return ptr;
    }

    TypeRegistry::TypeRegistry(std::pmr::memory_resource* mr)
        : m_primitives(mr), m_nullableTypes(mr), m_arrayTypes(mr), m_mr(mr)
    {

        for (const auto kind : kPrimitiveKinds)
        {
            m_primitives.emplace(kind, arenaMake<PrimitiveType>(m_mr, kind));
        }
    }

    SemanticType* TypeRegistry::primitive(SemanticTypeKind kind) const noexcept
    {
        if (auto it = m_primitives.find(kind); it != m_primitives.end())
        {
            return it->second;
        }
        return nullptr;
    }

    NullableType* TypeRegistry::nullable(SemanticType* inner)
    {
        if (!inner)
        {
            return nullptr;
        }
        if (inner->kind() == SemanticTypeKind::kNullable)
        {
            return static_cast<NullableType*>(inner);
        }
        if (auto it = m_nullableTypes.find(inner); it != m_nullableTypes.end())
        {
            return it->second;
        }

        auto* type = arenaMake<NullableType>(m_mr, inner);
        m_nullableTypes.emplace(inner, type);
        return type;
    }

    ArrayType* TypeRegistry::array(SemanticType* element)
    {
        if (auto it = m_arrayTypes.find(element); it != m_arrayTypes.end())
        {
            return it->second;
        }

        auto* type = arenaMake<ArrayType>(m_mr, element);
        m_arrayTypes.emplace(element, type);
        return type;
    }

    RecordType* TypeRegistry::record()
    {
        return arenaMake<RecordType>(m_mr, m_mr);
    }

} // namespace indigo
