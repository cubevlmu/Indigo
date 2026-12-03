# Indigo Semantic Analysis v0.4 — TypeChecker

This stage implements expression typing and the first typed-AST annotations.

## Pipeline position

```text
DeclarationCollector
  ↓
ImportResolver
  ↓
TypeResolver
  ↓
SymbolBinder
  ↓
TypeChecker          ← implemented in this revision
  ↓
ControlFlowChecker
  ↓
DatabaseSemanticChecker
  ↓
Lowering / IR
```

## SemanticContext annotations

The checker records:

```text
Expr* → Type*
Expr* → ImplicitConversion
```

`ImplicitConversion` currently distinguishes:

- numeric widening
- wrapping `T` as `T?`
- `null` to nullable
- nullable inner-type widening

These annotations are intended for later lowering; the Syntax AST itself stays backend-neutral.

## Primitive numeric rules

Canonical aliases remain:

```text
int  = int32
uint = uint32
```

Implicit widening:

```text
int32  → int64
int32  → float64
int32  → decimal
int64  → decimal

uint32 → uint64
uint32 → float64
uint32 → decimal
uint64 → decimal

float32 → float64
```

No implicit signed/unsigned mixing is allowed.

Examples:

```indigo
int32 + int64     // int64
int32 + float64   // float64
uint32 + uint64   // uint64
int64 + decimal   // decimal

int32 + uint32    // error
int64 + float64   // error
float64 + decimal // error
```

Integer division remains integer division:

```indigo
5 / 2 // 2
```

`%` accepts only integer operands.

## Explicit conversions

Primitive conversion calls are represented as builtin calls:

```indigo
int64(x)
uint32(x)
float64(x)
decimal(x)
```

All non-null numeric primitive types may be explicitly converted to another numeric primitive type.

Non-numeric conversion policy is intentionally conservative in v0.1. `string(x)` does not yet imply a universal formatting operation; broader formatting belongs in the standard API design.

## Operators

Boolean operators require `bool` exactly:

```indigo
!x
x && y
x || y
```

C-style integer truthiness is rejected.

Arithmetic is defined for compatible numeric operands. `string + string` is also supported; there is no automatic number-to-string conversion.

Equality supports:

- identical types
- numeric operands with a safe common widened type
- nullable values against `null`
- nullable/non-null variants of the same compatible type

Relational operators support:

- compatible numeric types
- `char`
- `date`
- `time`
- `datetime`

Strings intentionally do not use `<`, `<=`, `>` or `>=` in v0.1.

## Nullable flow narrowing

Nullable values are not automatically lifted into arithmetic or member access.

```indigo
if user != null {
    var name = user.name
}
```

Inside the true branch, `user : User?` is narrowed to `User`.

The checker also understands the inverse branch:

```indigo
if user == null {
    ...
} else {
    // user is User here
}
```

Narrowing propagates through the useful short-circuit cases:

```text
A && B  → A=true facts are visible while checking B
A || B  → A=false facts are visible while checking B
```

Assignment to a narrowed variable clears that narrowing fact.

## Variables and constants

A declaration with no explicit type is inferred from its initializer:

```indigo
var x = 1        // int32
var y = x + 1    // int32
```

A declaration with neither a type nor an initializer is rejected.

`null` alone cannot infer a variable type:

```indigo
var x = null // error
```

Global inferred types are resolved recursively and cyclic inference is diagnosed.

## Functions and calls

Function calls check:

- arity
- argument types
- implicit widening
- return type

Return statements are checked against the declared function return type.

Indigo still has no source-level `void` type. The semantic implementation uses an internal `NoValueType` only to model expressions such as calls to no-return functions and `array.append(...)`; it is never a legal source type.

## Object construction

`new Struct { ... }` and `new Table { ... }` verify:

- target is a struct/table type
- field names exist
- fields are not initialized twice
- initializer values are assignable
- required fields are present

A field may be omitted when it has a default value, is nullable, or is an auto-increment table field.

## Arrays

Array construction and indexing are typed.

Builtins currently recognized:

```indigo
arr.length
arr.append(value)
arr.removeAt(index)
arr.clear()
```

`length` has type `int32`. Mutating operations produce the internal no-value result.

## Anonymous records

Anonymous projections synthesize a semantic `RecordType`:

```indigo
select {
    id: u.id
    name: u.name
}
```

This is a static compiler type, not a runtime dictionary.

## Query result typing

For projection type `P`:

```text
from ... select ...         → P[]
first from ... select ...   → P?
single from ... select ...  → P
count from ...              → int32
exists from ...             → bool
```

Query `where`, `join ... on`, and `having` expressions must be `bool`; `skip` and `take` must be non-null integers.

A LEFT JOIN alias is nullable. Direct field projection from that alias is lifted to a nullable field type in query context.

Aggregates:

```text
count(x) → int32
sum(x)   → type(x)
avg(integer/decimal) → decimal
avg(float)           → float64
min/max(x)           → type(x)
```

Aggregates are restricted to query context.

## Deferred to later passes

The TypeChecker does not own these responsibilities:

- all-path return / unreachable-code analysis
- break/continue placement
- nested transaction legality
- table constraint/index referential validation
- SQL-translatability of arbitrary expressions
- SQL dialect capability checks

Those belong to `ControlFlowChecker` and `DatabaseSemanticChecker`.
