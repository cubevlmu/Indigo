/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/semantic/Context.hpp>
#include <indigo/semantic/DatabaseModel.hpp>
#include <unordered_set>

namespace indigo {

  class DatabaseSemanticChecker final
  {
  public:
    explicit DatabaseSemanticChecker(SemanticContext& context) : m_context(context)
    {
    }

    bool checkAll();

  private:
    struct PendingForeignKey
    {
      TableDatabaseInfo* ownerInfo = nullptr;
      DatabaseForeignKeyInfo* foreignKey = nullptr;
      SourceSpan span{};
    };

    SemanticContext& m_context;
    std::vector<PendingForeignKey> m_pendingForeignKeys;
    std::unordered_set<const TableDecl*> m_builtTables;

    void checkModuleFile(const AstModule& syntax, ModuleSymbol& module);
    void checkDeclaration(const Decl& declaration, ModuleSymbol& module);
    void checkDatabase(const DatabaseDecl& declaration, ModuleSymbol& module);
    void checkTable(const TableDecl& declaration, TableSymbol& table, ModuleSymbol& module);
    void checkFunction(const FuncDecl& declaration, ModuleSymbol& module);
    void checkBlock(const BlockStmt& block, ModuleSymbol& module);
    void checkStatement(const Stmt& statement, ModuleSymbol& module);
    void checkExpressionForDatabaseUse(const Expr* expression,
      ModuleSymbol& module,
      bool projectionContext = false);
    void checkQuery(const QueryExpr& query, ModuleSymbol& module);

    TableDatabaseInfo* buildTableInfo(const TableDecl& declaration,
      TableSymbol& table,
      ModuleSymbol& module);

    std::vector<FieldSymbol*> resolveFieldList(
      const std::pmr::vector<Identifier>& names,
      TableSymbol& table,
      SourceSpan span,
      std::string_view purpose);

    FieldSymbol* resolveField(std::string_view name,
      TableSymbol& table,
      SourceSpan span,
      std::string_view purpose);

    TableSymbol* resolveReferencedTable(const QualifiedName& name,
      TableSymbol& currentTable,
      ModuleSymbol& module,
      SourceSpan span);

    DatabaseSymbol* owningDatabase(const TableSymbol& table) const;
    Scope* owningDatabaseScope(const TableSymbol& table) const;
    Scope* owningSchemaScope(const TableSymbol& table) const;

    bool isDatabaseStorable(SemanticType* type) const;
    bool isPortableAutoInteger(SemanticType* type) const;
    bool sameStorageType(SemanticType* left, SemanticType* right) const;
    SemanticType* unwrapNullable(SemanticType* type) const;

    bool isConstantDefaultExpr(const Expr* expression) const;
    bool isSqlExpression(const Expr* expression, bool projectionContext) const;
    bool isCheckExpression(const Expr* expression) const;
    bool isAggregateCall(const CallExpr& call) const;
    bool containsAggregate(const Expr* expression) const;

    bool isUniqueTarget(const TableDatabaseInfo& info, FieldSymbol* field) const;
    static std::string qualifiedText(const QualifiedName& name);
    static std::string fieldListText(const std::vector<FieldSymbol*>& fields);
  };

} // namespace indigo
