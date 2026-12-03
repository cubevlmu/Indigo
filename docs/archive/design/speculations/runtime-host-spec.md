# Indigo Runtime and Host Boundary v0.1

## 1. Runtime Role

The Indigo runtime:

1. loads compiled Indigo modules
2. resolves module dependencies
3. executes module `init()` functions
4. exposes ordinary functions to the host
5. validates host call arguments
6. executes Indigo logic
7. invokes native `extern` functions
8. generates/executes database operations through connectors
9. returns values or runtime errors to the host

---

## 2. Source vs Compiled Module

Production runtimes are expected to load a compiled module format rather than parse Indigo source directly.

Conceptual pipeline:

```text
.ind
  ↓ indigoc
compiled module / bytecode
  ↓ runtime
execution
```

The exact compiled-module format is intentionally left for a later specification.

---

## 3. Host API

The canonical interoperability layer should be a C ABI.

Conceptual API:

```c
IndigoRuntime *indigo_runtime_create(void);

IndigoStatus indigo_runtime_load_module(
    IndigoRuntime *runtime,
    const void *data,
    size_t size
);

IndigoStatus indigo_runtime_call(
    IndigoRuntime *runtime,
    const char *function_name,
    const IndigoValue *args,
    size_t argc,
    IndigoValue *result
);
```

Other languages may wrap or reimplement the runtime.

---

## 4. Portable Runtime Standard

The long-term goal is to define:

```text
Indigo Language Specification
Indigo Compiled Module / Bytecode Specification
Indigo Runtime Semantic Specification
Indigo Native ABI Specification
Indigo Database Connector Specification
```

A runtime implementation may then be written natively in:

- C
- C++
- Rust
- Go
- Java
- .NET
- other languages

Conformance is semantic, not implementation-specific.

---

## 5. Native Extern Binding

Indigo declaration:

```indigo
extern func now() : datetime
```

Runtime implementation binds a native function with a matching signature.

Native binding must validate:

- function name
- parameter count
- parameter types
- return type

Binding mismatch should fail module load or runtime initialization rather than silently coerce incompatible types.

---

## 6. Database Connector Binding

Indigo source:

```indigo
database Main {
}
```

Host conceptually binds:

```c
indigo_runtime_bind_database(
    runtime,
    "Main",
    connector
);
```

The connector determines:

- transport/library
- SQL dialect backend
- connection/session
- transaction behavior
- parameter binding
- result decoding

Credentials remain outside Indigo source.

---

## 7. Function Visibility

All ordinary Indigo functions are host-callable by default.

No `export` keyword exists in v0.1.

Global variables are not directly readable/writable through the host API.

Host interaction occurs through functions.

---

## 8. init

`func init()`:

- may exist once per module
- is runtime-only
- is not part of the host callable function set
- runs after dependencies are initialized
- runs before normal module use

---

## 9. Execution Model

v0.1 is single-threaded.

The language does not define concurrent execution primitives.

A host may own multiple independent runtimes if concurrency is required.

---

## 10. Memory Management

The language requires automatic memory management.

The C reference runtime may initially use:

```text
single-threaded mark-and-sweep GC
```

Suggested root set:

- VM stack
- globals
- active call frames
- host-pinned Indigo values
- runtime-owned execution objects

Suggested managed heap objects:

- strings
- bytes
- arrays
- structs
- table entities
- later closure/function objects if introduced

The specification must not require mark-and-sweep specifically.

---

## 11. Runtime Errors

Errors include:

- explicit `throw`
- nullability violation escaping static checks
- bounds errors
- invalid native binding
- database execution errors
- `single` query cardinality errors
- arithmetic/runtime faults as defined later

Errors propagate to the host as structured runtime errors.

Suggested fields:

```text
code
message
module
function
source location (if debug metadata exists)
cause
```

---

## 12. Host Values

The future C ABI should define a stable tagged value representation capable of transporting:

- bool
- char
- signed/unsigned integers
- floating-point numbers
- decimal
- string
- bytes
- date/time/datetime
- null
- arrays
- structs/entities

Complex values should use opaque runtime-managed handles rather than exposing internal heap layout.

---

## 13. No OOP Runtime Model

The runtime does not need:

- virtual dispatch
- class metadata
- inheritance tables
- interface tables
- generic specialization

This is intentional and should keep the runtime small and portable.
