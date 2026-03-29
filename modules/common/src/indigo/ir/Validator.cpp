/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "indigo/ir/Validator.hpp"

#include <algorithm>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

namespace indigo {

    static bool validType(const Module& m, TypeId id)
    {
        return id.valid() && id.value < m.types.size();
    }

    static bool validTable(const Module& m, TableId id)
    {
        return id.valid() && id.value < m.tables.size();
    }

    static bool validField(const Module& m, FieldId id)
    {
        return id.valid() && id.value < m.fields.size();
    }

    static bool validDbExpr(const DbPlan& p, DbExprId id)
    {
        return id.valid() && id.value < p.expressions.size();
    }

    static bool validDbSource(const DbPlan& p, DbSourceId id)
    {
        return id.valid() && id.value < p.sources.size();
    }

    static bool opcodeHasReference(Opcode op)
    {
        switch (op) {
        case Opcode::kConst:
        case Opcode::kCall:
        case Opcode::kCallExtern:
        case Opcode::kNewObject:
        case Opcode::kGetField:
        case Opcode::kSetField:
        case Opcode::kGlobalGet:
        case Opcode::kGlobalSet:
        case Opcode::kDbQuery:
        case Opcode::kDbExec:
        case Opcode::kTxBegin:
            return true;
        default:
            return false;
        }
    }

    static bool referenceInRange(const Module& m, const Instruction& i)
    {
        switch (i.opcode) {
        case Opcode::kConst:
            return i.reference < m.constants.size();
        case Opcode::kCall:
            return i.reference < m.functions.size();
        case Opcode::kCallExtern:
            return i.reference < m.externs.size();
        case Opcode::kNewObject:
            return i.reference < m.tables.size();
        case Opcode::kGetField:
        case Opcode::kSetField:
            return i.reference < m.fields.size();
        case Opcode::kGlobalGet:
        case Opcode::kGlobalSet:
            return i.reference < m.globals.size();
        case Opcode::kDbQuery:
        case Opcode::kDbExec:
            return i.reference < m.dbPlans.size();
        case Opcode::kTxBegin:
            return i.reference < m.databases.size();
        default:
            return true;
        }
    }


    std::vector<ValidationIssue>
        Validator::validate(const Module& module) const
    {
        std::vector<ValidationIssue> out;
        auto moduleIssue = [&](std::string message) { out.push_back({ std::move(message),{},{} }); };

        for (std::size_t i = 0; i < module.types.size(); ++i) {
            const auto& t = module.types[i];
            if ((t.kind == TypeKind::kNullable || t.kind == TypeKind::kArray) &&
                !validType(module, t.element))
                moduleIssue("type " + std::to_string(i) + " has invalid element type");
            if (t.kind == TypeKind::kEnum && !validType(module, t.underlying))
                moduleIssue("enum type " + std::to_string(i) + " has invalid underlying type");
            for (const auto& f : t.fields)
                if (!validType(module, f.type))
                    moduleIssue("record type has invalid field type");
        }

        for (std::size_t i = 0; i < module.constants.size(); ++i)
            if (!validType(module, module.constants[i].type))
                moduleIssue("constant has invalid type");

        for (std::size_t i = 0; i < module.fields.size(); ++i) {
            const auto& f = module.fields[i];
            if (!validTable(module, f.table))
                moduleIssue("field has invalid owning table");
            if (!validType(module, f.type))
                moduleIssue("field has invalid type");
            if (f.defaultValue && f.defaultValue->value >= module.constants.size())
                moduleIssue("field has invalid default constant");
        }

        for (std::size_t i = 0; i < module.tables.size(); ++i) {
            const auto& t = module.tables[i];
            if (!t.database.valid() || t.database.value >= module.databases.size())
                moduleIssue("table has invalid database");
            if (t.schema.valid() && t.schema.value >= module.schemas.size())
                moduleIssue("table has invalid schema");
            if (!validType(module, t.entityType))
                moduleIssue("table has invalid entity type");
            for (auto f : t.fields)
                if (!validField(module, f) || module.fields[f.value].table != t.id)
                    moduleIssue("table has invalid field reference");
            if (t.primaryKey)
                for (auto f : t.primaryKey->fields)
                    if (!validField(module, f))
                        moduleIssue("primary key has invalid field");
            for (const auto& k : t.uniqueKeys)
                for (auto f : k.fields)
                    if (!validField(module, f))
                        moduleIssue("unique key has invalid field");
            for (const auto& fk : t.foreignKeys) {
                if (!validTable(module, fk.referencedTable))
                    moduleIssue("foreign key has invalid target table");
                for (auto f : fk.fields)
                    if (!validField(module, f))
                        moduleIssue("foreign key has invalid local field");
                for (auto f : fk.referencedFields)
                    if (!validField(module, f))
                        moduleIssue("foreign key has invalid referenced field");
            }
            for (const auto& ix : t.indexes)
                for (auto f : ix.fields)
                    if (!validField(module, f))
                        moduleIssue("index has invalid field");
        }

        for (const auto& plan : module.dbPlans) {
            if (!validType(module, plan.resultType))
                moduleIssue("DbIR plan has invalid result type");
            if ((plan.kind == DbPlanKind::kInsert || plan.kind == DbPlanKind::kUpdate ||
                plan.kind == DbPlanKind::kDelete) &&
                !validTable(module, plan.targetTable))
                moduleIssue("DbIR mutation plan has invalid target table");
            for (auto t : plan.parameterTypes)
                if (!validType(module, t))
                    moduleIssue("DbIR parameter has invalid type");
            for (std::size_t i = 0; i < plan.sources.size(); ++i) {
                const auto& s = plan.sources[i];
                if (s.id.value != i)
                    moduleIssue("DbIR source ids are not dense");
                if (!validTable(module, s.table))
                    moduleIssue("DbIR source has invalid table");
                if (s.on && !validDbExpr(plan, *s.on))
                    moduleIssue("DbIR join has invalid predicate");
            }
            for (std::size_t i = 0; i < plan.expressions.size(); ++i) {
                const auto& e = plan.expressions[i];
                if (e.id.value != i)
                    moduleIssue("DbIR expression ids are not dense");
                if (!validType(module, e.type))
                    moduleIssue("DbIR expression has invalid type");
                for (auto child : e.operands)
                    if (!validDbExpr(plan, child))
                        moduleIssue("DbIR expression has invalid operand");
                if (e.kind == DbExprKind::kParameter && e.reference >= plan.parameterTypes.size())
                    moduleIssue("DbIR parameter expression index is invalid");
                if (e.kind == DbExprKind::kParameterField) {
                    if (e.reference >= module.fields.size())
                        moduleIssue("DbIR parameter-field has invalid field");
                    if (e.operands.size() != 1 || !validDbExpr(plan, e.operands[0]))
                        moduleIssue("DbIR parameter-field must reference exactly one parameter expression");
                    else if (plan.expressions[e.operands[0].value].kind != DbExprKind::kParameter)
                        moduleIssue("DbIR parameter-field operand is not a parameter");
                }
                if (e.kind == DbExprKind::kConstant && e.reference >= module.constants.size())
                    moduleIssue("DbIR constant expression index is invalid");
                if (e.kind == DbExprKind::kConvert && e.operands.size() != 1)
                    moduleIssue("DbIR conversion must have one operand");
                if (e.kind == DbExprKind::kColumn) {
                    if (!validDbSource(plan, e.source))
                        moduleIssue("DbIR column has invalid source");
                    if (e.reference >= module.fields.size())
                        moduleIssue("DbIR column has invalid field");
                }
                if (e.kind == DbExprKind::kOuterColumn) {
                    if (e.correlationDepth == 0)
                        moduleIssue("DbIR outer-column has zero correlation depth");
                    if (!e.source.valid())
                        moduleIssue("DbIR outer-column has invalid source id");
                    if (e.reference >= module.fields.size())
                        moduleIssue("DbIR outer-column has invalid field");
                }
                if (e.kind == DbExprKind::kSubquery) {
                    if (e.reference >= module.dbPlans.size())
                        moduleIssue("DbIR subquery references invalid plan");
                    else if (module.dbPlans[e.reference].kind != DbPlanKind::kSelect)
                        moduleIssue("DbIR subquery references a mutation plan");
                }
            }
            if (plan.where && !validDbExpr(plan, *plan.where))
                moduleIssue("DbIR where has invalid expression");
            for (auto e : plan.groupBy)
                if (!validDbExpr(plan, e))
                    moduleIssue("DbIR group-by has invalid expression");
            if (plan.having && !validDbExpr(plan, *plan.having))
                moduleIssue("DbIR having has invalid expression");
            for (const auto& o : plan.orderBy)
                if (!validDbExpr(plan, o.expression))
                    moduleIssue("DbIR order has invalid expression");
            if (plan.skip && !validDbExpr(plan, *plan.skip))
                moduleIssue("DbIR skip has invalid expression");
            if (plan.take && !validDbExpr(plan, *plan.take))
                moduleIssue("DbIR take has invalid expression");
            if (plan.kind == DbPlanKind::kSelect) {
                if (plan.projection.kind == DbProjectionKind::kEntity &&
                    !validDbSource(plan, plan.projection.source))
                    moduleIssue("DbIR entity projection has invalid source");
                if (plan.projection.kind == DbProjectionKind::kScalar && !plan.projection.scalar)
                    moduleIssue("DbIR scalar projection is missing its expression");
                if (plan.projection.scalar && !validDbExpr(plan, *plan.projection.scalar))
                    moduleIssue("DbIR scalar projection has invalid expression");
                if (plan.projection.kind == DbProjectionKind::kRecord && plan.projection.fields.empty())
                    moduleIssue("DbIR record projection has no fields");
                for (const auto& f : plan.projection.fields)
                    if (!validDbExpr(plan, f.expression))
                        moduleIssue("DbIR record projection has invalid expression");
            }
            for (const auto& a : plan.assignments) {
                if (!validField(module, a.field))
                    moduleIssue("DbIR assignment has invalid field");
                if (!validDbExpr(plan, a.value))
                    moduleIssue("DbIR assignment has invalid value expression");
            }
        }

        if (!module.exports.empty()) {
            const auto text = [&](StringId id) -> std::string_view {
                return id.valid() && id.value < module.strings.size() ? module.strings[id.value]
                    : std::string_view{};
                };
            const auto identifier = [](std::string_view name) {
                const auto letter = [](char c) {
                    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
                    };
                return !name.empty() && letter(name.front()) &&
                    std::all_of(name.begin(), name.end(), [&](char c) {
                    return letter(c) || (c >= '0' && c <= '9');
                        });
                };
            const auto moduleNameValid = [&](std::string_view name) {
                for (;;) {
                    const auto dot = name.find('.');
                    if (!identifier(name.substr(0, dot)))
                        return false;
                    if (dot == std::string_view::npos)
                        return true;
                    name.remove_prefix(dot + 1);
                }
                };
            std::unordered_map<std::string_view, const Type*> records;
            const auto signatureType = [&](const auto& self, TypeId id, bool allowUnit, unsigned depth, bool scalarOnly) -> bool {
                if (!validType(module, id))
                    return false;
                auto kind = module.types[id.value].kind;
                if (kind == TypeKind::kUnit)
                    return allowUnit;
                if (kind == TypeKind::kNullable) {
                    id = module.types[id.value].element;
                    if (!validType(module, id))
                        return false;
                    kind = module.types[id.value].kind;
                }
                if (kind >= TypeKind::kBool && kind <= TypeKind::kDateTime) return true;
                if (scalarOnly || depth >= 4) return false;
                const auto& type = module.types[id.value];
                if (kind == TypeKind::kArray)
                    return self(self, type.element, false, depth + 1, false);
                if (kind != TypeKind::kRecord) return false;
                const auto name = text(type.name);
                if (!moduleNameValid(name) || name.find('.') == std::string_view::npos || type.fields.empty())
                    return false;
                const auto [it, inserted] = records.try_emplace(name, &type);
                if (!inserted && it->second != &type) return false;
                std::unordered_set<std::string_view> fields;
                for (const auto& field : type.fields)
                    if (!identifier(text(field.name)) || !fields.insert(text(field.name)).second ||
                        !self(self, field.type, false, depth + 1, true))
                        return false;
                return true;
                };
            std::unordered_set<std::string_view> publicIds;
            std::unordered_set<u32> targets;
            std::unordered_map<std::string_view, ModuleVersion> versions;
            for (const auto& entry : module.exports) {
                const auto name = text(entry.qualifiedName);
                const auto owner = text(entry.moduleName);
                if (!moduleNameValid(owner))
                    moduleIssue("export has invalid logical module name");
                if (const auto [it, inserted] = versions.try_emplace(owner, entry.moduleVersion);
                    !inserted && it->second != entry.moduleVersion)
                    moduleIssue("exports disagree on logical module version");
                if (!publicIds.insert(name).second)
                    moduleIssue("duplicate public export identifier");
                if (!entry.function.valid() || entry.function.value >= module.functions.size()) {
                    moduleIssue("export has invalid function reference");
                    continue;
                }
                if (!targets.insert(entry.function.value).second)
                    moduleIssue("function has multiple public exports");
                const auto& target = module.functions[entry.function.value];
                const auto shortName = text(target.name);
                const auto dot = name.rfind('.');
                if (!identifier(shortName) || dot == std::string_view::npos ||
                    name.substr(0, dot) != owner || name.substr(dot + 1) != shortName)
                    moduleIssue("export identifier does not match its module and function name");
                if (target.isInit || target.isExtern || shortName == "init")
                    moduleIssue("export must target a non-init Indigo function");
                if (!signatureType(signatureType, target.returnType, true, 0, false))
                    moduleIssue("export has unsupported return type: " + std::string(name));
                std::unordered_set<std::string_view> parameters;
                for (const auto& parameter : target.parameters) {
                    const auto paramName = text(parameter.name);
                    if (!identifier(paramName) || !parameters.insert(paramName).second)
                        moduleIssue("export has invalid or duplicate parameter name");
                    if (!signatureType(signatureType, parameter.type, false, 0, false))
                        moduleIssue("export has unsupported parameter type: " + std::string(name));
                }
            }
        }

        for (const auto& fn : module.functions)
            validateFunction(module, fn, out);
        return out;
    }

    void Validator::validateFunction(const Module& module,
        const Function& fn,
        std::vector<ValidationIssue>& issues) const
    {
        auto issue = [&](BlockId block, std::string message) {
            issues.push_back({ std::move(message), fn.id, block });
            };
        if (!validType(module, fn.returnType)) {
            issue({}, "function has invalid return type");
            return;
        }
        if (!fn.entry.valid() || fn.entry.value >= fn.blocks.size()) {
            issue({}, "function has invalid entry block");
            return;
        }
        std::vector<unsigned> definitions(fn.registerTypes.size(), 0);
        for (auto type : fn.registerTypes)
            if (!validType(module, type))
                issue(fn.entry, "register has invalid type");
        for (const auto& p : fn.parameters) {
            if (!p.reg.valid() || p.reg.value >= fn.registerTypes.size())
                issue(fn.entry, "parameter uses invalid register");
            else {
                ++definitions[p.reg.value];
                if (fn.registerTypes[p.reg.value] != p.type)
                    issue(fn.entry, "parameter register type mismatch");
            }
        }
        auto checkReg = [&](RegisterId reg, BlockId block) {
            if (!reg.valid() || reg.value >= fn.registerTypes.size())
                issue(block, "instruction/terminator references invalid register");
            };
        auto checkBranchArgs = [&](BlockId from, BlockId target, const std::vector<RegisterId>& args) {
            if (!target.valid() || target.value >= fn.blocks.size()) {
                issue(from, "branch target is invalid");
                return;
            }
            const auto& params = fn.blocks[target.value].parameters;
            if (params.size() != args.size()) {
                issue(from, "branch argument count does not match target block parameters");
                return;
            }
            for (std::size_t i = 0; i < args.size(); ++i) {
                checkReg(args[i], from);
                if (args[i].valid() && args[i].value < fn.registerTypes.size() &&
                    fn.registerTypes[args[i].value] != params[i].type)
                    issue(from, "branch argument type does not match target block parameter");
            }
            };

        for (const auto& block : fn.blocks) {
            if (!block.id.valid() || block.id.value >= fn.blocks.size() ||
                &fn.blocks[block.id.value] != &block)
                issue(block.id, "block id is not dense/canonical");
            for (const auto& p : block.parameters) {
                if (!p.reg.valid() || p.reg.value >= fn.registerTypes.size())
                    issue(block.id, "block parameter uses invalid register");
                else {
                    ++definitions[p.reg.value];
                    if (fn.registerTypes[p.reg.value] != p.type)
                        issue(block.id, "block parameter register type mismatch");
                }
            }
            for (const auto& inst : block.instructions) {
                for (auto r : inst.operands)
                    checkReg(r, block.id);
                if (inst.result.valid()) {
                    if (inst.result.value >= fn.registerTypes.size())
                        issue(block.id, "instruction result register is invalid");
                    else {
                        ++definitions[inst.result.value];
                        if (fn.registerTypes[inst.result.value] != inst.resultType)
                            issue(block.id, "instruction result type mismatch");
                    }
                }
                else if (inst.resultType.valid())
                    issue(block.id, "void instruction unexpectedly has result type");
                if (opcodeHasReference(inst.opcode) && !referenceInRange(module, inst))
                    issue(block.id, "instruction reference is out of range");
                if ((inst.opcode == Opcode::kDbQuery || inst.opcode == Opcode::kDbExec) &&
                    inst.reference < module.dbPlans.size()) {
                    const auto& plan = module.dbPlans[inst.reference];
                    if (inst.operands.size() != plan.parameterTypes.size())
                        issue(block.id,
                            "DbIR instruction operand count does not match plan parameters");
                    const auto n = std::min(inst.operands.size(), plan.parameterTypes.size());
                    for (std::size_t oi = 0; oi < n; ++oi) {
                        auto r = inst.operands[oi];
                        if (r.valid() && r.value < fn.registerTypes.size() &&
                            fn.registerTypes[r.value] != plan.parameterTypes[oi])
                            issue(block.id,
                                "DbIR instruction operand type does not match plan parameter");
                    }
                    if (inst.opcode == Opcode::kDbQuery) {
                        if (!inst.result.valid())
                            issue(block.id, "DbQuery must produce a result");
                        else if (inst.resultType != plan.resultType)
                            issue(block.id, "DbQuery result type does not match plan result type");
                        if (plan.kind != DbPlanKind::kSelect)
                            issue(block.id, "DbQuery references a mutation plan");
                    }
                    else if (plan.kind == DbPlanKind::kSelect) {
                        issue(block.id, "DbExec references a select plan");
                    }
                }
            }
            if (std::holds_alternative<std::monostate>(block.terminator)) {
                issue(block.id, "basic block has no terminator");
                continue;
            }
            std::visit(
                [&](const auto& t) {
                    using T = std::decay_t<decltype(t)>;
                    if constexpr (std::is_same_v<T, BranchTerminator>)
                        checkBranchArgs(block.id, t.target, t.arguments);
                    else if constexpr (std::is_same_v<T, CondBranchTerminator>) {
                        checkReg(t.condition, block.id);
                        checkBranchArgs(block.id, t.trueTarget, t.trueArguments);
                        checkBranchArgs(block.id, t.falseTarget, t.falseArguments);
                    }
                    else if constexpr (std::is_same_v<T, ReturnTerminator>) {
                        if (t.value)
                            checkReg(*t.value, block.id);
                        const auto unit = module.types[fn.returnType.value].kind == TypeKind::kUnit;
                        if (unit && t.value)
                            issue(block.id, "unit function returns a value");
                        if (!unit && !t.value)
                            issue(block.id, "value-returning function returns without value");
                        if (t.value && t.value->valid() && t.value->value < fn.registerTypes.size() &&
                            fn.registerTypes[t.value->value] != fn.returnType)
                            issue(block.id, "return value type does not match function return type");
                    }
                    else if constexpr (std::is_same_v<T, ThrowTerminator>)
                        checkReg(t.value, block.id);
                },
                block.terminator);
        }
        for (std::size_t i = 0; i < definitions.size(); ++i) {
            if (definitions[i] != 1)
                issue(fn.entry,
                    definitions[i] == 0 ? "register has no SSA definition"
                    : "register has multiple SSA definitions");
        }
    }

} // namespace indigo
