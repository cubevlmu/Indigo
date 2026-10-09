# Indigo IR v0.1 Status

## Frozen architecture

- typed virtual-register Function IR
- SSA: one definition per register
- block arguments instead of phi instructions
- Function IR / DbIR / SchemaIR are separate layers
- SQL is not embedded in Function IR
- database execution references `DbPlanId`
- runtime-facing references use dense module-local IDs
- source mappings remain optional metadata

## Implemented in this package

### Core IR

- dense typed ID wrappers
- string table
- canonical IR type model
- constant pool
- Function / BasicBlock / Instruction / Terminator model
- block parameters
- `FunctionBuilder`
- `DbPlan` / expression DAG model
- `DbPlanBuilder`
- SchemaIR database/schema/table/field/key/FK/index model
- module container

### Validation

- register ID/type validation
- exactly-one SSA-definition validation
- block terminator requirement
- branch target/argument arity/type validation
- return type validation
- opcode reference range validation
- type/constant/table/field cross-reference validation
- basic DbIR cross-reference validation

### Lowering

- semantic Type -> IR Type canonicalization
- SchemaIR lowering from validated semantic metadata
- order-independent FK ID lowering
- direct tables and schema-nested tables
- scalar schema default constant lowering for basic literals
- function predeclaration
- parameter register allocation
- trivial identity/no-value body lowering

### Debugging

- textual Function IR printer

## Deliberately deferred

The following are not claimed complete in IR v0.1:

- general AST expression lowering
- sealed-block/dominance-aware SSA construction
- mutable locals across branches/loops
- full query AST -> DbIR lowering
- CRUD -> DbIR lowering
- IR optimizer
- SQLite/MySQL SQL generation
- compact binary module serialization
- runtime interpreter

These are subsequent layers and should not alter the core SSA/block-argument contracts without a spec revision.

## Verification performed

Configured with:

```bash
cmake -S . -B build-ir \
  -DINDIGO_BUILD_ANTLR_FRONTEND=OFF \
  -DINDIGO_BUILD_TESTS=ON
```

Built successfully with C++20:

- `indigo_ir`
- `indigo-ir-builder-validator`
- `indigo-ir-block-arguments`
- `indigo-ir-validator-negative`
- `indigo-ir-schema-lowering`
- `indigo-ir-function-declaration`
- `indigo-ir-db-builder`

IR tests:

```text
6/6 passed
0 failed
```

No compiler warnings were observed while rebuilding `indigo_ir` after cleanup.
