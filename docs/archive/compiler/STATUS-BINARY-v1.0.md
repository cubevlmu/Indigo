# INDI Binary Module Status — v1.0

## Implemented

- `INDI` fixed magic
- 32-byte fixed header
- format version 1.0
- little-endian container
- 32-bit outer offsets/sizes (<4 GiB per module)
- 16-byte section directory entries
- critical/non-critical section semantics
- ULEB128 / SLEB128 codecs
- index+1 optional ID encoding
- UTF-8 length-prefixed string pool
- Types
- Constants
- Globals
- Extern functions
- Function metadata
- SSA blocks/instructions/terminators
- Databases / schemas / tables / fields
- DbIR plans including correlated subqueries
- optional instruction SourceSpan Debug section
- CRC-32/IEEE validation
- structural section validation
- unknown critical section rejection
- existing IR Validator executed after decode

## Tests

- binary round-trip
- invalid magic / truncation / CRC / unknown critical section
- release debug stripping vs debug retention
- fixed header and section-directory layout
- complete existing compiler regression suite

Result: **63/63 PASS**.

## Deferred beyond v1.0

- section compression
- cryptographic signatures
- multi-module archive/package container
- >4 GiB module format
- lazy code paging tables
- whole-module canonical ID reordering/delta compression

## Next compiler/runtime stage

Implement the register interpreter/runtime loader directly on verified deserialized `ir::Module`.
