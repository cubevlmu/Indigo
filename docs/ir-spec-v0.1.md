# Indigo Register IL / IR Specification v0.1

## 1. Position in the compiler

```text
Typed AST + semantic bindings
        ↓
     Lowering
        ↓
┌─────────────────────────────────────────┐
│ Indigo IR Module                        │
│  • Function IR — typed SSA registers    │
│  • DbIR        — dialect-neutral DB plan│
│  • SchemaIR    — logical DB schema      │
└─────────────────────────────────────────┘
        ↓
 validation / optimization
        ↓
 runtime interpreter / SQL backends
```

The IR is **not SQL** and is **not a stack bytecode**. It is the compiler/runtime
contract from which a future compact serialized module format can be derived.

## 2. Function IR

Indigo uses a strongly typed virtual-register IR in SSA form.

```text
func @Add(%0: i32, %1: i32) -> i32 {
bb0:
  %2: i32 = Add %0 %1
  ret %2
}
```

Rules:

1. Every register has exactly one definition.
2. Function parameters, basic-block parameters and result-producing instructions define registers.
3. Register types are fixed for the lifetime of a function.
4. Every basic block has exactly one terminator.
5. Control-flow merges use **block arguments**, not phi instructions.
6. Instructions may only reference registers belonging to the same function.
7. A valid IR module contains no semantic `ErrorType`.

### 2.1 Block arguments

```text
bb0:
  br_if %0, bb1, bb2
bb1:
  %1: i32 = Const 1
  br bb3(%1)
bb2:
  %2: i32 = Const 2
  br bb3(%2)
bb3(%3: i32):
  ret %3
```

The branch argument count and types must exactly match the destination block parameters.

## 3. Canonical IR types

Source aliases disappear before IR:

```text
int  -> i32
uint -> u32
```

IR kinds:

```text
unit bool char
i32 i64 u32 u64
f32 f64 decimal
string bytes
date time datetime
nullable<T>
array<T>
struct / table / enum / record
null   (compiler/runtime internal)
```

`unit` represents a function with no return value; source code has no `void` type.

## 4. Instruction set v0.1

### Constants/data
`Const`, `Move`

### Arithmetic/logical
`Add Sub Mul Div Rem Neg LogicalNot`

### Comparison
`CmpEq CmpNe CmpLt CmpLe CmpGt CmpGe`

### Boolean
`LogicalAnd LogicalOr`

### Conversion
`Convert` plus a semantic conversion opcode such as `SignExtend`, `ZeroExtend`,
`IntToFloat`, `NullableWrap`.

### Calls
`Call`, `CallExtern`

### Heap/object
`NewObject`, `GetField`, `SetField`

### Arrays
`NewArray`, `ArrayLength`, `ArrayGet`, `ArraySet`, `ArrayAppend`, `ArrayRemoveAt`, `ArrayClear`

### Globals
`GlobalGet`, `GlobalSet`

### Database bridge
`DbQuery`, `DbExec`

Their `reference` field contains a `DbPlanId`; SQL text is never embedded in Function IR.

### Transactions
`TxBegin`, `TxCommit`, `TxRollback`

Runtime exceptions unwind active transactions and cause rollback.

### Terminators
`br`, `br_if`, `ret`, `throw`, `unreachable`.

## 5. Opcode reference field

The generic in-memory instruction representation uses a compact opcode-specific `reference`:

| Opcode | reference means |
|---|---|
| Const | ConstantId |
| Call | FunctionId |
| CallExtern | ExternId |
| GetField / SetField | FieldId |
| GlobalGet / GlobalSet | GlobalId |
| DbQuery / DbExec | DbPlanId |
| TxBegin | DatabaseId |

This is an in-memory IR design. A serialized format may use a different packed encoding.

## 6. DbIR

DbIR is dialect-neutral and represents database work before SQLite/MySQL SQL emission.

```text
DbPlan
  kind: Select / Insert / Update / Delete
  parameters
  sources
  expression DAG
  where
  groupBy / having
  orderBy
  skip / take
  projection
  assignments
```

A function captures runtime values as DbIR parameters and executes a plan through:

```text
%7: array<User> = DbQuery #plan3 %0 %4
```

The SQLite/MySQL backend turns `plan3` into parameterized SQL and binds `%0/%4` separately.

No SQL string interpolation is allowed.

## 7. SchemaIR

SchemaIR assigns module-local IDs to databases, schemas, tables and fields, and retains:

- primary keys
- unique keys
- foreign keys
- indexes
- auto-increment metadata
- canonical field types

It is consumed by DDL generators and by DbIR validation/lowering.

## 8. Stable references

Runtime-facing IR refers to entities by module-local IDs, never C++ pointers or source names.
Names remain in the string table for diagnostics/debugging/reflection.

Semantic `SymbolId` may be retained only as non-serialized provenance while lowering.

## 9. Debug mapping

`Instruction::source` exists in the in-memory representation. The serialized format should
move source mappings to an optional side table so release modules can strip them.

## 10. GC contract

Register types identify GC roots. At safepoints/interpreter boundaries, the runtime scans
reference-typed registers in active frames and follows heap references. The language spec
requires automatic memory management but does not mandate Mark & Sweep; the reference runtime
may start with single-threaded tracing Mark & Sweep.

## 11. Validation before execution

A runtime must never execute an unvalidated module. At minimum validate:

- all IDs are in range
- exactly one SSA definition per register
- register/result type consistency
- each block has a terminator
- branch target and block-argument arity/type consistency
- return type consistency
- opcode-specific reference kind/range
- DbIR and SchemaIR cross references

The current `Validator` implements the core Function IR structural checks; opcode/DbIR/schema
validation is intentionally expanded in subsequent revisions.
