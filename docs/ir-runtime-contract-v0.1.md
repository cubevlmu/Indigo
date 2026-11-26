# Indigo Runtime / Register IL Contract v0.1

A runtime frame conceptually contains:

```cpp
struct Frame {
    FunctionId function;
    BlockId block;
    uint32_t instructionIndex;
    Value* registers;
};
```

Register storage is allocated once from `Function::registerTypes.size()`.
Parameters are written into their designated registers before entering the entry block.
When branching to a block with parameters, branch argument values are copied into the block
parameter registers as a simultaneous transfer.

The reference runtime is single-threaded in Indigo v0.1.

`DbQuery` returns a value according to the plan result mode:

```text
Many   -> T[]
First  -> T?
Single -> T (runtime error unless exactly one row)
Count  -> i32
Exists -> bool
```

`DbExec` returns affected-row information when required by the eventual runtime API.

Transactions are runtime frames associated with logical `DatabaseId`s. An escaping Indigo
runtime error or `throw` rolls back active transactions. Explicit `TxRollback` rolls back the
current transaction and control flow continues at the compiler-generated continuation block.
