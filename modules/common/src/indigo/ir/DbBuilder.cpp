/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/DbBuilder.hpp"

namespace indigo {

    DbPlanId createDbPlan(Module& module, DbPlanKind kind, DbResultMode mode, TypeId resultType)
    {
        DbPlan plan;
        plan.kind = kind;
        plan.resultMode = mode;
        plan.resultType = resultType;
        return module.addDbPlan(std::move(plan));
    }

    DbPlanBuilder::DbPlanBuilder(Module& module, DbPlanId id) : m_module(module), m_planId(id)
    {
        (void)m_module.dbPlans.at(id.value);
    }

    u32 DbPlanBuilder::addParameter(TypeId type)
    {
        plan().parameterTypes.push_back(type);
        return static_cast<u32>(plan().parameterTypes.size() - 1);
    }

    DbSourceId DbPlanBuilder::addSource(TableId table, DbJoinKind join)
    {
        DbSource source;
        source.id = DbSourceId{ static_cast<u32>(plan().sources.size()) };
        source.table = table;
        source.join = join;
        plan().sources.push_back(std::move(source));
        return plan().sources.back().id;
    }

    DbExprId DbPlanBuilder::append(DbExpression expression)
    {
        expression.id = DbExprId{ static_cast<u32>(plan().expressions.size()) };
        plan().expressions.push_back(std::move(expression));
        return plan().expressions.back().id;
    }

    DbExprId DbPlanBuilder::parameter(u32 index, TypeId type)
    {
        // Nested subplans share the root plan's parameter signature. During recursive
        // lowering the child signature is synchronized after the full tree is built,
        // so construction intentionally permits a temporarily out-of-range index.
        DbExpression e;
        e.kind = DbExprKind::kParameter;
        e.type = type;
        e.reference = index;
        return append(std::move(e));
    }
    
    DbExprId DbPlanBuilder::parameterField(u32 parameterIndex, FieldId field, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kParameterField;
        e.type = type;
        e.reference = field.value;
        e.operands = { parameter(parameterIndex, plan().parameterTypes[parameterIndex]) };
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::constant(ConstantId value, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kConstant;
        e.type = type;
        e.reference = value.value;
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::column(DbSourceId source, FieldId field, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kColumn;
        e.type = type;
        e.source = source;
        e.reference = field.value;
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::outerColumn(u32 depth, DbSourceId source, FieldId field, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kOuterColumn;
        e.type = type;
        e.source = source;
        e.reference = field.value;
        e.correlationDepth = depth;
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::subquery(DbPlanId plan, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kSubquery;
        e.type = type;
        e.reference = plan.value;
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::unary(DbUnaryOp op, DbExprId value, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kUnary;
        e.type = type;
        e.unary = op;
        e.operands = { value };
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::binary(DbBinaryOp op, DbExprId left, DbExprId right, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kBinary;
        e.type = type;
        e.binary = op;
        e.operands = { left, right };
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::aggregate(DbAggregateOp op, std::span<const DbExprId> args, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kAggregate;
        e.type = type;
        e.aggregate = op;
        e.operands.assign(args.begin(), args.end());
        return append(std::move(e));
    }

    DbExprId DbPlanBuilder::convert(DbConversionOp op, DbExprId value, TypeId type)
    {
        DbExpression e;
        e.kind = DbExprKind::kConvert;
        e.type = type;
        e.conversion = op;
        e.operands = { value };
        return append(std::move(e));
    }

} // namespace indigo
