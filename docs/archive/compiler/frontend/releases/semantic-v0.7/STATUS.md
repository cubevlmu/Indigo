# Verification Status — v0.7

## Semantic pipeline implemented

1. DeclarationCollector
2. ImportResolver
3. TypeResolver
4. SymbolBinder / local + query scopes
5. TypeChecker
6. ControlFlowChecker
7. DatabaseSemanticChecker

## Pass 6 additions

- TableDatabaseInfo metadata
- portable database-storable type checks
- nullable/notnull consistency
- primary/composite-primary validation
- portable auto-increment rules
- unique/index checks
- foreign-key target/type/uniqueness checks
- cross-logical-database FK rejection
- portable field-default rules
- CHECK expression SQL-lowerability
- query SQL-lowerability + aggregate placement
- insert/update/delete database semantics

## Verification

Semantic-only C++20 build succeeds with the project's warning flags.

```text
33/33 tests passed
0 failed
0 compiler warnings observed
```

The full ANTLR-generated frontend still requires the ANTLR 4.13.2 tool jar and C++ runtime when `INDIGO_BUILD_ANTLR_FRONTEND=ON`.

## Next compiler stage

The semantic frontend is sufficiently complete to start lowering:

```text
Semantic AST annotations
  ↓
Schema IR + Query IR
  ↓
SQLite / MySQL SQL backends
```

The recommended next package is **Lowering v0.1**: freeze Schema IR and Query IR first, then implement backend SQL emitters.
