/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/detail/TypeSystem.hpp>

#include <optional>
#include <span>

namespace indigo {

  class RegisterFrame final
  {
  public:
    RegisterFrame(const Function& function, TypeSystem& types,
      std::span<const Value> arguments);
    Value get(RegisterId reg) const;
    void set(RegisterId reg, Value value);
    BlockId branch(BlockId target,
      const std::vector<RegisterId>& arguments);

  private:
    const Function& m_function;
    TypeSystem& m_types;
    std::vector<std::optional<Value>> m_values;
  };

} // namespace indigo
