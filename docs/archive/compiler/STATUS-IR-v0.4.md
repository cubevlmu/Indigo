# Indigo IR v0.4 Status

Implemented in this revision:

- correlated/nested DbIR subqueries
- arbitrary correlation depth representation
- shared host-parameter signature across a query-plan tree
- correlated subquery host captures
- stable `DbPlanBuilder` by ID (no vector-element reference invalidation)
- SQLite SELECT / JOIN / GROUP / ORDER / paging SQL generation
- MySQL SELECT / JOIN / GROUP / ORDER / paging SQL generation
- parameter binding metadata
- entity-field binding for `insert entity`
- INSERT / UPDATE / DELETE SQL generation
- top-level First / Single / Count / Exists wrappers
- SQLite schema DDL
- MySQL schema DDL
- enum backing type preserved in IR
- updated IR validation

Verification:

```text
C++20 build: PASS
CTest: 59/59 PASS
Failures: 0
```

New tests:

- `ir_db_correlated`
- `ir_sql_select`
- `ir_sql_correlated`
- `ir_sql_correlated_capture`
- `ir_sql_insert_binding`
- `ir_sql_schema`

Known intentional limitations:

- nested `single` is rejected because portable scalar SQL cannot preserve
  Indigo's >1-row error semantics
- SQLite does not implement Indigo schemas as SQL namespaces; collisions are
  diagnosed during schema SQL generation
- SQL execution is not part of this revision; `SqlCommand` is consumed by the
  upcoming runtime/DB connector layer

Next compiler/runtime milestones:

1. `.indi` binary module serialization/deserialization
2. register interpreter + heap/GC + connector execution
3. full source->AstBuilder acceptance remains a frontend completion task
