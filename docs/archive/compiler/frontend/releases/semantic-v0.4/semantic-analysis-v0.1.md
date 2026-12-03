# Indigo Semantic Analysis Design v0.1

## Pipeline

```text
Syntax AST
  ↓
Pass 1  DeclarationCollector
  ↓
Pass 2  ImportResolver
  ↓
Pass 3  TypeResolver
  ↓
Pass 4  SymbolBinder / ScopeBuilder
  ↓
Pass 5  TypeChecker
  ↓
Pass 6  ControlFlowChecker
  ↓
Pass 7  DatabaseSemanticChecker
  ↓
Typed AST / semantic annotations
```

This package implements the foundation and **Pass 1**.

## Pass 1 responsibilities

`DeclarationCollector` collects and validates declarations whose names must be
known before bodies are analyzed:

- modules
- logical databases
- schemas
- tables
- structs
- enums
- enum members
- functions
- extern functions
- extern namespaces
- globals/constants
- function parameters
- table/struct fields

It does **not** resolve field types or function return types yet.

## Merge rules

### Module

Multiple files may use the same module name. Their top-level declarations share
one `ModuleSymbol` and module scope.

### Database

A logical database may be reopened across files of the same module.

```indigo
database Main {
    ...
}
```

Repeated `Main` declarations merge into one `DatabaseSymbol`.

### Schema

A schema may be reopened inside a merged database.

Repeated schema declarations merge into one `SchemaSymbol`.

### Table

Tables do **not** merge.

Two tables with the same name in the same schema/database scope are a compile error.

This prevents hidden cross-file table extension.

## Unified namespace

Within one scope, Indigo uses one symbol namespace.

Therefore this is illegal:

```indigo
struct User {
}

func User() {
}
```

The same applies to globals, tables, enums, functions, etc.

## Function rules

- function overloading does not exist
- duplicate function names are errors
- parameter names must be unique
- `init` is stored as an ordinary `FunctionSymbol`
- `init` must have zero parameters and no return type
- only one `init` may exist per merged module scope

## Scope model

```text
CompilationScope
BuiltinScope

ModuleScope
├─ DatabaseScope
│  └─ SchemaScope
│     └─ TypeScope(Table)
├─ TypeScope(Struct/Enum)
├─ ExternNamespaceScope
└─ FunctionScope
```

Later passes add:

```text
BlockScope
QueryScope
```

## Name lookup policy

Later `SymbolBinder` will apply the frozen lookup order:

```text
Local
→ Parameter
→ Module
→ Imported module
→ Builtin
```

An extern namespace never injects members into the containing module:

```indigo
crypto.hash(data)   // valid
hash(data)          // not found unless separately declared
```

## Imports

Pass 1 preserves imports on `ModuleSymbol::pendingImports`.

`ImportResolver` will resolve file imports after all modules have been collected,
so import order does not affect declaration availability.

## Types

The package includes the frozen semantic type hierarchy:

- primitive types
- nullable
- array
- struct
- table
- enum
- internal `NullType`
- internal `ErrorType`

Canonical aliases:

```text
int  → int32
uint → uint32
```

`TypeResolver` is intentionally the next pass.
