/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once
#include <indigo/Common.hpp>
#include <indigo/ir/Module.hpp>
#include <span>
#include <string_view>

namespace indigo
{

  class FunctionBuilder final
  {
  public:
    FunctionBuilder(Module& module, FunctionId function);

    Function& function() noexcept
    {
      return m_function;
    }
    RegisterId makeRegister(TypeId type);
    BlockId makeBlock();
    RegisterId addBlockParameter(BlockId block, TypeId type);
    RegisterId addParameter(std::string_view name, TypeId type);

    RegisterId emit(BlockId block,
      Opcode opcode,
      TypeId resultType,
      std::span<const RegisterId> operands = {},
      u32 reference = 0,
      ConversionOp conversion = ConversionOp::kNone,
      SourceSpan source = {});

    void emitVoid(BlockId block,
      Opcode opcode,
      std::span<const RegisterId> operands = {},
      u32 reference = 0,
      SourceSpan source = {});

    void setBranch(BlockId block, BlockId target, std::span<const RegisterId> args = {});
    void setCondBranch(BlockId block,
      RegisterId condition,
      BlockId trueTarget,
      std::span<const RegisterId> trueArgs,
      BlockId falseTarget,
      std::span<const RegisterId> falseArgs);
    void setReturn(BlockId block, std::optional<RegisterId> value = std::nullopt);
    void setThrow(BlockId block, RegisterId value);
    void setUnreachable(BlockId block);

  private:
    Module& m_module;
    Function& m_function;

    BasicBlock& block(BlockId id);
  };

  FunctionId createFunction(Module& module,
    std::string_view name,
    TypeId returnType,
    bool isInit = false);

} // namespace indigo
