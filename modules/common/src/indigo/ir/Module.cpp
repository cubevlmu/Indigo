/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Module.hpp"

#include <stdexcept>

namespace indigo {

    StringId Module::internString(std::string_view value)
    {
        for (u32 i = 0; i < strings.size(); ++i) {
            if (strings[i] == value)
                return StringId{ i };
        }
        strings.emplace_back(value);
        return StringId{ static_cast<u32>(strings.size() - 1) };
    }

    std::string_view Module::string(StringId id) const
    {
        if (!id.valid() || id.value >= strings.size())
            throw std::out_of_range("invalid StringId");
        return strings[id.value];
    }

    TypeId Module::addType(Type type)
    {
        types.push_back(std::move(type));
        return TypeId{ static_cast<u32>(types.size() - 1) };
    }

    ConstantId Module::addConstant(Constant constant)
    {
        constants.push_back(std::move(constant));
        return ConstantId{ static_cast<u32>(constants.size() - 1) };
    }

    DbPlanId Module::addDbPlan(DbPlan plan)
    {
        plan.id = DbPlanId{ static_cast<u32>(dbPlans.size()) };
        dbPlans.push_back(std::move(plan));
        return dbPlans.back().id;
    }

    u16 Module::publicContractVersion() const
    {
        const auto aggregate = [&](TypeId id) {
            const auto& type = types.at(id.value);
            const auto kind = type.kind == TypeKind::kNullable ? types.at(type.element.value).kind : type.kind;
            return kind == TypeKind::kArray || kind == TypeKind::kRecord;
            };
        for (const auto& entry : exports) {
            const auto& function = functions.at(entry.function.value);
            if (aggregate(function.returnType)) return AggregateContractSchemaVersion;
            for (const auto& parameter : function.parameters)
                if (aggregate(parameter.type)) return AggregateContractSchemaVersion;
        }
        return exports.empty() ? 0 : ContractSchemaVersion;
    }

} // namespace indigo
