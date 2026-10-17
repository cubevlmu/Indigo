# Indigo SSA Function Lowering v0.2

## Scope

This stage lowers typed function AST into strongly typed register SSA IR.

Implemented:

- parameters -> initial SSA registers
- local variable declarations
- local assignments and compound assignments
- integer/float/string literal constants supported by existing semantic typing
- unary `+`, `-`, `!`, prefix/postfix `++/--` for local identifiers
- arithmetic and comparison expressions
- short-circuit `&&` / `||` using CFG, not eager boolean opcodes
- internal function calls
- explicit primitive conversion builtins
- `if / else if / else`
- `while`
- C-style `for`
- `break / continue`
- `return / throw`
- array indexing, indexed assignment, `length`, `new T[length]`, `append/removeAt/clear`

## SSA rule

A virtual register is defined exactly once. Source variables are represented by a
mapping from `VariableSymbol*` to the current SSA register.

```text
var x = 1
x = x + 1
```

lowers conceptually to:

```text
%0 = const i32 1
%1 = const i32 1
%2 = add %0, %1
```

No instruction rewrites `%0`.

## If merge

Mutable source variables that differ between predecessor flows are merged with
block parameters.

```text
entry:
    br_if %cond, then, else
then:
    %a = const i32 1
    br merge(%a)
else:
    %b = const i32 2
    br merge(%b)
merge(%x: i32):
    ...
```

## Loop-carried values

Loop headers and exits use block parameters. `continue` transfers the current
versions to the header (or the iteration block for `for`); `break` transfers the
current versions to the exit block.

This makes loops native SSA without a later phi-insertion pass.

## Short circuit

`&&` and `||` lower to conditional branches and a value merge block. The RHS is
not evaluated on the short-circuit path.

## Deliberately deferred

The following require other IR pieces and remain explicit lowering errors rather
than silent miscompilations:

- Query expressions and CRUD -> DbIR lowering stage
- transactions -> database-selection semantics + DbIR/runtime contract
- extern calls -> final extern/linkage table
- globals -> final global initialization/linkage model
- object construction / object field get/set -> unified runtime member ID model
- array literal initializer form `new T[] { ... }`

A local with an explicit type but no initializer has no SSA value until assigned.
Reading it before assignment is rejected by lowering. A dedicated definite-
assignment semantic analysis can move this diagnostic earlier later.
