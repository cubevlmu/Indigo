# Indigo IR Lowering Plan v0.1

## Lowering order

1. Create canonical IR types.
2. Materialize SchemaIR and assign `TableId` / `FieldId`.
3. Predeclare functions and externs and assign IDs.
4. Lower function bodies to SSA Function IR.
5. Lower queries/CRUD to DbIR and emit `DbQuery` / `DbExec` instructions.
6. Validate.
7. Optimize.
8. Hand to runtime or backend.

## SSA construction

Source variables are not registers. The lowering environment maps a source variable symbol to
the current SSA register. Assignments create a new register.

At control-flow joins, variables with different incoming values become block parameters.
A future `SsaBuilder` should implement the sealed-block algorithm or an equivalent dominance-aware
algorithm so loops do not need ad-hoc phi patching.

## Current implementation boundary

Implemented now:

- complete core data model for typed register Function IR
- block-argument representation
- FunctionBuilder
- core Validator
- text printer
- canonical semantic Type -> IR Type lowering
- SchemaIR lowering from validated semantic metadata
- function predeclaration and parameter register allocation
- trivial identity/no-value function body lowering

Deliberately deferred:

- general expression lowering
- structured `if/for/while` SSA construction
- complete DbIR expression lowering
- CRUD lowering
- optimizer
- binary serialization
- SQL backend

The deferred features must build on the existing ID/type/block contracts rather than bypassing them.
