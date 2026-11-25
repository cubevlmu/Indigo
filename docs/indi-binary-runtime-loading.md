# `.indi` Runtime Loading Contract

Recommended runtime load sequence:

```text
bytes
  -> binary::deserialize
     -> header/directory/CRC validation
     -> section decoding
     -> IR Validator
  -> verified ir::Module
  -> native extern binding
  -> database connector binding
  -> Runtime module instance
```

## Trust boundary

`.indi` input is treated as untrusted bytes. The interpreter must only receive a
module returned by a successful binary decode/verify step.

## Module-local IDs

All serialized IDs are module-local indexes. Runtime tables should preserve these
indexes so instructions can use direct indexed lookup instead of string lookup.

Examples:

```text
FunctionId -> RuntimeFunction[]
FieldId    -> RuntimeField[]
DbPlanId   -> prepared/generated SQL cache[]
StringId   -> immutable string pool[]
```

## Strings

A loader may keep strings as one immutable module-owned pool. Runtime `string`
objects created from string constants are distinct heap/runtime values unless the
implementation chooses interning as an optimization.

## Function code

Register types are known before code execution. A runtime may precompute a GC root
mask per function from `registerTypes` and reuse it for each frame.

## DbIR

DbPlans remain backend-neutral after loading. SQL may be generated lazily on first
execution and cached by `(DbPlanId, connector dialect)`.

## Debug stripping

Release modules can omit Debug entirely. This must not affect execution semantics.
