/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Lowering.hpp>

namespace indigo {

  class SsaFunctionLowerer final
  {
  public:
    SsaFunctionLowerer(LoweringContext& context, std::vector<LoweringIssue>& issues)
      : m_context(context), m_issues(issues)
    {
    }

    bool lower(const FuncDecl& declaration,
      FunctionSymbol& symbol,
      FunctionId function);

  private:
    LoweringContext& m_context;
    std::vector<LoweringIssue>& m_issues;
  };

} // namespace indigo
