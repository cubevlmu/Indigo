# Indigo Semantic Analysis v0.5 — Control Flow

## Position in the semantic pipeline

```text
Syntax AST
  ↓
DeclarationCollector
  ↓
ImportResolver
  ↓
TypeResolver
  ↓
SymbolBinder
  ↓
TypeChecker
  ↓
ControlFlowChecker
  ↓
DatabaseSemanticChecker
  ↓
Typed / validated semantic program
```

`ControlFlowChecker` is deliberately separate from `TypeChecker`. Type checking
answers whether expressions and statements are type-correct; control-flow
analysis answers whether execution paths are structurally legal and whether a
value-returning function can reach its end.

## Implemented rules

### All-path return

A function with a semantic return type other than `NoValue` must not have a
reachable fallthrough path to the closing brace.

These satisfy the rule:

- every `if/else` branch returns
- a reachable path throws
- a statically infinite loop has no reachable `break`

A missing `else` leaves a fallthrough path.

### Unreachable statements

Statements after a reachable terminating transfer are diagnosed as warnings.
Terminating transfers include:

- `return`
- `throw`
- valid `break`
- valid `continue`
- valid `rollback` within a transaction block
- an `if/else` whose alternatives all terminate
- a statically infinite loop without a reachable `break`

Unreachable statements are still recursively analyzed so independent semantic
errors are not hidden.

### Loop context

`break` and `continue` are only valid when `loopDepth > 0`.

Loops consume their own `break` and `continue` flow. `return`, `throw`, and
`rollback` propagate outward.

A loop is considered statically infinite when:

- `while` has the literal boolean condition `true`, or
- `for` has no condition, or its condition is the literal boolean `true`.

A reachable `break` makes such a loop capable of falling through.

### Transaction context

`rollback` is only valid inside `transaction { ... }`.

Nested transactions are rejected in Indigo v0.1.

An explicit `rollback` terminates the current transaction body and resumes
execution immediately after the transaction statement. Therefore statements
after `rollback` in the same transaction body are unreachable, while statements
after the transaction itself remain reachable.

`return`, `throw`, `break`, and `continue` propagate through a transaction block.
The runtime/lowering phase is responsible for applying the required commit or
rollback behavior when these exits are lowered.

## Diagnostics

Added diagnostics:

- `MissingReturnPath`
- `UnreachableCode` (warning)
- `BreakOutsideLoop`
- `ContinueOutsideLoop`
- `RollbackOutsideTransaction`
- `NestedTransaction`

## Deliberate v0.1 limits

This pass does not yet perform general constant folding. Only literal `true` is
recognized for infinite-loop reasoning.

It also does not implement definite assignment; that can be added as a separate
data-flow pass if Indigo later gains declarations that can exist without an
initializer and require use-before-assignment analysis.
