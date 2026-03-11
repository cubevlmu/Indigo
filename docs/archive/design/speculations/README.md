# Indigo v0.1 Specification Pack

This archive contains the first consolidated draft of the Indigo language design discussed so far.

This is a historical design pack. The implementation now uses an ANTLR4 lexer
and parser, followed by AST construction, semantic analysis, SSA / SchemaIR /
DbIR lowering and `.indi` serialization. See [current implementation status](../../../STATUS.md)
for verified capabilities and remaining work. The re2c / handwritten-parser
pipeline below records the original proposal.

Files:

- `language-spec.md` — main language specification
- `grammar.ebnf.md` — parser-oriented grammar draft
- `lexer-spec.md` — re2c lexer/token specification
- `database-sql-spec.md` — database semantics and SQLite/MySQL lowering rules
- `runtime-host-spec.md` — runtime, host API, extern, connector, GC boundary

Current project direction:

```text
Indigo source (.ind)
    ↓
Compiler
    ├─ re2c lexer
    ├─ handwritten parser
    ├─ semantic analysis
    ├─ typed AST
    └─ query/schema IR
         ↓
    SQLite / MySQL SQL backends

Later:
compiled Indigo module / bytecode
    ↓
portable Indigo runtime
    ↓
database connector
    ↓
database
```

The specification intentionally excludes OOP, generics, overloads, switch, ternary expressions,
try/catch, multithreading, and several advanced SQL constructs in v0.1.
