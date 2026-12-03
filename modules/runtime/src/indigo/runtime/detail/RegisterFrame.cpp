/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/detail/RegisterFrame.hpp"
#include "indigo/runtime/Error.hpp"

namespace indigo {

    RegisterFrame::RegisterFrame(const Function& function, TypeSystem& types,
        std::span<const Value> arguments)
        : m_function(function), m_types(types), m_values(function.registerTypes.size())
    {
        if (arguments.size() != function.parameters.size())
            throw RuntimeError("incorrect argument count");
        for (std::size_t i = 0; i < arguments.size(); ++i)
            set(function.parameters[i].reg, arguments[i]);
    }

    Value RegisterFrame::get(RegisterId reg) const
    {
        if (!reg.valid() || reg.value >= m_values.size() || !m_values[reg.value])
            throw RuntimeError("read of uninitialized/invalid Indigo register");
        return *m_values[reg.value];
    }

    void RegisterFrame::set(RegisterId reg, Value value)
    {
        if (!reg.valid() || reg.value >= m_values.size())
            throw RuntimeError("write to invalid Indigo register");
        m_values[reg.value] = m_types.convert(value, m_function.registerTypes[reg.value]);
    }

    BlockId RegisterFrame::branch(BlockId target,
        const std::vector<RegisterId>& arguments)
    {
        if (!target.valid() || target.value >= m_function.blocks.size())
            throw RuntimeError("invalid branch target");
        const auto& parameters = m_function.blocks[target.value].parameters;
        if (parameters.size() != arguments.size())
            throw RuntimeError("branch parameter count mismatch");
        std::vector<Value> copied;
        copied.reserve(arguments.size());
        for (const auto reg : arguments)
            copied.push_back(get(reg));
        for (std::size_t i = 0; i < copied.size(); ++i)
            set(parameters[i].reg, std::move(copied[i]));
        return target;
    }

} // namespace indigo
