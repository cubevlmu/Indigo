/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <stdexcept>
#include <string>
#include <utility>

namespace indigo {

  class RuntimeError : public std::runtime_error
  {
  public:
    explicit RuntimeError(std::string message) : std::runtime_error(std::move(message))
    {
    }
  };

} // namespace indigo
