/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#pragma once

#include <indigo/Standardlib.hpp>

#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace indigo {

  using Kind = TypeKind;
  class Bindings final
  {
  public:
    struct Type
    {
      Kind kind;
      std::optional<Kind> element;
      constexpr Type(Kind kind, std::optional<Kind> element = {}) : kind(kind), element(element)
      {
      }
    };
    explicit Bindings(Runtime& runtime) : m_runtime(runtime)
    {
    }
    void add(std::string_view name, Type result, std::initializer_list<Type> parameters,
      Runtime::ExternCallback callback);
    void commit();

  private:
    Runtime& m_runtime;
    std::vector<std::pair<std::string, Runtime::ExternCallback>> m_pending;
  };
  void bindMath(Bindings& bindings);
  void bindText(Bindings& bindings);
  void bindTemporal(Bindings& bindings);
  void bindCollections(Bindings& bindings);
  void bindConvert(Bindings& bindings);
  void bindConsole(Bindings& bindings, std::ostream& output);

} // namespace indigo
