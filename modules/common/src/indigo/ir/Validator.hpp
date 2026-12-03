/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */
/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once
#include <indigo/Common.hpp>
#include <indigo/ir/Module.hpp>
#include <string>
#include <vector>

namespace indigo {

  struct ValidationIssue final
  {
    std::string message;
    FunctionId function;
    BlockId block;
  };

  class Validator final
  {
  public:
    std::vector<ValidationIssue> validate(const Module& module) const;

  private:
    void validateFunction(const Module& module,
      const Function& fn,
      std::vector<ValidationIssue>& issues) const;
  };

} // namespace indigo
