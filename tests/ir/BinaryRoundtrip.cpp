/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ir/DbBuilder.hpp"
#include <gtest/gtest.h>

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Builder.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Schema.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include <iostream>
#include <string>

using namespace indigo;


TEST(Ir, BinaryRoundtrip)
{
    Module m;
    m.formatMajor = 0;
    m.formatMinor = 4;

    Type unit;
    unit.kind = TypeKind::kUnit;
    auto unitTy = m.addType(unit);
    Type intType;
    intType.kind = TypeKind::kInt32;
    auto i32Ty = m.addType(intType);
    Type boolean;
    boolean.kind = TypeKind::kBool;
    auto boolTy = m.addType(boolean);
    Type str;
    str.kind = TypeKind::kString;
    auto strTy = m.addType(str);

    Constant c0;
    c0.type = i32Ty;
    c0.value = indigo::i64{42};
    auto c0id = m.addConstant(c0);
    Constant c1;
    c1.type = strTy;
    c1.value = std::string{"hello binary"};
    [[maybe_unused]] auto c1id = m.addConstant(c1);

    Global g;
    g.id = GlobalId{0};
    g.name = m.internString("Counter");
    g.type = i32Ty;
    g.initializer = c0id;
    m.globals.push_back(g);

    ExternFunction ext;
    ext.id = ExternId{0};
    ext.qualifiedName = m.internString("log");
    ext.returnType = unitTy;
    ext.parameterTypes.push_back(strTy);
    m.externs.push_back(ext);

    auto fid = createFunction(m, "Add", i32Ty);
    FunctionBuilder fb(m, fid);
    auto a = fb.addParameter("a", i32Ty);
    auto b = fb.addParameter("b", i32Ty);
    RegisterId ops[] = {a, b};
    auto sum = fb.emit(fb.function().entry, Opcode::kAdd, i32Ty, ops);
    fb.setReturn(fb.function().entry, sum);
    fb.function().blocks[0].instructions[0].source.begin.offset = 10;
    fb.function().blocks[0].instructions[0].source.begin.line = 2;
    fb.function().blocks[0].instructions[0].source.begin.column = 5;
    fb.function().blocks[0].instructions[0].source.end.offset = 15;
    fb.function().blocks[0].instructions[0].source.end.line = 2;
    fb.function().blocks[0].instructions[0].source.end.column = 10;

    DatabaseDef db;
    db.id = DatabaseId{0};
    db.name = m.internString("Main");
    m.databases.push_back(db);
    SchemaDef schema;
    schema.id = SchemaId{0};
    schema.database = db.id;
    schema.name = m.internString("App");
    m.schemas.push_back(schema);
    m.databases[0].schemas.push_back(schema.id);
    Type tableTy;
    tableTy.kind = TypeKind::kTable;
    tableTy.name = m.internString("User");
    auto userTy = m.addType(tableTy);
    TableDef table;
    table.id = TableId{0};
    table.database = db.id;
    table.schema = schema.id;
    table.name = m.internString("User");
    table.entityType = userTy;
    FieldDef age;
    age.id = FieldId{0};
    age.table = table.id;
    age.name = m.internString("age");
    age.type = i32Ty;
    m.fields.push_back(age);
    table.fields.push_back(age.id);
    m.tables.push_back(table);
    m.schemas[0].tables.push_back(table.id);
    Type arr;
    arr.kind = TypeKind::kArray;
    arr.element = userTy;
    auto arrTy = m.addType(arr);
    auto pid = createDbPlan(m, DbPlanKind::kSelect, DbResultMode::kMany, arrTy);
    DbPlanBuilder pb(m, pid);
    auto p0 = pb.addParameter(i32Ty);
    auto src = pb.addSource(table.id);
    auto col = pb.column(src, age.id, i32Ty);
    auto par = pb.parameter(p0, i32Ty);
    auto pred = pb.binary(DbBinaryOp::kGe, col, par, boolTy);
    pb.plan().where = pred;
    pb.plan().projection.kind = DbProjectionKind::kEntity;
    pb.plan().projection.source = src;

    auto bytes = serialize(m, {.includeDebug = true});
    if (bytes.size() < HeaderSize ||
        std::string(reinterpret_cast<const char *>(bytes.data()), 4) != "INDI")
        FAIL() << "Regression check 1 failed";

    auto decoded = deserialize(bytes);
    if (!decoded.ok()) {
        for (const auto &e : decoded.errors)
            std::cerr << e.offset << ": " << e.message << '\n';
        FAIL() << "Regression check 2 failed";
    }
    const auto &d = decoded.module;
    if (d.formatMajor != 0 || d.formatMinor != 4)
        FAIL() << "Regression check 3 failed";
    if (d.functions.size() != 1 || d.dbPlans.size() != 1 || d.tables.size() != 1 ||
        d.fields.size() != 1)
        FAIL() << "Regression check 4 failed";
    if (d.string(d.functions[0].name) != "Add")
        FAIL() << "Regression check 5 failed";
    if (d.functions[0].blocks[0].instructions[0].opcode != Opcode::kAdd)
        FAIL() << "Regression check 6 failed";
    if (d.functions[0].blocks[0].instructions[0].source.begin.offset != 10)
        FAIL() << "Regression check 7 failed";
    if (!std::holds_alternative<std::string>(d.constants[1].value) ||
        std::get<std::string>(d.constants[1].value) != "hello binary")
        FAIL() << "Regression check 8 failed";
    if (d.dbPlans[0].where == std::nullopt || d.dbPlans[0].expressions.size() != 3)
        FAIL() << "Regression check 9 failed";
    if (!Validator{}.validate(d).empty())
        FAIL() << "Regression check 10 failed";
}
