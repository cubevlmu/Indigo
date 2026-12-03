/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/runtime/detail/Transactions.hpp>
#include <indigo/runtime/detail/TypeSystem.hpp>

namespace indigo {

    class DatabaseExecutor final
    {
    public:
        DatabaseExecutor(const Module& module, TypeSystem& types, Heap& heap)
            : m_module(module), m_types(types), m_heap(heap)
        {
        }
        void bind(std::string_view name, std::shared_ptr<DatabaseConnection> connection);
        void applySchema(std::string_view name);
        Value execute(DbPlanId id, std::span<const Value> arguments,
            const ExecutionControl* control);
        void begin(DatabaseId id);
        void commit()
        {
            m_transactions.commit();
        }
        void rollback()
        {
            m_transactions.rollback();
        }
        Transactions& transactions() noexcept
        {
            return m_transactions;
        }

    private:
        const Module& m_module;
        TypeSystem& m_types;
        Heap& m_heap;
        std::unordered_map<u32, std::shared_ptr<DatabaseConnection>> m_connections;
        std::unordered_map<std::uint64_t, SqlCommand> m_sqlCache;
        Transactions m_transactions;
        DatabaseConnection& connection(DatabaseId id) const;
        const SqlCommand& command(DbPlanId id, SqlDialect dialect);
    };

} // namespace indigo
