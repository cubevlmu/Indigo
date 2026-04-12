/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ir/Lowering.hpp"
#include "indigo/Common.hpp"
#include "indigo/frontend/SourceText.hpp"
#include "indigo/ir/SsaLowering.hpp"
#include "indigo/semantic/DatabaseModel.hpp"
#include <algorithm>
#include <string>

namespace indigo {

static TypeKind mapPrimitive(SemanticTypeKind k)
{
    using S = SemanticTypeKind;
    switch (k) {
    case S::kBool:
        return TypeKind::kBool;
    case S::kChar:
        return TypeKind::kChar;
    case S::kInt32:
        return TypeKind::kInt32;
    case S::kInt64:
        return TypeKind::kInt64;
    case S::kUInt32:
        return TypeKind::kUInt32;
    case S::kUInt64:
        return TypeKind::kUInt64;
    case S::kFloat32:
        return TypeKind::kFloat32;
    case S::kFloat64:
        return TypeKind::kFloat64;
    case S::kDecimal:
        return TypeKind::kDecimal;
    case S::kString:
        return TypeKind::kString;
    case S::kBytes:
        return TypeKind::kBytes;
    case S::kDate:
        return TypeKind::kDate;
    case S::kTime:
        return TypeKind::kTime;
    case S::kDateTime:
        return TypeKind::kDateTime;
    case S::kNull:
        return TypeKind::kNull;
    case S::kNoValue:
        return TypeKind::kUnit;
    default:
        return TypeKind::kUnit;
    }
}
static std::string symbolTypeName(SemanticType *type)
{
    using K = SemanticTypeKind;
    if (!type)
        return {};
    if (type->kind() == K::kStruct)
        return std::string(static_cast<StructType *>(type)->symbol()->name());
    if (type->kind() == K::kTable)
        return std::string(static_cast<TableType *>(type)->symbol()->name());
    if (type->kind() == K::kEnum)
        return std::string(static_cast<EnumType *>(type)->symbol()->name());
    return {};
}
static u32 sourceId(SemanticType *type)
{
    using K = SemanticTypeKind;
    if (type->kind() == K::kStruct)
        return static_cast<StructType *>(type)->symbol()->id();
    if (type->kind() == K::kTable)
        return static_cast<TableType *>(type)->symbol()->id();
    if (type->kind() == K::kEnum)
        return static_cast<EnumType *>(type)->symbol()->id();
    return 0;
}


TypeId LoweringContext::lowerType(SemanticType *type)
{
    if (!type)
        return {};
    if (auto it = m_types.find(type); it != m_types.end())
        return it->second;
    Type out;
    using K = SemanticTypeKind;
    switch (type->kind()) {
    case K::kNullable:
        out.kind = TypeKind::kNullable;
        out.element = lowerType(static_cast<NullableType *>(type)->inner());
        break;
    case K::kArray:
        out.kind = TypeKind::kArray;
        out.element = lowerType(static_cast<ArrayType *>(type)->element());
        break;
    case K::kStruct: {
        out.kind = TypeKind::kStruct;
        out.name = m_output.internString(symbolTypeName(type));
        out.sourceSymbolId = sourceId(type);
        const auto *symbol = static_cast<StructType *>(type)->symbol();
        const auto *owner = symbol->declaringScope ? symbol->declaringScope->owner() : nullptr;
        const auto isScalar = [](const auto *field) {
            const auto *fieldType = field->type;
            if (fieldType && fieldType->kind() == K::kNullable)
                fieldType = static_cast<const NullableType *>(fieldType)->inner();
            return fieldType && mapPrimitive(fieldType->kind()) != TypeKind::kUnit &&
                   mapPrimitive(fieldType->kind()) != TypeKind::kNull;
        };
        if (owner && owner->kind() == SymbolKind::kModule && !owner->name().empty() &&
            !symbol->fields.empty() && std::all_of(symbol->fields.begin(), symbol->fields.end(), isScalar)) {
            out.kind = TypeKind::kRecord;
            out.name = m_output.internString(std::string(owner->name()) + "." + std::string(symbol->name()));
            for (const auto *field : symbol->fields)
                out.fields.push_back({m_output.internString(field->name()), lowerType(field->type)});
        }
        break;
    }
    case K::kTable:
        out.kind = TypeKind::kTable;
        out.name = m_output.internString(symbolTypeName(type));
        out.sourceSymbolId = sourceId(type);
        break;
    case K::kEnum: {
        out.kind = TypeKind::kEnum;
        out.name = m_output.internString(symbolTypeName(type));
        out.sourceSymbolId = sourceId(type);
        auto *symbol = static_cast<EnumType *>(type)->symbol();
        out.underlying = lowerType(symbol->baseType == EnumBaseType::kString
                                       ? m_semantic.types().primitive(SemanticTypeKind::kString)
                                       : m_semantic.types().canonicalInt());
        break;
    }
    case K::kRecord: {
        out.kind = TypeKind::kRecord;
        out.name = m_output.internString("$record");
        auto *r = static_cast<RecordType *>(type);
        for (const auto &f : r->fields())
            out.fields.push_back({m_output.internString(f.name), lowerType(f.type)});
        break;
    }
    case K::kError:
        return {};
    default:
        out.kind = mapPrimitive(type->kind());
        break;
    }
    auto id = m_output.addType(std::move(out));
    m_types[type] = id;
    return id;
}

DatabaseId LoweringContext::databaseId(DatabaseSymbol *s) const
{
    auto i = m_databases.find(s);
    return i == m_databases.end() ? DatabaseId{} : i->second;
}
SchemaId LoweringContext::schemaId(SchemaSymbol *s) const
{
    auto i = m_schemas.find(s);
    return i == m_schemas.end() ? SchemaId{} : i->second;
}
TableId LoweringContext::tableId(TableSymbol *s) const
{
    auto i = m_tables.find(s);
    return i == m_tables.end() ? TableId{} : i->second;
}
FieldId LoweringContext::fieldId(FieldSymbol *s) const
{
    auto i = m_fields.find(s);
    return i == m_fields.end() ? FieldId{} : i->second;
}
FunctionId LoweringContext::functionId(FunctionSymbol *s) const
{
    auto i = m_functions.find(s);
    return i == m_functions.end() ? FunctionId{} : i->second;
}
void LoweringContext::bindDatabase(DatabaseSymbol *s, DatabaseId id)
{
    m_databases[s] = id;
}
void LoweringContext::bindSchema(SchemaSymbol *s, SchemaId id)
{
    m_schemas[s] = id;
}
void LoweringContext::bindTable(TableSymbol *s, TableId id)
{
    m_tables[s] = id;
}
void LoweringContext::bindField(FieldSymbol *s, FieldId id)
{
    m_fields[s] = id;
}
void LoweringContext::bindFunction(FunctionSymbol *s, FunctionId id)
{
    m_functions[s] = id;
}
ExternId LoweringContext::externId(FunctionSymbol *symbol) const
{
    const auto found = m_externs.find(symbol);
    return found == m_externs.end() ? ExternId{} : found->second;
}
void LoweringContext::bindExtern(FunctionSymbol *symbol, ExternId id)
{
    m_externs[symbol] = id;
}

bool SchemaLowerer::lower()
{
    auto &out = m_context.output();
    auto &sem = m_context.semantic();

    struct PendingTable
    {
        const TableDecl *syntax = nullptr;
        TableSymbol *symbol = nullptr;
        TableId id;
    };
    std::vector<PendingTable> pending;

    auto lowerScalarDefault = [&](const Expr *expr,
                                  SemanticType *semanticType) -> std::optional<ConstantId> {
        if (!expr || !semanticType)
            return std::nullopt;
        Constant c;
        c.type = m_context.lowerType(semanticType);
        try {
            if (expr->kind == AstKind::kStringLiteralExpr) {
                c.value = std::string(static_cast<const StringLiteralExpr &>(*expr).value);
                return out.addConstant(std::move(c));
            }
            if (expr->kind != AstKind::kLiteralExpr)
                return std::nullopt;
            const auto &lit = static_cast<const LiteralExpr &>(*expr);
            std::string raw(lit.raw);
            raw.erase(std::remove(raw.begin(), raw.end(), '_'), raw.end());
            switch (lit.literalKind) {
            case LiteralKind::kBool:
                c.value = (raw == "true" || raw == "TRUE" || raw == "True");
                break;
            case LiteralKind::kNull:
                c.value = std::monostate{};
                break;
            case LiteralKind::kInteger: {
                int base = 10;
                std::size_t off = 0;
                if (raw.rfind("0x", 0) == 0 || raw.rfind("0X", 0) == 0) {
                    base = 16;
                    off = 2;
                } else if (raw.rfind("0b", 0) == 0 || raw.rfind("0B", 0) == 0) {
                    base = 2;
                    off = 2;
                }
                const auto k = semanticType->kind();
                if (k == SemanticTypeKind::kUInt32 || k == SemanticTypeKind::kUInt64)
                    c.value = static_cast<u64>(std::stoull(raw.substr(off), nullptr, base));
                else
                    c.value = static_cast<i64>(std::stoll(raw.substr(off), nullptr, base));
                break;
            }
            case LiteralKind::kFloat:
                if (semanticType->kind() == SemanticTypeKind::kDecimal)
                    c.value = raw;
                else
                    c.value = std::stod(raw);
                break;
            case LiteralKind::kChar:
                c.value = static_cast<u64>(characterScalar(lit.raw));
                break;
            }
            return out.addConstant(std::move(c));
        } catch (...) {
            return std::nullopt;
        }
    };

    auto createTable = [&](const TableDecl &td, TableSymbol &ts, DatabaseId dbid,
                           SchemaId sid) {
        if (m_context.tableId(&ts).valid())
            return;

        TableDef t;
        t.id = TableId{static_cast<u32>(out.tables.size())};
        t.database = dbid;
        t.schema = sid;
        t.name = out.internString(td.name.text);
        t.entityType = m_context.lowerType(ts.type);
        m_context.bindTable(&ts, t.id);

        for (std::size_t i = 0; i < ts.fields.size(); ++i) {
            auto *fs = ts.fields[i];
            FieldDef f;
            f.id = FieldId{static_cast<u32>(out.fields.size())};
            f.table = t.id;
            f.name = out.internString(fs->name());
            f.type = m_context.lowerType(fs->type);
            f.nullable = fs->type && fs->type->kind() == SemanticTypeKind::kNullable;

            if (i < td.fields.size() && td.fields[i]) {
                const auto *syntaxField = td.fields[i];
                f.primary = syntaxField->primary;
                f.autoIncrement = syntaxField->autoIncrement;
                f.unique = syntaxField->unique;
                if (syntaxField->defaultValue) {
                    f.defaultValue = lowerScalarDefault(syntaxField->defaultValue, fs->type);
                    if (!f.defaultValue)
                        m_issues.push_back(
                            {syntaxField->defaultValue->span,
                             "table field default cannot be represented as an IR constant"});
                }
            }

            m_context.bindField(fs, f.id);
            t.fields.push_back(f.id);
            out.fields.push_back(std::move(f));
        }

        if (sid.valid())
            out.schemas[sid.value].tables.push_back(t.id);
        else
            out.databases[dbid.value].directTables.push_back(t.id);

        out.tables.push_back(std::move(t));
        pending.push_back({&td, &ts, out.tables.back().id});
        for (const auto *constraint : td.constraints) {
            if (constraint && constraint->kind == AstKind::kCheckConstraint)
                m_issues.push_back(
                    {constraint->span, "check constraint lowering is not supported by SchemaIR"});
        }
    };

    // Phase 1: assign all database/schema/table/field IDs. This makes FK lowering
    // order-independent.
    for (auto *module : sem.modules()) {
        if (!module)
            continue;
        for (auto *syntax : module->declarations) {
            if (!syntax)
                continue;
            for (auto *decl : syntax->declarations) {
                if (!decl || decl->kind != AstKind::kDatabaseDecl)
                    continue;
                const auto &d = static_cast<const DatabaseDecl &>(*decl);
                auto *ds = dynamic_cast<DatabaseSymbol *>(sem.symbolFor(&d));
                if (!ds)
                    continue;

                auto dbid = m_context.databaseId(ds);
                if (!dbid.valid()) {
                    DatabaseDef db;
                    db.id = DatabaseId{static_cast<u32>(out.databases.size())};
                    db.name = out.internString(d.name.text);
                    dbid = db.id;
                    out.databases.push_back(std::move(db));
                    m_context.bindDatabase(ds, dbid);
                }

                for (auto *member : d.members) {
                    if (!member)
                        continue;
                    if (member->kind == AstKind::kSchemaDecl) {
                        const auto &sd = static_cast<const SchemaDecl &>(*member);
                        auto *ss = dynamic_cast<SchemaSymbol *>(sem.symbolFor(&sd));
                        if (!ss)
                            continue;
                        auto sid = m_context.schemaId(ss);
                        if (!sid.valid()) {
                            SchemaDef s;
                            s.id = SchemaId{static_cast<u32>(out.schemas.size())};
                            s.database = dbid;
                            s.name = out.internString(sd.name.text);
                            sid = s.id;
                            out.schemas.push_back(std::move(s));
                            out.databases[dbid.value].schemas.push_back(sid);
                            m_context.bindSchema(ss, sid);
                        }
                        for (auto *td : sd.tables) {
                            auto *ts = td ? dynamic_cast<TableSymbol *>(sem.symbolFor(td))
                                          : nullptr;
                            if (td && ts)
                                createTable(*td, *ts, dbid, sid);
                        }
                    } else if (member->kind == AstKind::kTableDecl) {
                        const auto *td = static_cast<const TableDecl *>(member);
                        auto *ts = dynamic_cast<TableSymbol *>(sem.symbolFor(td));
                        if (ts)
                            createTable(*td, *ts, dbid, {});
                    }
                }
            }
        }
    }

    // Phase 2: materialize relational constraints after every table/field has an IR ID.
    for (const auto &item : pending) {
        auto *info = sem.tableDatabaseInfo(item.symbol);
        if (!info)
            continue;
        auto &dest = out.tables[item.id.value];

        if (info->primaryKey) {
            KeyDef k;
            for (auto *f : info->primaryKey->fields) {
                auto id = m_context.fieldId(f);
                k.fields.push_back(id);
                if (id.valid())
                    out.fields[id.value].primary = true;
            }
            dest.primaryKey = std::move(k);
        }
        for (auto *uk : info->uniqueKeys) {
            KeyDef k;
            for (auto *f : uk->fields)
                k.fields.push_back(m_context.fieldId(f));
            if (k.fields.size() == 1 && k.fields[0].valid())
                out.fields[k.fields[0].value].unique = true;
            dest.uniqueKeys.push_back(std::move(k));
        }
        for (auto *fk : info->foreignKeys) {
            ForeignKeyDef x;
            for (auto *f : fk->fields)
                x.fields.push_back(m_context.fieldId(f));
            x.referencedTable = m_context.tableId(fk->referencedTable);
            for (auto *f : fk->referencedFields)
                x.referencedFields.push_back(m_context.fieldId(f));
            dest.foreignKeys.push_back(std::move(x));
        }
        for (auto *ix : info->indexes) {
            IndexDef x;
            x.unique = ix->unique;
            for (auto *f : ix->fields)
                x.fields.push_back(m_context.fieldId(f));
            dest.indexes.push_back(std::move(x));
        }
        if (info->autoIncrementField) {
            auto id = m_context.fieldId(info->autoIncrementField);
            if (id.valid())
                out.fields[id.value].autoIncrement = true;
        }
    }

    return m_issues.empty();
}

bool FunctionLowerer::declareFunctions()
{
    auto &sem = m_context.semantic();
    auto &out = m_context.output();
    auto validateExport = [&](const auto &attributes, bool allowed) -> const Attribute * {
        const Attribute *first = nullptr;
        bool valid = allowed;
        for (const auto *attribute : attributes) {
            if (!attribute || attribute->name.text != "export")
                continue;
            if (!allowed) {
                m_issues.push_back({attribute->span, "@export is not allowed on init or extern declarations"});
                return nullptr;
            }
            if (first) {
                m_issues.push_back({attribute->span, "duplicate @export attribute"});
                valid = false;
            } else {
                first = attribute;
            }
            if (!attribute->arguments.empty()) {
                m_issues.push_back({attribute->span, "@export does not take arguments"});
                valid = false;
            }
        }
        return valid ? first : nullptr;
    };
    auto declareExtern = [&](const ExternFuncDecl &declaration) {
        (void)validateExport(declaration.attributes, false);
        auto *symbol = dynamic_cast<FunctionSymbol *>(sem.symbolFor(&declaration));
        if (!symbol || m_context.externId(symbol).valid()) return;
        std::string name(symbol->name());
        for (auto *scope = symbol->declaringScope; scope && scope->kind() != ScopeKind::kModule;
             scope = scope->parent()) {
            if (auto *owner = scope->owner(); owner && owner->kind() == SymbolKind::kExternNamespace)
                name = std::string(owner->name()) + "." + name;
        }
        ExternFunction external;
        external.id = ExternId{static_cast<u32>(out.externs.size())};
        external.qualifiedName = out.internString(name);
        external.returnType = m_context.lowerType(symbol->returnType ? symbol->returnType : sem.types().noValueType());
        for (const auto *parameter : symbol->parameters) external.parameterTypes.push_back(m_context.lowerType(parameter->type));
        for (const auto &existing : out.externs) {
            if (out.string(existing.qualifiedName) != name) continue;
            if (existing.returnType != external.returnType || existing.parameterTypes != external.parameterTypes)
                m_issues.push_back({declaration.span, "conflicting native signature for '" + name + "'"});
            else m_context.bindExtern(symbol, existing.id);
            return;
        }
        m_context.bindExtern(symbol, external.id);
        out.externs.push_back(std::move(external));
    };
    for (auto *module : sem.modules())
        for (auto *syntax : module->declarations)
            for (auto *decl : syntax->declarations) {
                if (decl && decl->kind == AstKind::kExternFuncDecl) {
                    declareExtern(static_cast<const ExternFuncDecl &>(*decl));
                    continue;
                }
                if (decl && decl->kind == AstKind::kExternNamespaceDecl) {
                    const auto &external = static_cast<const ExternNamespaceDecl &>(*decl);
                    (void)validateExport(external.attributes, false);
                    for (const auto *function : external.functions)
                        if (function) declareExtern(*function);
                    continue;
                }
                if (decl && (decl->kind == AstKind::kGlobalVarDecl ||
                             decl->kind == AstKind::kGlobalConstDecl)) {
                    m_issues.push_back(
                        {decl->span, "global declaration lowering is not supported"});
                    continue;
                }
                if (!decl || decl->kind != AstKind::kFuncDecl)
                    continue;
                auto *sym = dynamic_cast<FunctionSymbol *>(sem.symbolFor(decl));
                if (!sym)
                    continue;
                if (m_context.functionId(sym).valid())
                    continue;
                auto ret = m_context.lowerType(sym->returnType ? sym->returnType
                                                               : sem.types().noValueType());
                auto id = createFunction(out, sym->name(), ret, sym->isInit);
                m_context.bindFunction(sym, id);
                FunctionBuilder b(out, id);
                for (auto *p : sym->parameters)
                    (void)b.addParameter(p->name(), m_context.lowerType(p->type));

                const auto &function = static_cast<const FuncDecl &>(*decl);
                if (const auto *attribute = validateExport(function.attributes, !sym->isInit)) {
                    if (syntax->name.parts.empty()) {
                        m_issues.push_back({attribute->span, "@export requires a named module"});
                        continue;
                    }
                    std::string qualifiedName(module->name());
                    qualifiedName += '.';
                    qualifiedName += sym->name();
                    const auto name = out.internString(qualifiedName);
                    if (std::any_of(out.exports.begin(), out.exports.end(), [&](const auto &entry) {
                            return entry.qualifiedName == name;
                        })) {
                        m_issues.push_back({attribute->span, "duplicate export '" + qualifiedName + "'"});
                        continue;
                    }
                    out.exports.push_back({name, id, out.internString(module->name()), {}});
                }
            }
    return m_issues.empty();
}

bool FunctionLowerer::lowerFunctions()
{
    auto &sem = m_context.semantic();
    SsaFunctionLowerer ssa(m_context, m_issues);

    for (auto *module : sem.modules()) {
        if (!module)
            continue;
        for (auto *syntax : module->declarations) {
            if (!syntax)
                continue;
            for (auto *decl : syntax->declarations) {
                if (!decl || decl->kind != AstKind::kFuncDecl)
                    continue;
                auto *sym = dynamic_cast<FunctionSymbol *>(sem.symbolFor(decl));
                if (!sym)
                    continue;
                auto id = m_context.functionId(sym);
                if (!id.valid())
                    continue;
                (void)ssa.lower(static_cast<const FuncDecl &>(*decl), *sym, id);
            }
        }
    }
    return m_issues.empty();
}

} // namespace indigo
