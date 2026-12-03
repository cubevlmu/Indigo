# Indigo DbIR Lowering v0.3

## Scope

This stage lowers database-aware Syntax AST into backend-independent DbIR and
emits Function IR instructions that execute the resulting plans.

```text
Typed AST
  ├─ QueryExpr
  ├─ InsertStmt
  ├─ UpdateStmt
  ├─ DeleteStmt
  └─ TransactionStmt
       ↓
DbAstLowerer
       ↓
DbPlan[] + Function IR db.query/db.exec/tx.*
```

## Host value capture

Values originating outside a query are explicit plan parameters.

```indigo
where u.age >= minAge
```

becomes conceptually:

```text
DbPlan parameter 0 : i32
column(u.age : i64)
convert.sign_extend(param(0)) : i64
cmp.ge(...)
```

The corresponding `DbQuery` Function IR instruction carries the actual SSA
registers in exactly the same order as `DbPlan::parameterTypes`.

Repeated references to the same local/parameter symbol are deduplicated.

## Select plans

Implemented clauses:

- FROM
- INNER JOIN
- LEFT JOIN
- ON
- WHERE
- GROUP BY
- HAVING
- ORDER BY ASC/DESC
- SKIP
- TAKE
- DISTINCT
- entity projection
- scalar projection
- anonymous/named record projection
- aggregates: count/sum/avg/min/max
- result modes: Many/First/Single/Count/Exists

Null equality is normalized to DbIR `IsNull` / `IsNotNull` rather than SQL
`= NULL` / `!= NULL`.

## Mutation plans

### INSERT

Inline table construction:

```indigo
insert new User {
    name: name
    age: 18
}
```

lowers directly to field assignments.

Entity insertion:

```indigo
insert user
```

captures the entity once and uses `ParameterField` expressions to bind its
non-auto fields. Auto-increment fields are omitted.

### UPDATE

The update alias is represented as a Base DbSource. Compound update assignments
are expanded into column arithmetic:

```indigo
u.age += 1
```

becomes:

```text
set age = add(column(u.age), const(1))
```

### DELETE

DELETE uses the target table plus optional WHERE expression.

## Table entity Function IR

Table entities now have enough stable SchemaIR identity for the Function IR to
support:

- `NewObject` with `TableId`
- `GetField` with `FieldId`
- `SetField` with `FieldId`

Struct runtime fields remain deferred until StructIR receives stable member IDs.

## Transactions

Source syntax intentionally does not specify a database:

```indigo
transaction {
    ...
}
```

v0.1 infers the logical database from enclosed database operations.

Rules:

1. At least one database operation must appear in the transaction.
2. Every operation must target the same logical `database`.
3. Cross-logical-database transactions are rejected.
4. Normal block completion emits `TxCommit`.
5. Explicit `rollback` emits `TxRollback` and branches to the continuation after
   the transaction.
6. `return`, or a loop `break/continue` that escapes the transaction, commits
   before transferring control.
7. `throw` emits rollback before throwing; runtime errors must also rollback an
   active transaction frame.
8. Nested transactions remain forbidden by semantic analysis in v0.1.

Local script variables are not transactional: values assigned before an
explicit rollback keep their script-level values after the transaction block;
only database state rolls back.

## Current deliberate gap

Nested and correlated query expressions are still rejected by DbIR lowering.
The language specification keeps subqueries as a v0.1 feature; the next DbIR
revision must represent correlated child plans explicitly before SQL backend
work is considered complete.
