/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Module.hpp>
#include <indigo/runtime/Heap.hpp>

namespace indigo {

  class TypeSystem final
  {
  public:
    TypeSystem(const Module& module, Heap& heap) : m_module(module), m_heap(heap)
    {
    }
    Value constant(ConstantId id) const;
    Value defaultValue(TypeId type) const;
    Value convert(const Value& value, TypeId type) const;
    bool accepts(const Value& value, TypeId type) const;

  private:
    const Module& m_module;
    Heap& m_heap;
  };

} // namespace indigo
