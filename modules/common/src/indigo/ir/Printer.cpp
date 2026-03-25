/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Printer.hpp"
#include <sstream>
#include <type_traits>

namespace indigo {

    static const char* opName(Opcode op)
    {
        switch (op) {
#define C(x)                                                                                       \
        case Opcode::k##x:                                                                             \
        return #x
            C(Const);
            C(Move);
            C(Add);
            C(Sub);
            C(Mul);
            C(Div);
            C(Rem);
            C(Neg);
            C(LogicalNot);
            C(CmpEq);
            C(CmpNe);
            C(CmpLt);
            C(CmpLe);
            C(CmpGt);
            C(CmpGe);
            C(LogicalAnd);
            C(LogicalOr);
            C(Convert);
            C(Call);
            C(CallExtern);
            C(NewObject);
            C(GetField);
            C(SetField);
            C(NewArray);
            C(ArrayLength);
            C(ArrayGet);
            C(ArraySet);
            C(ArrayAppend);
            C(ArrayRemoveAt);
            C(ArrayClear);
            C(GlobalGet);
            C(GlobalSet);
            C(DbQuery);
            C(DbExec);
            C(TxBegin);
            C(TxCommit);
            C(TxRollback);
#undef C
        }
        return "?";
    }
    
    static std::string typeName(const Module& m, TypeId id)
    {
        if (!id.valid() || id.value >= m.types.size())
            return "<invalid>";
        const auto& t = m.types[id.value];
        switch (t.kind) {
#define K(x, s)                                                                                    \
        case TypeKind::k##x:                                                                           \
        return s
            K(Unit, "unit");
            K(Bool, "bool");
            K(Char, "char");
            K(Int32, "i32");
            K(Int64, "i64");
            K(UInt32, "u32");
            K(UInt64, "u64");
            K(Float32, "f32");
            K(Float64, "f64");
            K(Decimal, "decimal");
            K(String, "string");
            K(Bytes, "bytes");
            K(Date, "date");
            K(Time, "time");
            K(DateTime, "datetime");
            K(Null, "null");
#undef K
        case TypeKind::kNullable:
            return "nullable<" + typeName(m, t.element) + ">";
        case TypeKind::kArray:
            return "array<" + typeName(m, t.element) + ">";
        case TypeKind::kStruct:
        case TypeKind::kTable:
        case TypeKind::kEnum:
        case TypeKind::kRecord:
            return t.name.valid() ? std::string(m.string(t.name)) : "<aggregate>";
        }
        return "?";
    }


    std::string TextPrinter::print(const Module& m) const
    {
        std::ostringstream out;
        out << "ir.module v" << m.formatMajor << '.' << m.formatMinor << "\n";
        for (const auto& fn : m.functions) {
            out << "func @" << m.string(fn.name) << '(';
            for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
                if (i)
                    out << ", ";
                const auto& p = fn.parameters[i];
                out << '%' << p.reg.value << ": " << typeName(m, p.type);
            }
            out << ") -> " << typeName(m, fn.returnType) << " {\n";
            for (const auto& b : fn.blocks) {
                out << "bb" << b.id.value;
                if (!b.parameters.empty()) {
                    out << '(';
                    for (std::size_t i = 0; i < b.parameters.size(); ++i) {
                        if (i)
                            out << ", ";
                        out << '%' << b.parameters[i].reg.value << ": "
                            << typeName(m, b.parameters[i].type);
                    }
                    out << ')';
                }
                out << ":\n";
                for (const auto& inst : b.instructions) {
                    out << "  ";
                    if (inst.result.valid())
                        out << '%' << inst.result.value << ": " << typeName(m, inst.resultType)
                        << " = ";
                    out << opName(inst.opcode);
                    switch (inst.opcode) {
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
                        out << " #" << inst.reference;
                        break;
                    default:
                        break;
                    }
                    for (auto r : inst.operands)
                        out << " %" << r.value;
                    out << '\n';
                }
                out << "  ";
                std::visit(
                    [&](const auto& t) {
                        using T = std::decay_t<decltype(t)>;
                        if constexpr (std::is_same_v<T, std::monostate>)
                            out << "<missing-terminator>";
                        else if constexpr (std::is_same_v<T, BranchTerminator>)
                            out << "br bb" << t.target.value;
                        else if constexpr (std::is_same_v<T, CondBranchTerminator>)
                            out << "br_if %" << t.condition.value << ", bb" << t.trueTarget.value
                            << ", bb" << t.falseTarget.value;
                        else if constexpr (std::is_same_v<T, ReturnTerminator>) {
                            out << "ret";
                            if (t.value)
                                out << " %" << t.value->value;
                        }
                        else if constexpr (std::is_same_v<T, ThrowTerminator>)
                            out << "throw %" << t.value.value;
                        else if constexpr (std::is_same_v<T, UnreachableTerminator>)
                            out << "unreachable";
                    },
                    b.terminator);
                out << '\n';
            }
            out << "}\n";
        }
        return out.str();
    }

} // namespace indigo
