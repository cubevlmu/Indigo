/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/detail/DatabaseExecutor.hpp>
#include <indigo/runtime/detail/ExecutionBudget.hpp>

#include <functional>

namespace indigo {

    class VirtualMachine final
    {
    public:
        using ExternCallback = std::function<Value(std::span<const Value>)>;
        VirtualMachine(const Module& module, TypeSystem& types, Heap& heap,
            DatabaseExecutor& database);
        void bindExtern(std::string_view name, ExternCallback callback);
        void resetBudget()
        {
            m_budget.reset();
        }
        void setExecutionControl(const ExecutionControl* control)
        {
            m_budget.control = control;
        }
        void setInstructionBudget(std::size_t limit)
        {
            m_budget.setLimit(limit);
        }
        Value runFunction(FunctionId id, std::span<const Value> arguments);

    private:
        const Module& m_module;
        TypeSystem& m_types;
        Heap& m_heap;
        DatabaseExecutor& m_database;
        std::vector<Value> m_globals;
        std::unordered_map<u32, ExternCallback> m_externs;
        ExecutionBudget m_budget;
    };

} // namespace indigo
