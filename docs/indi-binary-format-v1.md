# Indigo Binary Module Format (`.indi`) — Versions 1.0 to 1.2

Status: implementation baseline for Indigo v0.12.

## 1. Goals

`.indi` is the portable compiled-module container consumed by the Indigo Runtime.
It is designed for:

- compact storage;
- fast linear decoding;
- deterministic module-local indexes;
- validation before execution;
- forward-compatible optional sections;
- no dependency on PE/ELF/Mach-O;
- no database-dialect-specific SQL embedded in the module.

The design borrows the useful ideas of DEX and ECMA-335 metadata: centralized
pools/tables, cross-indexed records, compact integer encodings, and a directory
that makes independent data regions discoverable. It deliberately does not copy
PE metadata roots, RVAs, MUTF-8, or DEX's historical fixed ID limits.

## 2. Byte order and limits

Version 1 is always little-endian.

The outer container uses 32-bit file offsets and sizes, so a single v1 `.indi`
file is smaller than 4 GiB. Internal IDs and counts use ULEB128 and are not
restricted to 16 bits.

All section starts are aligned to 4 bytes. Records inside a section are packed
and have no additional alignment requirement.

## 3. File header

The file starts with a fixed 32-byte header.

| Offset | Size | Field | Meaning |
|---:|---:|---|---|
| 0x00 | 4 | magic | ASCII `INDI` |
| 0x04 | 1 | format_major | `1` |
| 0x05 | 1 | format_minor | `0` without public exports, `1` with scalar exports, `2` with aggregate exports |
| 0x06 | 1 | endian | `1` = little-endian |
| 0x07 | 1 | flags | bit 0 = Debug section present |
| 0x08 | 2 | header_size | `32` |
| 0x0A | 2 | section_count | number of directory entries |
| 0x0C | 4 | file_size | total bytes in file |
| 0x10 | 4 | directory_offset | absolute file offset |
| 0x14 | 4 | payload_crc32 | CRC-32/IEEE of bytes `[32, file_size)` |
| 0x18 | 4 | ir_version | `(ir_major << 16) | ir_minor` |
| 0x1C | 4 | reserved | must be zero |

A reader rejects unknown major versions. A v1.0 reader also rejects a newer
minor version because instruction and record semantics may have changed.

## 4. Section directory

The directory is normally emitted at the end of the file. Each entry is exactly
16 bytes:

| Offset | Size | Field |
|---:|---:|---|
| +0 | 2 | section_kind |
| +2 | 2 | section_flags |
| +4 | 4 | section_offset |
| +8 | 4 | section_size |
| +12 | 4 | item_count |

Section flag bit 0 means **critical**.

- Unknown critical section: loader rejects the module.
- Unknown non-critical section: loader may skip it.

Section ranges must be inside the file, 4-byte aligned, non-overlapping, and may
not overlap the section directory.

### 4.1 Section kinds

| ID | Section | Critical in v1 |
|---:|---|---|
| 1 | Strings | yes |
| 2 | Types | yes |
| 3 | Constants | yes |
| 4 | Globals | yes |
| 5 | Externs | yes |
| 6 | FunctionDefs | yes |
| 7 | FunctionCode | yes |
| 8 | Databases | yes |
| 9 | Schemas | yes |
| 10 | Tables | yes |
| 11 | Fields | yes |
| 12 | DbPlans | yes |
| 13 | Debug | no |
| 14 | Public Contract (1.1 and 1.2) | yes |

IDs in tables are implicit: record index 0 is ID 0, record index 1 is ID 1, etc.
This avoids serializing redundant `id` fields.

## 5. Integer encoding

### 5.1 ULEB128

Non-negative indexes, counts, references, and most integer metadata use ULEB128.
Values below 128 occupy one byte.

### 5.2 SLEB128

Signed integer constants use SLEB128.

### 5.3 Optional IDs

Optional IDs use an index-plus-one encoding:

```text
0       => absent / invalid
id + 1  => present ID
```

This makes the common absent value a one-byte zero and avoids a fixed sentinel
such as `0xffffffff`.

## 6. String pool

Each Strings record is:

```text
uleb128 byte_length
byte[byte_length] utf8
```

Strings are length-prefixed, not NUL-terminated. Embedded U+0000 is therefore
representable. The writer preserves existing `Module::strings` indexes and may
append deduplicated string-constant payloads to the physical pool.

## 7. Type records

Every type starts with:

```text
u8       TypeKind
opt-id   name_string
uleb128  source_symbol_id
```

Then kind-specific payload follows:

```text
Nullable / Array:  type-id element
Enum:              type-id underlying
Record:            uleb field_count
                   repeated { string-id name, type-id type }
others:            no payload
```

`source_symbol_id` is provenance/debug metadata and is not type identity.

## 8. Constants

Each constant begins with:

```text
type-id type
u8      payload_tag
```

Tags:

| Tag | Payload |
|---:|---|
| 0 | null/monostate |
| 1 | `u8` bool |
| 2 | SLEB128 signed integer |
| 3 | ULEB128 unsigned integer |
| 4 | IEEE-754 binary64, 8 little-endian bytes |
| 5 | string-pool ID decoded as `std::string` |
| 6 | StringId value |

Source `char` constants use tag 3: a Unicode scalar value stored in the IR as
`u64` and encoded as ULEB128. They do not store the quoted source spelling or a
UTF-8 string payload. String constants use decoded UTF-8, including embedded
U+0000 produced by an escape.

## 9. Function definitions and code

Function metadata and executable code are separate sections. Function ID is the
record index in FunctionDefs and the same index selects its record in
FunctionCode.

### 9.1 FunctionDefs

```text
string-id name
type-id   return_type
u8        flags            // bit0 init, bit1 extern
uleb      parameter_count
repeated {
    string-id   parameter_name
    register-id register
    type-id     type
}
uleb      register_count
repeated type-id register_type
block-id  entry_block
```

### 9.2 FunctionCode

```text
uleb block_count
repeated block {
    uleb block_parameter_count
    repeated { register-id, type-id }

    uleb instruction_count
    repeated instruction

    terminator
}
```

Block IDs are implicit dense indexes.

### 9.3 Instruction encoding

```text
u8   opcode
u8   flags            // bit0 = has result
[register-id result, type-id result_type]
uleb operand_count
repeated register-id operand
[uleb reference]      // only for reference-bearing opcodes
[u8 conversion]       // only for Convert
```

`reference` means constant/function/extern/field/global/DbPlan/database ID as
specified by the opcode.

Source spans are not stored in release FunctionCode.

### 9.4 Terminators

Tag values:

```text
1 Branch
2 ConditionalBranch
3 Return
4 Throw
5 Unreachable
```

Branch arguments are serialized explicitly and therefore preserve SSA block
arguments without requiring a separate phi table.

## 10. Schema metadata

Databases, schemas, tables, and fields are separate dense tables with ULEB IDs.
Repeated field/key/index lists are stored inline in their owning table record.

A table contains:

- database and optional schema indexes;
- name and entity type;
- field ID list;
- optional primary key;
- unique keys;
- foreign keys;
- indexes.

A field contains a packed one-byte flag set:

```text
bit0 nullable
bit1 primary
bit2 autoIncrement
bit3 unique
```

## 11. DbIR plans

DbPlans store portable database plans, not SQL text. A runtime can deserialize a
`.indi` module and later select SQLite, MySQL, or another backend.

Each plan stores:

- plan/result mode and result type;
- optional mutation target table;
- parameter types;
- dense DbExpression table;
- source/join table;
- where/group/having/order/skip/take;
- projection;
- distinct bit;
- insert/update assignments.

The projection slot is present for every plan in the v1 layout. INSERT, UPDATE
and DELETE have no result projection, so the writer emits `DbProjectionKind::kRecord`
with a field count of zero for these plans. It must not encode an invalid entity
source ID from a default-initialized projection. SELECT retains its entity,
scalar or record projection. This convention does not change the v1 layout.

DbExpression records use a common prefix:

```text
u8      kind
type-id type
uleb    operand_count
repeated db-expr-id operand
```

Only the payload required by the expression kind follows. For example Column
stores `field-id + source-id`, while Binary stores only its one-byte operator.
This avoids a large fixed union record.

Correlated queries are preserved through `OuterColumn(correlationDepth, ...)`
and `Subquery(DbPlanId)`.

## 12. Debug section

Debug is optional and non-critical. v1 stores one SourceSpan per instruction:

```text
for each function:
    uleb block_count
    for each block:
        uleb instruction_count
        repeated {
            uleb begin_offset
            uleb begin_line
            uleb begin_column
            uleb end_offset
            uleb end_line
            uleb end_column
        }
```

A release writer omits this section. A runtime that does not understand a future
debug encoding can skip an unknown non-critical debug section.

## 12a. Public Contract section (1.1 and 1.2)

INDI 1.1 and 1.2 require a non-empty critical Contract section. INDI 1.0 has no
exports. A reader checks the file minor version before decoding. Debug
stripping preserves the Contract.

The payload starts with a little-endian `u16` schema version equal to the file
minor version. Each entry
then contains, in order:

1. Logical module name (`StringId`, ULEB128).
2. Module version (`u16` major, minor, patch, in that order). Source compilation
   currently defaults to `1.0.0`.
3. Stable public identifier (`StringId`, ULEB128), in the form
   `module.qualified.name.Function`.
4. Local target (`FunctionId`, ULEB128). Only its public identifier is stable
   across recompilation; the target ID is local to this artifact.

The directory `item_count` is the number of entries. One artifact may carry
exports from multiple logical source modules. Public identifiers are unique,
a function can appear only once, and exports from the same logical module must
agree on its version. Targets cannot be `init` or extern. Parameter names,
order, and types and the return type are read from `FunctionDefs` and `Types`;
they are not duplicated. Schema 1 supports scalars (Bool through DateTime),
Nullable of a scalar, and Unit for return types only.

The writer chooses INDI 1.2 with schema 2 when an exported parameter or result
uses an array or named record. Their layout is stored in the existing Types
entries. A public record uses a qualified name and ordered field names and
types. Fields support scalar and nullable scalar types. Arrays carry the
element type, which can be nullable and can itself be an array or named record.
Public signatures allow up to four nested array or record levels. Schema 2 may
also include scalar exports, which retain the same RPC signature as schema 1.
The reader validates that the export types agree with the file minor version.

## 13. Validation requirements

A conforming loader validates before execution:

1. `INDI` magic and supported version;
2. little-endian marker;
3. header/file size agreement;
4. section directory bounds/alignment;
5. no duplicate sections or overlapping ranges;
6. CRC-32/IEEE;
7. unknown critical section rejection;
8. bounded ULEB/SLEB decoding;
9. known v1 enum/opcode tags;
10. complete section consumption;
11. FunctionDefs/FunctionCode count agreement;
12. Debug/function/block/instruction count agreement;
13. the normal Indigo IR `Validator` after reconstruction.

The Runtime must never execute unverified external module bytes.

## 14. Compatibility policy

- Major version change: incompatible container or execution semantics.
- Minor version change: additive evolution that may add known section kinds or
  encodings, but an older reader is not required to execute it.
- Unknown non-critical sections are the escape hatch for tooling/debug metadata.
- New executable opcodes require a format minor/major update; v1.0 never silently
  skips unknown code instructions.

## 15. Deliberately deferred

The following are not part of v1.0:

- section compression;
- cryptographic signatures;
- package/multi-module archive container;
- lazy code paging indexes;
- delta encoding of sorted metadata IDs;
- canonical reordering of all pools/tables;
- >4 GiB single-module files.

These can be added without changing the core IR model.
