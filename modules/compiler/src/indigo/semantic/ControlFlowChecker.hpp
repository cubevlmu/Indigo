/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>

namespace indigo {

  class ControlFlowChecker final
  {
  public:
    explicit ControlFlowChecker(SemanticContext& context) : m_context(context)
    {
    }

    bool checkAll();

  private:
    struct FlowResult
    {
      bool canFallThrough = true;
      bool mayReturn = false;
      bool mayThrow = false;
      bool mayBreak = false;
      bool mayContinue = false;
      bool mayRollback = false;
    };

    struct FlowContext
    {
      u32 loopDepth = 0;
      u32 transactionDepth = 0;
    };

    SemanticContext& m_context;

    void checkModuleFile(const AstModule& syntax, ModuleSymbol& module);
    void checkDeclaration(const Decl& declaration, ModuleSymbol& module);
    void checkFunction(const FuncDecl& declaration, FunctionSymbol& function);

    FlowResult analyzeBlock(const BlockStmt& block, FlowContext context);
    FlowResult analyzeStatement(const Stmt& statement, FlowContext context);
    FlowResult analyzeIf(const IfStmt& statement, FlowContext context);
    FlowResult analyzeFor(const ForStmt& statement, FlowContext context);
    FlowResult analyzeWhile(const WhileStmt& statement, FlowContext context);
    FlowResult analyzeTransaction(const TransactionStmt& statement, FlowContext context);

    bool isStaticallyTrue(const Expr* expression) const;
    static FlowResult mergeAlternatives(const FlowResult& left,
      const FlowResult& right);
    static void accumulateExits(FlowResult& into, const FlowResult& from);
  };

} // namespace indigo
