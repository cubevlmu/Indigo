/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */


#include "indigo/semantic/SymbolBinder.hpp"

#include <string>
#include <vector>

namespace indigo
{

    std::string qualifiedText(const QualifiedName& name)
    {
        std::string out;
        for (std::size_t i = 0; i < name.parts.size(); ++i)
        {
            if (i)
                out.push_back('.');
            out.append(name.parts[i].text);
        }
        return out;
    }

    bool SymbolBinder::bindAll()
    {
        for (auto* module : m_context.modules())
        {
            if (!module)
                continue;
            for (auto* syntax : module->declarations)
            {
                if (syntax)
                    bindModuleFile(*syntax, *module);
            }
        }
        return !m_context.diagnostics().hasErrors();
    }

    void SymbolBinder::bindModuleFile(const AstModule& syntax, ModuleSymbol& module)
    {
        m_context.bindScope(syntax, *module.memberScope);

        for (auto* declaration : syntax.declarations)
        {
            if (declaration)
                bindDeclaration(*declaration, module);
        }
    }

    void SymbolBinder::bindDeclaration(const Decl& declaration, ModuleSymbol& module)
    {
        Symbol* symbol = m_context.symbolFor(&declaration);

        switch (declaration.kind)
        {
        case AstKind::kFuncDecl:
            if (symbol && symbol->kind() == SymbolKind::kFunction)
            {
                bindFunction(static_cast<const FuncDecl&>(declaration),
                    *static_cast<FunctionSymbol*>(symbol),
                    module);
            }
            break;

        case AstKind::kGlobalVarDecl:
        {
            const auto& decl = static_cast<const GlobalVarDecl&>(declaration);
            bindExpression(decl.declaration.initializer, *module.memberScope, module);
            break;
        }
        case AstKind::kGlobalConstDecl:
        {
            const auto& decl = static_cast<const GlobalConstDecl&>(declaration);
            bindExpression(decl.declaration.initializer, *module.memberScope, module);
            break;
        }
        case AstKind::kStructDecl:
        {
            const auto& decl = static_cast<const StructDecl&>(declaration);
            auto* typeSymbol = symbol && symbol->kind() == SymbolKind::kStruct
                ? static_cast<StructSymbol*>(symbol)
                : nullptr;
            Scope* scope = typeSymbol ? typeSymbol->memberScope : module.memberScope;
            for (auto* field : decl.fields)
            {
                if (field)
                    bindExpression(field->defaultValue, *scope, module);
            }
            break;
        }
        case AstKind::kEnumDecl:
        {
            const auto& decl = static_cast<const EnumDecl&>(declaration);
            auto* enumSymbol = symbol && symbol->kind() == SymbolKind::kEnum
                ? static_cast<EnumSymbol*>(symbol)
                : nullptr;
            Scope* scope = enumSymbol ? enumSymbol->memberScope : module.memberScope;
            for (auto* member : decl.members)
            {
                if (member)
                    bindExpression(member->value, *scope, module);
            }
            break;
        }
        case AstKind::kDatabaseDecl:
        {
            const auto& db = static_cast<const DatabaseDecl&>(declaration);
            auto* dbSymbol = symbol && symbol->kind() == SymbolKind::kDatabase
                ? static_cast<DatabaseSymbol*>(symbol)
                : nullptr;
            if (!dbSymbol)
                break;
            m_context.bindScope(db, *dbSymbol->memberScope);
            for (auto* member : db.members)
            {
                if (!member)
                    continue;
                if (member->kind == AstKind::kSchemaDecl)
                {
                    const auto& schema = static_cast<const SchemaDecl&>(*member);
                    auto* schemaSymbol = m_context.symbolFor(&schema);
                    auto* ss = schemaSymbol && schemaSymbol->kind() == SymbolKind::kSchema
                        ? static_cast<SchemaSymbol*>(schemaSymbol)
                        : nullptr;
                    if (!ss)
                        continue;
                    m_context.bindScope(schema, *ss->memberScope);
                    for (auto* table : schema.tables)
                    {
                        if (!table)
                            continue;
                        auto* tsb = m_context.symbolFor(table);
                        auto* ts = tsb && tsb->kind() == SymbolKind::kTable
                            ? static_cast<TableSymbol*>(tsb)
                            : nullptr;
                        if (!ts)
                            continue;
                        m_context.bindScope(*table, *ts->memberScope);
                        for (auto* field : table->fields)
                            if (field)
                                bindExpression(field->defaultValue, *ts->memberScope, module);
                        for (auto* constraint : table->constraints)
                        {
                            if (constraint && constraint->kind == AstKind::kCheckConstraint)
                                bindExpression(
                                    static_cast<CheckConstraint*>(constraint)->expression,
                                    *ts->memberScope,
                                    module);
                        }
                    }
                }
                else if (member->kind == AstKind::kTableDecl)
                {
                    const auto& table = static_cast<const TableDecl&>(*member);
                    auto* tsb = m_context.symbolFor(&table);
                    auto* ts = tsb && tsb->kind() == SymbolKind::kTable
                        ? static_cast<TableSymbol*>(tsb)
                        : nullptr;
                    if (!ts)
                        continue;
                    m_context.bindScope(table, *ts->memberScope);
                    for (auto* field : table.fields)
                        if (field)
                            bindExpression(field->defaultValue, *ts->memberScope, module);
                    for (auto* constraint : table.constraints)
                    {
                        if (constraint && constraint->kind == AstKind::kCheckConstraint)
                            bindExpression(
                                static_cast<const CheckConstraint*>(constraint)->expression,
                                *ts->memberScope,
                                module);
                    }
                }
            }
            break;
        }
        default:
            break;
        }
    }

    void SymbolBinder::bindFunction(const FuncDecl& declaration,
        FunctionSymbol& function,
        ModuleSymbol& module)
    {
        if (!declaration.body || !function.functionScope)
            return;
        m_context.bindScope(declaration, *function.functionScope);
        bindBlock(*declaration.body, *function.functionScope, &function, module);
    }

    void SymbolBinder::bindBlock(const BlockStmt& block,
        Scope& parent,
        FunctionSymbol* function,
        ModuleSymbol& module)
    {
        Scope* scope = m_context.makeScope(ScopeKind::kBlock, &parent, parent.owner());
        m_context.bindScope(block, *scope);
        for (auto* statement : block.statements)
        {
            if (statement)
                bindStatement(*statement, *scope, function, module);
        }
    }

    void SymbolBinder::bindStatement(const Stmt& statement,
        Scope& scope,
        FunctionSymbol* function,
        ModuleSymbol& module)
    {
        switch (statement.kind)
        {
        case AstKind::kVarDeclStmt:
            bindLocal(static_cast<const VarDeclStmt&>(statement), scope, function, module);
            break;
        case AstKind::kConstDeclStmt:
            bindLocal(static_cast<const ConstDeclStmt&>(statement), scope, function, module);
            break;
        case AstKind::kExprStmt:
            bindExpression(static_cast<const ExprStmt&>(statement).expression, scope, module);
            break;
        case AstKind::kIfStmt:
        {
            const auto& s = static_cast<const IfStmt&>(statement);
            for (const auto& branch : s.branches)
            {
                bindExpression(branch.condition, scope, module);
                if (branch.body)
                    bindBlock(*branch.body, scope, function, module);
            }
            if (s.elseBody)
                bindBlock(*s.elseBody, scope, function, module);
            break;
        }
        case AstKind::kForStmt:
        {
            const auto& s = static_cast<const ForStmt&>(statement);
            Scope* loopScope = m_context.makeScope(ScopeKind::kBlock, &scope, scope.owner());
            m_context.bindScope(statement, *loopScope);
            if (s.initializer)
                bindStatement(*s.initializer, *loopScope, function, module);
            bindExpression(s.condition, *loopScope, module);
            bindExpression(s.iteration, *loopScope, module);
            if (s.body)
                bindBlock(*s.body, *loopScope, function, module);
            break;
        }
        case AstKind::kWhileStmt:
        {
            const auto& s = static_cast<const WhileStmt&>(statement);
            bindExpression(s.condition, scope, module);
            if (s.body)
                bindBlock(*s.body, scope, function, module);
            break;
        }
        case AstKind::kReturnStmt:
            bindExpression(static_cast<const ReturnStmt&>(statement).value, scope, module);
            break;
        case AstKind::kThrowStmt:
            bindExpression(static_cast<const ThrowStmt&>(statement).value, scope, module);
            break;
        case AstKind::kInsertStmt:
            bindExpression(static_cast<const InsertStmt&>(statement).value, scope, module);
            break;
        case AstKind::kUpdateStmt:
        {
            const auto& s = static_cast<const UpdateStmt&>(statement);
            auto* table = resolveTable(s.table, scope, module, s.span);
            Scope* q = m_context.makeScope(ScopeKind::kQuery, &scope, scope.owner());
            m_context.bindScope(statement, *q);
            if (table)
                (void)defineQueryAlias(s.alias, *table, false, *q);
            bindExpression(s.where, *q, module);
            for (const auto& a : s.assignments)
            {
                bindExpression(a.target, *q, module);
                bindExpression(a.value, *q, module);
            }
            break;
        }
        case AstKind::kDeleteStmt:
        {
            const auto& s = static_cast<const DeleteStmt&>(statement);
            auto* table = resolveTable(s.table, scope, module, s.span);
            Scope* q = m_context.makeScope(ScopeKind::kQuery, &scope, scope.owner());
            m_context.bindScope(statement, *q);
            if (table)
                (void)defineQueryAlias(s.alias, *table, false, *q);
            bindExpression(s.where, *q, module);
            break;
        }
        case AstKind::kTransactionStmt:
        {
            const auto& s = static_cast<const TransactionStmt&>(statement);
            if (s.body)
                bindBlock(*s.body, scope, function, module);
            break;
        }
        case AstKind::kBlockStmt:
            bindBlock(static_cast<const BlockStmt&>(statement), scope, function, module);
            break;
        default:
            break;
        }
    }

    void SymbolBinder::bindLocal(const VarDeclStmt& statement,
        Scope& scope,
        FunctionSymbol* function,
        ModuleSymbol& module)
    {
        const auto& decl = statement.declaration;
        bindExpression(
            decl.initializer, scope, module); // declaration not visible in its own initializer

        const auto name = std::string_view(decl.name.text);
        if (scope.lookupLocal(name))
        {
            m_context.diagnostics().error(DiagnosticCode::kDuplicateLocal,
                statement.span,
                "duplicate local variable '" + std::string(name) + "'");
            return;
        }
        if (parameterExists(function, name))
        {
            m_context.diagnostics().error(DiagnosticCode::kParameterShadowing,
                statement.span,
                "local variable '" + std::string(name) +
                "' cannot shadow a parameter");
            return;
        }
        if (outerLocal(scope, name))
        {
            m_context.diagnostics().warning(DiagnosticCode::kLocalShadowing,
                statement.span,
                "local variable '" + std::string(name) +
                "' shadows an outer local");
        }

        auto* symbol = m_context.arena().make<VariableSymbol>(m_context.nextSymbolId(),
            SymbolKind::kLocalVariable,
            name,
            statement.span,
            m_context.memory());
        symbol->declaration = &statement;
        symbol->isConst = false;
        if (decl.type)
            symbol->type = m_typeResolver.resolve(decl.type, scope, module);
        (void)scope.define(symbol);
        m_context.bindDeclaration(statement, *symbol);
    }

    void SymbolBinder::bindLocal(const ConstDeclStmt& statement,
        Scope& scope,
        FunctionSymbol* function,
        ModuleSymbol& module)
    {
        const auto& decl = statement.declaration;
        bindExpression(decl.initializer, scope, module);

        const auto name = std::string_view(decl.name.text);
        if (scope.lookupLocal(name))
        {
            m_context.diagnostics().error(DiagnosticCode::kDuplicateLocal,
                statement.span,
                "duplicate local constant '" + std::string(name) + "'");
            return;
        }
        if (parameterExists(function, name))
        {
            m_context.diagnostics().error(DiagnosticCode::kParameterShadowing,
                statement.span,
                "local constant '" + std::string(name) +
                "' cannot shadow a parameter");
            return;
        }
        if (outerLocal(scope, name))
        {
            m_context.diagnostics().warning(DiagnosticCode::kLocalShadowing,
                statement.span,
                "local constant '" + std::string(name) +
                "' shadows an outer local");
        }

        auto* symbol = m_context.arena().make<VariableSymbol>(m_context.nextSymbolId(),
            SymbolKind::kLocalVariable,
            name,
            statement.span,
            m_context.memory());
        symbol->declaration = &statement;
        symbol->isConst = true;
        if (decl.type)
            symbol->type = m_typeResolver.resolve(decl.type, scope, module);
        (void)scope.define(symbol);
        m_context.bindDeclaration(statement, *symbol);
    }

    void SymbolBinder::bindExpression(const Expr* expression, Scope& scope, ModuleSymbol& module)
    {
        if (!expression)
            return;

        switch (expression->kind)
        {
        case AstKind::kIdentifierExpr:
        {
            const auto& e = static_cast<const IdentifierExpr&>(*expression);
            if (auto* symbol = resolveName(e.name.text, scope, module, e.span))
                m_context.bindReference(e, *symbol);
            break;
        }
        case AstKind::kUnaryExpr:
            bindExpression(static_cast<const UnaryExpr&>(*expression).operand, scope, module);
            break;
        case AstKind::kBinaryExpr:
        {
            const auto& e = static_cast<const BinaryExpr&>(*expression);
            bindExpression(e.left, scope, module);
            bindExpression(e.right, scope, module);
            break;
        }
        case AstKind::kAssignmentExpr:
        {
            const auto& e = static_cast<const AssignmentExpr&>(*expression);
            bindExpression(e.target, scope, module);
            bindExpression(e.value, scope, module);
            break;
        }
        case AstKind::kCallExpr:
        {
            const auto& e = static_cast<const CallExpr&>(*expression);
            bindExpression(e.callee, scope, module);
            for (auto* arg : e.arguments)
                bindExpression(arg, scope, module);
            if (auto* callee = m_context.referencedSymbol(e.callee))
            {
                if (callee->kind() == SymbolKind::kFunction ||
                    callee->kind() == SymbolKind::kExternFunction ||
                    callee->kind() == SymbolKind::kBuiltin)
                {
                    m_context.bindReference(e, *callee);
                }
                else
                {
                    m_context.diagnostics().error(DiagnosticCode::kNotCallable,
                        e.span,
                        "symbol '" + std::string(callee->name()) +
                        "' is not callable");
                }
            }
            break;
        }
        case AstKind::kMemberExpr:
        {
            const auto& e = static_cast<const MemberExpr&>(*expression);
            bindExpression(e.object, scope, module);
            Symbol* base = m_context.referencedSymbol(e.object);
            if (!base)
                break; // TypeChecker may recover inferred local member access later.
            if (auto* member = lookupMember(base, e.member.text))
            {
                m_context.bindReference(e, *member);
            }
            else
            {
                Scope* directMembers = memberScope(base);
                SemanticType* baseType = valueType(base);
                Scope* typedMembers = memberScope(baseType);

                if (directMembers || typedMembers)
                {
                    m_context.diagnostics().error(DiagnosticCode::kUnknownMember,
                        e.span,
                        "unknown member '" + std::string(e.member.text) +
                        "' on '" + std::string(base->name()) + "'");
                }
                else if (!baseType && base->kind() != SymbolKind::kLocalVariable)
                {
                    // Non-value namespaces/symbols can be rejected now. Primitive,
                    // array and inferred-value member semantics are deferred to
                    // TypeChecker (e.g. array length/append builtins).
                    m_context.diagnostics().error(DiagnosticCode::kInvalidMemberAccess,
                        e.span,
                        "symbol '" + std::string(base->name()) +
                        "' has no members");
                }
            }
            break;
        }
        case AstKind::kIndexExpr:
        {
            const auto& e = static_cast<const IndexExpr&>(*expression);
            bindExpression(e.object, scope, module);
            bindExpression(e.index, scope, module);
            break;
        }
        case AstKind::kNewObjectExpr:
        {
            const auto& e = static_cast<const NewObjectExpr&>(*expression);
            if (auto* symbol = resolveQualified(e.typeName, scope, module, e.span))
                m_context.bindReference(e, *symbol);
            for (const auto& field : e.fields)
                bindExpression(field.value, scope, module);
            break;
        }
        case AstKind::kNewArrayExpr:
        {
            const auto& e = static_cast<const NewArrayExpr&>(*expression);
            if (auto* symbol = resolveQualified(e.elementType, scope, module, e.span))
                m_context.bindReference(e, *symbol);
            bindExpression(e.initialLength, scope, module);
            for (auto* value : e.elements)
                bindExpression(value, scope, module);
            break;
        }
        case AstKind::kAnonymousObjectExpr:
        {
            const auto& e = static_cast<const AnonymousObjectExpr&>(*expression);
            for (const auto& field : e.fields)
                bindExpression(field.value, scope, module);
            break;
        }
        case AstKind::kQueryExpr:
            bindQuery(static_cast<const QueryExpr&>(*expression), scope, module);
            break;
        default:
            break;
        }
    }

    void SymbolBinder::bindQuery(const QueryExpr& query, Scope& outer, ModuleSymbol& module)
    {
        Scope* q = m_context.makeScope(ScopeKind::kQuery, &outer, outer.owner());
        m_context.bindScope(query, *q);

        if (auto* table = resolveTable(query.from.source, outer, module, query.span))
            (void)defineQueryAlias(query.from.alias, *table, false, *q);

        for (const auto& join : query.joins)
        {
            if (auto* table = resolveTable(join.source, outer, module, query.span))
                (void)defineQueryAlias(join.alias, *table, join.kind == JoinKind::kLeft, *q);
            bindExpression(join.condition, *q, module);
        }

        bindExpression(query.where, *q, module);
        for (auto* expr : query.groupBy)
            bindExpression(expr, *q, module);
        bindExpression(query.having, *q, module);
        for (const auto& item : query.orderBy)
            bindExpression(item.expression, *q, module);
        bindExpression(query.skip, *q, module);
        bindExpression(query.take, *q, module);
        bindExpression(query.projection, *q, module);
    }

    Symbol* SymbolBinder::resolveName(std::string_view name,
        Scope& lexicalScope,
        ModuleSymbol& module,
        SourceSpan span,
        bool diagnose)
    {
        for (Scope* s = &lexicalScope; s; s = s->parent())
        {
            if (auto* symbol = s->lookupLocal(name))
                return symbol;
            if (s == module.memberScope)
                break;
        }

        Symbol* imported = nullptr;
        for (auto* im : module.memberScope->importedModules())
        {
            if (!im || !im->memberScope)
                continue;
            if (auto* candidate = im->memberScope->lookupLocal(name))
            {
                if (imported && imported != candidate)
                {
                    if (diagnose)
                        m_context.diagnostics().error(DiagnosticCode::kAmbiguousSymbol,
                            span,
                            "symbol '" + std::string(name) +
                            "' is ambiguous between imported modules");
                    return nullptr;
                }
                imported = candidate;
            }
        }
        if (imported)
            return imported;

        if (auto* nested = resolveNestedVisible(name, module, span, false))
            return nested;
        if (auto* builtin = m_context.builtinScope()->lookupLocal(name))
            return builtin;

        if (diagnose)
            m_context.diagnostics().error(
                DiagnosticCode::kUndefinedSymbol, span, "undefined symbol '" + std::string(name) + "'");
        return nullptr;
    }

    Symbol* SymbolBinder::resolveNestedVisible(std::string_view name,
        ModuleSymbol& module,
        SourceSpan span,
        bool diagnose)
    {
        Symbol* found = nullptr;
        bool ambiguous = false;

        auto consider = [&](Symbol* candidate)
            {
                if (!candidate || candidate->kind() != SymbolKind::kTable)
                    return;
                if (!found)
                    found = candidate;
                else if (found != candidate)
                    ambiguous = true;
            };

        auto scanModule = [&](ModuleSymbol* m)
            {
                if (!m || !m->memberScope)
                    return;
                for (auto* top : m->memberScope->localSymbols())
                {
                    if (!top || top->kind() != SymbolKind::kDatabase)
                        continue;
                    auto* db = static_cast<DatabaseSymbol*>(top);
                    for (auto* dmember : db->memberScope->localSymbols())
                    {
                        if (!dmember)
                            continue;
                        if (dmember->kind() == SymbolKind::kTable && dmember->name() == name)
                        {
                            consider(dmember);
                        }
                        else if (dmember->kind() == SymbolKind::kSchema)
                        {
                            auto* schema = static_cast<SchemaSymbol*>(dmember);
                            consider(schema->memberScope->lookupLocal(name));
                        }
                    }
                }
            };

        scanModule(&module);
        for (auto* imported : module.memberScope->importedModules())
            scanModule(imported);

        if (ambiguous)
        {
            if (diagnose)
                m_context.diagnostics().error(DiagnosticCode::kAmbiguousSymbol,
                    span,
                    "short name '" + std::string(name) +
                    "' is ambiguous; use a qualified name");
            return nullptr;
        }
        return found;
    }

    Symbol* SymbolBinder::resolveQualified(const QualifiedName& name,
        Scope& lexicalScope,
        ModuleSymbol& module,
        SourceSpan span,
        bool diagnose)
    {
        if (name.parts.empty())
            return nullptr;
        if (name.parts.size() == 1)
        {
            Symbol* direct = resolveName(name.parts.front().text, lexicalScope, module, span, false);
            if (direct)
                return direct;
            Symbol* nested = resolveNestedVisible(name.parts.front().text, module, span, diagnose);
            if (nested)
                return nested;
            if (diagnose)
                m_context.diagnostics().error(DiagnosticCode::kUndefinedSymbol,
                    span,
                    "undefined symbol '" +
                    std::string(name.parts.front().text) + "'");
            return nullptr;
        }

        Symbol* current = resolveName(name.parts.front().text, lexicalScope, module, span, false);
        std::size_t index = 1;
        if (!current)
        {
            std::string prefix;
            for (std::size_t i = 0; i + 1 < name.parts.size(); ++i)
            {
                if (!prefix.empty())
                    prefix.push_back('.');
                prefix.append(name.parts[i].text);
                if (auto* m = m_context.findModule(prefix))
                {
                    current = m;
                    index = i + 1;
                }
            }
        }
        if (!current)
        {
            if (diagnose)
                m_context.diagnostics().error(DiagnosticCode::kUndefinedSymbol,
                    span,
                    "undefined symbol '" + qualifiedText(name) + "'");
            return nullptr;
        }
        for (; index < name.parts.size(); ++index)
        {
            auto* ms = memberScope(current);
            if (!ms)
            {
                if (diagnose)
                    m_context.diagnostics().error(DiagnosticCode::kInvalidMemberAccess,
                        span,
                        "symbol '" + std::string(current->name()) +
                        "' has no members");
                return nullptr;
            }
            current = ms->lookupLocal(name.parts[index].text);
            if (!current)
            {
                if (diagnose)
                    m_context.diagnostics().error(DiagnosticCode::kUndefinedSymbol,
                        span,
                        "undefined symbol '" + qualifiedText(name) + "'");
                return nullptr;
            }
        }
        return current;
    }

    Symbol* SymbolBinder::lookupMember(Symbol* base, std::string_view member) const
    {
        if (!base)
            return nullptr;
        if (auto* scope = memberScope(base))
        {
            if (auto* symbol = scope->lookupLocal(member))
                return symbol;
        }
        if (auto* type = valueType(base))
        {
            if (auto* scope = memberScope(type))
                return scope->lookupLocal(member);
        }
        return nullptr;
    }

    Scope* SymbolBinder::memberScope(Symbol* symbol) const
    {
        if (!symbol)
            return nullptr;
        switch (symbol->kind())
        {
        case SymbolKind::kModule:
            return static_cast<ModuleSymbol*>(symbol)->memberScope;
        case SymbolKind::kDatabase:
            return static_cast<DatabaseSymbol*>(symbol)->memberScope;
        case SymbolKind::kSchema:
            return static_cast<SchemaSymbol*>(symbol)->memberScope;
        case SymbolKind::kTable:
            return static_cast<TableSymbol*>(symbol)->memberScope;
        case SymbolKind::kStruct:
            return static_cast<StructSymbol*>(symbol)->memberScope;
        case SymbolKind::kEnum:
            return static_cast<EnumSymbol*>(symbol)->memberScope;
        case SymbolKind::kExternNamespace:
            return static_cast<ExternNamespaceSymbol*>(symbol)->memberScope;
        default:
            return nullptr;
        }
    }

    Scope* SymbolBinder::memberScope(SemanticType* type) const
    {
        if (!type)
            return nullptr;
        if (type->kind() == SemanticTypeKind::kNullable)
            type = static_cast<NullableType*>(type)->inner();
        switch (type->kind())
        {
        case SemanticTypeKind::kStruct:
            return static_cast<StructType*>(type)->symbol()->memberScope;
        case SemanticTypeKind::kTable:
            return static_cast<TableType*>(type)->symbol()->memberScope;
        case SemanticTypeKind::kEnum:
            return static_cast<EnumType*>(type)->symbol()->memberScope;
        default:
            return nullptr;
        }
    }

    SemanticType* SymbolBinder::valueType(Symbol* symbol) const
    {
        if (!symbol)
            return nullptr;
        switch (symbol->kind())
        {
        case SymbolKind::kGlobalVariable:
        case SymbolKind::kLocalVariable:
        case SymbolKind::kParameter:
            return static_cast<VariableSymbol*>(symbol)->type;
        case SymbolKind::kField:
            return static_cast<FieldSymbol*>(symbol)->type;
        case SymbolKind::kQueryAlias:
            return static_cast<QueryAliasSymbol*>(symbol)->type;
        case SymbolKind::kTable:
            return static_cast<TableSymbol*>(symbol)->type;
        case SymbolKind::kStruct:
            return static_cast<StructSymbol*>(symbol)->type;
        case SymbolKind::kEnum:
            return static_cast<EnumSymbol*>(symbol)->type;
        default:
            return nullptr;
        }
    }

    TableSymbol* SymbolBinder::resolveTable(const QualifiedName& name,
        Scope& scope,
        ModuleSymbol& module,
        SourceSpan span)
    {
        Symbol* symbol = resolveQualified(name, scope, module, span, true);
        if (!symbol)
            return nullptr;
        if (symbol->kind() != SymbolKind::kTable)
        {
            m_context.diagnostics().error(DiagnosticCode::kQuerySourceNotTable,
                span,
                "query source '" + qualifiedText(name) + "' is not a table");
            return nullptr;
        }
        return static_cast<TableSymbol*>(symbol);
    }

    QueryAliasSymbol* SymbolBinder::defineQueryAlias(const Identifier& alias,
        TableSymbol& table,
        bool nullable,
        Scope& queryScope)
    {
        const auto name = std::string_view(alias.text);
        if (queryScope.lookupLocal(name))
        {
            m_context.diagnostics().error(DiagnosticCode::kDuplicateQueryAlias,
                alias.span,
                "duplicate query alias '" + std::string(name) + "'");
            return nullptr;
        }
        auto* symbol = m_context.arena().make<QueryAliasSymbol>(
            m_context.nextSymbolId(), SymbolKind::kQueryAlias, name, alias.span, m_context.memory());
        symbol->type = nullable ? static_cast<SemanticType*>(m_context.types().nullable(table.type))
            : static_cast<SemanticType*>(table.type);
        (void)queryScope.define(symbol);
        return symbol;
    }

    bool SymbolBinder::parameterExists(FunctionSymbol* function, std::string_view name) const
    {
        return function && function->functionScope && function->functionScope->lookupLocal(name) &&
            function->functionScope->lookupLocal(name)->kind() == SymbolKind::kParameter;
    }

    Symbol* SymbolBinder::outerLocal(Scope& scope, std::string_view name) const
    {
        for (Scope* parent = scope.parent(); parent; parent = parent->parent())
        {
            if (parent->kind() == ScopeKind::kFunction || parent->kind() == ScopeKind::kModule)
                break;
            if (auto* symbol = parent->lookupLocal(name))
            {
                if (symbol->kind() == SymbolKind::kLocalVariable)
                    return symbol;
            }
        }
        return nullptr;
    }

} // namespace indigo
