# Indigo Runtime P0: SQLite-first reference implementation

This is the original P0 implementation report. For the current source layout,
cycle collector, native source support and standard library, see
[Runtime architecture](../../RUNTIME-ARCHITECTURE.md) and
[current verification](VERIFICATION-RUNTIME-FOUNDATION.md).

Local integration on Windows/MSVC is now verified. See
[VERIFICATION-RUNTIME-P0.md](VERIFICATION-RUNTIME-P0.md) for actual commands,
results and integration fixes. The original remote implementation report below
records its Linux verification; its "not yet verified here" statements refer to
that original environment.

## Scope and current verification

This patch implements an initial **C++20, single-threaded runtime** against the
existing `.indi` v1 deserializer and IR / DbIR v0.3. It intentionally does not
rewrite the compiler, SQL dialect generator or binary format.

```text
.ind -- NeoCompiler --> .indi -- ir::binary::deserialize/Validator --> Runtime
                               |                                 |
                               |                                 +-- SSA register VM
                               |                                 +-- host functions / externs
                               |                                 +-- DbPlan / SqlCommand cache
                               |                                         |
                               +-----------------------------------------+
                                                                         |
                                                         DatabaseConnection (C++ interface)
                                                                         |
                                                    SQLiteConnection / SQLite prepared statement
```

**Verified here:** IR-only standalone build with GCC/C++20 and SQLite3; `.indi`
serialization / validation / deserialization; execution against real SQLite
`:memory:` database. The smoke suite covers CRUD, SQL parameter escaping,
entity and record materialization, scalar and entity result modes,
`first`/`single` cardinality, `count`, `exists`, SSA branches, arithmetic,
arrays, globals, functions, extern callbacks, nested SQLite `SAVEPOINT`,
explicit rollback, throw rollback, execution budget and corrupted binary.

**Not yet verified here:** the original complete `NeoCompiler` / ANTLR / tpkg
build and the source-origin `.ind -> .indi -> IndigoRun` CTest, because this
container lacks the repo's tpkg-generated toolchain / ANTLR C++ runtime.
The source-level acceptance script is supplied for the Windows/local Agent.

## Build

### Full repository (Windows local Agent)

From the original repo root, after restoring tpkg dependencies:

```powershell
cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DCMAKE_PREFIX_PATH=".tpkg/generated/cmake"
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure -R "^Runtime\."
```

The runtime prefers a discoverable `SQLite::SQLite3` installation. If one is
not available, it tries the `unofficial::sqlite3::sqlite3` CMake package and
then the Windows SDK's `winsqlite3.h` / `winsqlite3.lib` on Windows. It does
not bundle SQLite itself. On Linux, install the SQLite3 development package.

### Standalone runtime (no compiler / tpkg dependencies)

```bash
cmake -S runtime/standalone -B build-runtime-only -DCMAKE_BUILD_TYPE=Debug
cmake --build build-runtime-only --parallel 4
ctest --test-dir build-runtime-only --output-on-failure
```

This compiles only the IR codec/validator/SQL generator subset and runtime;
it does **not** validate the front-end compiler or the source-level acceptance
case. This is useful for iteration on runtime correctness independent of ANTLR.

## Running a compiled module

```powershell
# Windows single-config generator; replace the executable paths as appropriate.
.\build\compilier\Release\NeoCompiler.exe compile examples\sqlite_runtime_demo.ind -o demo.indi
.\build\compilier\Release\NeoCompiler.exe verify demo.indi
.\build\runtime\Release\IndigoRun.exe demo.indi --db Main=:memory: --schema --entry main
# Expected stdout: 2
```

For Ninja single-config builds, the executables usually live directly under
`build/compilier/` and `build/runtime/`, without `Release`.

Other entry functions can be called with ordered, typed `--arg` values:

```powershell
.\build\runtime\Release\IndigoRun.exe demo.indi --db Main=demo.sqlite --schema --entry Adults --arg 18
```

`--db NAME=PATH` maps an Indigo logical database name to a SQLite file or
`:memory:`. Repeat `--db` for multiple independent logical databases. Never
put database credentials inside Indigo source or `.indi`. `--schema` applies
SchemaIR DDL **explicitly**, it is not an automatic migration system. SQLite
schema application is transactional. A persistent file retains previous rows.

The C++ embedding API is now in `runtime/src/indigo/runtime/runtime.hpp`.
Include `indigo/runtime/database/sqlite.hpp` when using the SQLite driver:

```cpp
const std::vector<indigo::u8> binary = /* load .indi bytes */;
auto vm = indigo::runtime::Runtime::load(binary);
vm.bindDatabase("Main", std::make_shared<indigo::runtime::SQLiteConnection>("demo.sqlite"));
vm.applySchema("Main");
auto rows = vm.call("Adults", {indigo::runtime::Value::integer(18)});
```

## Contract details

- `Runtime::load` uses existing `.indi` decoding, CRC and IR validation.
  `Runtime(ir::Module)` also validates a manually constructed module.
- The register VM implements block parameters via simultaneous copying,
  which preserves SSA phi semantics. Registers use per-function `TypeId`.
- `Runtime::call` validates host argument count/types and enforces a default
  budget of 2,000,000 VM instructions per call and 256 nested calls.
  Database operations themselves have no wall-clock deadline yet.
- `Value` uses `std::variant` with `shared_ptr` reference values. Arrays,
  table entities and record projections can be returned to the host.
- The **database driver boundary** is `DatabaseConnection::executeRaw` /
  `execute(SqlCommand, boundValues)`; it does not compile DbIR. The existing
  `SqlGenerator` compiles DbPlan to dialect-specific SQL and `SqlBind` metadata.
- SQL host parameter values are **never interpolated**. The VM resolves
  parameters and entity fields into `SqlBind` slots, and SQLite executes
  prepared statements with `sqlite3_bind_*`.
- `first` maps zero rows to null; `single` throws unless exactly one row
  exists. `many` returns an array, `count` returns an integer, `exists` a bool.
- `TxBegin` / `TxCommit` / `TxRollback` maintain a runtime transaction stack;
  nested transactions on one SQLite connection use savepoints. A RuntimeError
  from an entry call or module initializer rolls back the active frames.
  Source-level `rollback` continuation is still controlled by compiler IR.
- SQL generation is lazily cached per `(DbPlanId, SqlDialect)` in each runtime
  instance. Statement execution currently prepares/finalizes each call.

## Deliberate P0 limitations

1. **Original P0 had no cycle collection.** This limitation was addressed by
   the subsequent ARC plus tracing cycle collector. Its managed-domain and host
   lifetime contract is documented in [Runtime architecture](../../RUNTIME-ARCHITECTURE.md).
2. **Not all language features:** general user `struct` heap instances and
   arbitrary struct field IDs are not available in the present compiler IR;
   decimal arithmetic, full global declaration lowering, and advanced
   conversions are not finished. Unsupported operations should fail loudly.
3. **SQLite-specific concerns:** `u64 > INT64_MAX` is rejected by the SQLite
   INTEGER binder. SQLite NUMERIC/REAL may not preserve arbitrary-precision
   decimal values. Date/time currently use text representation. SQLite has no
   Indigo schema namespace: existing SQL backend detects conflicting names.
4. **No MySQL / PostgreSQL connection drivers yet.** Their eventual drivers
   must implement `DatabaseConnection`, validate the SQL dialect and retain
   parameter binding and transaction semantics.
5. **No automatic migrations** or database schema versioning. `--schema`
   creates missing objects with existing `CREATE IF NOT EXISTS` statements;
   it does not reconcile existing mismatched table layouts.
6. **No full sandbox:** `.indi` validation, instruction budget and bounded
   recursion are defense in depth. There is no SQL timeout, memory quota,
   deterministic execution mode, or security isolation suitable for arbitrary
   hostile `.indi` files or externally supplied native callbacks.
7. **Runtime is single-threaded.** Do not call the same Runtime concurrently.
   `SQLiteConnection` owns one SQLite handle. Driver lifetime is shared
   through `shared_ptr`.

8. **Nullable entity projections:** missing LEFT JOIN entities are detected by
   a non-nullable SchemaIR field. An all-NULL row from an entity whose every field
   is nullable has no reliable presence marker and is explicitly rejected.

## Modified original files

- `CMakeLists.txt`: fix case-sensitive include and add Runtime/tests.
- `compilier/src/indigo/common.hpp`: add missing `<limits>` include for
  standalone translation units.

Everything else is additive under `runtime/`, `examples/` and this docs folder.
