/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include <indigo/Version.hpp>
#include <indigo/contract/ContractProjection.hpp>
#include "ForeignCodeGen.hpp"
#include "indigo/ir/Binary.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <locale>
#include <map>
#include <sstream>

using namespace indigo;

constexpr std::string_view sdk = "global::Indigo.Sdk.";
constexpr std::string_view tasks = "global::System.Threading.Tasks.ValueTask";

struct Mapping
{
    std::string_view scalar;
    std::string_view type;
};
static Mapping mapping(Scalar scalar)
{
    switch (scalar) {
    case Scalar::kUnit: return { "Unit", "" };
    case Scalar::kBool: return { "Bool", "bool" };
    case Scalar::kChar: return { "Char", "global::System.Text.Rune" };
    case Scalar::kInt32: return { "Int32", "int" };
    case Scalar::kInt64: return { "Int64", "long" };
    case Scalar::kUInt32: return { "UInt32", "uint" };
    case Scalar::kUInt64: return { "UInt64", "ulong" };
    case Scalar::kFloat32: return { "Float32", "float" };
    case Scalar::kFloat64: return { "Float64", "double" };
    case Scalar::kDecimal: return { "Decimal", "global::Indigo.Sdk.IndigoDecimal" };
    case Scalar::kString: return { "String", "string" };
    case Scalar::kBytes: return { "Bytes", "global::System.ReadOnlyMemory<byte>" };
    case Scalar::kDate: return { "Date", "global::Indigo.Sdk.IndigoDate" };
    case Scalar::kTime: return { "Time", "global::Indigo.Sdk.IndigoTime" };
    case Scalar::kDateTime: return { "DateTime", "global::Indigo.Sdk.IndigoDateTime" };
    case Scalar::kArray:
    case Scalar::kRecord:
        break;
    }
    throw std::runtime_error("unsupported C# public type");
}

static std::string csNamespace(std::string_view module)
{
    std::string result = "Indigo.Generated";
    for (;;) {
        const auto dot = module.find('.');
        result += ".@";
        result += module.substr(0, dot);
        if (dot == std::string_view::npos) return result;
        module.remove_prefix(dot + 1);
    }
}

static std::pair<std::string_view, std::string_view> splitName(std::string_view name)
{
    const auto dot = name.rfind('.');
    return { name.substr(0, dot), name.substr(dot + 1) };
}

static std::string csType(const ServiceType& type)
{
    std::string base;
    if (type.scalar == Scalar::kArray) {
        base = "global::System.Collections.Generic.IReadOnlyList<" + csType(*type.aggregate->element) + '>';
    }
    else if (type.scalar == Scalar::kRecord) {
        const auto [owner, name] = splitName(type.aggregate->name);
        base = "global::" + csNamespace(owner) + ".@" + std::string(name);
    }
    else {
        base = mapping(type.scalar).type;
    }
    return type.nullable ? base + '?' : base;
}

static void descriptor(std::ostream& out, const ServiceType& type)
{
    if (type.scalar == Scalar::kArray) {
        out << sdk << "IndigoType.Array(";
        descriptor(out, *type.aggregate->element);
    }
    else if (type.scalar == Scalar::kRecord) {
        out << sdk << "IndigoType.Record(\"" << type.aggregate->name << "\", new " << sdk << "IndigoParameter[] { ";
        for (const auto& field : type.aggregate->fields) {
            out << "new(\"" << field.name << "\", ";
            descriptor(out, field.type);
            out << "), ";
        }
        out << '}';
    }
    else {
        out << "new " << sdk << "IndigoType(" << sdk << "IndigoScalar." << mapping(type.scalar).scalar;
    }
    out << (type.nullable ? ", true)" : ", false)");
}

static std::string encodeValue(const ServiceType& type, const std::string& value, const std::string& prefix, unsigned depth)
{
    const auto sdkValue = std::string(sdk) + "IndigoValue.";
    if (type.scalar == Scalar::kArray) {
        const auto item = prefix + std::to_string(depth);
        return sdkValue + "FromArray(" + value + ", " + item + " => " +
            encodeValue(*type.aggregate->element, item, prefix, depth + 1) + ')';
    }
    if (type.scalar != Scalar::kRecord) return sdkValue + "From(" + value + ')';
    const auto item = prefix + std::to_string(depth);
    std::string call = sdkValue + "FromFields(";
    bool first = true;
    for (const auto& field : type.aggregate->fields) {
        if (!first) call += ", ";
        first = false;
        call += encodeValue(field.type, item + ".@" + field.name, prefix, depth + 1);
    }
    call += ')';
    return "(" + value + " is { } " + item + " ? " + call + " : default)";
}

static std::string decodeValue(const ServiceType& type, const std::string& value, const std::string& prefix, unsigned depth)
{
    std::string call;
    if (type.scalar == Scalar::kArray) {
        const auto item = prefix + std::to_string(depth);
        call = value + ".ReadArray(" + item + " => " +
            decodeValue(*type.aggregate->element, item, prefix, depth + 1) + ')';
    }
    else if (type.scalar == Scalar::kRecord) {
        auto shape = type;
        shape.nullable = false;
        call = "new " + csType(shape) + '(';
        for (psize i = 0; i < type.aggregate->fields.size(); ++i) {
            if (i != 0) call += ", ";
            call += decodeValue(type.aggregate->fields[i].type, value + ".Field(" + std::to_string(i) + ')',
                prefix, depth + 1);
        }
        call += ')';
    }
    else {
        return value + (type.nullable ? ".Get<" : ".GetRequired<") + csType(type) + ">()";
    }
    return type.nullable ? "(" + value + ".IsNull ? null : " + call + ')' : call;
}

static void dto(std::ostream& out, const Aggregate& record)
{
    const auto name = splitName(record.name).second;
    out << "    public sealed class @" << name << '(';
    bool first = true;
    for (const auto& field : record.fields) {
        if (field.name == name) throw std::runtime_error("C# field conflicts with DTO name: " + record.name);
        if (!first) out << ", ";
        first = false;
        out << csType(field.type) << " @" << field.name;
    }
    out << ")\n    {\n";
    for (const auto& field : record.fields)
        out << "        public " << csType(field.type) << " @" << field.name << " { get; } = @" << field.name << ";\n";
    out << "    }\n\n";
}

static void emit(std::ostream& out, const std::string& ns, const ServiceFunction& f, psize index)
{
    // Validator guarantees identifiers and module segments contain only ASCII
    // letters/digits/underscores, so these string literals need no escaping.
    out << "        private static readonly " << sdk << "IndigoFunction __f" << index << " = new(\""
        << f.id << "\", \"" << f.module << "\", new(" << f.version.major << ", " << f.version.minor
        << ", " << f.version.patch << "), ";
    descriptor(out, f.result);
    out << ",\n            new " << sdk << "IndigoParameter[] { ";
    for (const auto& p : f.parameters) {
        out << "new(\"" << p.name << "\", ";
        descriptor(out, p.type);
        out << "), ";
    }
    out << "});\n\n";

    std::string token = "cancellationToken";
    while (std::any_of(f.parameters.begin(), f.parameters.end(), [&](const auto& p) { return p.name == token; }))
        token += '_';
    std::string locals = "__value";
    while (std::any_of(f.parameters.begin(), f.parameters.end(), [&](const auto& p) { return p.name.starts_with(locals); }))
        locals += '_';
    const bool unit = f.result.scalar == Scalar::kUnit;
    const auto name = std::string_view(f.id).substr(f.module.size() + 1);
    out << "        public async " << tasks;
    if (!unit) out << '<' << csType(f.result) << '>';
    out << " @" << name << "Async(";
    for (const auto& p : f.parameters)
        out << csType(p.type) << " @" << p.name << ", ";
    out << "global::System.Threading.CancellationToken @" << token << " = default)\n        {\n            ";
    if (f.result.aggregate) out << "var " << locals << "Result = ";
    else if (!unit) out << "return ";
    out << "(await this._invoker.InvokeAsync(global::" << ns << ".Client.__f" << index << ", ";
    if (f.parameters.empty()) out << "default";
    else {
        out << "new " << sdk << "IndigoValue[] { ";
        for (psize p = 0; p < f.parameters.size(); ++p) {
            const auto& parameter = f.parameters[p];
            out << encodeValue(parameter.type, "@" + parameter.name, locals + std::to_string(p) + '_', 0) << ", ";
        }
        out << '}';
    }
    out << ", @" << token << ").ConfigureAwait(false))";
    if (unit) out << ".RequireUnit()";
    else if (f.result.aggregate) out << ";\n            return "
        << decodeValue(f.result, locals + "Result", locals, 0);
    else out << (f.result.nullable ? ".Get<" : ".GetRequired<") << csType(f.result) << ">()";
    out << ";\n        }\n\n";
}

static std::string generate(const indigo::Module& module)
{
    if (module.exports.empty()) throw std::runtime_error("artifact has no public exports");
    std::map<std::string, std::vector<ServiceFunction>, std::less<>> modules;
    std::map<std::string, std::vector<const Aggregate*>, std::less<>> dtos;
    std::map<std::string, const Aggregate*, std::less<>> records;
    const auto collect = [&](const auto& self, const ServiceType& type) -> void {
        if (type.scalar == Scalar::kArray) self(self, *type.aggregate->element);
        else if (type.scalar == Scalar::kRecord) records.try_emplace(type.aggregate->name, type.aggregate.get());
        };
    for (const auto& entry : module.exports) {
        auto signature = indigo::signature(module, entry);
        modules[signature.module].push_back(std::move(signature));
    }
    for (const auto& [_, functions] : modules) {
        for (const auto& function : functions) {
            collect(collect, function.result);
            for (const auto& parameter : function.parameters) collect(collect, parameter.type);
        }
    }
    for (const auto& [qualified, record] : records) {
        const auto [owner, name] = splitName(qualified);
        modules.try_emplace(std::string(owner));
        dtos[std::string(owner)].push_back(record);
    }
    for (const auto& [qualified, _] : records) {
        const auto [owner, name] = splitName(qualified);
        const auto nested = modules.lower_bound(qualified + '.');
        if (modules.contains(qualified) || (nested != modules.end() && nested->first.starts_with(qualified + '.')) ||
            (name == "Client" && !modules.find(owner)->second.empty()))
            throw std::runtime_error("C# namespace or client conflicts with DTO: " + qualified);
    }
    for (const auto& [name, _] : modules) {
        for (auto start = name.find('.'); start != std::string::npos; start = name.find('.', start + 1)) {
            const auto segmentEnd = name.find('.', start + 1);
            const auto parent = modules.find(name.substr(0, start));
            if (name.substr(start + 1, segmentEnd - start - 1) == "Client" &&
                parent != modules.end() && !parent->second.empty())
                throw std::runtime_error("C# namespace conflicts with generated Client: " + name);
        }
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "// <auto-generated />\n#nullable enable\n\n";
    for (auto& [name, signatures] : modules) {
        std::sort(signatures.begin(), signatures.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        const auto ns = csNamespace(name);
        out << "namespace " << ns << "\n{\n";
        for (const auto* record : dtos[name]) dto(out, *record);
        if (!signatures.empty()) {
            out << "    public sealed class Client\n    {\n"
                << "        private readonly " << sdk << "IIndigoInvoker _invoker;\n\n"
                << "        public Client(" << sdk << "IIndigoInvoker invoker)\n"
                << "            => _invoker = invoker ?? throw new global::System.ArgumentNullException(nameof(invoker));\n\n";
            for (psize i = 0; i < signatures.size(); ++i) emit(out, ns, signatures[i], i);
            out << "    }\n";
        }
        out << "}\n\n";
    }
    return out.str();
}

static std::string generateContract(const indigo::Module& module)
{
    if (module.exports.empty()) throw std::runtime_error("artifact has no public exports");
    std::vector<ServiceFunction> functions;
    functions.reserve(module.exports.size());
    for (const auto& entry : module.exports)
        functions.push_back(signature(module, entry));
    std::sort(functions.begin(), functions.end(), [](const auto& a, const auto& b) { return a.id < b.id; });

    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\"contractVersion\":" << module.publicContractVersion() << ",\"functions\":[";
    bool first = true;
    for (const auto& function : functions) {
        if (!first) out << ',';
        first = false;
        // The same validated identifiers are used in generated C# strings.
        out << "\n  {\"function\":\"" << function.id << "\",\"module\":\"" << function.module << "\",\"contract\":";
        writeFunctionContract(out, function);
        out << '}';
    }
    out << "\n]}\n";
    return out.str();
}


int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "IndigoBind " INDIGO_PRODUCT_VERSION << '\n';
        return 0;
    }
    try {
        const std::string_view format = argc == 7 && std::string_view(argv[5]) == "--format" ? argv[6] : "";
        if ((argc != 5 && format != "contract-json" && format != "java" && format != "go") ||
            std::string_view(argv[1]) != "--input" ||
            std::string_view(argv[3]) != "--output")
            throw std::invalid_argument("usage: IndigoBind --input <module.indi> --output <file> [--format contract-json|java|go]");
        const std::filesystem::path input(argv[2]), output(argv[4]);
        if (std::filesystem::exists(output) && std::filesystem::equivalent(input, output))
            throw std::invalid_argument("input and output must be different files");
        std::ifstream in(input, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open input artifact");
        const std::vector<indigo::u8> bytes(std::istreambuf_iterator<char>(in), {});
        const auto result = indigo::deserialize(bytes);
        if (!result.ok()) throw std::runtime_error("invalid .indi: " + result.errors.front().message);
        std::string code;
        if (format == "contract-json") code = generateContract(result.module);
        else if (format == "java" || format == "go")
            code = indigo::generateForeign(result.module,
                format == "java" ? indigo::Language::kJava : indigo::Language::kGo);
        else code = generate(result.module);
        std::ofstream dest(output, std::ios::binary | std::ios::trunc);
        dest << code;
        dest.close();
        if (!dest) throw std::runtime_error("cannot write output");
        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << "IndigoBind: " << error.what() << '\n';
        return 1;
    }
}
