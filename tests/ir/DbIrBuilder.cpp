/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/ir/DbBuilder.hpp"
#include <gtest/gtest.h>

#include "indigo/Common.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Schema.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include <iostream>

using namespace indigo;

TEST(Ir, DbIrBuilder)
{
    Module m;
    Type i32;
    i32.kind = TypeKind::kInt32;
    auto i32Ty = m.addType(i32);
    Type boolean;
    boolean.kind = TypeKind::kBool;
    auto boolTy = m.addType(boolean);
    Type tableTy;
    tableTy.kind = TypeKind::kTable;
    tableTy.name = m.internString("User");
    auto userTy = m.addType(tableTy);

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

    Type arrayUser;
    arrayUser.kind = TypeKind::kArray;
    arrayUser.element = userTy;
    auto resultTy = m.addType(arrayUser);
    auto pid = createDbPlan(m, DbPlanKind::kSelect, DbResultMode::kMany, resultTy);
    DbPlanBuilder b(m, pid);
    auto p0 = b.addParameter(i32Ty);
    auto src = b.addSource(table.id);
    auto ageExpr = b.column(src, age.id, i32Ty);
    auto minExpr = b.parameter(p0, i32Ty);
    auto pred = b.binary(DbBinaryOp::kGe, ageExpr, minExpr, boolTy);
    b.plan().where = pred;
    b.plan().projection.kind = DbProjectionKind::kEntity;
    b.plan().projection.source = src;

    auto issues = Validator{}.validate(m);
    if (!issues.empty()) {
        for (const auto &i : issues)
            std::cerr << i.message << '\n';
        FAIL() << "Regression check 1 failed";
    }
}
