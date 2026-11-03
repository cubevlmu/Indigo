# Indigo Semantic Analysis v0.2 — Import + Type Resolution

## Implemented pass order

```text
Syntax AST
  ↓
Pass 1  DeclarationCollector
  ↓
Pass 2a ImportResolver
  ↓
Pass 2b TypeResolver
  ↓
Pass 3  SymbolBinder / local ScopeBuilder
  ↓
Pass 4  TypeChecker
  ↓
Pass 5  ControlFlowChecker
  ↓
Pass 6  DatabaseSemanticChecker
  ↓
Typed AST / semantic annotations
```

## Source units and imports

Indigo import syntax is path-based:

```indigo
import "../models/user.ind"
```

Therefore semantic analysis tracks a logical source path for each AST source unit:

```text
logical source path
    → source AST Module
    → merged ModuleSymbol
```

`DeclarationCollector::collect(module, logicalPath)` registers this mapping.

Relative import paths are resolved against the importing source unit's directory,
normalized lexically, then looked up in the compilation's source-unit registry.

### Module merging

Different source files may declare the same module:

```text
models/user.ind  → module blog.models
models/post.ind  → module blog.models
```

Both source units share one `ModuleSymbol`.

Imports are module-visible after collection. Importing a source file therefore
makes the target source file's merged module visible.

### Import rules

- missing target → error
- self-import of the same merged module → error
- duplicate import of the same target module → harmless/deduplicated
- imported symbols are directly visible
- imported modules do not recursively re-export their own imports
- local/imported or imported/imported name collisions → compile error

## Type resolution

`TypeResolver` converts syntax types into canonical semantic `Type*`.

### Primitive canonicalization

```text
int    → Int32
int32  → Int32
uint   → UInt32
uint32 → UInt32
```

Other primitives map directly to the frozen TypeKind set.

### Compound type interning

`TypeRegistry` interns:

```text
ArrayType(T)
NullableType(T)
```

so repeated semantic occurrences share canonical `Type*` objects.

### Arbitrary postfix composition

The parser grammar now supports repeated type suffixes:

```indigo
User
User?
User[]
User?[]
User[]?
User?[]?
```

The syntax AST represents these as nested `NullableTypeSyntax` and
`ArrayTypeSyntax` nodes.

Nested nullable of nullable/null is rejected semantically.

### User-defined type lookup

Type lookup follows lexical scope first, then the current module's directly
imported modules.

User-defined semantic types:

```text
StructSymbol → StructType
TableSymbol  → TableType
EnumSymbol   → EnumType
```

Fully qualified database/schema names are supported:

```indigo
Main.App.User
```

A fully qualified module prefix is also understood by the resolver when needed.

### Declarations resolved in Pass 2

- table field types
- struct field types
- function parameter types
- function return types
- extern function parameter/return types
- explicitly typed global variables/constants

Untyped globals remain unresolved until TypeChecker performs initializer
inference.

Local variables are intentionally deferred to Pass 3/4 because block scopes and
expression binding have not been built yet.

## Semantic annotations

`SemanticContext` now stores:

```text
AstNode*     → Symbol*
TypeSyntax*  → Type*
```

This avoids mutating the syntax AST with semantic/backend-specific state.
