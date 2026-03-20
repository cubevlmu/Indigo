/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Builder.hpp"

#include <stdexcept>

namespace indigo
{

    FunctionId createFunction(Module &module, std::string_view name, TypeId returnType, bool isInit)
    {
        Function fn;
        fn.id = FunctionId{static_cast<u32>(module.functions.size())};
        fn.name = module.internString(name);
        fn.returnType = returnType;
        fn.isInit = isInit;
        module.functions.push_back(std::move(fn));
        return module.functions.back().id;
    }

    FunctionBuilder::FunctionBuilder(Module &module, FunctionId id)
        : m_module(module), m_function(module.functions.at(id.value))
    {
        if (m_function.blocks.empty())
        {
            m_function.entry = makeBlock();
        }
    }

    RegisterId FunctionBuilder::makeRegister(TypeId type)
    {
        const auto id = RegisterId{static_cast<u32>(m_function.registerTypes.size())};
        m_function.registerTypes.push_back(type);
        return id;
    }

    BlockId FunctionBuilder::makeBlock()
    {
        BasicBlock b;
        b.id = BlockId{static_cast<u32>(m_function.blocks.size())};
        m_function.blocks.push_back(std::move(b));
        return m_function.blocks.back().id;
    }

    RegisterId FunctionBuilder::addBlockParameter(BlockId blockId, TypeId type)
    {
        auto reg = makeRegister(type);
        block(blockId).parameters.push_back({reg, type});
        return reg;
    }

    RegisterId FunctionBuilder::addParameter(std::string_view name, TypeId type)
    {
        auto reg = makeRegister(type);
        m_function.parameters.push_back({m_module.internString(name), reg, type});
        return reg;
    }

    RegisterId FunctionBuilder::emit(
        BlockId blockId,
        Opcode opcode,
        TypeId resultType,
        std::span<const RegisterId> operands,
        u32 reference,
        ConversionOp conversion,
        SourceSpan source
    )
    {
        auto result = makeRegister(resultType);
        Instruction inst;
        inst.opcode = opcode;
        inst.result = result;
        inst.resultType = resultType;
        inst.operands.assign(operands.begin(), operands.end());
        inst.reference = reference;
        inst.conversion = conversion;
        inst.source = source;
        block(blockId).instructions.push_back(std::move(inst));
        return result;
    }

    void FunctionBuilder::emitVoid(
        BlockId blockId,
        Opcode opcode,
        std::span<const RegisterId> operands,
        u32 reference,
        SourceSpan source
    )
    {
        Instruction inst;
        inst.opcode = opcode;
        inst.operands.assign(operands.begin(), operands.end());
        inst.reference = reference;
        inst.source = source;
        block(blockId).instructions.push_back(std::move(inst));
    }

    void FunctionBuilder::setBranch(BlockId blockId, BlockId target, std::span<const RegisterId> args)
    {
        BranchTerminator t;
        t.target = target;
        t.arguments.assign(args.begin(), args.end());
        block(blockId).terminator = std::move(t);
    }

    void FunctionBuilder::setCondBranch(
        BlockId blockId,
        RegisterId condition,
        BlockId tt,
        std::span<const RegisterId> ta,
        BlockId ft,
        std::span<const RegisterId> fa
    )
    {
        CondBranchTerminator t;
        t.condition = condition;
        t.trueTarget = tt;
        t.falseTarget = ft;
        t.trueArguments.assign(ta.begin(), ta.end());
        t.falseArguments.assign(fa.begin(), fa.end());
        block(blockId).terminator = std::move(t);
    }

    void FunctionBuilder::setReturn(BlockId blockId, std::optional<RegisterId> value)
    {
        block(blockId).terminator = ReturnTerminator{value};
    }
    void FunctionBuilder::setThrow(BlockId blockId, RegisterId value)
    {
        block(blockId).terminator = ThrowTerminator{value};
    }
    void FunctionBuilder::setUnreachable(BlockId blockId)
    {
        block(blockId).terminator = UnreachableTerminator{};
    }

    BasicBlock &FunctionBuilder::block(BlockId id)
    {
        if (!id.valid() || id.value >= m_function.blocks.size())
            throw std::out_of_range("invalid BlockId");
        return m_function.blocks[id.value];
    }

} // namespace indigo
