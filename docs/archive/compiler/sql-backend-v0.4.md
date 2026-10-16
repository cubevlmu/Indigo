# Indigo DbIR / SQL Backend v0.4

## Scope

This revision completes the first SQL backend boundary for Indigo IR.

```text
Typed AST
  -> Function SSA IR
  -> DbIR
       -> SQLite SQL
       -> MySQL SQL
```

The SQL generator consumes only `ir::Module`. It does not depend on AST or
semantic-analysis objects. This is intentional: after `.indi` module loading,
the runtime can select a database connector/backend without reconstructing the
compiler frontend.

## Correlated subqueries

DbIR adds two expression forms:

```text
OuterColumn(depth, source, field)
Subquery(DbPlanId)
```

`depth == 1` refers to the immediate parent query. Greater depths allow nested
correlations without embedding AST pointers in IR.

All plans inside one SQL statement share the root plan's host-parameter
signature. Function IR therefore still has one flat operand list for `DbQuery`.
A child plan may reference the same root parameter index.

Example Indigo:

```indigo
from User u
where exists (
    from Post p
    where p.userId == u.id
    select p
)
select u
```

Conceptual SQL:

```sql
SELECT q0_t0.*
FROM "User" AS q0_t0
WHERE EXISTS(
    SELECT q1_t0.*
    FROM "Post" AS q1_t0
    WHERE q1_t0."userId" = q0_t0."id"
)
```

Aliases encode query depth (`q0_`, `q1_`, ...) so a nested source cannot shadow
an outer source name required by correlation.

### Nested-result restrictions

Portable v0.4 supports:

- `exists (subquery)`
- `count (subquery)` through DbIR query-result mode
- scalar `first` subquery

Nested `single` is intentionally rejected by the SQL backend because a scalar
SQL subquery cannot portably preserve Indigo's required `zero or >1 => runtime
error` cardinality semantics. Top-level `single` is supported by fetching at
most two rows.

Row-collection (`Many`) queries cannot appear as scalar expressions.

## SQL parameters

Runtime values are never interpolated into SQL text.

`SqlCommand` contains:

```cpp
std::string sql;
std::vector<SqlBind> bindings;
```

Each `?` in SQL corresponds to one `SqlBind` in order.

A binding contains:

- root DbIR parameter index
- optional `FieldId` for `insert entity` field extraction
- expected `TypeId`

This supports:

```indigo
insert user
```

without serializing or interpolating `user` into SQL. The runtime/connector
extracts the requested entity field and binds it as a prepared-statement value.

Compile-time constants are emitted as SQL literals with escaping. Host values
always use placeholders.

## Result modes

Top-level query modes are compiled as follows:

- `Many`: ordinary SELECT
- `First`: outer wrapper with `LIMIT 1`
- `Single`: outer wrapper with `LIMIT 2`; runtime validates cardinality
- `Count`: count rows of the completed inner query
- `Exists`: `SELECT EXISTS(...)`

The wrapper approach preserves explicit `skip/take/distinct/group` semantics of
the inner query.

## Dialects

### SQLite

- identifier quoting: `"name"`
- logical Indigo `schema` is organizational; physical SQL table name is the
  table name only
- schema generation rejects physical table-name collisions across Indigo
  schemas in one logical database
- `skip` without `take`: `LIMIT -1 OFFSET ...`
- auto integer primary key: `INTEGER PRIMARY KEY AUTOINCREMENT`

### MySQL

- identifier quoting: backticks
- Indigo `schema` maps to a MySQL schema/database qualifier
- schema generator emits `CREATE SCHEMA IF NOT EXISTS`
- `skip` without `take` uses MySQL's maximum LIMIT value
- integer auto primary keys use `AUTO_INCREMENT`

The outer Indigo `database` name remains a logical connector binding and is not
inserted into SQL text.

## Schema SQL

`SqlGenerator::compileSchema(DatabaseId)` emits DDL for:

- tables
- nullability
- defaults
- primary keys
- auto increment
- unique constraints
- foreign keys
- indexes

IR enum types now preserve their `int` or `string` backing type so schema
backends can map enum columns without compiler-front-end information.

## Safety / validation

The DbIR validator now understands:

- `OuterColumn`
- `Subquery`
- enum backing `TypeId`

`DbPlanBuilder` no longer stores a reference to an element of
`Module::dbPlans`. It stores `DbPlanId` and resolves it on access. This avoids a
use-after-reallocation bug when recursive subquery lowering appends another
plan to the vector.
