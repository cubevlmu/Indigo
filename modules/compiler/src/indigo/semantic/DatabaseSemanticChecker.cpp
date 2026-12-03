/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */


#include "indigo/semantic/DatabaseSemanticChecker.hpp"

#include <string>
#include <unordered_set>

namespace indigo
{

    bool sameFields(const std::pmr::vector<FieldSymbol*>& left,
        const std::vector<FieldSymbol*>& right)
    {

        if (left.size() != right.size())
        {
            return false;
        }

        for (std::size_t i = 0; i < left.size(); ++i)
        {
            if (left[i] != right[i])
            {
                return false;
            }
        }
        return true;
    }

    TableSymbol* tableFromType(SemanticType* type)
    {
        if (!type)
        {
            return nullptr;
        }
        if (type->kind() == SemanticTypeKind::kNullable)
        {
            type = static_cast<NullableType*>(type)->inner();
        }
        if (type->kind() != SemanticTypeKind::kTable)
        {
            return nullptr;
        }
        return static_cast<TableType*>(type)->symbol();
    }

    bool DatabaseSemanticChecker::checkAll()
    {
        // Phase A: build schema metadata for every table first. This makes foreign-key
        // validation order-independent across source files and schemas.
        for (auto* module : m_context.modules())
        {
            if (!module)
            {
                continue;
            }

            for (auto* syntax : module->declarations)
            {
                if (!syntax)
                {
                    continue;
                }

                for (auto* declaration : syntax->declarations)
                {
                    if (!declaration || declaration->kind != AstKind::kDatabaseDecl)
                    {
                        continue;
                    }

                    const auto& database = static_cast<const DatabaseDecl&>(*declaration);
                    for (auto* member : database.members)
                    {
                        if (!member)
                        {
                            continue;
                        }

                        if (member->kind == AstKind::kSchemaDecl)
                        {
                            const auto& schema = static_cast<const SchemaDecl&>(*member);
                            for (auto* tableDecl : schema.tables)
                            {
                                if (!tableDecl || m_builtTables.contains(tableDecl))
                                {
                                    continue;
                                }
                                m_builtTables.insert(tableDecl);
                                auto* base = m_context.symbolFor(tableDecl);
                                if (base && base->kind() == SymbolKind::kTable)
                                {
                                    (void)buildTableInfo(
                                        *tableDecl, *static_cast<TableSymbol*>(base), *module);
                                }
                            }
                        }
                        else if (member->kind == AstKind::kTableDecl)
                        {
                            const auto* tableDecl = static_cast<const TableDecl*>(member);
                            if (!m_builtTables.contains(tableDecl))
                            {
                                m_builtTables.insert(tableDecl);
                                auto* base = m_context.symbolFor(tableDecl);
                                if (base && base->kind() == SymbolKind::kTable)
                                {
                                    (void)buildTableInfo(
                                        *tableDecl, *static_cast<TableSymbol*>(base), *module);
                                }
                            }
                        }
                    }
                }
            }
        }

        // Phase B: referenced keys can now be checked against complete target metadata.
        for (const auto& pending : m_pendingForeignKeys)
        {
            if (!pending.foreignKey || !pending.foreignKey->referencedTable)
            {
                continue;
            }

            auto* targetInfo = m_context.tableDatabaseInfo(pending.foreignKey->referencedTable);

            if (!targetInfo || pending.foreignKey->referencedFields.size() != 1)
            {
                continue;
            }

            FieldSymbol* referenced = pending.foreignKey->referencedFields[0];
            if (!isUniqueTarget(*targetInfo, referenced))
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kForeignKeyTargetNotUnique,
                    pending.span,
                    "foreign key target '" + std::string(pending.foreignKey->referencedTable->name()) +
                    "." + std::string(referenced->name()) +
                    "' must be a single-column primary or unique key");
            }
        }

        // Phase C: validate SQL-lowerability and mutation semantics in executable code.
        for (auto* module : m_context.modules())
        {
            if (!module)
            {
                continue;
            }
            for (auto* syntax : module->declarations)
            {
                if (syntax)
                {
                    checkModuleFile(*syntax, *module);
                }
            }
        }

        return !m_context.diagnostics().hasErrors();
    }

    void DatabaseSemanticChecker::checkModuleFile(const AstModule& syntax, ModuleSymbol& module)
    {

        for (auto* declaration : syntax.declarations)
        {
            if (declaration)
            {
                checkDeclaration(*declaration, module);
            }
        }
    }

    void DatabaseSemanticChecker::checkDeclaration(const Decl& declaration, ModuleSymbol& module)
    {

        switch (declaration.kind)
        {
        case AstKind::kFuncDecl:
            checkFunction(static_cast<const FuncDecl&>(declaration), module);
            break;

        case AstKind::kGlobalVarDecl:
        {
            const auto& decl = static_cast<const GlobalVarDecl&>(declaration);
            checkExpressionForDatabaseUse(decl.declaration.initializer, module);
            break;
        }

        case AstKind::kGlobalConstDecl:
        {
            const auto& decl = static_cast<const GlobalConstDecl&>(declaration);
            checkExpressionForDatabaseUse(decl.declaration.initializer, module);
            break;
        }

        case AstKind::kStructDecl:
        {
            const auto& decl = static_cast<const StructDecl&>(declaration);
            for (auto* field : decl.fields)
            {
                if (field)
                {
                    checkExpressionForDatabaseUse(field->defaultValue, module);
                }
            }
            break;
        }

        case AstKind::kDatabaseDecl:
            checkDatabase(static_cast<const DatabaseDecl&>(declaration), module);
            break;

        default:
            break;
        }
    }

    void DatabaseSemanticChecker::checkDatabase(const DatabaseDecl& declaration,
        ModuleSymbol& module)
    {

        // Table shape itself was validated in Phase A. Here we only inspect nested
        // expressions that can contain queries.
        for (auto* member : declaration.members)
        {
            if (!member)
            {
                continue;
            }

            auto visitTable = [&](const TableDecl& table)
                {
                    for (auto* field : table.fields)
                    {
                        if (field)
                        {
                            checkExpressionForDatabaseUse(field->defaultValue, module);
                        }
                    }
                    for (auto* constraint : table.constraints)
                    {
                        if (constraint && constraint->kind == AstKind::kCheckConstraint)
                        {
                            const auto* check = static_cast<const CheckConstraint*>(constraint);
                            checkExpressionForDatabaseUse(check->expression, module);
                        }
                    }
                };

            if (member->kind == AstKind::kSchemaDecl)
            {
                const auto& schema = static_cast<const SchemaDecl&>(*member);
                for (auto* table : schema.tables)
                {
                    if (table)
                    {
                        visitTable(*table);
                    }
                }
            }
            else if (member->kind == AstKind::kTableDecl)
            {
                visitTable(static_cast<const TableDecl&>(*member));
            }
        }
    }

    void DatabaseSemanticChecker::checkFunction(const FuncDecl& declaration,
        ModuleSymbol& module)
    {

        if (declaration.body)
        {
            checkBlock(*declaration.body, module);
        }
    }

    void DatabaseSemanticChecker::checkBlock(const BlockStmt& block, ModuleSymbol& module)
    {

        for (auto* statement : block.statements)
        {
            if (statement)
            {
                checkStatement(*statement, module);
            }
        }
    }

    void DatabaseSemanticChecker::checkStatement(const Stmt& statement, ModuleSymbol& module)
    {

        switch (statement.kind)
        {
        case AstKind::kVarDeclStmt:
            checkExpressionForDatabaseUse(
                static_cast<const VarDeclStmt&>(statement).declaration.initializer, module);
            break;

        case AstKind::kConstDeclStmt:
            checkExpressionForDatabaseUse(
                static_cast<const ConstDeclStmt&>(statement).declaration.initializer, module);
            break;

        case AstKind::kExprStmt:
            checkExpressionForDatabaseUse(static_cast<const ExprStmt&>(statement).expression,
                module);
            break;

        case AstKind::kIfStmt:
        {
            const auto& syntax = static_cast<const IfStmt&>(statement);
            for (const auto& branch : syntax.branches)
            {
                checkExpressionForDatabaseUse(branch.condition, module);
                if (branch.body)
                {
                    checkBlock(*branch.body, module);
                }
            }
            if (syntax.elseBody)
            {
                checkBlock(*syntax.elseBody, module);
            }
            break;
        }

        case AstKind::kForStmt:
        {
            const auto& syntax = static_cast<const ForStmt&>(statement);
            if (syntax.initializer)
            {
                checkStatement(*syntax.initializer, module);
            }
            checkExpressionForDatabaseUse(syntax.condition, module);
            checkExpressionForDatabaseUse(syntax.iteration, module);
            if (syntax.body)
            {
                checkBlock(*syntax.body, module);
            }
            break;
        }

        case AstKind::kWhileStmt:
        {
            const auto& syntax = static_cast<const WhileStmt&>(statement);
            checkExpressionForDatabaseUse(syntax.condition, module);
            if (syntax.body)
            {
                checkBlock(*syntax.body, module);
            }
            break;
        }

        case AstKind::kReturnStmt:
            checkExpressionForDatabaseUse(static_cast<const ReturnStmt&>(statement).value,
                module);
            break;

        case AstKind::kThrowStmt:
            checkExpressionForDatabaseUse(static_cast<const ThrowStmt&>(statement).value, module);
            break;

        case AstKind::kInsertStmt:
        {
            const auto& syntax = static_cast<const InsertStmt&>(statement);
            checkExpressionForDatabaseUse(syntax.value, module);

            SemanticType* type = m_context.expressionType(syntax.value);
            if (type && type->kind() == SemanticTypeKind::kNullable)
            {
                m_context.diagnostics().error(DiagnosticCode::kNullableInsertValue,
                    syntax.span,
                    "insert requires a non-null table entity");
            }
            break;
        }

        case AstKind::kUpdateStmt:
        {
            const auto& syntax = static_cast<const UpdateStmt&>(statement);
            checkExpressionForDatabaseUse(syntax.where, module);
            if (syntax.where && !isSqlExpression(syntax.where, false))
            {
                m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                    syntax.where->span,
                    "update where expression cannot be lowered to SQL");
            }

            Scope* queryScope = m_context.scopeFor(&statement);
            QueryAliasSymbol* alias = nullptr;
            if (queryScope)
            {
                auto* symbol = queryScope->lookupLocal(syntax.alias.text);
                if (symbol && symbol->kind() == SymbolKind::kQueryAlias)
                {
                    alias = static_cast<QueryAliasSymbol*>(symbol);
                }
            }
            TableSymbol* updateTable = alias ? tableFromType(alias->type) : nullptr;

            std::unordered_set<FieldSymbol*> assigned;
            for (const auto& assignment : syntax.assignments)
            {
                checkExpressionForDatabaseUse(assignment.value, module);

                auto* member = assignment.target && assignment.target->kind == AstKind::kMemberExpr
                    ? static_cast<const MemberExpr*>(assignment.target)
                    : nullptr;

                auto* fieldBase = member ? m_context.referencedSymbol(member) : nullptr;
                auto* field = fieldBase && fieldBase->kind() == SymbolKind::kField
                    ? static_cast<FieldSymbol*>(fieldBase)
                    : nullptr;

                bool validTarget = field && member && member->object;
                if (validTarget)
                {
                    auto* objectSymbol = m_context.referencedSymbol(member->object);
                    auto* objectAlias = objectSymbol && objectSymbol->kind() == SymbolKind::kQueryAlias
                        ? static_cast<QueryAliasSymbol*>(objectSymbol)
                        : nullptr;
                    validTarget = objectAlias && updateTable &&
                        tableFromType(objectAlias->type) == updateTable &&
                        field->declaringScope == updateTable->memberScope;
                }

                if (!validTarget)
                {
                    m_context.diagnostics().error(
                        DiagnosticCode::kInvalidUpdateTarget,
                        assignment.target ? assignment.target->span : syntax.span,
                        "update assignment target must be a field of the update table alias");
                    continue;
                }

                if (!assigned.insert(field).second)
                {
                    m_context.diagnostics().error(
                        DiagnosticCode::kDuplicateUpdateField,
                        assignment.target->span,
                        "field '" + std::string(field->name()) +
                        "' is assigned more than once in the same update");
                }

                if (!isSqlExpression(assignment.value, false))
                {
                    m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                        assignment.value ? assignment.value->span
                        : syntax.span,
                        "update value expression cannot be lowered to SQL");
                }
            }
            break;
        }

        case AstKind::kDeleteStmt:
        {
            const auto& syntax = static_cast<const DeleteStmt&>(statement);
            checkExpressionForDatabaseUse(syntax.where, module);
            if (syntax.where && !isSqlExpression(syntax.where, false))
            {
                m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                    syntax.where->span,
                    "delete where expression cannot be lowered to SQL");
            }
            break;
        }

        case AstKind::kTransactionStmt:
        {
            const auto& syntax = static_cast<const TransactionStmt&>(statement);
            if (syntax.body)
            {
                checkBlock(*syntax.body, module);
            }
            break;
        }

        case AstKind::kBlockStmt:
            checkBlock(static_cast<const BlockStmt&>(statement), module);
            break;

        default:
            break;
        }
    }

    void DatabaseSemanticChecker::checkExpressionForDatabaseUse(const Expr* expression,
        ModuleSymbol& module,
        bool projectionContext)
    {

        if (!expression)
        {
            return;
        }

        switch (expression->kind)
        {
        case AstKind::kUnaryExpr:
            checkExpressionForDatabaseUse(
                static_cast<const UnaryExpr*>(expression)->operand, module, projectionContext);
            break;

        case AstKind::kBinaryExpr:
        {
            const auto* binary = static_cast<const BinaryExpr*>(expression);
            checkExpressionForDatabaseUse(binary->left, module, projectionContext);
            checkExpressionForDatabaseUse(binary->right, module, projectionContext);
            break;
        }

        case AstKind::kAssignmentExpr:
        {
            const auto* assignment = static_cast<const AssignmentExpr*>(expression);
            checkExpressionForDatabaseUse(assignment->target, module, projectionContext);
            checkExpressionForDatabaseUse(assignment->value, module, projectionContext);
            break;
        }

        case AstKind::kCallExpr:
        {
            const auto* call = static_cast<const CallExpr*>(expression);
            checkExpressionForDatabaseUse(call->callee, module, projectionContext);
            for (auto* argument : call->arguments)
            {
                checkExpressionForDatabaseUse(argument, module, projectionContext);
            }
            break;
        }

        case AstKind::kMemberExpr:
            checkExpressionForDatabaseUse(
                static_cast<const MemberExpr*>(expression)->object, module, projectionContext);
            break;

        case AstKind::kIndexExpr:
        {
            const auto* index = static_cast<const IndexExpr*>(expression);
            checkExpressionForDatabaseUse(index->object, module, projectionContext);
            checkExpressionForDatabaseUse(index->index, module, projectionContext);
            break;
        }

        case AstKind::kNewObjectExpr:
        {
            const auto* object = static_cast<const NewObjectExpr*>(expression);
            for (const auto& field : object->fields)
            {
                checkExpressionForDatabaseUse(field.value, module, true);
            }
            break;
        }

        case AstKind::kNewArrayExpr:
        {
            const auto* array = static_cast<const NewArrayExpr*>(expression);
            checkExpressionForDatabaseUse(array->initialLength, module, projectionContext);
            for (auto* value : array->elements)
            {
                checkExpressionForDatabaseUse(value, module, projectionContext);
            }
            break;
        }

        case AstKind::kAnonymousObjectExpr:
        {
            const auto* object = static_cast<const AnonymousObjectExpr*>(expression);
            for (const auto& field : object->fields)
            {
                checkExpressionForDatabaseUse(field.value, module, true);
            }
            break;
        }

        case AstKind::kQueryExpr:
            checkQuery(static_cast<const QueryExpr&>(*expression), module);
            break;

        default:
            break;
        }
    }

    void DatabaseSemanticChecker::checkQuery(const QueryExpr& query, ModuleSymbol& module)
    {

        auto requireSql =
            [&](const Expr* expression, std::string_view place, bool projection = false)
            {
                if (!expression)
                {
                    return;
                }
                checkExpressionForDatabaseUse(expression, module, projection);
                if (!isSqlExpression(expression, projection))
                {
                    m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                        expression->span,
                        std::string(place) +
                        " expression cannot be lowered to SQL");
                }
            };

        for (const auto& join : query.joins)
        {
            requireSql(join.condition, "join condition");
            if (containsAggregate(join.condition))
            {
                m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                    join.condition ? join.condition->span : query.span,
                    "aggregate functions are not valid in a join condition");
            }
        }

        requireSql(query.where, "where");
        if (containsAggregate(query.where))
        {
            m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                query.where ? query.where->span : query.span,
                "aggregate functions are not valid in where");
        }

        for (auto* group : query.groupBy)
        {
            requireSql(group, "group by");
            if (containsAggregate(group))
            {
                m_context.diagnostics().error(DiagnosticCode::kSqlExpressionNotSupported,
                    group ? group->span : query.span,
                    "aggregate functions are not valid in group by");
            }
        }

        requireSql(query.having, "having");

        for (const auto& order : query.orderBy)
        {
            requireSql(order.expression, "order by");
        }

        requireSql(query.skip, "skip");
        requireSql(query.take, "take");
        requireSql(query.projection, "select", true);
    }

    TableDatabaseInfo* DatabaseSemanticChecker::buildTableInfo(const TableDecl& declaration,
        TableSymbol& table,
        ModuleSymbol& module)
    {

        auto* info = m_context.arena().make<TableDatabaseInfo>(m_context.memory());
        info->table = &table;
        m_context.bindTableDatabaseInfo(table, *info);

        std::vector<FieldSymbol*> inlinePrimary;
        std::vector<const PrimaryConstraint*> primaryConstraints;
        std::vector<FieldSymbol*> autoFields;

        for (auto* syntax : declaration.fields)
        {
            if (!syntax)
            {
                continue;
            }

            auto* base = m_context.symbolFor(syntax);
            auto* field =
                base && base->kind() == SymbolKind::kField ? static_cast<FieldSymbol*>(base) : nullptr;
            if (!field)
            {
                continue;
            }

            if (!isDatabaseStorable(field->type))
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kUnsupportedDatabaseFieldType,
                    syntax->span,
                    "table field '" + std::string(field->name()) +
                    "' has a type that cannot be stored by the SQL backends");
            }

            if (syntax->notNull && field->type && field->type->kind() == SemanticTypeKind::kNullable)
            {
                m_context.diagnostics().error(DiagnosticCode::kNullableNotNullConflict,
                    syntax->span,
                    "nullable field '" + std::string(field->name()) +
                    "' cannot also be declared notnull");
            }

            if (syntax->primary)
            {
                inlinePrimary.push_back(field);
            }

            if (syntax->unique)
            {
                auto* key = m_context.arena().make<DatabaseKeyInfo>(m_context.memory());
                key->fields.push_back(field);
                info->uniqueKeys.push_back(key);
            }

            if (syntax->autoIncrement)
            {
                autoFields.push_back(field);
                if (!isPortableAutoInteger(field->type))
                {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidAutoIncrement,
                        syntax->span,
                        "auto field '" + std::string(field->name()) +
                        "' must be a non-null int/int32/int64 field");
                }
                if (syntax->defaultValue)
                {
                    m_context.diagnostics().error(DiagnosticCode::kInvalidAutoIncrement,
                        syntax->span,
                        "auto field '" + std::string(field->name()) +
                        "' cannot also declare a default value");
                }
            }

            if (syntax->defaultValue && !isConstantDefaultExpr(syntax->defaultValue))
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kInvalidDatabaseDefault,
                    syntax->defaultValue->span,
                    "database field default must be a compile-time scalar constant in v0.1");
            }
        }

        for (auto* constraint : declaration.constraints)
        {
            if (!constraint)
            {
                continue;
            }

            if (constraint->kind == AstKind::kPrimaryConstraint)
            {
                primaryConstraints.push_back(static_cast<const PrimaryConstraint*>(constraint));
            }
        }

        if (inlinePrimary.size() > 1 || primaryConstraints.size() > 1 ||
            (!inlinePrimary.empty() && !primaryConstraints.empty()))
        {
            m_context.diagnostics().error(
                DiagnosticCode::kMultiplePrimaryKeys,
                declaration.span,
                "table '" + std::string(table.name()) +
                "' declares more than one primary key; use one constraints.primary(...) "
                "for a composite primary key");
        }

        if (!inlinePrimary.empty())
        {
            auto* key = m_context.arena().make<DatabaseKeyInfo>(m_context.memory());
            key->fields.push_back(inlinePrimary.front());
            info->primaryKey = key;
        }
        else if (!primaryConstraints.empty())
        {
            auto fields = resolveFieldList(primaryConstraints.front()->fields,
                table,
                primaryConstraints.front()->span,
                "primary key");

            if (!fields.empty())
            {
                auto* key = m_context.arena().make<DatabaseKeyInfo>(m_context.memory());
                for (auto* field : fields)
                {
                    key->fields.push_back(field);
                }
                info->primaryKey = key;
            }
        }

        if (info->primaryKey)
        {
            for (auto* field : info->primaryKey->fields)
            {
                if (field && field->type && field->type->kind() == SemanticTypeKind::kNullable)
                {
                    m_context.diagnostics().error(DiagnosticCode::kPrimaryKeyNullable,
                        field->span(),
                        "primary-key field '" + std::string(field->name()) +
                        "' cannot be nullable");
                }
            }
        }

        if (autoFields.size() > 1)
        {
            m_context.diagnostics().error(DiagnosticCode::kMultipleAutoIncrement,
                declaration.span,
                "table '" + std::string(table.name()) +
                "' may contain at most one auto field");
        }

        if (!autoFields.empty())
        {
            info->autoIncrementField = autoFields.front();
            bool primaryMatch = info->primaryKey && info->primaryKey->fields.size() == 1 &&
                info->primaryKey->fields[0] == autoFields.front();

            if (!primaryMatch)
            {
                m_context.diagnostics().error(DiagnosticCode::kInvalidAutoIncrement,
                    autoFields.front()->span(),
                    "auto field '" + std::string(autoFields.front()->name()) +
                    "' must be the table's single-column primary key");
            }
        }

        for (auto* indexSyntax : declaration.indexes)
        {
            if (!indexSyntax)
            {
                continue;
            }

            auto fields = resolveFieldList(indexSyntax->fields,
                table,
                indexSyntax->span,
                indexSyntax->unique ? "unique index" : "index");

            if (fields.empty())
            {
                continue;
            }

            bool duplicate = false;
            for (auto* existing : info->indexes)
            {
                if (existing && existing->unique == indexSyntax->unique &&
                    sameFields(existing->fields, fields))
                {
                    duplicate = true;
                    break;
                }
            }

            if (duplicate)
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kDuplicateIndex,
                    indexSyntax->span,
                    "duplicate " + std::string(indexSyntax->unique ? "unique index" : "index") +
                    " on (" + fieldListText(fields) + ")");
                continue;
            }

            auto* index = m_context.arena().make<DatabaseIndexInfo>(m_context.memory());
            index->unique = indexSyntax->unique;
            index->syntax = indexSyntax;
            for (auto* field : fields)
            {
                index->fields.push_back(field);
            }
            info->indexes.push_back(index);

            if (index->unique)
            {
                bool duplicateUnique = false;
                for (auto* existingKey : info->uniqueKeys)
                {
                    if (existingKey && sameFields(existingKey->fields, fields))
                    {
                        duplicateUnique = true;
                        break;
                    }
                }
                if (duplicateUnique)
                {
                    m_context.diagnostics().error(DiagnosticCode::kDuplicateIndex,
                        indexSyntax->span,
                        "duplicate unique constraint on (" +
                        fieldListText(fields) + ")");
                }
                else
                {
                    auto* key = m_context.arena().make<DatabaseKeyInfo>(m_context.memory());
                    for (auto* field : fields)
                    {
                        key->fields.push_back(field);
                    }
                    info->uniqueKeys.push_back(key);
                }
            }
        }

        for (auto* constraint : declaration.constraints)
        {
            if (!constraint)
            {
                continue;
            }

            if (constraint->kind == AstKind::kCheckConstraint)
            {
                const auto* check = static_cast<const CheckConstraint*>(constraint);
                if (check->expression && !isCheckExpression(check->expression))
                {
                    m_context.diagnostics().error(
                        DiagnosticCode::kSqlExpressionNotSupported,
                        check->expression->span,
                        "check constraint expression cannot be lowered to SQL");
                }
                continue;
            }

            if (constraint->kind != AstKind::kForeignConstraint)
            {
                continue;
            }

            const auto* foreign = static_cast<const ForeignConstraint*>(constraint);
            auto localFields = resolveFieldList(foreign->fields, table, foreign->span, "foreign key");

            if (localFields.size() != 1)
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kForeignKeyArityMismatch,
                    foreign->span,
                    "v0.1 foreign keys must contain exactly one local field because "
                    "the current syntax names one referenced field");
                continue;
            }

            TableSymbol* target =
                resolveReferencedTable(foreign->referencedTable, table, module, foreign->span);
            if (!target)
            {
                continue;
            }

            FieldSymbol* targetField = resolveField(foreign->referencedField.text,
                *target,
                foreign->referencedField.span,
                "foreign key target");
            if (!targetField)
            {
                continue;
            }

            if (owningDatabase(table) != owningDatabase(*target))
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kCrossDatabaseForeignKey,
                    foreign->span,
                    "foreign keys may not cross logical database boundaries in v0.1");
            }

            if (!sameStorageType(localFields.front()->type, targetField->type))
            {
                m_context.diagnostics().error(
                    DiagnosticCode::kForeignKeyTypeMismatch,
                    foreign->span,
                    "foreign key field '" + std::string(localFields.front()->name()) +
                    "' is not storage-compatible with '" + std::string(target->name()) + "." +
                    std::string(targetField->name()) + "'");
            }

            auto* fk = m_context.arena().make<DatabaseForeignKeyInfo>(m_context.memory());
            fk->syntax = foreign;
            fk->referencedTable = target;
            fk->fields.push_back(localFields.front());
            fk->referencedFields.push_back(targetField);
            info->foreignKeys.push_back(fk);
            m_pendingForeignKeys.push_back(PendingForeignKey{ info, fk, foreign->span });
        }

        return info;
    }

    std::vector<FieldSymbol*> DatabaseSemanticChecker::resolveFieldList(
        const std::pmr::vector<Identifier>& names,
        TableSymbol& table,
        SourceSpan span,
        std::string_view purpose)
    {

        std::vector<FieldSymbol*> result;
        std::unordered_set<FieldSymbol*> seen;

        if (names.empty())
        {
            m_context.diagnostics().error(DiagnosticCode::kUnknownConstraintField,
                span,
                std::string(purpose) + " must name at least one field");
            return result;
        }

        for (const auto& name : names)
        {
            FieldSymbol* field = resolveField(name.text, table, name.span, purpose);
            if (!field)
            {
                continue;
            }

            if (!seen.insert(field).second)
            {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateConstraintField,
                    name.span,
                    std::string(purpose) + " contains field '" +
                    std::string(field->name()) + "' more than once");
                continue;
            }

            result.push_back(field);
        }

        return result;
    }

    FieldSymbol* DatabaseSemanticChecker::resolveField(std::string_view name,
        TableSymbol& table,
        SourceSpan span,
        std::string_view purpose)
    {

        Symbol* symbol = table.memberScope ? table.memberScope->lookupLocal(name) : nullptr;

        if (!symbol || symbol->kind() != SymbolKind::kField)
        {
            m_context.diagnostics().error(DiagnosticCode::kUnknownConstraintField,
                span,
                std::string(purpose) + " references unknown field '" +
                std::string(name) + "' on table '" +
                std::string(table.name()) + "'");
            return nullptr;
        }

        return static_cast<FieldSymbol*>(symbol);
    }

    TableSymbol* DatabaseSemanticChecker::resolveReferencedTable(const QualifiedName& name,
        TableSymbol& currentTable,
        ModuleSymbol& module,
        SourceSpan span)
    {

        if (name.parts.empty())
        {
            m_context.diagnostics().error(DiagnosticCode::kForeignKeyTargetNotFound,
                span,
                "foreign key has an empty referenced table name");
            return nullptr;
        }

        auto asTable = [](Symbol* symbol) -> TableSymbol*
            {
                return symbol && symbol->kind() == SymbolKind::kTable ? static_cast<TableSymbol*>(symbol)
                    : nullptr;
            };

        if (name.parts.size() == 1)
        {
            const auto part = std::string_view(name.parts[0].text);

            if (Scope* schema = owningSchemaScope(currentTable))
            {
                if (auto* table = asTable(schema->lookupLocal(part)))
                {
                    return table;
                }
            }

            Scope* db = owningDatabaseScope(currentTable);
            if (db)
            {
                if (auto* direct = asTable(db->lookupLocal(part)))
                {
                    return direct;
                }

                TableSymbol* candidate = nullptr;
                for (auto* child : db->localSymbols())
                {
                    if (!child || child->kind() != SymbolKind::kSchema)
                    {
                        continue;
                    }
                    auto* schema = static_cast<SchemaSymbol*>(child);
                    auto* table =
                        schema->memberScope ? asTable(schema->memberScope->lookupLocal(part)) : nullptr;
                    if (!table)
                    {
                        continue;
                    }
                    if (candidate && candidate != table)
                    {
                        m_context.diagnostics().error(
                            DiagnosticCode::kAmbiguousSymbol,
                            span,
                            "foreign key table name '" + std::string(part) +
                            "' is ambiguous; use a schema-qualified name");
                        return nullptr;
                    }
                    candidate = table;
                }
                if (candidate)
                {
                    return candidate;
                }
            }
        }

        Scope* scope = module.memberScope;
        Symbol* symbol = nullptr;
        for (std::size_t i = 0; i < name.parts.size(); ++i)
        {
            if (!scope)
            {
                symbol = nullptr;
                break;
            }

            symbol = scope->lookupLocal(name.parts[i].text);
            if (!symbol)
            {
                break;
            }

            if (i + 1 == name.parts.size())
            {
                break;
            }

            switch (symbol->kind())
            {
            case SymbolKind::kDatabase:
                scope = static_cast<DatabaseSymbol*>(symbol)->memberScope;
                break;
            case SymbolKind::kSchema:
                scope = static_cast<SchemaSymbol*>(symbol)->memberScope;
                break;
            default:
                scope = nullptr;
                break;
            }
        }

        if (auto* table = asTable(symbol))
        {
            return table;
        }

        // Support Schema.Table relative to the current database.
        if (name.parts.size() == 2)
        {
            if (Scope* db = owningDatabaseScope(currentTable))
            {
                Symbol* first = db->lookupLocal(name.parts[0].text);
                auto* schema = first && first->kind() == SymbolKind::kSchema
                    ? static_cast<SchemaSymbol*>(first)
                    : nullptr;
                if (schema && schema->memberScope)
                {
                    if (auto* table = asTable(schema->memberScope->lookupLocal(name.parts[1].text)))
                    {
                        return table;
                    }
                }
            }
        }

        m_context.diagnostics().error(DiagnosticCode::kForeignKeyTargetNotFound,
            span,
            "foreign key references unknown table '" + qualifiedText(name) +
            "'");
        return nullptr;
    }

    DatabaseSymbol* DatabaseSemanticChecker::owningDatabase(const TableSymbol& table) const
    {

        for (Scope* scope = table.declaringScope; scope; scope = scope->parent())
        {
            Symbol* owner = scope->owner();
            if (owner && owner->kind() == SymbolKind::kDatabase)
            {
                return static_cast<DatabaseSymbol*>(owner);
            }
        }
        return nullptr;
    }

    Scope* DatabaseSemanticChecker::owningDatabaseScope(const TableSymbol& table) const
    {

        for (Scope* scope = table.declaringScope; scope; scope = scope->parent())
        {
            if (scope->kind() == ScopeKind::kDatabase)
            {
                return scope;
            }
        }
        return nullptr;
    }

    Scope* DatabaseSemanticChecker::owningSchemaScope(const TableSymbol& table) const
    {

        for (Scope* scope = table.declaringScope; scope; scope = scope->parent())
        {
            if (scope->kind() == ScopeKind::kSchema)
            {
                return scope;
            }
            if (scope->kind() == ScopeKind::kDatabase)
            {
                break;
            }
        }
        return nullptr;
    }

    bool DatabaseSemanticChecker::isDatabaseStorable(SemanticType* type) const
    {
        type = unwrapNullable(type);
        if (!type)
        {
            return false;
        }

        switch (type->kind())
        {
        case SemanticTypeKind::kBool:
        case SemanticTypeKind::kChar:
        case SemanticTypeKind::kInt32:
        case SemanticTypeKind::kInt64:
        case SemanticTypeKind::kUInt32:
        case SemanticTypeKind::kUInt64:
        case SemanticTypeKind::kFloat32:
        case SemanticTypeKind::kFloat64:
        case SemanticTypeKind::kDecimal:
        case SemanticTypeKind::kString:
        case SemanticTypeKind::kBytes:
        case SemanticTypeKind::kDate:
        case SemanticTypeKind::kTime:
        case SemanticTypeKind::kDateTime:
        case SemanticTypeKind::kEnum:
            return true;
        default:
            return false;
        }
    }

    bool DatabaseSemanticChecker::isPortableAutoInteger(SemanticType* type) const
    {
        if (!type || type->kind() == SemanticTypeKind::kNullable)
        {
            return false;
        }
        return type->kind() == SemanticTypeKind::kInt32 || type->kind() == SemanticTypeKind::kInt64;
    }

    bool DatabaseSemanticChecker::sameStorageType(SemanticType* left, SemanticType* right) const
    {
        left = unwrapNullable(left);
        right = unwrapNullable(right);

        if (!left || !right)
        {
            return false;
        }

        if (left == right)
        {
            return true;
        }

        // Canonical primitive types are interned, so differing primitive pointers mean
        // differing storage semantics. Enum types must also be the exact same enum.
        return false;
    }

    SemanticType* DatabaseSemanticChecker::unwrapNullable(SemanticType* type) const
    {
        if (type && type->kind() == SemanticTypeKind::kNullable)
        {
            return static_cast<NullableType*>(type)->inner();
        }
        return type;
    }

    bool DatabaseSemanticChecker::isConstantDefaultExpr(const Expr* expression) const
    {

        if (!expression)
        {
            return true;
        }

        switch (expression->kind)
        {
        case AstKind::kLiteralExpr:
        case AstKind::kStringLiteralExpr:
            return true;

        case AstKind::kUnaryExpr:
        {
            const auto* unary = static_cast<const UnaryExpr*>(expression);
            return unary->position == UnaryPosition::kPrefix &&
                (unary->op == UnaryOp::kPositive || unary->op == UnaryOp::kNegative) &&
                isConstantDefaultExpr(unary->operand);
        }

        case AstKind::kIdentifierExpr:
        case AstKind::kMemberExpr:
        {
            Symbol* symbol = m_context.referencedSymbol(expression);
            return symbol && symbol->kind() == SymbolKind::kEnumMember;
        }

        default:
            return false;
        }
    }

    bool DatabaseSemanticChecker::isSqlExpression(const Expr* expression,
        bool projectionContext) const
    {

        if (!expression)
        {
            return true;
        }

        switch (expression->kind)
        {
        case AstKind::kLiteralExpr:
        case AstKind::kStringLiteralExpr:
            return true;

        case AstKind::kIdentifierExpr:
        {
            Symbol* symbol = m_context.referencedSymbol(expression);
            if (!symbol)
            {
                return false;
            }
            switch (symbol->kind())
            {
            case SymbolKind::kField:
            case SymbolKind::kParameter:
            case SymbolKind::kLocalVariable:
            case SymbolKind::kGlobalVariable:
            case SymbolKind::kEnumMember:
                return true;
            case SymbolKind::kQueryAlias:
                return projectionContext;
            default:
                return false;
            }
        }

        case AstKind::kUnaryExpr:
        {
            const auto* unary = static_cast<const UnaryExpr*>(expression);
            if (unary->op == UnaryOp::kIncrement || unary->op == UnaryOp::kDecrement)
            {
                return false;
            }
            return isSqlExpression(unary->operand, false);
        }

        case AstKind::kBinaryExpr:
        {
            const auto* binary = static_cast<const BinaryExpr*>(expression);
            return isSqlExpression(binary->left, false) && isSqlExpression(binary->right, false);
        }

        case AstKind::kMemberExpr:
        {
            Symbol* symbol = m_context.referencedSymbol(expression);
            if (!symbol ||
                (symbol->kind() != SymbolKind::kField && symbol->kind() != SymbolKind::kEnumMember))
            {
                return false;
            }
            if (symbol->kind() == SymbolKind::kEnumMember)
            {
                return true;
            }
            const auto* member = static_cast<const MemberExpr*>(expression);
            Symbol* object = m_context.referencedSymbol(member->object);
            return object && object->kind() == SymbolKind::kQueryAlias;
        }

        case AstKind::kCallExpr:
        {
            const auto* call = static_cast<const CallExpr*>(expression);
            Symbol* callee = m_context.referencedSymbol(call->callee);
            if (!callee || callee->kind() != SymbolKind::kBuiltin)
            {
                return false;
            }
            for (auto* argument : call->arguments)
            {
                if (!isSqlExpression(argument, false))
                {
                    return false;
                }
            }
            return true;
        }

        case AstKind::kNewObjectExpr:
        {
            if (!projectionContext)
            {
                return false;
            }
            const auto* object = static_cast<const NewObjectExpr*>(expression);
            for (const auto& field : object->fields)
            {
                if (!isSqlExpression(field.value, false))
                {
                    return false;
                }
            }
            return true;
        }

        case AstKind::kAnonymousObjectExpr:
        {
            if (!projectionContext)
            {
                return false;
            }
            const auto* object = static_cast<const AnonymousObjectExpr*>(expression);
            for (const auto& field : object->fields)
            {
                if (!isSqlExpression(field.value, false))
                {
                    return false;
                }
            }
            return true;
        }

        case AstKind::kQueryExpr:
        {
            const auto* query = static_cast<const QueryExpr*>(expression);
            return query->mode != QueryResultMode::kMany;
        }

        default:
            return false;
        }
    }

    bool DatabaseSemanticChecker::isCheckExpression(const Expr* expression) const
    {

        if (!expression)
        {
            return true;
        }

        switch (expression->kind)
        {
        case AstKind::kLiteralExpr:
        case AstKind::kStringLiteralExpr:
            return true;

        case AstKind::kIdentifierExpr:
        {
            Symbol* symbol = m_context.referencedSymbol(expression);
            return symbol &&
                (symbol->kind() == SymbolKind::kField || symbol->kind() == SymbolKind::kEnumMember);
        }

        case AstKind::kMemberExpr:
        {
            Symbol* symbol = m_context.referencedSymbol(expression);
            return symbol && symbol->kind() == SymbolKind::kEnumMember;
        }

        case AstKind::kUnaryExpr:
        {
            const auto* unary = static_cast<const UnaryExpr*>(expression);
            return unary->op != UnaryOp::kIncrement && unary->op != UnaryOp::kDecrement &&
                isCheckExpression(unary->operand);
        }

        case AstKind::kBinaryExpr:
        {
            const auto* binary = static_cast<const BinaryExpr*>(expression);
            return isCheckExpression(binary->left) && isCheckExpression(binary->right);
        }

        case AstKind::kCallExpr:
        {
            const auto* call = static_cast<const CallExpr*>(expression);
            Symbol* callee = m_context.referencedSymbol(call->callee);
            if (!callee || callee->kind() != SymbolKind::kBuiltin || isAggregateCall(*call))
            {
                return false;
            }
            for (auto* argument : call->arguments)
            {
                if (!isCheckExpression(argument))
                {
                    return false;
                }
            }
            return true;
        }

        default:
            return false;
        }
    }

    bool DatabaseSemanticChecker::isAggregateCall(const CallExpr& call) const
    {

        Symbol* callee = m_context.referencedSymbol(call.callee);
        if (!callee || callee->kind() != SymbolKind::kBuiltin)
        {
            return false;
        }

        const auto name = callee->name();
        return name == "count" || name == "sum" || name == "avg" || name == "min" || name == "max";
    }

    bool DatabaseSemanticChecker::containsAggregate(const Expr* expression) const
    {

        if (!expression)
        {
            return false;
        }

        switch (expression->kind)
        {
        case AstKind::kCallExpr:
        {
            const auto* call = static_cast<const CallExpr*>(expression);
            if (isAggregateCall(*call))
            {
                return true;
            }
            for (auto* argument : call->arguments)
            {
                if (containsAggregate(argument))
                {
                    return true;
                }
            }
            return false;
        }

        case AstKind::kUnaryExpr:
            return containsAggregate(static_cast<const UnaryExpr*>(expression)->operand);

        case AstKind::kBinaryExpr:
        {
            const auto* binary = static_cast<const BinaryExpr*>(expression);
            return containsAggregate(binary->left) || containsAggregate(binary->right);
        }

        case AstKind::kMemberExpr:
            return containsAggregate(static_cast<const MemberExpr*>(expression)->object);

        case AstKind::kAnonymousObjectExpr:
        {
            for (const auto& field :
                static_cast<const AnonymousObjectExpr*>(expression)->fields)
            {
                if (containsAggregate(field.value))
                {
                    return true;
                }
            }
            return false;
        }

        case AstKind::kNewObjectExpr:
        {
            for (const auto& field : static_cast<const NewObjectExpr*>(expression)->fields)
            {
                if (containsAggregate(field.value))
                {
                    return true;
                }
            }
            return false;
        }

        default:
            return false;
        }
    }

    bool DatabaseSemanticChecker::isUniqueTarget(const TableDatabaseInfo& info,
        FieldSymbol* field) const
    {

        if (!field)
        {
            return false;
        }

        if (info.primaryKey && info.primaryKey->fields.size() == 1 &&
            info.primaryKey->fields[0] == field)
        {
            return true;
        }

        for (auto* key : info.uniqueKeys)
        {
            if (key && key->fields.size() == 1 && key->fields[0] == field)
            {
                return true;
            }
        }

        return false;
    }

    std::string DatabaseSemanticChecker::qualifiedText(const QualifiedName& name)
    {

        std::string out;
        for (std::size_t i = 0; i < name.parts.size(); ++i)
        {
            if (i)
            {
                out.push_back('.');
            }
            out.append(name.parts[i].text);
        }
        return out;
    }

    std::string DatabaseSemanticChecker::fieldListText(const std::vector<FieldSymbol*>& fields)
    {

        std::string out;
        for (std::size_t i = 0; i < fields.size(); ++i)
        {
            if (i)
            {
                out.append(", ");
            }
            if (fields[i])
            {
                out.append(fields[i]->name());
            }
        }
        return out;
    }

} // namespace indigo
