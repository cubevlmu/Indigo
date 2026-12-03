#include <gtest/gtest.h>

#include "indigo/ir/Builder.hpp"
#include "indigo/runtime/database/sqlite/SQLite.hpp"
#include "indigo/runtime/Runtime.hpp"

#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace indigo;




static void check(bool ok, const std::string &message)
{
    if (!ok)
        throw std::runtime_error("TEST FAILURE: " + message);
}

template <typename F> void shouldFail(F &&action, const std::string &message)
{
    try {
        action();
    } catch (const RuntimeError &) {
        return;
    }
    throw std::runtime_error("expected RuntimeError: " + message);
}

struct CancelAfterWrite final : DatabaseConnection
{
    SQLiteConnection sqlite{":memory:"};
    std::stop_source stop;
    bool failRollback = false;
    bool cancel = true;
    bool cancelAfterCommit = false;
    SqlDialect dialect() const noexcept override
    {
        return sqlite.dialect();
    }
    void executeRaw(std::string_view sql) override
    {
        if (failRollback && sql == "ROLLBACK") throw RuntimeError("simulated rollback failure");
        sqlite.executeRaw(sql);
        if (cancelAfterCommit && sql == "COMMIT") stop.request_stop();
    }
    QueryResult execute(const SqlCommand &sql, std::span<const Value> arguments) override
    {
        auto result = sqlite.execute(sql, arguments);
        if (cancel) stop.request_stop();
        return result;
    }
};

struct RuntimeSmokeFixture
{
    Module m;
    TypeId unit, boolean, i32type, i64type, text, users, user, userNullable, ages, rec;
    DatabaseId database{0};
    TableId table{0};
    FieldId id{0}, name{1}, age{2};
    DbPlanId insertPlan, entityInsertPlan, adultsPlan, firstPlan, singlePlan, countPlan, existsPlan,
        updatePlan, deletePlan, scalarPlan, recordPlan;

    RuntimeSmokeFixture()
    {
        auto primitive = [&](TypeKind k) {
            Type type;
            type.kind = k;
            return m.addType(std::move(type));
        };
        unit = primitive(TypeKind::kUnit);
        boolean = primitive(TypeKind::kBool);
        i32type = primitive(TypeKind::kInt32);
        i64type = primitive(TypeKind::kInt64);
        text = primitive(TypeKind::kString);
        Type record;
        record.kind = TypeKind::kTable;
        record.name = m.internString("User");
        user = m.addType(std::move(record));
        Type optional;
        optional.kind = TypeKind::kNullable;
        optional.element = user;
        userNullable = m.addType(std::move(optional));
        Type arr;
        arr.kind = TypeKind::kArray;
        arr.element = i32type;
        ages = m.addType(std::move(arr));
        Type usersArray;
        usersArray.kind = TypeKind::kArray;
        usersArray.element = user;
        users = m.addType(std::move(usersArray));
        Type recordType;
        recordType.kind = TypeKind::kRecord;
        recordType.fields = {{m.internString("age"), i32type}, {m.internString("name"), text}};
        rec = m.addType(std::move(recordType));

        DatabaseDef db;
        db.id = database;
        db.name = m.internString("Main");
        db.directTables = {table};
        m.databases.push_back(std::move(db));
        TableDef tab;
        tab.id = table;
        tab.database = database;
        tab.name = m.internString("User");
        tab.entityType = user;
        tab.fields = {id, name, age};
        tab.primaryKey = KeyDef{{id}};
        m.tables.push_back(std::move(tab));
        FieldDef f;
        f.id = id;
        f.table = table;
        f.name = m.internString("id");
        f.type = i64type;
        f.primary = true;
        f.autoIncrement = true;
        m.fields.push_back(f);
        f = FieldDef{};
        f.id = name;
        f.table = table;
        f.name = m.internString("name");
        f.type = text;
        m.fields.push_back(f);
        f = FieldDef{};
        f.id = age;
        f.table = table;
        f.name = m.internString("age");
        f.type = i32type;
        m.fields.push_back(f);

        // INSERT (name, age) VALUES (?, ?)
        DbPlan insert;
        insert.kind = DbPlanKind::kInsert;
        insert.resultMode = DbResultMode::kAffectedRows;
        insert.resultType = unit;
        insert.targetTable = table;
        insert.parameterTypes = {text, i32type};
        insert.expressions = {parameter(0, text, 0), parameter(1, i32type, 1)};
        insert.assignments = {{name, DbExprId{0}}, {age, DbExprId{1}}};
        insertPlan = m.addDbPlan(std::move(insert));

        // INSERT FROM TABLE ENTITY: ensures SqlBind.field extraction is exercised.
        DbPlan entityInsert;
        entityInsert.kind = DbPlanKind::kInsert;
        entityInsert.resultMode = DbResultMode::kAffectedRows;
        entityInsert.resultType = unit;
        entityInsert.targetTable = table;
        entityInsert.parameterTypes = {user};
        auto p = parameter(0, user, 0);
        entityInsert.expressions.push_back(p);
        for (auto field : {name, age}) {
            DbExpression ref;
            ref.id = DbExprId{static_cast<u32>(entityInsert.expressions.size())};
            ref.kind = DbExprKind::kParameterField;
            ref.type = m.fields[field.value].type;
            ref.reference = field.value;
            ref.operands = {DbExprId{0}};
            entityInsert.assignments.push_back({field, ref.id});
            entityInsert.expressions.push_back(ref);
        }
        entityInsertPlan = m.addDbPlan(std::move(entityInsert));

        DbPlan select = selectBase();
        select.resultMode = DbResultMode::kMany;
        select.resultType = users;
        select.parameterTypes = {i32type};
        select.expressions = {column(0, age, i32type), parameter(1, i32type, 0)};
        DbExpression pred;
        pred.kind = DbExprKind::kBinary;
        pred.id = DbExprId{2};
        pred.type = boolean;
        pred.binary = DbBinaryOp::kGe;
        pred.operands = {DbExprId{0}, DbExprId{1}};
        select.expressions.push_back(pred);
        select.where = DbExprId{2};
        select.orderBy.push_back({DbExprId{0}, DbOrderDirection::kDesc});
        adultsPlan = m.addDbPlan(std::move(select));

        select = selectBase();
        select.resultMode = DbResultMode::kFirst;
        select.resultType = userNullable;
        firstPlan = m.addDbPlan(std::move(select));
        select = selectBase();
        select.resultMode = DbResultMode::kSingle;
        select.resultType = user;
        singlePlan = m.addDbPlan(std::move(select));
        select = selectBase();
        select.resultMode = DbResultMode::kCount;
        select.resultType = i32type;
        countPlan = m.addDbPlan(std::move(select));
        select = selectBase();
        select.resultMode = DbResultMode::kExists;
        select.resultType = boolean;
        existsPlan = m.addDbPlan(std::move(select));

        select = selectBase();
        select.resultMode = DbResultMode::kMany;
        select.resultType = ages;
        select.projection.kind = DbProjectionKind::kScalar;
        select.expressions = {column(0, age, i32type)};
        select.projection.scalar = DbExprId{0};
        select.orderBy = {{DbExprId{0}, DbOrderDirection::kDesc}};
        scalarPlan = m.addDbPlan(std::move(select));

        select = selectBase();
        select.resultMode = DbResultMode::kFirst;
        select.resultType = rec;
        select.projection.kind = DbProjectionKind::kRecord;
        select.expressions = {column(0, name, text), column(1, age, i32type)};
        select.projection.fields = {{m.internString("age"), DbExprId{1}},
                                    {m.internString("name"), DbExprId{0}}};
        recordPlan = m.addDbPlan(std::move(select));

        DbPlan update;
        update.kind = DbPlanKind::kUpdate;
        update.resultMode = DbResultMode::kAffectedRows;
        update.resultType = unit;
        update.targetTable = table;
        update.sources = {{DbSourceId{0}, table, DbJoinKind::kBase, std::nullopt}};
        update.parameterTypes = {i32type, text};
        update.expressions = {parameter(0, i32type, 0), column(1, name, text),
                              parameter(2, text, 1)};
        DbExpression equals;
        equals.id = DbExprId{3};
        equals.type = boolean;
        equals.kind = DbExprKind::kBinary;
        equals.binary = DbBinaryOp::kEq;
        equals.operands = {DbExprId{1}, DbExprId{2}};
        update.expressions.push_back(equals);
        update.assignments.push_back({age, DbExprId{0}});
        update.where = DbExprId{3};
        updatePlan = m.addDbPlan(std::move(update));

        DbPlan del;
        del.kind = DbPlanKind::kDelete;
        del.resultMode = DbResultMode::kAffectedRows;
        del.resultType = unit;
        del.targetTable = table;
        del.sources = {{DbSourceId{0}, table, DbJoinKind::kBase, std::nullopt}};
        del.parameterTypes = {text};
        del.expressions = {column(0, name, text), parameter(1, text, 0)};
        equals.id = DbExprId{2};
        equals.operands = {DbExprId{0}, DbExprId{1}};
        del.expressions.push_back(equals);
        del.where = DbExprId{2};
        deletePlan = m.addDbPlan(std::move(del));
        functions();
    }

    DbExpression parameter(u32 idValue, TypeId typeId, u32 paramId)
    {
        DbExpression e;
        e.id = DbExprId{idValue};
        e.kind = DbExprKind::kParameter;
        e.type = typeId;
        e.reference = paramId;
        return e;
    }
    DbExpression column(u32 idValue, FieldId field, TypeId typeId)
    {
        DbExpression e;
        e.id = DbExprId{idValue};
        e.kind = DbExprKind::kColumn;
        e.type = typeId;
        e.reference = field.value;
        e.source = DbSourceId{0};
        return e;
    }
    DbPlan selectBase()
    {
        DbPlan plan;
        plan.kind = DbPlanKind::kSelect;
        plan.targetTable = table;
        plan.sources = {{DbSourceId{0}, table, DbJoinKind::kBase, std::nullopt}};
        plan.projection.kind = DbProjectionKind::kEntity;
        plan.projection.source = DbSourceId{0};
        return plan;
    }
    ConstantId c(TypeId type, ConstantPayload payload)
    {
        return m.addConstant({type, std::move(payload)});
    }
    RegisterId lit(FunctionBuilder &fb, BlockId block, TypeId type, ConstantPayload payload)
    {
        return fb.emit(block, Opcode::kConst, type, {}, c(type, std::move(payload)).value);
    }
    FunctionBuilder function(std::string_view name, TypeId result)
    {
        return FunctionBuilder(m, createFunction(m, name, result));
    }
    void functions()
    {
        // func Insert(name: string, age: int): unit = transaction { insert... }
        {
            auto fb = function("Insert", unit);
            const auto block = fb.function().entry;
            const auto n = fb.addParameter("name", text), a = fb.addParameter("age", i32type);
            fb.emitVoid(block, Opcode::kTxBegin, {}, database.value);
            const RegisterId args[]{n, a};
            fb.emitVoid(block, Opcode::kDbExec, args, insertPlan.value);
            fb.emitVoid(block, Opcode::kTxCommit);
            fb.setReturn(block);
        }
        // func InsertEntity(name:string,age:int) { var obj = new User{...}; insert obj }
        {
            auto fb = function("InsertEntity", unit);
            const auto block = fb.function().entry;
            const auto n = fb.addParameter("name", text), a = fb.addParameter("age", i32type);
            const auto obj = fb.emit(block, Opcode::kNewObject, user, {}, table.value);
            const RegisterId sn[]{obj, n}, sa[]{obj, a};
            fb.emitVoid(block, Opcode::kSetField, sn, name.value);
            fb.emitVoid(block, Opcode::kSetField, sa, age.value);
            fb.emitVoid(block, Opcode::kTxBegin, {}, database.value);
            const RegisterId v[]{obj};
            fb.emitVoid(block, Opcode::kDbExec, v, entityInsertPlan.value);
            fb.emitVoid(block, Opcode::kTxCommit);
            fb.setReturn(block);
        }
        {
            auto fb = function("Adults", users);
            const auto b = fb.function().entry;
            const auto a = fb.addParameter("minimum", i32type);
            const RegisterId p[]{a};
            const auto result = fb.emit(b, Opcode::kDbQuery, users, p, adultsPlan.value);
            fb.setReturn(b, result);
        }
        for (const auto &[funcName, resultType, plan] :
             std::vector<std::tuple<std::string, TypeId, DbPlanId>>{
                 {"First", userNullable, firstPlan},
                 {"Single", user, singlePlan},
                 {"Count", i32type, countPlan},
                 {"Exists", boolean, existsPlan}}) {
            auto fb = function(funcName, resultType);
            const auto b = fb.function().entry;
            auto v = fb.emit(b, Opcode::kDbQuery, resultType, {}, plan.value);
            fb.setReturn(b, v);
        }
        for (const auto &[name, resultType, plan] :
             std::vector<std::tuple<std::string, TypeId, DbPlanId>>{{"Ages", ages, scalarPlan},
                                                                    {"Record", rec, recordPlan}}) {
            auto fb = function(name, resultType);
            const auto b = fb.function().entry;
            auto v = fb.emit(b, Opcode::kDbQuery, resultType, {}, plan.value);
            fb.setReturn(b, v);
        }
        {
            Global global;
            global.id = GlobalId{0};
            global.type = i32type;
            global.name = m.internString("MutableGlobal");
            global.initializer = c(i32type, i64{7});
            m.globals.push_back(global);
            auto fb = function("Global", i32type);
            const auto b = fb.function().entry;
            const auto v = fb.emit(b, Opcode::kGlobalGet, i32type, {}, 0);
            fb.setReturn(b, v);
        }
        {
            auto fb = function("SetGlobal", unit);
            const auto b = fb.function().entry;
            const auto v = fb.addParameter("v", i32type);
            const RegisterId args[]{v};
            fb.emitVoid(b, Opcode::kGlobalSet, args, 0);
            fb.setReturn(b);
        }
        {
            auto fb = function("Update", unit);
            const auto b = fb.function().entry;
            const auto a = fb.addParameter("age", i32type), n = fb.addParameter("name", text);
            const RegisterId args[]{a, n};
            fb.emitVoid(b, Opcode::kDbExec, args, updatePlan.value);
            fb.setReturn(b);
        }
        {
            auto fb = function("Delete", unit);
            const auto b = fb.function().entry;
            const auto n = fb.addParameter("name", text);
            const RegisterId args[]{n};
            fb.emitVoid(b, Opcode::kDbExec, args, deletePlan.value);
            fb.setReturn(b);
        }
        {
            auto fb = function("Rollback", unit);
            const auto b = fb.function().entry;
            const auto n = fb.addParameter("name", text), a = fb.addParameter("age", i32type);
            fb.emitVoid(b, Opcode::kTxBegin, {}, database.value);
            const RegisterId args[]{n, a};
            fb.emitVoid(b, Opcode::kDbExec, args, insertPlan.value);
            fb.emitVoid(b, Opcode::kTxRollback);
            fb.setReturn(b);
        }
        {
            auto fb = function("ThrowRollback", unit);
            const auto b = fb.function().entry;
            const auto n = fb.addParameter("name", text), a = fb.addParameter("age", i32type);
            fb.emitVoid(b, Opcode::kTxBegin, {}, database.value);
            const RegisterId args[]{n, a};
            fb.emitVoid(b, Opcode::kDbExec, args, insertPlan.value);
            auto err = lit(fb, b, text, std::string("deliberate failure"));
            fb.setThrow(b, err);
        }
        {
            auto fb = function("Nested", unit);
            const auto b = fb.function().entry;
            const auto n = fb.addParameter("name", text), a = fb.addParameter("age", i32type);
            const RegisterId args[]{n, a};
            fb.emitVoid(b, Opcode::kTxBegin, {}, database.value);
            fb.emitVoid(b, Opcode::kDbExec, args, insertPlan.value);
            fb.emitVoid(b, Opcode::kTxBegin, {}, database.value);
            fb.emitVoid(b, Opcode::kDbExec, args, insertPlan.value);
            fb.emitVoid(b, Opcode::kTxRollback);
            fb.emitVoid(b, Opcode::kTxCommit);
            fb.setReturn(b);
        }
        // Register SSA, block argument transfer, arithmetic and loop branch.
        {
            auto fb = function("Sum", i32type);
            const auto entry = fb.function().entry;
            const auto x = fb.addParameter("x", i32type), y = fb.addParameter("y", i32type);
            const auto positive = fb.makeBlock(), negative = fb.makeBlock(), merge = fb.makeBlock();
            const auto zero = lit(fb, entry, i32type, i64{0});
            const RegisterId cmpArgs[]{x, zero};
            const auto cmp = fb.emit(entry, Opcode::kCmpGe, boolean, cmpArgs);
            fb.setCondBranch(entry, cmp, positive, {}, negative, {});
            const RegisterId operands[]{x, y};
            const auto sum = fb.emit(positive, Opcode::kAdd, i32type, operands);
            const auto diff = fb.emit(negative, Opcode::kSub, i32type, operands);
            const auto merged = fb.addBlockParameter(merge, i32type);
            const RegisterId a[]{sum}, b[]{diff};
            fb.setBranch(positive, merge, a);
            fb.setBranch(negative, merge, b);
            fb.setReturn(merge, merged);
        }
        {
            auto fb = function("ArrayOps", i32type);
            const auto b = fb.function().entry;
            const auto len = lit(fb, b, i32type, i64{2});
            const RegisterId sz[]{len};
            const auto array = fb.emit(b, Opcode::kNewArray, ages, sz);
            const auto index = lit(fb, b, i32type, i64{1});
            const auto eleven = lit(fb, b, i32type, i64{11});
            const RegisterId assign[]{array, index, eleven};
            fb.emitVoid(b, Opcode::kArraySet, assign);
            const RegisterId idx[]{array, index};
            const auto v = fb.emit(b, Opcode::kArrayGet, i32type, idx);
            const RegisterId add[]{array, v};
            fb.emitVoid(b, Opcode::kArrayAppend, add);
            const auto count =
                fb.emit(b, Opcode::kArrayLength, i32type, std::span<const RegisterId>(&array, 1));
            fb.setReturn(b, count);
        }
        {
            ExternFunction ext;
            ext.id = ExternId{0};
            ext.qualifiedName = m.internString("Host.Double");
            ext.returnType = i32type;
            ext.parameterTypes = {i32type};
            m.externs.push_back(ext);
            auto fb = function("External", i32type);
            const auto b = fb.function().entry;
            const auto n = fb.addParameter("value", i32type);
            const RegisterId args[]{n};
            const auto out = fb.emit(b, Opcode::kCallExtern, i32type, args, 0);
            fb.setReturn(b, out);
        }
        {
            auto fb = function("RecursiveCaller", i32type);
            const auto b = fb.function().entry;
            const auto a = fb.addParameter("value", i32type);
            const auto another = lit(fb, b, i32type, i64{1});
            const RegisterId add[]{a, another};
            // Sum is the ninth function, but fetch by string below to avoid relying on order.
            u32 target = 0;
            for (const auto &f : m.functions)
                if (m.string(f.name) == "Sum")
                    target = f.id.value;
            const auto call = fb.emit(b, Opcode::kCall, i32type, add, target);
            fb.setReturn(b, call);
        }
        {
            Type outer;
            outer.kind = TypeKind::kArray;
            outer.element = ages;
            const auto nested = m.addType(std::move(outer));
            auto fb = function("IndependentArrayDefaults", i32type);
            const auto block = fb.function().entry;
            const auto zero = lit(fb, block, i32type, i64{0});
            const auto one = lit(fb, block, i32type, i64{1});
            const auto two = lit(fb, block, i32type, i64{2});
            const RegisterId length[]{two};
            const auto array = fb.emit(block, Opcode::kNewArray, nested, length);
            const RegisterId firstArgs[]{array, zero}, secondArgs[]{array, one};
            const auto first = fb.emit(block, Opcode::kArrayGet, ages, firstArgs);
            const auto second = fb.emit(block, Opcode::kArrayGet, ages, secondArgs);
            const RegisterId append[]{first, one};
            fb.emitVoid(block, Opcode::kArrayAppend, append);
            const RegisterId other[]{second};
            fb.setReturn(block, fb.emit(block, Opcode::kArrayLength, i32type, other));
        }
    }
};


TEST(VM, SQLiteSmoke)
{
    RuntimeSmokeFixture f;
    const auto bytes = serialize(f.m);
    auto vm = Runtime::load(bytes);
    auto sqlite = std::make_shared<SQLiteConnection>(":memory:");
    vm.bindDatabase("Main", sqlite);
    vm.applySchema("Main");
    auto invoke = [&](std::string_view function, std::vector<Value> args = {}) {
        return vm.call(function, args);
    };
    check(std::get<i64>(invoke("Count").data) == 0, "initial count");
    check(!std::get<bool>(invoke("Exists").data), "empty exists");
    check(invoke("First").isNull(), "empty first must yield null");
    shouldFail([&] { (void)invoke("Single"); }, "single: zero rows");
    invoke("Insert", {Value::string("Alice"), Value::integer(22)});
    invoke("InsertEntity", {Value::string("Bob"), Value::integer(40)});
    const std::string injection = "O'Reilly'); DROP TABLE User; --";
    invoke("Insert", {Value::string(injection), Value::integer(50)});
    check(std::get<i64>(invoke("Count").data) == 3, "three rows");
    check(std::get<std::shared_ptr<ArrayData>>(invoke("Ages").data)->elements.size() == 3,
          "scalar many decoding");
    check(
        std::get<i64>(
            std::get<std::shared_ptr<ArrayData>>(invoke("Ages").data)->elements.front().data) ==
            50,
        "scalar ordering");
    auto projection = std::get<std::shared_ptr<RecordData>>(invoke("Record").data);
    check(projection->fields.size() == 2 &&
              std::holds_alternative<std::string>(projection->fields.at("name").data),
          "record projection mapping");
    check(std::get<std::shared_ptr<ObjectData>>(invoke("First").data)->fields.size() == 3,
          "nonempty first entity");
    check(std::get<bool>(invoke("Exists").data), "exists rows");
    shouldFail([&] { (void)invoke("Single"); }, "single: >1 rows");
    const auto adults = invoke("Adults", {Value::integer(30)});
    auto arr = std::get<std::shared_ptr<ArrayData>>(adults.data);
    check(arr->elements.size() == 2, "parameter filtering / Many");
    const auto &row = std::get<std::shared_ptr<ObjectData>>(arr->elements[0].data);
    check(row->table == f.table && std::get<i64>(row->fields.at(f.age.value).data) == 50,
          "entity decoding / ordering");
    check(std::get<std::string>(row->fields.at(f.name.value).data) == injection,
          "SQL binding prevents injection");
    invoke("Update", {Value::integer(32), Value::string("Alice")});
    check(std::get<std::shared_ptr<ArrayData>>(invoke("Adults", {Value::integer(30)}).data)
                  ->elements.size() == 3,
          "update where / bind ordering");
    invoke("Delete", {Value::string("Bob")});
    check(std::get<i64>(invoke("Count").data) == 2, "delete row");
    invoke("Rollback", {Value::string("discarded"), Value::integer(5)});
    check(std::get<i64>(invoke("Count").data) == 2, "explicit rollback");
    shouldFail(
        [&] { invoke("ThrowRollback", {Value::string("discarded"), Value::integer(5)}); },
        "exception rollback");
    check(std::get<i64>(invoke("Count").data) == 2,
          "exception rollback left database unchanged");
    invoke("Nested", {Value::string("nested"), Value::integer(9)});
    check(std::get<i64>(invoke("Count").data) == 3,
          "nested SAVEPOINT rollback preserves outer insert");
    {
        // Each connection opens its own private in-memory SQLite database.
        auto isolated = Runtime::load(bytes);
        isolated.bindDatabase("Main", std::make_shared<SQLiteConnection>(":memory:"));
        isolated.applySchema("Main");
        check(std::get<i64>(isolated.call("Count").data) == 0,
              "second runtime observed writes to the first database");
        const Value args[]{Value::string("isolated"), Value::integer(31)};
        (void)isolated.call("Insert", args);
        const auto row = std::get<std::shared_ptr<ObjectData>>(isolated.call("Single").data);
        check(std::get<std::string>(row->fields.at(f.name.value).data) == "isolated",
              "second runtime did not read its own write");
        check(std::get<i64>(invoke("Count").data) == 3,
              "first runtime observed writes to the second database");
    }
    for (const bool failRollback : {false, true}) {
        auto controlledVm = Runtime::load(bytes);
        auto driver = std::make_shared<CancelAfterWrite>();
        controlledVm.bindDatabase("Main", driver);
        controlledVm.applySchema("Main");
        driver->failRollback = failRollback;
        const ExecutionControl control{driver->stop.get_token(), {}};
        const Value args[]{Value::string("pending"), Value::integer(31)};
        const auto insert = f.m.functions.front().id;
        auto expectCancelled = [&] {
            try {
                (void)controlledVm.call(insert, args, &control);
                check(false, "expected cancelled transaction");
            } catch (const ExecutionStopped &e) {
                check(!failRollback && e.reason == StopReason::kCancelled,
                      "cancellation was reported despite a failed rollback");
            } catch (const RuntimeError &e) {
                check(failRollback && std::string_view(e.what()).find("cleanup failed") != std::string_view::npos,
                      "unexpected controlled execution failure");
            }
        };
        expectCancelled();
        driver->cancel = false;
        if (failRollback) {
            shouldFail([&] { (void)controlledVm.call("Count"); }, "quarantined runtime");
        } else {
            check(std::get<i64>(controlledVm.call("Count").data) == 0,
                  "cancelled write leaked an uncommitted row");
            driver->stop = std::stop_source{};
            driver->cancelAfterCommit = true;
            const ExecutionControl afterCommit{driver->stop.get_token(), {}};
            try {
                (void)controlledVm.call(insert, args, &afterCommit);
                check(false, "expected cancellation observed after commit");
            } catch (const ExecutionStopped &e) {
                check(e.reason == StopReason::kCancelled, "unexpected stop reason");
            }
            check(std::get<i64>(controlledVm.call("Count").data) == 1,
                  "cancellation wrongly reverted committed work");
        }
    }
    {
        SqlCommand query;
        query.dialect = SqlDialect::kSQLite;
        query.sql = "WITH RECURSIVE seq(n) AS (VALUES(1) UNION ALL "
                    "SELECT n+1 FROM seq WHERE n < 10000) SELECT sum(n) FROM seq";
        unsigned checks = 0;
        const std::function<bool()> stopInSql = [&] { return ++checks > 1; };
        const ExecutionControl control{{}, {}, &stopInSql};
        try {
            (void)sqlite->executeControlled(query, {}, control);
            check(false, "SQLite read did not observe cancellation");
        } catch (const ExecutionStopped &e) {
            check(e.reason == StopReason::kCancelled && checks == 2, "unexpected SQLite stop");
        }
        check(std::get<i64>(sqlite->execute(query, {}).rows.at(0).at(0).data) == 50'005'000,
              "SQLite progress handler leaked into the next statement");
    }
    check(std::get<i64>(invoke("Sum", {Value::integer(2), Value::integer(3)}).data) == 5,
          "SSA true branch");
    check(std::get<i64>(invoke("Sum", {Value::integer(-2), Value::integer(3)}).data) == -5,
          "SSA false branch");
    check(std::get<i64>(invoke("ArrayOps").data) == 3, "array get/set/append/length");
    check(std::get<i64>(invoke("IndependentArrayDefaults").data) == 0,
          "default nested arrays must not alias");
    check(formatValue(Value::string(std::string("A\0B", 3))) == "\"A\\0B\"",
          "formatted strings escape embedded NUL");
    check(std::get<i64>(invoke("Global").data) == 7, "global initializer");
    invoke("SetGlobal", {Value::integer(9)});
    check(std::get<i64>(invoke("Global").data) == 9, "mutable global");
    shouldFail([&] { (void)invoke("External", {Value::integer(2)}); }, "unbound extern");
    vm.bindExtern("Host.Double", [](std::span<const Value> args) {
        return Value::integer(std::get<i64>(args[0].data) * 2);
    });
    check(std::get<i64>(invoke("External", {Value::integer(21)}).data) == 42, "extern invoke");
    check(std::get<i64>(invoke("RecursiveCaller", {Value::integer(2)}).data) == 3,
          "function to function call");
    shouldFail([&] { (void)invoke("Sum", {Value::integer(2147483647), Value::integer(1)}); },
               "signed overflow");
    shouldFail([&] { (void)invoke("Sum", {Value::string("bad"), Value::integer(1)}); },
               "host argument type validation");
    shouldFail([&] { (void)invoke("Missing"); }, "missing function");
    vm.setInstructionBudget(1);
    shouldFail([&] { (void)invoke("Count"); }, "instruction budget");
    vm.setInstructionBudget(2'000'000);
    invoke("Delete", {Value::string("Alice")});
    invoke("Delete", {Value::string(injection)});
    check(std::get<i64>(invoke("Count").data) == 1, "reduce to one row");
    check(std::get<std::string>(std::get<std::shared_ptr<ObjectData>>(invoke("Single").data)
                                    ->fields.at(f.name.value)
                                    .data) == "nested",
          "single: exactly one row");
    shouldFail([&] { vm.applySchema("Unknown"); }, "unknown database");
    auto broken = bytes;
    broken.at(broken.size() / 2) ^= 0x7f;
    shouldFail(
        [&] {
            auto corrupt = Runtime::load(broken);
            (void)corrupt;
        },
        "binary checksum");
    std::cout << "Indigo Runtime .indi + SQLite: all smoke checks passed\n";
}
