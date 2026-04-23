/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>

#include <string>
#include <string_view>
#include <unordered_map>

namespace indigo {

  class TypeChecker final
  {
  public:
    explicit TypeChecker(SemanticContext& context) : m_context(context)
    {
    }

    bool checkAll();

  private:
    struct FlowState
    {
      std::unordered_map<Symbol*, SemanticType*> narrowed;
    };

    enum class VisitState : u8
    {
      kUnseen,
      kChecking,
      kDone,
    };

    SemanticContext& m_context;
    std::unordered_map<VariableSymbol*, VisitState> m_globalStates;
    u32 m_queryDepth = 0;

    void checkModuleFile(const AstModule& syntax, ModuleSymbol& module);
    void checkDeclaration(const Decl& declaration, ModuleSymbol& module);
    void checkDatabase(const DatabaseDecl& declaration, ModuleSymbol& module);
    void checkTable(const TableDecl& declaration, TableSymbol& table, ModuleSymbol& module);
    void checkStruct(const StructDecl& declaration,
      StructSymbol& symbol,
      ModuleSymbol& module);
    void checkEnum(const EnumDecl& declaration, EnumSymbol& symbol, ModuleSymbol& module);
    void checkFunction(const FuncDecl& declaration,
      FunctionSymbol& function,
      ModuleSymbol& module);
    void checkGlobal(VariableSymbol& symbol, ModuleSymbol& module);

    void checkBlock(const BlockStmt& block,
      FunctionSymbol* function,
      ModuleSymbol& module,
      FlowState state);
    void checkStatement(const Stmt& statement,
      FunctionSymbol* function,
      ModuleSymbol& module,
      FlowState& state);

    SemanticType* checkExpression(const Expr* expression,
      ModuleSymbol& module,
      FlowState& state,
      SemanticType* expected = nullptr);
    SemanticType* checkLiteral(const LiteralExpr& expression, SemanticType* expected);
    SemanticType* checkIdentifier(const IdentifierExpr& expression,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkUnary(const UnaryExpr& expression,
      ModuleSymbol& module,
      FlowState& state,
      SemanticType* expected);
    SemanticType* checkBinary(const BinaryExpr& expression, ModuleSymbol& module, FlowState& state);
    SemanticType* checkAssignment(const AssignmentExpr& expression,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkCall(const CallExpr& expression, ModuleSymbol& module, FlowState& state);
    SemanticType* checkMember(const MemberExpr& expression, ModuleSymbol& module, FlowState& state);
    SemanticType* checkIndex(const IndexExpr& expression, ModuleSymbol& module, FlowState& state);
    SemanticType* checkNewObject(const NewObjectExpr& expression,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkNewArray(const NewArrayExpr& expression,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkAnonymousObject(const AnonymousObjectExpr& expression,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkQuery(const QueryExpr& expression, ModuleSymbol& module, FlowState& state);

    SemanticType* checkArrayMethodCall(const CallExpr& expression,
      const MemberExpr& member,
      SemanticType* objectType,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkBuiltinCall(const CallExpr& expression,
      BuiltinSymbol& builtin,
      ModuleSymbol& module,
      FlowState& state);
    SemanticType* checkFunctionCall(const CallExpr& expression,
      FunctionSymbol& function,
      ModuleSymbol& module,
      FlowState& state);

    SemanticType* assignmentTargetType(const Expr* target,
      ModuleSymbol& module,
      FlowState& state,
      bool diagnose = true);
    bool requireConvertible(const Expr& expression,
      SemanticType* source,
      SemanticType* target,
      SourceSpan span);
    bool requireBoolean(const Expr* expression, ModuleSymbol& module, FlowState& state);

    SemanticType* symbolValueType(Symbol* symbol,
      ModuleSymbol& module,
      const FlowState& state);
    SemanticType* enumMemberType(EnumMemberSymbol& member) const;
    SemanticType* typeFromTypeSymbol(Symbol* symbol) const;
    SemanticType* builtinType(std::string_view name) const;
    FieldSymbol* lookupField(SemanticType* type, std::string_view name) const;

    bool isNumeric(SemanticType* type) const;
    bool isInteger(SemanticType* type) const;
    bool isSignedInteger(SemanticType* type) const;
    bool isUnsignedInteger(SemanticType* type) const;
    bool isImplicitlyConvertible(SemanticType* source, SemanticType* target) const;
    bool isExplicitlyConvertible(SemanticType* source, SemanticType* target) const;
    SemanticType* commonNumericType(SemanticType* left, SemanticType* right) const;
    SemanticType* arithmeticResult(BinaryOp op, SemanticType* left, SemanticType* right) const;
    bool equalityComparable(SemanticType* left, SemanticType* right) const;
    bool relationalComparable(SemanticType* left, SemanticType* right) const;

    SemanticType* makeNullable(SemanticType* type);
    SemanticType* unwrapNullable(SemanticType* type) const;
    bool isNullable(SemanticType* type) const;
    bool isError(SemanticType* type) const;
    bool isNoValue(SemanticType* type) const;

    void deriveNarrowing(const Expr* condition, bool truth, FlowState& state);
    void clearNarrowingForTarget(const Expr* target, FlowState& state);

    std::string typeName(SemanticType* type) const;
    bool integerLiteralFits(const LiteralExpr& expression, SemanticType* target) const;
    SemanticType* inferIntegerLiteral(const LiteralExpr& expression) const;

    void recordType(const Expr& expression, SemanticType* type);
    void recordConversion(const Expr& expression, SemanticType* source, SemanticType* target);
  };

} // namespace indigo
