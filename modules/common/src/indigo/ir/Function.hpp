/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/SourceSpan.hpp>
#include <indigo/ir/Id.hpp>

#include <optional>
#include <variant>

namespace indigo {

    enum class Opcode : u16
    {
        kConst,
        kMove,

        kAdd,
        kSub,
        kMul,
        kDiv,
        kRem,
        kNeg,
        kLogicalNot,
        kCmpEq,
        kCmpNe,
        kCmpLt,
        kCmpLe,
        kCmpGt,
        kCmpGe,
        kLogicalAnd,
        kLogicalOr,

        kConvert,

        kCall,
        kCallExtern,

        kNewObject,
        kGetField,
        kSetField,

        kNewArray,
        kArrayLength,
        kArrayGet,
        kArraySet,
        kArrayAppend,
        kArrayRemoveAt,
        kArrayClear,

        kGlobalGet,
        kGlobalSet,

        kDbQuery,
        kDbExec,

        kTxBegin,
        kTxCommit,
        kTxRollback,
    };

    enum class ConversionOp : u8
    {
        kNone,
        kSignExtend,
        kZeroExtend,
        kTruncate,
        kIntToFloat,
        kFloatToInt,
        kIntToDecimal,
        kDecimalToInt,
        kFloatExtend,
        kFloatTruncate,
        kNullableWrap,
        kEnumToUnderlying,
        kUnderlyingToEnum,
    };

    struct Instruction final
    {
        Opcode opcode = Opcode::kMove;
        RegisterId result; // invalid for side-effect-only instructions
        TypeId resultType; // invalid when result is invalid
        std::vector<RegisterId> operands;
        u32 reference = 0; // opcode-specific ID: const/function/field/plan/global/database
        ConversionOp conversion = ConversionOp::kNone;
        SourceSpan source{};
    };

    struct BlockParameter final
    {
        RegisterId reg;
        TypeId type;
    };

    struct BranchTerminator final
    {
        BlockId target;
        std::vector<RegisterId> arguments;
    };

    struct CondBranchTerminator final
    {
        RegisterId condition;
        BlockId trueTarget;
        std::vector<RegisterId> trueArguments;
        BlockId falseTarget;
        std::vector<RegisterId> falseArguments;
    };

    struct ReturnTerminator final
    {
        std::optional<RegisterId> value;
    };

    struct ThrowTerminator final
    {
        RegisterId value;
    };
    struct UnreachableTerminator final
    {
    };

    using Terminator = std::variant<std::monostate,
        BranchTerminator,
        CondBranchTerminator,
        ReturnTerminator,
        ThrowTerminator,
        UnreachableTerminator>;

    struct BasicBlock final
    {
        BlockId id;
        std::vector<BlockParameter> parameters;
        std::vector<Instruction> instructions;
        Terminator terminator;
    };

    struct FunctionParameter final
    {
        StringId name;
        RegisterId reg;
        TypeId type;
    };

    struct Function final
    {
        FunctionId id;
        StringId name;
        TypeId returnType; // Unit for no-value functions.
        bool isInit = false;
        bool isExtern = false;
        std::vector<FunctionParameter> parameters;
        std::vector<TypeId> registerTypes; // index == RegisterId.value
        std::vector<BasicBlock> blocks;
        BlockId entry;
    };

} // namespace indigo
