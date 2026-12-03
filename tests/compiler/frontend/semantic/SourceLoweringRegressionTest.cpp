#include "indigo/frontend/Frontend.hpp"
#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include "indigo/ir/Lowering.hpp"
#include "indigo/semantic/Context.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeResolver.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/TypeChecker.hpp"
#include "indigo/semantic/DatabaseSemanticChecker.hpp"
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace indigo;


struct CompileResult
{
    bool analyzed = false;
    bool lowered = false;
    std::string diagnostics;
};

static CompileResult lower(std::string_view source, Module &output,
                    std::string_view secondSource = {})
{
    CompileResult result;
    AstArena arena;
    const auto parsed = parseSource(source, arena);
    if (!parsed.ok()) {
        for (const auto &diagnostic : parsed.diagnostics)
            result.diagnostics += diagnostic.message + "\n";
        return result;
    }
    SemanticContext sem;
    DeclarationCollector collector(sem);
    if (!secondSource.empty()) {
        const auto second = parseSource(secondSource, arena);
        if (!second.ok()) {
            for (const auto &diagnostic : second.diagnostics)
                result.diagnostics += diagnostic.message + "\n";
            return result;
        }
        if (!collector.collect(*second.module, "second.ind")) {
            for (const auto &diagnostic : sem.diagnostics().all())
                result.diagnostics += diagnostic.message + "\n";
            return result;
        }
    }
    result.analyzed =
        collector.collect(*parsed.module, "test.ind") &&
        ImportResolver(sem).resolveAll() && TypeResolver(sem).resolveAll() &&
        SymbolBinder(sem).bindAll() && TypeChecker(sem).checkAll() &&
        ControlFlowChecker(sem).checkAll() &&
        DatabaseSemanticChecker(sem).checkAll();
    if (!result.analyzed) {
        for (const auto &diagnostic : sem.diagnostics().all())
            result.diagnostics += diagnostic.message + "\n";
        return result;
    }
    LoweringContext context(output, sem);
    SchemaLowerer schema(context);
    FunctionLowerer functions(context);
    result.lowered = schema.lower() && functions.declareFunctions() && functions.lowerFunctions();
    for (const auto &issue : schema.issues())
        result.diagnostics += issue.message + "\n";
    for (const auto &issue : functions.issues())
        result.diagnostics += issue.message + "\n";
    if (result.lowered) {
        for (const auto &issue : Validator{}.validate(output)) {
            result.lowered = false;
            result.diagnostics += issue.message + "\n";
        }
    }
    return result;
}

static std::vector<const Instruction *> instructions(const Function &function, Opcode opcode)
{
    std::vector<const Instruction *> result;
    for (const auto &block : function.blocks)
        for (const auto &instruction : block.instructions)
            if (instruction.opcode == opcode)
                result.push_back(&instruction);
    return result;
}

static std::optional<i64> integerConstant(const Module &module, const Function &function,
                                   RegisterId reg)
{
    for (const auto *instruction : instructions(function, Opcode::kConst)) {
        if (instruction->result == reg) {
            const auto &value = module.constants.at(instruction->reference).value;
            if (const auto *integer = std::get_if<i64>(&value))
                return *integer;
        }
    }
    return std::nullopt;
}


TEST(SourceLowering, ExportsKeepQualifiedIdsWhenFunctionsAreReordered)
{
    constexpr auto prefix = "module Company.Accounts\n";
    constexpr auto internal = "func Helper(x : int) : int {\n    return x\n}\n";
    constexpr auto exported = "@export\nfunc Lookup(x : int) : int {\n    return x\n}\n";
    Module first, reordered;
    const auto firstResult = lower(std::string(prefix) + internal + exported, first);
    ASSERT_TRUE(firstResult.lowered) << firstResult.diagnostics;
    const auto reorderedResult = lower(std::string(prefix) + exported + internal, reordered);
    ASSERT_TRUE(reorderedResult.lowered) << reorderedResult.diagnostics;

    for (const auto *module : {&first, &reordered}) {
        ASSERT_EQ(module->exports.size(), 1u);
        const auto &entry = module->exports.front();
        EXPECT_EQ(module->string(entry.qualifiedName), "Company.Accounts.Lookup");
        const auto &target = module->functions.at(entry.function.value);
        EXPECT_EQ(module->string(target.name), "Lookup");
        ASSERT_EQ(target.parameters.size(), 1u);
        EXPECT_EQ(module->string(target.parameters.front().name), "x");
    }
    EXPECT_NE(first.exports.front().function, reordered.exports.front().function);
}

TEST(SourceLowering, SameShortNameCanBeExportedFromDifferentModules)
{
    constexpr auto function = "@export\nfunc Lookup(id : int, tag : string?) : int {\n    return id\n}\n";
    Module module;
    const auto result = lower(std::string("module Billing\n") + function, module,
                              std::string("module Inventory\n") + function);
    ASSERT_TRUE(result.lowered) << result.diagnostics;
    ASSERT_EQ(module.exports.size(), 2u);
    const auto &first = module.exports[0];
    const auto &second = module.exports[1];
    const auto firstName = module.string(first.qualifiedName);
    const auto secondName = module.string(second.qualifiedName);
    const auto bytes = serialize(module);
    ASSERT_EQ(bytes[5], 1u);
    const auto decoded = deserialize(bytes);
    ASSERT_TRUE(decoded.ok());
    const auto &out = decoded.module;
    ASSERT_EQ(out.exports.size(), 2u);
    for (const auto &entry : out.exports) {
        const auto owner = out.string(entry.moduleName);
        const auto &target = out.functions.at(entry.function.value);
        EXPECT_EQ(out.string(entry.qualifiedName), std::string(owner) + ".Lookup");
        EXPECT_EQ(entry.moduleVersion, ModuleVersion{});
        EXPECT_EQ(out.types.at(target.returnType.value).kind, TypeKind::kInt32);
        ASSERT_EQ(target.parameters.size(), 2u);
        EXPECT_EQ(out.string(target.parameters[0].name), "id");
        EXPECT_EQ(out.string(target.parameters[1].name), "tag");
        const auto &nullable = out.types.at(target.parameters[1].type.value);
        ASSERT_EQ(nullable.kind, TypeKind::kNullable);
        EXPECT_EQ(out.types.at(nullable.element.value).kind, TypeKind::kString);
    }
    EXPECT_TRUE((firstName == "Billing.Lookup" && secondName == "Inventory.Lookup") ||
                (firstName == "Inventory.Lookup" && secondName == "Billing.Lookup"));
    EXPECT_NE(first.function, second.function);
}

TEST(SourceLowering, RejectsInvalidExports)
{
    const auto reject = [](std::string_view source, std::string_view diagnostic) {
        Module module;
        const auto result = lower(source, module);
        EXPECT_FALSE(result.lowered);
        EXPECT_NE(result.diagnostics.find(diagnostic), std::string::npos) << result.diagnostics;
        EXPECT_TRUE(module.exports.empty());
    };
    reject("@export\nfunc Lookup() {\n}\n", "@export requires a named module");
    reject("module Api\n@export\nfunc init() {\n}\n", "@export is not allowed");
    reject("module Api\n@export\nextern func Native()\n", "@export is not allowed");
    reject("module Api\n@export\nextern namespace Host {\nfunc Native()\n}\n",
           "@export is not allowed");
    reject("module Api\n@export\n@export\nfunc Lookup() {\n}\n", "duplicate @export");
    reject("module Api\n@export(1)\nfunc Lookup() {\n}\n", "@export does not take arguments");
    reject("module Api\n@export\nfunc Lookup() {\n}\n@export\nfunc Lookup() {\n}\n",
           "duplicate symbol 'Lookup'");
}

TEST(SourceLowering, ArrayInitializersPreserveValuesAndEvaluationOrder)
{
    Module module;
    const auto result = lower(R"(
func Value(x : int) : int {
    return x
}
func Values() : int[] {
    return new int[] { Value(10), Value(20), Value(30) }
}
func Empty() : int[] {
    return new int[] {}
}
func Sized(n : int) : int[] {
    return new int[n]
}
)",
                              module);
    ASSERT_TRUE(result.analyzed) << result.diagnostics;
    ASSERT_TRUE(result.lowered) << result.diagnostics;
    auto decoded = deserialize(serialize(module));
    ASSERT_TRUE(decoded.ok());
    const auto &out = decoded.module;
    ASSERT_EQ(out.functions.size(), 4u);
    const auto &values = out.functions[1];
    const auto arrays = instructions(values, Opcode::kNewArray);
    const auto calls = instructions(values, Opcode::kCall);
    const auto stores = instructions(values, Opcode::kArraySet);
    ASSERT_EQ(arrays.size(), 1u);
    ASSERT_EQ(calls.size(), 3u);
    ASSERT_EQ(stores.size(), 3u);
    ASSERT_EQ(arrays[0]->operands.size(), 1u);
    EXPECT_EQ(integerConstant(out, values, arrays[0]->operands[0]), 3);
    for (std::size_t i = 0; i < stores.size(); ++i) {
        ASSERT_EQ(stores[i]->operands.size(), 3u);
        ASSERT_EQ(calls[i]->operands.size(), 1u);
        EXPECT_EQ(stores[i]->operands[0], arrays[0]->result);
        EXPECT_EQ(integerConstant(out, values, stores[i]->operands[1]), static_cast<i64>(i));
        EXPECT_EQ(stores[i]->operands[2], calls[i]->result);
        EXPECT_EQ(integerConstant(out, values, calls[i]->operands[0]),
                  static_cast<i64>((i + 1) * 10));
        EXPECT_LT(calls[i], stores[i]);
        if (i + 1 < calls.size())
            EXPECT_LT(stores[i], calls[i + 1]);
    }
    const auto &empty = out.functions[2];
    const auto emptyArrays = instructions(empty, Opcode::kNewArray);
    ASSERT_EQ(emptyArrays.size(), 1u);
    EXPECT_EQ(integerConstant(out, empty, emptyArrays[0]->operands[0]), 0);
    EXPECT_TRUE(instructions(empty, Opcode::kArraySet).empty());

    const auto &sized = out.functions[3];
    const auto sizedArrays = instructions(sized, Opcode::kNewArray);
    const auto sizedStores = instructions(sized, Opcode::kArraySet);
    ASSERT_EQ(sizedArrays.size(), 1u);
    EXPECT_TRUE(sizedStores.empty());
    EXPECT_EQ(sizedArrays[0]->operands[0], sized.parameters[0].reg);
}

TEST(SourceLowering, SizedArrayInitializersAreRejectedUntilTheirSemanticsAreDefined)
{
    Module module;
    const auto result = lower("func Values() : int[] {\nreturn new int[1] { 10, 20 }\n}\n", module);
    ASSERT_TRUE(result.analyzed) << result.diagnostics;
    EXPECT_FALSE(result.lowered);
    EXPECT_NE(result.diagnostics.find("explicit length with initializer elements"),
              std::string::npos);
}

TEST(SourceLowering, CompoundAssignmentReadsValueBeforeRightHandSideMutation)
{
    Module module;
    const auto result = lower(R"(
func Local(value : int) : int {
    return value += value = 10
}
func Array(values : int[], i : int) : int {
    return values[i] += values[i] = 10
}
)",
                              module);
    ASSERT_TRUE(result.analyzed) << result.diagnostics;
    ASSERT_TRUE(result.lowered) << result.diagnostics;
    ASSERT_EQ(module.functions.size(), 2u);
    const auto &local = module.functions[0];
    const auto localAdds = instructions(local, Opcode::kAdd);
    ASSERT_EQ(localAdds.size(), 1u);
    EXPECT_EQ(localAdds[0]->operands[0], local.parameters[0].reg);
    EXPECT_EQ(integerConstant(module, local, localAdds[0]->operands[1]), 10);
    const auto &array = module.functions[1];
    const auto gets = instructions(array, Opcode::kArrayGet);
    const auto sets = instructions(array, Opcode::kArraySet);
    const auto adds = instructions(array, Opcode::kAdd);
    ASSERT_EQ(gets.size(), 1u);
    ASSERT_EQ(sets.size(), 2u);
    ASSERT_EQ(adds.size(), 1u);
    EXPECT_LT(gets[0], sets[0]);
    EXPECT_LT(sets[0], adds[0]);
    EXPECT_LT(adds[0], sets[1]);
    EXPECT_EQ(adds[0]->operands[0], gets[0]->result);
    EXPECT_EQ(sets[1]->operands[2], adds[0]->result);
}

TEST(SourceLowering, ArrayCompoundAssignmentsReadModifyAndWrite)
{
    const std::pair<const char *, Opcode> cases[] = {{"+=", Opcode::kAdd},
                                                         {"-=", Opcode::kSub},
                                                         {"*=", Opcode::kMul},
                                                         {"/=", Opcode::kDiv}};
    for (const auto &[op, opcode] : cases) {
        SCOPED_TRACE(op);
        Module module;
        const std::string source = "func Change(a : int[], i : int, value : int) : int {\n"
                                   "    return a[i] " +
                                   std::string(op) + " value\n}\n";
        const auto result = lower(source, module);
        ASSERT_TRUE(result.analyzed) << result.diagnostics;
        ASSERT_TRUE(result.lowered) << result.diagnostics;
        ASSERT_EQ(module.functions.size(), 1u);
        const auto &function = module.functions[0];
        const auto loads = instructions(function, Opcode::kArrayGet);
        const auto operations = instructions(function, opcode);
        const auto stores = instructions(function, Opcode::kArraySet);
        ASSERT_EQ(loads.size(), 1u);
        ASSERT_EQ(operations.size(), 1u);
        ASSERT_EQ(stores.size(), 1u);
        EXPECT_EQ(operations[0]->operands[0], loads[0]->result);
        EXPECT_EQ(operations[0]->operands[1], function.parameters[2].reg);
        EXPECT_EQ(stores[0]->operands[0], function.parameters[0].reg);
        EXPECT_EQ(stores[0]->operands[1], function.parameters[1].reg);
        EXPECT_EQ(stores[0]->operands[2], operations[0]->result);
        const auto *returned = std::get_if<ReturnTerminator>(&function.blocks[0].terminator);
        ASSERT_NE(returned, nullptr);
        EXPECT_EQ(returned->value, operations[0]->result);
    }
}

TEST(SourceLowering, GlobalsProduceExplicitUnsupportedDiagnostics)
{
    for (const auto *source : {"var counter : int = 1\n", "const limit : int = 10\n"}) {
        SCOPED_TRACE(source);
        Module module;
        const auto result = lower(source, module);
        ASSERT_TRUE(result.analyzed) << result.diagnostics;
        EXPECT_FALSE(result.lowered);
        EXPECT_NE(result.diagnostics.find("global declaration lowering"), std::string::npos);
    }
}

TEST(SourceLowering, CheckConstraintsAreNotSilentlyDropped)
{
    Module module;
    const auto result = lower(R"(
database Main {
    table Item {
        id : int primary
        constraints {
            check(id > 0)
        }
    }
}
)",
                              module);
    ASSERT_TRUE(result.analyzed) << result.diagnostics;
    EXPECT_FALSE(result.lowered);
    EXPECT_NE(result.diagnostics.find("check constraint lowering"), std::string::npos);
}

TEST(SourceLowering, UnsupportedDefaultExpressionsAreNotSilentlyDropped)
{
    Module module;
    const auto result = lower(R"(
database Main {
    table Item {
        id : int primary
        quantity : int = -1
    }
}
)",
                              module);
    ASSERT_TRUE(result.analyzed) << result.diagnostics;
    EXPECT_FALSE(result.lowered);
    EXPECT_NE(result.diagnostics.find("default cannot be represented"), std::string::npos);
}
