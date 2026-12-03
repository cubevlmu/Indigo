/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/TypeResolver.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace indigo
{

    std::string lowerAscii(std::string_view value)
    {
        std::string out;
        out.reserve(value.size());

        for (const unsigned char ch : value)
        {
            out.push_back(static_cast<char>(std::tolower(ch)));
        }

        return out;
    }

    std::string qualifiedNameText(const QualifiedName& name)
    {
        std::string out;

        for (std::size_t i = 0; i < name.parts.size(); ++i)
        {
            if (i != 0)
            {
                out.push_back('.');
            }
            out.append(name.parts[i].text);
        }

        return out;
    }

    bool TypeResolver::resolveAll()
    {
        for (auto* module : m_context.modules())
        {
            if (module)
            {
                resolveModule(*module);
            }
        }

        return !m_context.diagnostics().hasErrors();
    }

    SemanticType* TypeResolver::resolve(const TypeSyntax* syntax,
        Scope& lexicalScope,
        ModuleSymbol& module)
    {

        if (!syntax)
        {
            return m_context.types().errorType();
        }

        if (auto* cached = m_context.typeFor(syntax))
        {
            return cached;
        }

        SemanticType* resolved = m_context.types().errorType();

        switch (syntax->kind)
        {
        case AstKind::kNamedTypeSyntax:
            resolved =
                resolveNamed(static_cast<const NamedTypeSyntax&>(*syntax), lexicalScope, module);
            break;

        case AstKind::kArrayTypeSyntax:
        {
            const auto& arraySyntax = static_cast<const ArrayTypeSyntax&>(*syntax);

            SemanticType* element = resolve(arraySyntax.element, lexicalScope, module);

            if (element->kind() != SemanticTypeKind::kError)
            {
                resolved = m_context.types().array(element);
            }
            break;
        }

        case AstKind::kNullableTypeSyntax:
        {
            const auto& nullableSyntax = static_cast<const NullableTypeSyntax&>(*syntax);

            SemanticType* inner = resolve(nullableSyntax.inner, lexicalScope, module);

            if (inner->kind() == SemanticTypeKind::kError)
            {
                break;
            }

            if (inner->kind() == SemanticTypeKind::kNullable || inner->kind() == SemanticTypeKind::kNull)
            {

                m_context.diagnostics().error(DiagnosticCode::kInvalidNullableType,
                    syntax->span,
                    "nullable type cannot wrap another nullable/null type");
                break;
            }

            resolved = m_context.types().nullable(inner);
            break;
        }

        default:
            m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                syntax->span,
                "AST node is not a valid type syntax");
            break;
        }

        m_context.bindTypeSyntax(*syntax, resolved);
        return resolved;
    }

    void TypeResolver::resolveModule(ModuleSymbol& module)
    {
        if (!module.memberScope)
        {
            return;
        }

        for (auto* symbol : module.memberScope->localSymbols())
        {
            if (symbol)
            {
                resolveSymbol(*symbol, module);
            }
        }
    }

    void TypeResolver::resolveSymbol(Symbol& symbol, ModuleSymbol& module)
    {

        switch (symbol.kind())
        {
        case SymbolKind::kDatabase:
        case SymbolKind::kSchema:
        case SymbolKind::kExternNamespace:
        {
            if (auto* members = memberScope(&symbol))
            {
                for (auto* child : members->localSymbols())
                {
                    if (child)
                    {
                        resolveSymbol(*child, module);
                    }
                }
            }
            break;
        }

        case SymbolKind::kTable:
            resolveTable(static_cast<TableSymbol&>(symbol), module);
            break;

        case SymbolKind::kStruct:
            resolveStruct(static_cast<StructSymbol&>(symbol), module);
            break;

        case SymbolKind::kFunction:
        case SymbolKind::kExternFunction:
            resolveFunction(static_cast<FunctionSymbol&>(symbol), module);
            break;

        case SymbolKind::kGlobalVariable:
            resolveGlobal(static_cast<VariableSymbol&>(symbol), module);
            break;

        default:
            break;
        }
    }

    void TypeResolver::resolveTable(TableSymbol& symbol, ModuleSymbol& module)
    {

        if (!symbol.memberScope)
        {
            return;
        }

        for (auto* field : symbol.fields)
        {
            if (!field || !field->declaration)
            {
                continue;
            }

            const auto* declaration = static_cast<const FieldDecl*>(field->declaration);

            if (!declaration->type)
            {
                m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                    declaration->span,
                    "table field '" + std::string(field->name()) +
                    "' requires an explicit type");
                field->type = m_context.types().errorType();
                continue;
            }

            field->type = resolve(declaration->type, *symbol.memberScope, module);
        }
    }

    void TypeResolver::resolveStruct(StructSymbol& symbol, ModuleSymbol& module)
    {

        if (!symbol.memberScope)
        {
            return;
        }

        for (auto* field : symbol.fields)
        {
            if (!field || !field->declaration)
            {
                continue;
            }

            const auto* declaration = static_cast<const FieldDecl*>(field->declaration);

            if (!declaration->type)
            {
                m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                    declaration->span,
                    "struct field '" + std::string(field->name()) +
                    "' requires an explicit type");
                field->type = m_context.types().errorType();
                continue;
            }

            field->type = resolve(declaration->type, *symbol.memberScope, module);
        }
    }

    void TypeResolver::resolveFunction(FunctionSymbol& symbol, ModuleSymbol& module)
    {

        if (!symbol.functionScope || !symbol.declaration)
        {
            return;
        }

        const TypeSyntax* returnSyntax = nullptr;
        const std::pmr::vector<ParameterDecl>* parameters = nullptr;

        if (const auto* declaration = dynamic_cast<const FuncDecl*>(symbol.declaration))
        {
            returnSyntax = declaration->returnType;
            parameters = &declaration->parameters;
        }
        else if (const auto* declaration = dynamic_cast<const ExternFuncDecl*>(symbol.declaration))
        {
            returnSyntax = declaration->returnType;
            parameters = &declaration->parameters;
        }
        else
        {
            m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference, symbol.span(),
                "function symbol has no function declaration");
            return;
        }

        if (returnSyntax)
        {
            symbol.returnType = resolve(returnSyntax, *symbol.functionScope, module);
        }

        const std::size_t count = std::min(symbol.parameters.size(), parameters->size());

        for (std::size_t i = 0; i < count; ++i)
        {
            auto* parameterSymbol = symbol.parameters[i];
            const auto& parameterSyntax = (*parameters)[i];

            if (!parameterSyntax.type)
            {
                m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                    parameterSyntax.name.span,
                    "parameter '" + std::string(parameterSymbol->name()) +
                    "' requires an explicit type");
                parameterSymbol->type = m_context.types().errorType();
                continue;
            }

            parameterSymbol->type = resolve(parameterSyntax.type, *symbol.functionScope, module);
        }
    }

    void TypeResolver::resolveGlobal(VariableSymbol& symbol, ModuleSymbol& module)
    {

        if (!symbol.declaration || !symbol.declaringScope)
        {
            return;
        }

        const TypeSyntax* syntax = nullptr;

        if (symbol.declaration->kind == AstKind::kGlobalVarDecl)
        {
            const auto* declaration = static_cast<const GlobalVarDecl*>(symbol.declaration);
            syntax = declaration->declaration.type;
        }
        else if (symbol.declaration->kind == AstKind::kGlobalConstDecl)
        {
            const auto* declaration = static_cast<const GlobalConstDecl*>(symbol.declaration);
            syntax = declaration->declaration.type;
        }

        // No explicit type means TypeChecker will infer from the initializer.
        if (!syntax)
        {
            return;
        }

        symbol.type = resolve(syntax, *symbol.declaringScope, module);
    }

    SemanticType* TypeResolver::resolveNamed(const NamedTypeSyntax& syntax,
        Scope& lexicalScope,
        ModuleSymbol& module)
    {

        if (syntax.name.parts.empty())
        {
            m_context.diagnostics().error(
                DiagnosticCode::kInvalidTypeReference, syntax.span, "empty type name");
            return m_context.types().errorType();
        }

        if (syntax.name.parts.size() == 1)
        {
            const auto name = std::string_view(syntax.name.parts.front().text);

            if (auto* builtin = builtinType(name))
            {
                return builtin;
            }
        }

        Symbol* symbol = resolveQualifiedSymbol(syntax.name, lexicalScope, module, syntax.span);

        if (!symbol)
        {
            return m_context.types().errorType();
        }

        SemanticType* type = typeFromSymbol(symbol);

        if (!type)
        {
            m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                syntax.span,
                "'" + qualifiedNameText(syntax.name) +
                "' does not name a type");
            return m_context.types().errorType();
        }

        return type;
    }

    Symbol* TypeResolver::resolveQualifiedSymbol(const QualifiedName& name,
        Scope& lexicalScope,
        ModuleSymbol& module,
        SourceSpan span)
    {

        if (name.parts.empty())
        {
            return nullptr;
        }

        if (name.parts.size() == 1)
        {
            Symbol* symbol = lookupSimple(name.parts.front().text, lexicalScope, module, span);

            if (!symbol)
            {
                m_context.diagnostics().error(DiagnosticCode::kUnknownType,
                    span,
                    "unknown type '" + std::string(name.parts.front().text) +
                    "'");
            }

            return symbol;
        }

        // First try normal lexical/module/import lookup for the first component.
        Symbol* current = lookupSimple(name.parts.front().text, lexicalScope, module, span);

        std::size_t partIndex = 1;

        // If that failed, allow a fully-qualified module prefix such as
        // package.models.User. Find the longest module-name prefix.
        if (!current)
        {
            std::string prefix;

            for (std::size_t i = 0; i + 1 < name.parts.size(); ++i)
            {
                if (!prefix.empty())
                {
                    prefix.push_back('.');
                }
                prefix.append(name.parts[i].text);

                if (auto* qualifiedModule = m_context.findModule(prefix))
                {
                    current = qualifiedModule;
                    partIndex = i + 1;
                }
            }
        }

        if (!current)
        {
            m_context.diagnostics().error(
                DiagnosticCode::kUnknownType, span, "unknown type '" + qualifiedNameText(name) + "'");
            return nullptr;
        }

        for (; partIndex < name.parts.size(); ++partIndex)
        {
            auto* scope = memberScope(current);
            if (!scope)
            {
                m_context.diagnostics().error(DiagnosticCode::kInvalidTypeReference,
                    span,
                    "'" + std::string(current->name()) + "' has no members");
                return nullptr;
            }

            current = scope->lookupLocal(name.parts[partIndex].text);

            if (!current)
            {
                m_context.diagnostics().error(DiagnosticCode::kUnknownType,
                    span,
                    "unknown type '" + qualifiedNameText(name) + "'");
                return nullptr;
            }
        }

        return current;
    }

    Symbol* TypeResolver::lookupSimple(std::string_view name,
        Scope& lexicalScope,
        ModuleSymbol& module,
        SourceSpan span)
    {

        // Lexical lookup up to and including this module.
        for (Scope* scope = &lexicalScope; scope != nullptr; scope = scope->parent())
        {

            if (auto* symbol = scope->lookupLocal(name))
            {
                return symbol;
            }

            if (scope == module.memberScope)
            {
                break;
            }
        }

        Symbol* imported = nullptr;

        for (auto* importedModule : module.memberScope->importedModules())
        {
            if (!importedModule || !importedModule->memberScope)
            {
                continue;
            }

            if (auto* candidate = importedModule->memberScope->lookupLocal(name))
            {

                if (imported && imported != candidate)
                {
                    m_context.diagnostics().error(DiagnosticCode::kAmbiguousType,
                        span,
                        "type name '" + std::string(name) +
                        "' is ambiguous between imported modules");
                    return nullptr;
                }

                imported = candidate;
            }
        }

        if (imported)
        {
            return imported;
        }

        // Database tables are nested under database/schema scopes, but Indigo
        // permits a unique table short name (e.g. `User`) inside a module.
        // Multiple matching tables require an explicit qualified name.
        Symbol* nested = nullptr;
        bool ambiguous = false;

        auto consider = [&](Symbol* candidate)
            {
                if (!candidate || candidate->kind() != SymbolKind::kTable)
                {
                    return;
                }
                if (!nested)
                {
                    nested = candidate;
                }
                else if (nested != candidate)
                {
                    ambiguous = true;
                }
            };

        auto scanModule = [&](ModuleSymbol* visibleModule)
            {
                if (!visibleModule || !visibleModule->memberScope)
                {
                    return;
                }

                for (auto* top : visibleModule->memberScope->localSymbols())
                {
                    if (!top || top->kind() != SymbolKind::kDatabase)
                    {
                        continue;
                    }

                    auto* database = static_cast<DatabaseSymbol*>(top);
                    for (auto* member : database->memberScope->localSymbols())
                    {
                        if (!member)
                        {
                            continue;
                        }

                        if (member->kind() == SymbolKind::kTable && member->name() == name)
                        {
                            consider(member);
                        }
                        else if (member->kind() == SymbolKind::kSchema)
                        {
                            auto* schema = static_cast<SchemaSymbol*>(member);
                            consider(schema->memberScope->lookupLocal(name));
                        }
                    }
                }
            };

        scanModule(&module);
        for (auto* visible : module.memberScope->importedModules())
        {
            scanModule(visible);
        }

        if (ambiguous)
        {
            m_context.diagnostics().error(DiagnosticCode::kAmbiguousType,
                span,
                "type name '" + std::string(name) +
                "' is ambiguous; use a qualified name");
            return nullptr;
        }

        return nested;
    }

    Scope* TypeResolver::memberScope(Symbol* symbol)
    {
        if (!symbol)
        {
            return nullptr;
        }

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
        case SymbolKind::kFunction:
        case SymbolKind::kExternFunction:
            return static_cast<FunctionSymbol*>(symbol)->functionScope;
        default:
            return nullptr;
        }
    }

    SemanticType* TypeResolver::typeFromSymbol(Symbol* symbol)
    {
        if (!symbol)
        {
            return nullptr;
        }

        switch (symbol->kind())
        {
        case SymbolKind::kStruct:
            return static_cast<StructSymbol*>(symbol)->type;
        case SymbolKind::kTable:
            return static_cast<TableSymbol*>(symbol)->type;
        case SymbolKind::kEnum:
            return static_cast<EnumSymbol*>(symbol)->type;
        default:
            return nullptr;
        }
    }

    SemanticType* TypeResolver::builtinType(std::string_view name) const
    {

        const std::string normalized = lowerAscii(name);
        auto& types = m_context.types();

        if (normalized == "bool")
            return types.primitive(SemanticTypeKind::kBool);
        if (normalized == "char")
            return types.primitive(SemanticTypeKind::kChar);

        if (normalized == "int" || normalized == "int32")
            return types.primitive(SemanticTypeKind::kInt32);
        if (normalized == "int64")
            return types.primitive(SemanticTypeKind::kInt64);

        if (normalized == "uint" || normalized == "uint32")
            return types.primitive(SemanticTypeKind::kUInt32);
        if (normalized == "uint64")
            return types.primitive(SemanticTypeKind::kUInt64);

        if (normalized == "float32")
            return types.primitive(SemanticTypeKind::kFloat32);
        if (normalized == "float64")
            return types.primitive(SemanticTypeKind::kFloat64);
        if (normalized == "decimal")
            return types.primitive(SemanticTypeKind::kDecimal);

        if (normalized == "string")
            return types.primitive(SemanticTypeKind::kString);
        if (normalized == "bytes")
            return types.primitive(SemanticTypeKind::kBytes);

        if (normalized == "date")
            return types.primitive(SemanticTypeKind::kDate);
        if (normalized == "time")
            return types.primitive(SemanticTypeKind::kTime);
        if (normalized == "datetime")
            return types.primitive(SemanticTypeKind::kDateTime);

        return nullptr;
    }

} // namespace indigo
