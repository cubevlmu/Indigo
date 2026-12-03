/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ir/Constant.hpp>
#include <indigo/ir/Db.hpp>
#include <indigo/ir/Function.hpp>
#include <indigo/ir/Schema.hpp>
#include <indigo/ir/Type.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace indigo {

    struct ExternFunction final
    {
        ExternId id;
        StringId qualifiedName;
        TypeId returnType;
        std::vector<TypeId> parameterTypes;
    };

    struct Global final
    {
        GlobalId id;
        StringId name;
        TypeId type;
        bool isConst = false;
        std::optional<ConstantId> initializer;
    };

    inline constexpr u16 ContractSchemaVersion = 1;
    inline constexpr u16 AggregateContractSchemaVersion = 2;

    struct ModuleVersion final
    {
        u16 major = 1;
        u16 minor = 0;
        u16 patch = 0;
        bool operator==(const ModuleVersion&) const = default;
    };

    struct FunctionExport final
    {
        StringId qualifiedName; // Public identity is the string, not its pool index.
        FunctionId function;   // Local to this IR module.
        StringId moduleName;   // Logical source module, not the artifact name.
        ModuleVersion moduleVersion;
    };

    struct Module final
    {
        u32 formatMajor = 0;
        u32 formatMinor = 3;

        std::vector<std::string> strings;
        std::vector<Type> types;
        std::vector<Constant> constants;
        std::vector<Global> globals;
        std::vector<ExternFunction> externs;
        std::vector<Function> functions;

        std::vector<DatabaseDef> databases;
        std::vector<SchemaDef> schemas;
        std::vector<TableDef> tables;
        std::vector<FieldDef> fields;
        std::vector<DbPlan> dbPlans;
        // Public Contract entries. Legacy artifacts have no exports.
        std::vector<FunctionExport> exports;

        StringId internString(std::string_view value);
        std::string_view string(StringId id) const;

        TypeId addType(Type type);
        ConstantId addConstant(Constant constant);
        DbPlanId addDbPlan(DbPlan plan);
        // Requires validated public signatures.
        u16 publicContractVersion() const;
    };

} // namespace indigo
