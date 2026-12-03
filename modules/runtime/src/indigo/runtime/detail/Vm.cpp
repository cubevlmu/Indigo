/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/detail/Vm.hpp"
#include "indigo/runtime/detail/RegisterFrame.hpp"
#include "indigo/runtime/detail/ValueOps.hpp"

#include <limits>

namespace indigo {

    VirtualMachine::VirtualMachine(const Module& module, TypeSystem& types, Heap& heap,
        DatabaseExecutor& database)
        : m_module(module), m_types(types), m_heap(heap), m_database(database)
    {
        m_globals.reserve(module.globals.size());
        for (const auto& global : module.globals)
            m_globals.push_back(global.initializer ? types.constant(*global.initializer)
                : types.defaultValue(global.type));
    }

    void VirtualMachine::bindExtern(std::string_view qualifiedName, ExternCallback callback)
    {
        if (!callback)
            fail("extern callback must not be empty");
        for (const auto& fn : m_module.externs) {
            if (m_module.string(fn.qualifiedName) == qualifiedName) {
                m_externs[fn.id.value] = std::move(callback);
                return;
            }
        }
        fail("unknown Indigo extern: " + std::string(qualifiedName));
    }

    Value VirtualMachine::runFunction(FunctionId id, std::span<const Value> args)
    {
        if (!id.valid() || id.value >= m_module.functions.size())
            fail("FunctionId out of range");
        ExecutionBudget::Call callDepth(m_budget);
        const auto& fn = m_module.functions[id.value];
        if (fn.isExtern)
            fail("extern function must be called via CallExtern instruction");
        if (fn.parameters.size() != args.size())
            fail("incorrect argument count for '" + std::string(m_module.string(fn.name)) + "'");
        RegisterFrame frame(fn, m_types, args);

        BlockId blockId = fn.entry;
        for (;;) {
            if (!blockId.valid() || blockId.value >= fn.blocks.size())
                fail("invalid execution block");
            const auto& block = fn.blocks[blockId.value];
            for (const auto& instruction : block.instructions) {
                m_heap.collectIfNeeded();
                m_budget.consume();
                const auto& ops = instruction.operands;
                const auto op = instruction.opcode;
                auto operand = [&](std::size_t i) -> Value {
                    if (i >= ops.size())
                        fail("instruction missing operand");
                    return frame.get(ops[i]);
                    };
                auto save = [&](Value value) {
                    if (!instruction.result.valid())
                        fail("instruction result register missing");
                    frame.set(instruction.result, std::move(value));
                    };
                switch (op) {
                case Op::kConst:
                    save(m_types.constant(ConstantId{ instruction.reference }));
                    break;
                case Op::kMove:
                    save(operand(0));
                    break;
                case Op::kAdd:
                case Op::kSub:
                case Op::kMul:
                case Op::kDiv:
                case Op::kRem: {
                    const auto k = typeOf(m_module, baseType(m_module, instruction.resultType)).kind;
                    save(arithmetic(op, operand(0), operand(1), k, instruction.resultType));
                    break;
                }
                case Op::kNeg: {
                    const auto source = operand(0);
                    const auto k = typeOf(m_module, baseType(m_module, instruction.resultType)).kind;
                    if (isFloat(k))
                        save(Value::floating(-asFloat(source), instruction.resultType));
                    else if (isSigned(k))
                        save(
                            arithmetic(Op::kSub, Value::integer(0), source, k, instruction.resultType));
                    else
                        fail("negation of non-signed/non-float value");
                    break;
                }
                case Op::kLogicalNot:
                    save(Value::boolean(!asBool(operand(0)), instruction.resultType));
                    break;
                case Op::kLogicalAnd:
                    save(Value::boolean(asBool(operand(0)) && asBool(operand(1)),
                        instruction.resultType));
                    break;
                case Op::kLogicalOr:
                    save(Value::boolean(asBool(operand(0)) || asBool(operand(1)),
                        instruction.resultType));
                    break;
                case Op::kCmpEq:
                case Op::kCmpNe:
                case Op::kCmpLt:
                case Op::kCmpLe:
                case Op::kCmpGt:
                case Op::kCmpGe: {
                    const auto a = operand(0), b = operand(1);
                    bool ok = false;
                    if (op == Op::kCmpEq || op == Op::kCmpNe)
                        ok = boolCompare(op, equality(a, b));
                    else if (std::holds_alternative<std::string>(a.data) &&
                        std::holds_alternative<std::string>(b.data)) {
                        const auto& x = std::get<std::string>(a.data),
                            & y = std::get<std::string>(b.data);
                        ok = op == Op::kCmpLt ? x < y
                            : op == Op::kCmpLe ? x <= y
                            : op == Op::kCmpGt ? x > y
                            : x >= y;
                    }
                    else
                        ok = compareNumeric(a, b, op);
                    save(Value::boolean(ok, instruction.resultType));
                    break;
                }
                case Op::kConvert:
                    save(m_types.convert(operand(0), instruction.resultType));
                    break;
                case Op::kCall:
                case Op::kCallExtern: {
                    std::vector<Value> arguments;
                    arguments.reserve(ops.size());
                    for (const auto reg : ops)
                        arguments.push_back(frame.get(reg));
                    Value result;
                    if (op == Op::kCall)
                        result = runFunction(FunctionId{ instruction.reference }, arguments);
                    else {
                        if (instruction.reference >= m_module.externs.size())
                            fail("invalid ExternId");
                        const auto& sig = m_module.externs[instruction.reference];
                        if (sig.parameterTypes.size() != arguments.size())
                            fail("extern argument count mismatch");
                        for (std::size_t i = 0; i < arguments.size(); ++i)
                            arguments[i] = m_types.convert(arguments[i], sig.parameterTypes[i]);
                        const auto cb = m_externs.find(instruction.reference);
                        if (cb == m_externs.end())
                            fail("unbound extern: " + std::string(m_module.string(sig.qualifiedName)));
                        result = cb->second(arguments);
                        m_heap.adopt(result);
                        result = m_types.convert(result, sig.returnType);
                    }
                    if (instruction.result.valid())
                        save(std::move(result));
                    break;
                }
                case Op::kNewObject: {
                    if (instruction.reference >= m_module.tables.size())
                        fail("NewObject invalid TableId");
                    const auto& table = m_module.tables[instruction.reference];
                    auto object = m_heap.makeObject();
                    object->table = table.id;
                    for (const auto field : table.fields) {
                        const auto& def = m_module.fields.at(field.value);
                        object->fields.emplace(field.value, def.defaultValue
                            ? m_types.constant(*def.defaultValue)
                            : m_types.defaultValue(def.type));
                    }
                    save(Value{ std::move(object), instruction.resultType });
                    break;
                }
                case Op::kGetField:
                case Op::kSetField: {
                    if (instruction.reference >= m_module.fields.size())
                        fail("invalid FieldId");
                    const auto& field = m_module.fields[instruction.reference];
                    auto object = objectOf(operand(0));
                    if (object->table != field.table)
                        fail("table field used with wrong entity type");
                    if (op == Op::kSetField)
                        object->fields[instruction.reference] = m_types.convert(operand(1), field.type);
                    else {
                        const auto it = object->fields.find(instruction.reference);
                        if (it == object->fields.end())
                            fail("entity field not initialized");
                        save(it->second);
                    }
                    break;
                }
                case Op::kNewArray: {
                    const auto size = arrayIndex(operand(0));
                    if (size > 1'000'000)
                        fail("array size exceeds Indigo runtime safety limit");
                    const auto& arrayType = typeOf(m_module, instruction.resultType);
                    if (arrayType.kind != Kind::kArray)
                        fail("NewArray result is not an array type");
                    auto array = m_heap.makeArray();
                    array->elements.reserve(size);
                    for (std::size_t i = 0; i < size; ++i) {
                        if ((i & 255u) == 0 && m_budget.control) m_budget.control->check();
                        array->elements.push_back(m_types.defaultValue(arrayType.element));
                    }
                    save(Value{ std::move(array), instruction.resultType });
                    break;
                }
                case Op::kArrayLength: {
                    const auto n = arrayOf(operand(0))->elements.size();
                    if (n > static_cast<std::size_t>(std::numeric_limits<i32>::max()))
                        fail("array length exceeds i32");
                    save(Value::integer(static_cast<i64>(n), instruction.resultType));
                    break;
                }
                case Op::kArrayGet: {
                    const auto array = arrayOf(operand(0));
                    const auto index = arrayIndex(operand(1));
                    if (index >= array->elements.size())
                        fail("array index out of range");
                    save(array->elements[index]);
                    break;
                }
                case Op::kArraySet: {
                    const auto val = operand(2); // read before mutating, handles overlapping registers
                    const auto array = arrayOf(operand(0));
                    const auto index = arrayIndex(operand(1));
                    if (index >= array->elements.size())
                        fail("array index out of range");
                    const auto arrayType = typeOf(m_module, frame.get(ops[0]).type);
                    array->elements[index] = m_types.convert(val, arrayType.element);
                    break;
                }
                case Op::kArrayAppend: {
                    const auto arrayValue = operand(0);
                    const auto array = arrayOf(arrayValue);
                    const auto kind = typeOf(m_module, arrayValue.type);
                    if (kind.kind != Kind::kArray)
                        fail("ArrayAppend on non-array TypeId");
                    if (array->elements.size() >= 1'000'000)
                        fail("array size exceeds runtime limit");
                    array->elements.push_back(m_types.convert(operand(1), kind.element));
                    break;
                }
                case Op::kArrayRemoveAt: {
                    const auto array = arrayOf(operand(0));
                    const auto index = arrayIndex(operand(1));
                    if (index >= array->elements.size())
                        fail("array index out of range");
                    array->elements.erase(array->elements.begin() + static_cast<std::ptrdiff_t>(index));
                    break;
                }
                case Op::kArrayClear:
                    arrayOf(operand(0))->elements.clear();
                    break;
                case Op::kGlobalGet: {
                    if (instruction.reference >= m_globals.size())
                        fail("invalid GlobalId");
                    save(m_globals[instruction.reference]);
                    break;
                }
                case Op::kGlobalSet: {
                    if (instruction.reference >= m_globals.size())
                        fail("invalid GlobalId");
                    if (m_module.globals[instruction.reference].isConst)
                        fail("cannot modify const global");
                    m_globals[instruction.reference] =
                        m_types.convert(operand(0), m_module.globals[instruction.reference].type);
                    break;
                }
                case Op::kDbQuery:
                case Op::kDbExec: {
                    std::vector<Value> parameters;
                    parameters.reserve(ops.size());
                    for (const auto r : ops)
                        parameters.push_back(frame.get(r));
                    auto value = m_database.execute(DbPlanId{ instruction.reference }, parameters, m_budget.control);
                    if (instruction.result.valid())
                        save(std::move(value));
                    break;
                }
                case Op::kTxBegin:
                    m_database.begin(DatabaseId{ instruction.reference });
                    break;
                case Op::kTxCommit:
                    m_database.commit();
                    break;
                case Op::kTxRollback:
                    m_database.rollback();
                    break;
                default:
                    fail("unknown Indigo opcode");
                }
            }
            m_budget.consume();
            const auto& term = block.terminator;
            if (auto branchTerm = std::get_if<BranchTerminator>(&term)) {
                blockId = frame.branch(branchTerm->target, branchTerm->arguments);
            }
            else if (auto conditional = std::get_if<CondBranchTerminator>(&term)) {
                const auto cond = asBool(frame.get(conditional->condition));
                blockId = cond ? frame.branch(conditional->trueTarget, conditional->trueArguments)
                    : frame.branch(conditional->falseTarget, conditional->falseArguments);
            }
            else if (auto returned = std::get_if<ReturnTerminator>(&term)) {
                return returned->value ? m_types.convert(frame.get(*returned->value), fn.returnType)
                    : m_types.defaultValue(fn.returnType);
            }
            else if (auto thrown = std::get_if<ThrowTerminator>(&term)) {
                fail("Indigo throw: " + formatValue(frame.get(thrown->value)));
            }
            else
                fail("Unreachable or missing terminator executed");
        }
    }

} // namespace indigo
