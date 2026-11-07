# Indigo Semantic Analysis v0.6 — Database Semantics

This document describes Pass 6 of the Indigo v0.1 frontend.

## Pipeline position

```text
Syntax AST
  ↓
DeclarationCollector
  ↓
ImportResolver
  ↓
TypeResolver
  ↓
SymbolBinder
  ↓
TypeChecker
  ↓
ControlFlowChecker
  ↓
DatabaseSemanticChecker   ← this pass
  ↓
Typed/Semantic AST annotations
  ↓
Schema IR / Query IR
```

`DatabaseSemanticChecker` deliberately validates the portable semantic subset
before SQLite/MySQL lowering. Backend-specific quoting and physical SQL type
selection remain backend responsibilities.

## Semantic database metadata

Validated schema facts are retained in `TableDatabaseInfo`:

- primary key
- unique keys
- foreign keys
- indexes
- auto-increment field

`SemanticContext::tableDatabaseInfo(TableSymbol*)` exposes this data to the next
lowering stage. Lowering therefore does not need to rediscover constraints from
syntax nodes.

## Field storage rules

Table fields may use these storage types:

```text
bool char
int32 int64 uint32 uint64
float32 float64 decimal
string bytes
date time datetime
enum
T? where T is one of the above
```

The following are not directly database-storable in v0.1:

```text
T[]
struct
other table entities
anonymous record types
NoValue / Null / Error internal types
```

A nullable type (`T?`) is the source of truth for database nullability.
`T? notnull` is therefore a compile-time conflict. `notnull` on a non-null type
is accepted as explicit schema documentation.

## Primary keys

A table has at most one primary-key declaration.

Single-column form:

```indigo
id : int64 primary
```

Composite form:

```indigo
constraints {
    primary(userId, roleId)
}
```

Multiple inline `primary` fields are rejected; composite keys must use the
constraint form. Primary-key fields cannot be nullable.

## Auto fields

For the SQLite/MySQL common portable subset, `auto` requires:

- exactly one `auto` field per table
- non-null `int32`/`int64`
- the field is the table's single-column primary key
- no explicit field default

This intentionally avoids relying on backend-specific unsigned/autoincrement
behavior.

## Unique keys and indexes

Inline unique constraint:

```indigo
email : string unique
```

Index block:

```indigo
indexes {
    index(userId)
    unique(email)
}
```

Every named field must exist. Duplicate fields inside one key/index are rejected.
Exact duplicate indexes and duplicate unique constraints are rejected.

## Foreign keys

v0.1 currently names one referenced field:

```indigo
foreign(userId) references User.id
```

Therefore Pass 6 currently requires one local field as well. Composite foreign
key syntax is deferred until the grammar can name multiple referenced fields.

Foreign-key validation requires:

- local field exists
- referenced table exists
- referenced field exists
- local/referenced storage types match after nullable unwrapping
- referenced field is a single-column primary or unique key
- source and target are inside the same Indigo logical `database`

Nullable local foreign keys are allowed when their non-null storage type matches
the referenced field.

## Database defaults

v0.1 database defaults must be portable compile-time scalar constants:

- scalar/string/null literals
- unary `+`/`-` over a constant
- enum members

Runtime/extern calls are not accepted as DDL defaults. Backend-specific default
functions can be introduced later through an explicit database intrinsic model.

## Check constraints

Check expressions must be SQL-lowerable and schema-local. They may use:

- fields of the current table
- literals
- enum constants
- arithmetic/comparison/logical unary and binary expressions
- supported non-aggregate builtin casts

Runtime globals, locals, extern calls, queries, arrays, mutations and aggregate
functions are rejected inside `check(...)`.

## Query SQL-lowerability

Expressions in these query positions must be translatable to SQL:

- join condition
- where
- group by
- having
- order by
- skip/take
- select projection

Captured local/global/parameter scalar values are accepted as SQL bind
parameters. Runtime/extern function calls are rejected. Builtin scalar casts and
query aggregates remain lowerable.

Aggregate calls are specifically rejected in:

- JOIN `on`
- `where`
- `group by`

They remain valid in projection, `having`, and ordering where the eventual Query
IR/backend supports them.

Full GROUP BY functional-dependency validation is intentionally deferred to the
Query IR semantic stage.

## CRUD validation

### Insert

`insert` requires a non-null table entity. `Table?` is rejected even though the
underlying entity type is a table.

### Update

Every assignment target must be a field reached through the update alias:

```indigo
update User u
set {
    u.name = name
}
```

Assigning a local/global variable inside an update block is rejected, and one
field cannot be assigned twice in the same update statement.

Update value and WHERE expressions must be SQL-lowerable.

### Delete

The WHERE expression, when present, must be SQL-lowerable.

## Deferred database work

The next lowering stage still owns:

- Schema IR
- Query IR
- SQL identifier/keyword quoting
- physical SQLite/MySQL type mapping
- SQL parameter numbering/binding layout
- DDL/DML emission
- backend-specific capabilities
- complete GROUP BY expression equivalence/function-dependency analysis
- composite foreign-key syntax with multiple referenced fields
