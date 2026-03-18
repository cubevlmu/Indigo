/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#pragma once

#include <indigo/ir/Module.hpp>
#include <indigo/contract/Contract.hpp>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace indigo {

    inline ServiceType describe(const Module& module, TypeId id)
    {
        using K = TypeKind;
        const auto& type = module.types.at(id.value);
        if (type.kind == K::kNullable) {
            auto result = describe(module, type.element);
            result.nullable = true;
            return result;
        }
        switch (type.kind) {
        case K::kUnit: return { Scalar::kUnit, false };
        case K::kBool: return { Scalar::kBool, false };
        case K::kChar: return { Scalar::kChar, false };
        case K::kInt32: return { Scalar::kInt32, false };
        case K::kInt64: return { Scalar::kInt64, false };
        case K::kUInt32: return { Scalar::kUInt32, false };
        case K::kUInt64: return { Scalar::kUInt64, false };
        case K::kFloat32: return { Scalar::kFloat32, false };
        case K::kFloat64: return { Scalar::kFloat64, false };
        case K::kDecimal: return { Scalar::kDecimal, false };
        case K::kString: return { Scalar::kString, false };
        case K::kBytes: return { Scalar::kBytes, false };
        case K::kDate: return { Scalar::kDate, false };
        case K::kTime: return { Scalar::kTime, false };
        case K::kDateTime: return { Scalar::kDateTime, false };
        case K::kArray: {
            auto aggregate = std::make_shared<Aggregate>();
            aggregate->element = describe(module, type.element);
            return { Scalar::kArray, false, std::move(aggregate) };
        }
        case K::kRecord: {
            auto aggregate = std::make_shared<Aggregate>();
            aggregate->name = module.string(type.name);
            for (const auto& field : type.fields)
                aggregate->fields.push_back({ std::string(module.string(field.name)), describe(module, field.type) });
            return { Scalar::kRecord, false, std::move(aggregate) };
        }
        default: throw std::invalid_argument("unsupported public type");
        }
    }

    // Call only after the module has passed IR validation.
    inline ServiceFunction signature(const Module& module, const FunctionExport& entry)
    {
        const auto& target = module.functions.at(entry.function.value);
        const auto& version = entry.moduleVersion;
        ServiceFunction result{ std::string(module.string(entry.qualifiedName)),
                        std::string(module.string(entry.moduleName)),
                        { version.major, version.minor, version.patch },{},
                        describe(module, target.returnType) };
        for (const auto& parameter : target.parameters)
            result.parameters.push_back({ std::string(module.string(parameter.name)),
                                         describe(module, parameter.type) });
        return result;
    }

    // Identifiers have already passed the public contract validator.
    inline void writeContractType(std::ostream& out, const ServiceType& type)
    {
        out << '[' << static_cast<int>(type.scalar) << ',' << (type.nullable ? "true" : "false");
        if (type.scalar == Scalar::kArray) {
            out << ',';
            writeContractType(out, *type.aggregate->element);
        }
        else if (type.scalar == Scalar::kRecord) {
            out << ",\"" << type.aggregate->name << "\",[";
            bool first = true;
            for (const auto& field : type.aggregate->fields) {
                if (!first) out << ',';
                first = false;
                out << "[\"" << field.name << "\",";
                writeContractType(out, field.type);
                out << ']';
            }
            out << ']';
        }
        out << ']';
    }

    inline void writeFunctionContract(std::ostream& out, const ServiceFunction& function)
    {
        out << '{';
        if (function.hasAggregates()) out << "\"schema\":" << AggregateContractSchemaVersion << ',';
        out << "\"version\":[" << function.version.major << ',' << function.version.minor << ',' << function.version.patch
            << "],\"parameters\":[";
        for (psize i = 0; i < function.parameters.size(); ++i) {
            if (i != 0) out << ',';
            const auto& parameter = function.parameters[i];
            out << "[\"" << parameter.name << "\",";
            writeContractType(out, parameter.type);
            out << ']';
        }
        out << "],\"result\":";
        writeContractType(out, function.result);
        out << '}';
    }
} // namespace indigo
