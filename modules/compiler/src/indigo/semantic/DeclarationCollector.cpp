/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/DeclarationCollector.hpp"

namespace indigo
{

    template <typename T>
    T* as(Symbol* symbol, SymbolKind expected)
    {
        if (!symbol || symbol->kind() != expected)
        {
            return nullptr;
        }
        return static_cast<T*>(symbol);
    }

    std::string duplicateMessage(std::string_view noun, std::string_view name)
    {

        std::string out = "duplicate ";
        out.append(noun);
        out.append(" '");
        out.append(name);
        out.push_back('\'');
        return out;
    }

    bool DeclarationCollector::collect(const AstModule& module)
    {
        auto* moduleSymbol = m_context.getOrCreateModule(module);
        collectModule(module, *moduleSymbol);
        return !m_context.diagnostics().hasErrors();
    }

    bool DeclarationCollector::collect(const AstModule& module, std::string_view logicalPath)
    {

        auto* moduleSymbol = m_context.getOrCreateModule(module);
        const bool sourceRegistered = m_context.registerSource(logicalPath, module, *moduleSymbol);

        collectModule(module, *moduleSymbol);
        return sourceRegistered && !m_context.diagnostics().hasErrors();
    }

    void DeclarationCollector::collectModule(const AstModule& module, ModuleSymbol& symbol)
    {

        for (auto* import : module.imports)
        {
            symbol.pendingImports.push_back(PendingImport{
                .declaration = import,
                .sourceModule = &module,
                });
        }

        for (auto* decl : module.declarations)
        {
            if (decl)
            {
                collectDecl(*decl, *symbol.memberScope, symbol);
            }
        }
    }

    void DeclarationCollector::collectDecl(const Decl& decl, Scope& scope, ModuleSymbol& module)
    {

        switch (decl.kind)
        {
        case AstKind::kDatabaseDecl:
            collectDatabase(static_cast<const DatabaseDecl&>(decl), scope, module);
            break;
        case AstKind::kStructDecl:
            collectStruct(static_cast<const StructDecl&>(decl), scope);
            break;
        case AstKind::kEnumDecl:
            collectEnum(static_cast<const EnumDecl&>(decl), scope);
            break;
        case AstKind::kFuncDecl:
            collectFunction(static_cast<const FuncDecl&>(decl), scope);
            break;
        case AstKind::kExternFuncDecl:
            collectExternFunction(static_cast<const ExternFuncDecl&>(decl), scope);
            break;
        case AstKind::kExternNamespaceDecl:
            collectExternNamespace(static_cast<const ExternNamespaceDecl&>(decl), scope);
            break;
        case AstKind::kGlobalVarDecl:
            collectGlobalVar(static_cast<const GlobalVarDecl&>(decl), scope);
            break;
        case AstKind::kGlobalConstDecl:
            collectGlobalConst(static_cast<const GlobalConstDecl&>(decl), scope);
            break;
        default:
            break;
        }
    }

    void DeclarationCollector::collectDatabase(const DatabaseDecl& decl,
        Scope& scope,
        ModuleSymbol& module)
    {

        const auto name = std::string_view(decl.name.text);
        DatabaseSymbol* symbol = nullptr;

        if (auto* existing = scope.lookupLocal(name))
        {
            symbol = as<DatabaseSymbol>(existing, SymbolKind::kDatabase);

            if (!symbol)
            {
                m_context.diagnostics().error(DiagnosticCode::kConflictingMergedDeclaration,
                    decl.span,
                    duplicateMessage("symbol", name));
                return;
            }
        }
        else
        {
            symbol = m_context.arena().make<DatabaseSymbol>(
                m_context.nextSymbolId(), SymbolKind::kDatabase, name, decl.span, m_context.memory());

            symbol->memberScope = m_context.makeScope(ScopeKind::kDatabase, &scope, symbol);

            (void)scope.define(symbol);
        }

        symbol->declarations.push_back(&decl);
        m_context.bindDeclaration(decl, *symbol);

        for (auto* member : decl.members)
        {
            if (!member)
            {
                continue;
            }

            if (member->kind == AstKind::kSchemaDecl)
            {
                collectSchema(
                    static_cast<const SchemaDecl&>(*member), *symbol->memberScope, module);
            }
            else if (member->kind == AstKind::kTableDecl)
            {
                collectTable(static_cast<const TableDecl&>(*member), *symbol->memberScope);
            }
        }
    }

    void DeclarationCollector::collectSchema(const SchemaDecl& decl,
        Scope& scope,
        ModuleSymbol&)
    {

        const auto name = std::string_view(decl.name.text);
        SchemaSymbol* symbol = nullptr;

        if (auto* existing = scope.lookupLocal(name))
        {
            symbol = as<SchemaSymbol>(existing, SymbolKind::kSchema);

            if (!symbol)
            {
                m_context.diagnostics().error(DiagnosticCode::kConflictingMergedDeclaration,
                    decl.span,
                    duplicateMessage("symbol", name));
                return;
            }
        }
        else
        {
            symbol = m_context.arena().make<SchemaSymbol>(
                m_context.nextSymbolId(), SymbolKind::kSchema, name, decl.span, m_context.memory());

            symbol->memberScope = m_context.makeScope(ScopeKind::kSchema, &scope, symbol);

            (void)scope.define(symbol);
        }

        symbol->declarations.push_back(&decl);
        m_context.bindDeclaration(decl, *symbol);

        for (auto* table : decl.tables)
        {
            if (table)
            {
                collectTable(*table, *symbol->memberScope);
            }
        }
    }

    void DeclarationCollector::collectTable(const TableDecl& decl, Scope& scope)
    {

        const auto name = std::string_view(decl.name.text);

        if (scope.lookupLocal(name))
        {
            m_context.diagnostics().error(
                DiagnosticCode::kDuplicateTable, decl.span, duplicateMessage("table", name));
            return;
        }

        auto* symbol = m_context.arena().make<TableSymbol>(
            m_context.nextSymbolId(), SymbolKind::kTable, name, decl.span, m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->memberScope = m_context.makeScope(ScopeKind::kType, &scope, symbol);

        symbol->type = m_context.arena().make<TableType>(symbol);

        (void)scope.define(symbol);

        collectFields(
            decl.fields, *symbol->memberScope, symbol->fields, DiagnosticCode::kDuplicateField);
    }

    void DeclarationCollector::collectStruct(const StructDecl& decl, Scope& scope)
    {

        const auto name = std::string_view(decl.name.text);

        auto* symbol = m_context.arena().make<StructSymbol>(
            m_context.nextSymbolId(), SymbolKind::kStruct, name, decl.span, m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->memberScope = m_context.makeScope(ScopeKind::kType, &scope, symbol);

        symbol->type = m_context.arena().make<StructType>(symbol);

        if (!defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol"))
        {
            return;
        }

        collectFields(
            decl.fields, *symbol->memberScope, symbol->fields, DiagnosticCode::kDuplicateField);
    }

    void DeclarationCollector::collectEnum(const EnumDecl& decl, Scope& scope)
    {

        const auto name = std::string_view(decl.name.text);

        auto* symbol = m_context.arena().make<EnumSymbol>(
            m_context.nextSymbolId(), SymbolKind::kEnum, name, decl.span, m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->memberScope = m_context.makeScope(ScopeKind::kType, &scope, symbol);

        symbol->type = m_context.arena().make<EnumType>(symbol);
        symbol->baseType = decl.baseType;

        if (!defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol"))
        {
            return;
        }

        u32 ordinal = 0;
        for (auto* member : decl.members)
        {
            if (!member)
            {
                continue;
            }

            const auto memberName = std::string_view(member->name.text);
            auto* memberSymbol = m_context.arena().make<EnumMemberSymbol>(m_context.nextSymbolId(),
                SymbolKind::kEnumMember,
                memberName,
                member->span,
                m_context.memory());

            memberSymbol->declaration = member;
            m_context.bindDeclaration(*member, *memberSymbol);
            memberSymbol->ordinal = ordinal++;

            if (!symbol->memberScope->define(memberSymbol))
            {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateEnumMember,
                    member->span,
                    duplicateMessage("enum member", memberName));
                continue;
            }

            symbol->members.push_back(memberSymbol);
        }
    }

    void DeclarationCollector::collectFunction(const FuncDecl& decl, Scope& scope)
    {

        const auto name = std::string_view(decl.name.text);

        auto* symbol = m_context.arena().make<FunctionSymbol>(
            m_context.nextSymbolId(), SymbolKind::kFunction, name, decl.span, m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->isInit = name == "init";
        symbol->functionScope = m_context.makeScope(ScopeKind::kFunction, &scope, symbol);

        if (!defineOrDiagnose(scope,
            symbol,
            symbol->isInit ? DiagnosticCode::kDuplicateInit
            : DiagnosticCode::kDuplicateSymbol,
            symbol->isInit ? "init function" : "symbol"))
        {
            return;
        }

        if (symbol->isInit && (!decl.parameters.empty() || decl.returnType != nullptr))
        {

            m_context.diagnostics().error(DiagnosticCode::kInvalidInitSignature,
                decl.span,
                "init must have no parameters and no return type");
        }

        u32 index = 0;
        for (const auto& parameter : decl.parameters)
        {
            auto* param = m_context.arena().make<ParameterSymbol>(m_context.nextSymbolId(),
                SymbolKind::kParameter,
                std::string_view(parameter.name.text),
                parameter.name.span,
                m_context.memory());

            param->declaration = &decl;
            param->index = index++;

            if (!symbol->functionScope->define(param))
            {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateParameter,
                    parameter.name.span,
                    duplicateMessage("parameter", parameter.name.text));
                continue;
            }

            symbol->parameters.push_back(param);
        }
    }

    void DeclarationCollector::collectExternFunction(const ExternFuncDecl& decl,
        Scope& scope,
        ExternNamespaceSymbol* parentNamespace)
    {

        const auto name = std::string_view(decl.name.text);

        auto* symbol = m_context.arena().make<ExternFunctionSymbol>(
            m_context.nextSymbolId(), SymbolKind::kExternFunction, name, decl.span, m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->functionScope = m_context.makeScope(ScopeKind::kFunction, &scope, symbol);

        if (!defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol"))
        {
            return;
        }

        u32 index = 0;
        for (const auto& parameter : decl.parameters)
        {
            auto* param = m_context.arena().make<ParameterSymbol>(m_context.nextSymbolId(),
                SymbolKind::kParameter,
                std::string_view(parameter.name.text),
                parameter.name.span,
                m_context.memory());

            param->declaration = &decl;
            param->index = index++;

            if (!symbol->functionScope->define(param))
            {
                m_context.diagnostics().error(DiagnosticCode::kDuplicateParameter,
                    parameter.name.span,
                    duplicateMessage("parameter", parameter.name.text));
                continue;
            }

            symbol->parameters.push_back(param);
        }

        if (parentNamespace)
        {
            parentNamespace->functions.push_back(symbol);
        }
    }

    void DeclarationCollector::collectExternNamespace(const ExternNamespaceDecl& decl,
        Scope& scope)
    {

        const auto name = std::string_view(decl.name.text);

        auto* symbol = m_context.arena().make<ExternNamespaceSymbol>(m_context.nextSymbolId(),
            SymbolKind::kExternNamespace,
            name,
            decl.span,
            m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->memberScope = m_context.makeScope(ScopeKind::kExternNamespace, &scope, symbol);

        if (!defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol"))
        {
            return;
        }

        for (auto* fn : decl.functions)
        {
            if (fn)
            {
                collectExternFunction(*fn, *symbol->memberScope, symbol);
            }
        }
    }

    void DeclarationCollector::collectGlobalVar(const GlobalVarDecl& decl, Scope& scope)
    {

        auto* symbol =
            m_context.arena().make<VariableSymbol>(m_context.nextSymbolId(),
                SymbolKind::kGlobalVariable,
                std::string_view(decl.declaration.name.text),
                decl.span,
                m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->isGlobal = true;
        symbol->isConst = false;

        (void)defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol");
    }

    void DeclarationCollector::collectGlobalConst(const GlobalConstDecl& decl, Scope& scope)
    {

        auto* symbol =
            m_context.arena().make<VariableSymbol>(m_context.nextSymbolId(),
                SymbolKind::kGlobalVariable,
                std::string_view(decl.declaration.name.text),
                decl.span,
                m_context.memory());

        symbol->declaration = &decl;
        m_context.bindDeclaration(decl, *symbol);
        symbol->isGlobal = true;
        symbol->isConst = true;

        (void)defineOrDiagnose(scope, symbol, DiagnosticCode::kDuplicateSymbol, "symbol");
    }

    void DeclarationCollector::collectFields(const std::pmr::vector<FieldDecl*>& fields,
        Scope& memberScope,
        std::pmr::vector<FieldSymbol*>& out,
        DiagnosticCode duplicateCode)
    {

        u32 index = 0;

        for (auto* field : fields)
        {
            if (!field)
            {
                continue;
            }

            const auto name = std::string_view(field->name.text);

            auto* symbol = m_context.arena().make<FieldSymbol>(
                m_context.nextSymbolId(), SymbolKind::kField, name, field->span, m_context.memory());

            symbol->declaration = field;
            m_context.bindDeclaration(*field, *symbol);
            symbol->index = index++;

            if (!memberScope.define(symbol))
            {
                m_context.diagnostics().error(
                    duplicateCode, field->span, duplicateMessage("field", name));
                continue;
            }

            out.push_back(symbol);
        }
    }

    Symbol* DeclarationCollector::defineOrDiagnose(Scope& scope,
        Symbol* symbol,
        DiagnosticCode duplicateCode,
        std::string_view noun)
    {

        if (scope.define(symbol))
        {
            return symbol;
        }

        m_context.diagnostics().error(
            duplicateCode, symbol->span(), duplicateMessage(noun, symbol->name()));

        return nullptr;
    }

    std::string DeclarationCollector::qualifiedModuleName(const AstModule& module)
    {

        std::string out;

        for (std::size_t i = 0; i < module.name.parts.size(); ++i)
        {
            if (i != 0)
            {
                out.push_back('.');
            }
            out.append(module.name.parts[i].text);
        }

        return out;
    }

} // namespace indigo
