/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/Common.hpp>
#include <indigo/ir/Module.hpp>
#include <span>

namespace indigo
{

  class DbPlanBuilder final
  {
  public:
    DbPlanBuilder(Module &module, DbPlanId plan);

    DbPlan &plan() noexcept
    {
      return m_module.dbPlans.at(m_planId.value);
    }
    u32 addParameter(TypeId type);
    DbSourceId addSource(TableId table, DbJoinKind join = DbJoinKind::kBase);

    DbExprId parameter(u32 index, TypeId type);
    DbExprId parameterField(u32 parameterIndex, FieldId field, TypeId type);
    DbExprId constant(ConstantId value, TypeId type);
    DbExprId column(DbSourceId source, FieldId field, TypeId type);
    DbExprId outerColumn(u32 depth, DbSourceId source, FieldId field, TypeId type);
    DbExprId subquery(DbPlanId plan, TypeId type);
    DbExprId unary(DbUnaryOp op, DbExprId value, TypeId type);
    DbExprId binary(DbBinaryOp op, DbExprId left, DbExprId right, TypeId type);
    DbExprId aggregate(DbAggregateOp op, std::span<const DbExprId> args, TypeId type);
    DbExprId convert(DbConversionOp op, DbExprId value, TypeId type);

  private:
    Module &m_module;
    DbPlanId m_planId;
    DbExprId append(DbExpression expression);
  };

  DbPlanId createDbPlan(Module &module,
                                      DbPlanKind kind,
                                      DbResultMode mode,
                                      TypeId resultType);

} // namespace indigo
