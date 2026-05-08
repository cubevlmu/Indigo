/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/Execution.hpp>

#include <cstddef>

namespace indigo {

    class ExecutionBudget final
    {
    public:
        void setLimit(std::size_t limit)
        {
            m_limit = limit;
        }
        void reset()
        {
            m_remaining = m_limit;
        }
        const ExecutionControl* control = nullptr;
        void consume()
        {
            if (control) control->check();
            if (m_remaining == 0)
                throw RuntimeError("Indigo instruction budget exceeded");
            --m_remaining;
        }
        class Call final
        {
        public:
            explicit Call(ExecutionBudget& budget) : m_budget(budget)
            {
                if (budget.m_depth >= 256)
                    throw RuntimeError("Indigo maximum recursion depth exceeded");
                ++budget.m_depth;
            }
            ~Call()
            {
                --m_budget.m_depth;
            }
            Call(const Call&) = delete;
            Call& operator=(const Call&) = delete;

        private:
            ExecutionBudget& m_budget;
        };

    private:
        std::size_t m_limit = 2'000'000;
        std::size_t m_remaining = 0;
        std::size_t m_depth = 0;
    };

} // namespace indigo
