/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/ir/Module.hpp>

#include <string>

namespace indigo {

  class TextPrinter final 
  {
  public: 
      std::string print(const Module& module) const;
  };

} // namespace indigo
