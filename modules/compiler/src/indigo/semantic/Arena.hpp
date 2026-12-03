/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <memory_resource>
#include <utility>

namespace indigo {

    class SemanticArena final
    {
    public:
        explicit SemanticArena(std::pmr::memory_resource* upstream = std::pmr::get_default_resource())
            : m_resource(upstream)
        {
        }

        SemanticArena(const SemanticArena&) = delete;
        SemanticArena& operator=(const SemanticArena&) = delete;

        std::pmr::memory_resource* resource() noexcept
        {
            return &m_resource;
        }

        template <typename T, typename... Args> T* make(Args &&...args)
        {
            std::pmr::polymorphic_allocator<T> allocator(&m_resource);
            T* ptr = allocator.allocate(1);
            std::construct_at(ptr, std::forward<Args>(args)...);
            return ptr;
        }

    private:
        std::pmr::monotonic_buffer_resource m_resource;
    };

} // namespace indigo
