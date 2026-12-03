/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Id.hpp>

#include <optional>
#include <vector>

namespace indigo
{

    enum class DbPlanKind : u8
    {
        kSelect,
        kInsert,
        kUpdate,
        kDelete
    };

    enum class DbJoinKind : u8
    {
        kBase,
        kInner,
        kLeft
    };

    enum class DbResultMode : u8
    {
        kMany,
        kFirst,
        kSingle,
        kCount,
        kExists,
        kAffectedRows
    };

    enum class DbExprKind : u8
    {
        kParameter,
        kParameterField,
        kConstant,
        kColumn,
        kOuterColumn,
        kUnary,
        kBinary,
        kAggregate,
        kConvert,
        kSubquery,
    };

    enum class DbUnaryOp : u8
    {
        kNegate,
        kLogicalNot,
        kIsNull,
        kIsNotNull
    };

    enum class DbBinaryOp : u8
    {
        kAdd,
        kSub,
        kMul,
        kDiv,
        kRem,
        kEq,
        kNe,
        kLt,
        kLe,
        kGt,
        kGe,
        kAnd,
        kOr,
    };

    enum class DbAggregateOp : u8
    {
        kCount,
        kSum,
        kAvg,
        kMin,
        kMax
    };

    enum class DbConversionOp : u8
    {
        kNone,
        kSignExtend,
        kZeroExtend,
        kFloatExtend,
        kIntToFloat,
        kIntToDecimal,
        kNullableWrap,
    };

    enum class DbOrderDirection : u8
    {
        kAsc,
        kDesc
    };
    
    enum class DbProjectionKind : u8
    {
        kEntity,
        kScalar,
        kRecord
    };

    struct DbExpression final
    {
        DbExprId id;
        DbExprKind kind = DbExprKind::kConstant;
        TypeId type;
        std::vector<DbExprId> operands;
        u32 reference = 0;        // parameter/constant/field/plan depending on kind
        DbSourceId source;        // Column / OuterColumn
        u32 correlationDepth = 0; // OuterColumn: 1 == immediate parent query
        DbUnaryOp unary = DbUnaryOp::kLogicalNot;
        DbBinaryOp binary = DbBinaryOp::kEq;
        DbAggregateOp aggregate = DbAggregateOp::kCount;
        DbConversionOp conversion = DbConversionOp::kNone;
    };

    struct DbSource final
    {
        DbSourceId id;
        TableId table;
        DbJoinKind join = DbJoinKind::kBase;
        std::optional<DbExprId> on;
    };

    struct DbOrderItem final
    {
        DbExprId expression;
        DbOrderDirection direction = DbOrderDirection::kAsc;
    };

    struct DbProjectionField final
    {
        StringId name;
        DbExprId expression;
    };

    struct DbProjection final
    {
        DbProjectionKind kind = DbProjectionKind::kEntity;
        DbSourceId source;
        std::optional<DbExprId> scalar;
        std::vector<DbProjectionField> fields;
    };

    struct DbAssignment final
    {
        FieldId field;
        DbExprId value;
    };

    struct DbPlan final
    {
        DbPlanId id;
        DbPlanKind kind = DbPlanKind::kSelect;
        DbResultMode resultMode = DbResultMode::kMany;
        TypeId resultType;
        TableId targetTable; // mutation target; first source for select may mirror it

        std::vector<TypeId> parameterTypes;
        std::vector<DbExpression> expressions;
        std::vector<DbSource> sources;
        std::optional<DbExprId> where;
        std::vector<DbExprId> groupBy;
        std::optional<DbExprId> having;
        std::vector<DbOrderItem> orderBy;
        std::optional<DbExprId> skip;
        std::optional<DbExprId> take;
        DbProjection projection;
        bool distinct = false;

        std::vector<DbAssignment> assignments; // insert/update
    };

} // namespace indigo
