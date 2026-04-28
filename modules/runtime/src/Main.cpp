/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include <indigo/Version.hpp>
#include "indigo/FileIO.hpp"
#include "indigo/runtime/database/Drivers.hpp"
#include "indigo/runtime/Runtime.hpp"
#include "indigo/Standardlib.hpp"

#ifdef INDIGO_HAS_COMPILER
#include "indigo/Compiler.hpp"
#include <filesystem>
#endif

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>


using namespace indigo;


static void usage()
{
#ifdef INDIGO_HAS_COMPILER
    std::cerr << "indigo <module.ind|module.indi>";
#else
    std::cerr << "indigo <module.indi>";
#endif
    std::cerr << " [--db NAME=FILE]... [--schema] "
        "[--entry FUNCTION] [--arg VALUE]... [--max-steps N] [--stdlib]\n"
        "  Use --db Main=:memory: for an in-memory SQLite database.\n"
        "  --mysql NAME=ENV reads a client option-file path from ENV.\n"
        "  --postgresql NAME=ENV reads libpq connection settings from ENV.\n"
        "  --schema explicitly creates missing tables from SchemaIR.\n"
        "  Arguments are parsed according to the entry function's IR parameter types.\n";
}

static Value parseArgument(const Module& m, TypeId id, const std::string& raw)
{
    const auto* t = &m.types.at(id.value);
    if (raw == "null" && t->kind == TypeKind::kNullable)
        return Value::null(id);
    if (t->kind == TypeKind::kNullable)
        t = &m.types.at(t->element.value);
    if (t->kind == TypeKind::kEnum)
        t = &m.types.at(t->underlying.value);
    if (t->kind == TypeKind::kString || t->kind == TypeKind::kDecimal ||
        t->kind == TypeKind::kDate || t->kind == TypeKind::kTime ||
        t->kind == TypeKind::kDateTime)
        return Value::string(raw, id);
    if (t->kind == TypeKind::kBool) {
        if (raw == "true" || raw == "1")
            return Value::boolean(true, id);
        if (raw == "false" || raw == "0")
            return Value::boolean(false, id);
        throw RuntimeError("boolean argument must be true/false");
    }
    std::size_t offset = 0;
    if (t->kind == TypeKind::kFloat32 || t->kind == TypeKind::kFloat64) {
        const auto number = std::stod(raw, &offset);
        if (offset != raw.size())
            throw RuntimeError("invalid floating-point argument: " + raw);
        return Value::floating(number, id);
    }
    if (t->kind == TypeKind::kUInt32 || t->kind == TypeKind::kUInt64 ||
        t->kind == TypeKind::kChar) {
        const auto number = std::stoull(raw, &offset);
        if (offset != raw.size() || raw.starts_with('-'))
            throw RuntimeError("invalid unsigned argument: " + raw);
        return Value::unsignedInteger(number, id);
    }
    if (t->kind == TypeKind::kInt32 || t->kind == TypeKind::kInt64) {
        const auto number = std::stoll(raw, &offset);
        if (offset != raw.size())
            throw RuntimeError("invalid signed argument: " + raw);
        return Value::integer(number, id);
    }
    throw RuntimeError("CLI cannot parse this parameter type; use the C++ host API");
}


int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "indigo " INDIGO_PRODUCT_VERSION << '\n';
        return 0;
    }
    if (argc < 2) {
        usage();
        return 2;
    }
    try {
        const std::string file = argv[1];
        std::string entry = "main";
        struct Binding
        {
            std::string name, setting, driver;
        };
        std::vector<Binding> dbPaths;
        std::vector<std::string> rawArgs;
        bool schema = false;
        bool standardLibrary = false;
        std::size_t maxSteps = 2'000'000;
        for (int i = 2; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--schema") {
                schema = true;
                continue;
            }
            if (option == "--stdlib") {
                standardLibrary = true;
                continue;
            }
            if (i + 1 >= argc) {
                usage();
                return 2;
            }
            const std::string value = argv[++i];
            if (option == "--entry")
                entry = value;
            else if (option == "--arg")
                rawArgs.push_back(value);
            else if (option == "--max-steps")
                maxSteps = std::stoull(value);
            else if (option == "--db" || option == "--mysql" || option == "--postgresql") {
                const auto eq = value.find('=');
                if (eq == 0 || eq == std::string::npos || eq + 1 == value.size())
                    throw RuntimeError("database flag expects NAME=PATH (SQLite) or NAME=ENV (remote)");
                auto setting = value.substr(eq + 1);
                if (option != "--db") {
                    const auto* env = std::getenv(setting.c_str());
                    if (!env || !*env) throw RuntimeError("remote database environment setting is missing");
                    setting = env;
                }
                dbPaths.push_back({ value.substr(0, eq), std::move(setting), option == "--db" ? "sqlite" : option.substr(2) });
            }
            else {
                usage();
                return 2;
            }
        }
#ifdef INDIGO_HAS_COMPILER
        std::optional<Module> compiled;
        if (std::filesystem::path(file).extension() == ".ind")
        {
            compiled.emplace();
            if (!compileFile(file, *compiled, std::cerr))
                return 1;
        }
#endif
        auto loadBinary = [&file]() {
            std::vector<u8> bytes;
            if (!readFileBytes(file, bytes))
                throw RuntimeError("cannot read module file: " + file);
            return Runtime::load(bytes);
            };
#ifdef INDIGO_HAS_COMPILER
        auto vm = compiled ? Runtime(std::move(*compiled)) : loadBinary();
#else
        auto vm = loadBinary();
#endif
        if (standardLibrary)
            bindStandardLibrary(vm);
        vm.setInstructionBudget(maxSteps);
        for (const auto& [name, setting, driver] : dbPaths) {
            const auto open = factory(driver);
            if (!open) throw RuntimeError(driver + " backend was not built");
            vm.bindDatabase(name, open(setting));
        }
        if (schema)
            for (const auto& binding : dbPaths)
                vm.applySchema(binding.name);

        const Function* target = nullptr;
        for (const auto& f : vm.module().functions)
            if (vm.module().string(f.name) == entry) {
                target = &f;
                break;
            }
        if (!target)
            throw RuntimeError("entry function not found: " + entry);
        if (target->parameters.size() != rawArgs.size())
            throw RuntimeError("wrong number of --arg values");
        std::vector<Value> args;
        for (std::size_t i = 0; i < rawArgs.size(); ++i)
            args.push_back(parseArgument(vm.module(), target->parameters[i].type, rawArgs[i]));
        auto value = vm.call(entry, args);
        std::cout << formatValue(value) << '\n';
        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << "indigo: " << error.what() << '\n';
        return 1;
    }
}
