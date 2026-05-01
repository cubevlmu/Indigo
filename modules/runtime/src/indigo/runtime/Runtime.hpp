/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Binary.hpp>
#include <indigo/runtime/database/Connection.hpp>
#include <indigo/runtime/Heap.hpp>

#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace indigo {

  struct RuntimeState;


  // Single-threaded host facade. Value shared handles remain valid roots while
  // the host holds them. A Runtime may be moved, but not entered recursively.
  class Runtime final
  {
  public:
    using ExternCallback = std::function<Value(std::span<const Value>)>;
    static Runtime load(std::span<const u8> bytes);
    explicit Runtime(Module verifiedModule);
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Runtime(Runtime&&) noexcept;
    Runtime& operator=(Runtime&&) noexcept;

    const Module& module() const;
    void bindDatabase(std::string_view name, std::shared_ptr<DatabaseConnection> connection);
    void bindExtern(std::string_view qualifiedName, ExternCallback callback);
    void applySchema(std::string_view databaseName);
    void initialize();
    Value call(std::string_view name, std::span<const Value> args = {});
    // Internal host dispatch for callers that already resolved a validated target.
    Value call(FunctionId id, std::span<const Value> args = {},
      const ExecutionControl* control = nullptr);
    void setInstructionBudget(std::size_t maxInstructions);
    CollectionStats collectGarbage();
    Heap& heap();

  private:
    std::unique_ptr<RuntimeState> m_state;
    RuntimeState& state() const;
    static Value invoke(RuntimeState& state, FunctionId id,
      std::span<const Value> arguments, const ExecutionControl* control);
  };

} // namespace indigo
