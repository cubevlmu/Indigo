# Indigo Frontend + Semantic v0.7

Pass 6 (`DatabaseSemanticChecker`) is now implemented. The semantic frontend now covers declaration collection, imports, types, binding, expression/type checking, control flow, and database semantics.

New in v0.7:

- portable SQL table-field validation
- primary/composite-primary validation
- `auto` validation for the SQLite/MySQL common subset
- unique/index validation
- foreign-key type/uniqueness/database-boundary checks
- portable DDL default validation
- SQL-lowerability checks for CHECK/query/update/delete expressions
- aggregate-position checks for JOIN/WHERE/GROUP BY
- non-null insert requirement
- update-target and duplicate-update-field checks
- `TableDatabaseInfo` semantic metadata for later Schema IR lowering
- 7 new database-semantic regression tests

See `docs/semantic-analysis-v0.6.md`.

---

# Indigo Frontend + Semantic v0.6

Pass 5 is implemented: `ControlFlowChecker` validates structured execution paths after type checking.

New in v0.6:

- all-path return analysis
- unreachable-statement warnings
- `break` / `continue` loop-context validation
- `rollback` transaction-context validation
- nested transaction rejection for v0.1
- statically infinite `while true` / `for ;;` handling
- `rollback` exits the current transaction body and resumes after the transaction
- full semantic regression coverage extended to control flow

See `docs/semantic-analysis-v0.5.md`.

---

# Indigo Frontend + Semantic v0.5

Pass 4 is implemented: `TypeChecker` now turns the bound syntax AST into a typed semantic tree through side-table annotations.

New in v0.5:

- expression type inference
- safe numeric widening and signed/unsigned rejection
- assignment/call/return checking
- local/global type inference
- nullable flow narrowing
- object and array type checking
- query result/projection typing
- anonymous semantic `RecordType`
- CRUD expression checks
- expression → type and implicit-conversion annotations

See `docs/semantic-analysis-v0.4.md`.

---

# Indigo Frontend + Semantic v0.4

Pass 3 is implemented: `SymbolBinder` now builds local/block/query scopes and
binds executable references.

New in v0.4:

- local/block/for scopes
- parameter/local shadowing rules
- identifier/member/call binding
- extern namespace call binding
- query/update/delete aliases
- left-join alias nullable typing
- AST-node → scope mapping
- AST-reference → symbol mapping
- unique database-table short-name resolution
- builtin name scope for aggregates/conversions
- parser support for `count(...)` and primitive conversion-call atoms

See `docs/semantic-analysis-v0.3.md`.

---

# Indigo Frontend + Semantic v0.3

Pass 2 is implemented and verified.

## Added in v0.3

- `SourceUnit` registry for multi-file compilation
- path-based relative `ImportResolver`
- self/missing import diagnostics
- direct-import visible-name conflict diagnostics
- canonical `TypeResolver`
- interned `ArrayType` / `NullableType`
- `AstNode* -> Symbol*` semantic binding
- `TypeSyntax* -> Type*` semantic binding
- imported type lookup
- database/schema-qualified type lookup
- primitive alias canonicalization (`int=int32`, `uint=uint32`)
- arbitrary type postfix composition such as `User?[]?`
- new semantic tests

Semantic-only verification:

```text
GCC 14.2.0 / C++20
8/8 tests passed
```

Next compiler stage:

```text
Pass 3: SymbolBinder + local/block/query scope construction
```

---

# Indigo Frontend + Semantic v0.2

This package extends the ANTLR4 frontend with the first semantic-analysis stage.

New code lives under:

```text
include/indigo/semantic/
src/semantic/
tests/semantic/
docs/semantic-analysis-v0.1.md
```

Implemented now:

- semantic arena
- diagnostics
- semantic type model
- symbol hierarchy
- scope hierarchy
- semantic context
- Pass 1 `DeclarationCollector`
- module merge
- database merge
- schema merge
- duplicate-table rejection
- unified namespace duplicate checks
- field/enum-member/parameter duplicate checks
- `init` signature checks
- semantic smoke tests

The next pass should be `ImportResolver`, then `TypeResolver`.

---

# Indigo Frontend — ANTLR4 + C++ AST (v0.1)

This package replaces the previous re2c frontend design.

## Finalized frontend architecture

```text
.ind source
    ↓
strict source validation
    ↓
ANTLR4 IndigoLexer.g4
    ↓
ANTLR4 IndigoParser.g4
    ↓
ANTLR parse tree
    ↓
AstBuilder
    ↓
Indigo Syntax AST
    ↓
Semantic Analyzer
    ↓
Typed AST / symbols
    ↓
Query + Schema IR
    ↓
SQLite / MySQL backend
```

## Tooling

Targeted generator/runtime version: **ANTLR 4.13.2**.

ANTLR's tool generates both lexer and parser C++ sources from the two grammar files.

The generated ANTLR parse tree is deliberately temporary. Compiler passes after
`AstBuilder` only depend on Indigo's own AST.

## AST decisions frozen

- virtual-class AST hierarchy
- `Decl / Stmt / Expr / TypeSyntax` roots
- ordinary comments are not stored
- database/schema AST remains nested
- cross-file database/schema merge happens during semantic analysis
- anonymous query projection is supported
- `StringLiteralExpr` is specialized
- other literals share `LiteralExpr`
- global/local variable declarations share declaration payload structs
- `init()` remains an ordinary `FuncDecl`; semantic analysis applies special rules
- generic `Attribute{name,args}`
- `NamedExpr` is shared by object/anonymous-object initialization
- `BinaryOp`, `UnaryOp`, `AssignmentOp` are enums
- assignment has its own AST node
- prefix/postfix `++/--` are distinguished
- `Identifier` carries source span
- `QualifiedName` is a vector of identifiers
- `CallExpr::callee` is an arbitrary expression
- `MemberExpr` stores `object + member`
- source span stores byte offset + line + column
- `AstVisitor` and `ConstAstVisitor` are provided
- AST memory is arena-owned with `std::pmr::monotonic_buffer_resource`

## Grammar files

```text
grammar/IndigoLexer.g4
grammar/IndigoParser.g4
```

Lexer keywords are case-insensitive while token text is preserved.

ASCII identifiers remain:

```text
[A-Za-z_][A-Za-z0-9_]*
```

## Build

Provide ANTLR's complete jar and an installed C++ runtime package:

```bash
cmake -S . -B build \
  -DINDIGO_ANTLR_JAR=/path/to/antlr-4.13.2-complete.jar

cmake --build build
ctest --test-dir build --output-on-failure
```

## Important status

The packaging environment had Java but did not have the ANTLR4 generator jar or
ANTLR4 C++ runtime installed. Therefore this package does **not** claim generated
C++ compilation success.

A static grammar cross-check is included and was run while packaging.

Before implementation proceeds, run the ANTLR generator once locally. Any
grammar-generation issue should be fixed before writing the full AstBuilder.
