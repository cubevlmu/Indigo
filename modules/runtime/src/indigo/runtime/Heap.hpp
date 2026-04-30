/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/runtime/Value.hpp>

#include <cstddef>
#include <unordered_map>

namespace indigo {

  struct CollectionStats final
  {
    std::size_t examined = 0;
    std::size_t collected = 0;
    std::size_t remaining = 0;
  };

  // Non-moving, single-threaded ARC with traced cycle collection. Shared handles
  // outside the managed graph (including host Values and VM registers) are roots.
  // Weak registration never extends a value's lifetime.
  class Heap final
  {
  public:
    Heap() = default;
    ~Heap();
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    std::shared_ptr<ArrayData> makeArray();
    std::shared_ptr<ObjectData> makeObject();
    std::shared_ptr<RecordData> makeRecord();

    // Use for graphs entering from native code. Repeated edges and cycles are
    // visited once; the native caller retains ownership throughout adoption.
    void adopt(const Value& value);
    CollectionStats collect();
    void collectIfNeeded();
    void collectNoThrow() noexcept;
    void setCollectionThreshold(std::size_t allocations);
    std::size_t liveObjects() const;

  private:
    using WeakObject = std::variant<std::weak_ptr<ArrayData>, std::weak_ptr<ObjectData>,
      std::weak_ptr<RecordData>>;
    std::unordered_map<const void*, WeakObject> m_objects;
    std::size_t m_allocations = 0;
    std::size_t m_threshold = 256;

    void remember(const Value& value);
  };

} // namespace indigo
