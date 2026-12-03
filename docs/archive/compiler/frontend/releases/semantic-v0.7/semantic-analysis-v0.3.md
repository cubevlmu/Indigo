# Indigo Semantic Analysis v0.3 — Symbol Binding

This stage implements Pass 3 of the Indigo semantic pipeline.

```text
Syntax AST
  ↓
DeclarationCollector
  ↓
ImportResolver
  ↓
TypeResolver
  ↓
SymbolBinder               ← this stage
  ↓
TypeChecker
  ↓
ControlFlowChecker
  ↓
DatabaseSemanticChecker
```

## Responsibilities

`SymbolBinder` performs name binding inside executable and expression-bearing AST:

- function body block scopes
- C-style `for` loop lifetime scopes
- local variable/constant declarations
- identifier references
- member references for nominal types and namespaces
- function/extern/builtin call targets
- query aliases and query-local scopes
- update/delete table aliases
- global/default/check expression references
- `new` type references

SemanticContext now records:

```text
AstNode declaration → Symbol
AstNode reference   → Symbol
TypeSyntax          → Type
AstNode             → Scope
```

These maps keep the syntax AST backend-neutral; later passes attach semantic
meaning externally rather than mutating parser nodes.

## Local declaration rules

A local is not visible in its own initializer:

```indigo
var x = x // resolves outer x, or undefined if none
```

Same-block duplicate locals are errors.

A local may shadow an outer local, but emits `LocalShadowing` warning.

A local may not shadow a function parameter at any nested block depth.

## Query scopes

Each query expression creates a `QueryScope` whose parent is the surrounding
lexical scope.

```indigo
from User u
left join Post p on p.userId == u.id
select u.name
```

- `u` has type `User`
- a left-join alias such as `p` has type `Post?`
- aliases exist only inside that query
- duplicate aliases are errors

Update/delete statements use the same scoped-alias model.

## Table short names

Database tables remain structurally nested under database/schema symbols, but a
unique visible table may be referenced by short name:

```indigo
from User u
```

If more than one visible database/schema contains `User`, the short name is
ambiguous and a qualified name is required:

```indigo
from Main.App.User u
```

The same unique-short-name rule is applied by `TypeResolver` for table entity
types so query and type syntax remain consistent.

## Member binding

Binder resolves members immediately when the base has a nominal member scope:

- struct/table fields
- enum members
- extern namespace functions
- database/schema members

Primitive/array/inferred-value members are deferred to `TypeChecker`, which will
own standard members such as array `length`, `append`, `removeAt`, and `clear`.

## Builtins

The builtin scope now contains aggregate/conversion names. They are bound like
normal symbols at the lowest lookup priority. Their signatures and conversion
rules belong to TypeChecker.

The parser grammar also permits `count(...)` and primitive-type conversion calls
such as `int64(x)` to enter the ordinary postfix-call path.
