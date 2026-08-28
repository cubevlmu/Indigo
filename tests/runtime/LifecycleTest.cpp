#include "indigo/ir/Builder.hpp"
#include "indigo/runtime/database/sqlite/SQLite.hpp"
#include "indigo/runtime/Runtime.hpp"
#include "TestSupport.hpp"

#include <gtest/gtest.h>

using namespace indigo;





struct LifecycleTestFixture
{
    Module module;
    TypeId unit, integer, boolean, array;
    LifecycleTestFixture()
    {
        auto primitive = [&](TypeKind kind) {
            Type type;
            type.kind = kind;
            return module.addType(type);
        };
        unit = primitive(TypeKind::kUnit);
        integer = primitive(TypeKind::kInt32);
        boolean = primitive(TypeKind::kBool);
        Type list;
        list.kind = TypeKind::kArray;
        list.element = integer;
        array = module.addType(list);
        module.globals.push_back({GlobalId{0}, module.internString("roots"), array, false, {}});
        for (const auto *name : {"Collect", "Check", "Reenter"})
            module.externs.push_back({ExternId{static_cast<u32>(module.externs.size())},
                                      module.internString(name),
                                      unit,
                                      {}});
        auto literal = [&](FunctionBuilder &builder, BlockId block, i64 value) {
            return builder.emit(block, Opcode::kConst, integer, {},
                                module.addConstant({integer, value}).value);
        };
        {
            FunctionBuilder builder(module, createFunction(module, "Keep", array));
            const auto block = builder.function().entry;
            const auto size = literal(builder, block, 1), index = literal(builder, block, 0),
                       value = literal(builder, block, 7);
            const RegisterId length[]{size};
            const auto listReg = builder.emit(block, Opcode::kNewArray, array, length);
            const RegisterId store[]{listReg, index, value};
            builder.emitVoid(block, Opcode::kArraySet, store);
            builder.emitVoid(block, Opcode::kCallExtern, {}, 0);
            builder.emitVoid(block, Opcode::kCallExtern, {}, 1);
            builder.setReturn(block, listReg);
        }
        {
            FunctionBuilder builder(module, createFunction(module, "ReadGlobal", array));
            const auto block = builder.function().entry;
            builder.setReturn(block, builder.emit(block, Opcode::kGlobalGet, array, {}, 0));
        }
        {
            FunctionBuilder builder(module, createFunction(module, "Reenter", unit));
            const auto block = builder.function().entry;
            builder.emitVoid(block, Opcode::kCallExtern, {}, 2);
            builder.setReturn(block);
        }
        {
            FunctionBuilder builder(module, createFunction(module, "init", unit, true));
            builder.setReturn(builder.function().entry);
        }
        {
            FunctionBuilder builder(module, createFunction(module, "Swap", integer));
            const auto entry = builder.function().entry;
            const auto loop = builder.makeBlock(), done = builder.makeBlock();
            const auto first = builder.addBlockParameter(loop, integer),
                       second = builder.addBlockParameter(loop, integer),
                       turn = builder.addBlockParameter(loop, integer);
            const auto two = literal(builder, entry, 2), seven = literal(builder, entry, 7),
                       zero = literal(builder, entry, 0), one = literal(builder, entry, 1);
            const RegisterId initial[]{two, seven, zero};
            builder.setBranch(entry, loop, initial);
            const RegisterId comparison[]{turn, zero};
            const auto condition = builder.emit(loop, Opcode::kCmpEq, boolean, comparison);
            const RegisterId swapped[]{second, first, one};
            builder.setCondBranch(loop, condition, loop, swapped, done, {});
            builder.setReturn(done, first);
        }
        for (u32 i = 0; i < 2; ++i)
            module.databases.push_back(
                {DatabaseId{i}, module.internString(i == 0 ? "One" : "Two"), {}, {}});
        {
            FunctionBuilder builder(module, createFunction(module, "SharedTransactions", unit));
            const auto block = builder.function().entry;
            builder.emitVoid(block, Opcode::kTxBegin, {}, 0);
            builder.emitVoid(block, Opcode::kTxBegin, {}, 1);
            builder.emitVoid(block, Opcode::kTxCommit);
            builder.emitVoid(block, Opcode::kTxCommit);
            builder.setReturn(block);
        }
    }
};

static void bindNoopGc(Runtime &vm)
{
    vm.bindExtern("Collect", [](auto) { return Value::null(); });
    vm.bindExtern("Check", [](auto) { return Value::null(); });
}


TEST(Lifecycle, VmRoots)
{
    LifecycleTestFixture fixture;
    auto vm = Runtime::load(serialize(fixture.module));
    vm.heap().setCollectionThreshold(1);
    std::weak_ptr<ArrayData> garbage;
    vm.bindExtern("Collect", [&](auto) {
        check(vm.collectGarbage().collected == 0, "active VM/global roots were reclaimed");
        auto cycle = vm.heap().makeArray();
        cycle->elements.emplace_back(cycle);
        garbage = cycle;
        return Value::null();
    });
    vm.bindExtern("Check", [&](auto) {
        check(garbage.expired(),
              "VM allocation safepoint did not reclaim an abandoned cycle");
        return Value::null();
    });
    auto returned = vm.call("Keep");
    std::weak_ptr<ArrayData> weak = std::get<std::shared_ptr<ArrayData>>(returned.data);
    check(vm.collectGarbage().remaining == 2,
          "global and returned host values should remain roots");
    check(std::get<i64>(
              std::get<std::shared_ptr<ArrayData>>(returned.data)->elements[0].data) == 7,
          "returned array was corrupted");
    returned = Value::null();
    check(weak.expired() && vm.collectGarbage().remaining == 1,
          "released result was retained or global was reclaimed");
}

TEST(Lifecycle, EntryAndMove)
{
    LifecycleTestFixture fixture;
    auto vm = Runtime::load(serialize(fixture.module));
    Runtime moved = std::move(vm);
    expectError([&] { (void)vm.module(); }, "moved from");
    expectError([&] { (void)moved.call("init"); }, "not host-callable");
    moved.bindExtern("Reenter", [&](auto) { return moved.call("ReadGlobal"); });
    expectError([&] { (void)moved.call("Reenter"); }, "recursive host entry");
    moved.bindExtern("Reenter", [](auto) { return Value::null(); });
    check(moved.call("Reenter").isNull(), "entry guard was not restored after an error");
    bindNoopGc(moved);
    check(std::get<std::shared_ptr<ArrayData>>(moved.call("Keep").data)->elements.size() ==
              1,
          "moved runtime lost service references");
}

TEST(Lifecycle, ParallelBranch)
{
    LifecycleTestFixture fixture;
    auto vm = Runtime::load(serialize(fixture.module));
    check(std::get<i64>(vm.call("Swap").data) == 7,
          "block parameters were not assigned simultaneously");
}

TEST(Lifecycle, EscapedValue)
{
    LifecycleTestFixture fixture;
    auto vm = Runtime::load(serialize(fixture.module));
    Value returned;
    {
        LifecycleTestFixture local;
        Runtime temporary(std::move(local.module));
        bindNoopGc(temporary);
        returned = temporary.call("Keep");
    }
    check(std::get<i64>(
              std::get<std::shared_ptr<ArrayData>>(returned.data)->elements[0].data) == 7,
          "heap destruction invalidated a host-owned value");
}

TEST(Lifecycle, SharedConnectionTransactions)
{
    LifecycleTestFixture fixture;
    auto vm = Runtime::load(serialize(fixture.module));
    auto connection = std::make_shared<SQLiteConnection>(":memory:");
    vm.bindDatabase("One", connection);
    vm.bindDatabase("Two", connection);
    check(vm.call("SharedTransactions").isNull(),
          "logical database aliases did not use a nested savepoint");
    connection->executeRaw("BEGIN TRANSACTION");
    connection->executeRaw("ROLLBACK");
}
