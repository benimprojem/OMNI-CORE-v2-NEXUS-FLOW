# NEXUS Flow — String / Char / Rune Contract

**Status:** Normative `str`/`char`/`rune` model. Rune literals, Unicode escapes, explicit scalar casts, byte indexing/iteration and read-only string-byte semantics are covered by CI run `49615054511`. The public AST string-view borrowed-lifetime/copy-out API and independent C consumer ownership regression passed CI run `49652580511` (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; all five jobs passed). Runtime checked-conversion and bounds-fault representation remain open.

## Canonical types

- `str` is a UTF-8 byte sequence.
- `char` is exactly one byte, unsigned, in the range 0–255.
- `rune` is one Unicode scalar value: U+0000–U+D7FF or U+E000–U+10FFFF.
- UTF-16 surrogate values U+D800–U+DFFF are invalid runes.
- A multibyte UTF-8 source character is not one `char`; it is one `rune` and multiple bytes in `str`.

## Explicit scalar conversions

- `char` and `rune` are distinct scalar-integer types, not arithmetic types. They do not participate in implicit numeric promotion or ordinary arithmetic.
- Conversions are explicit with `cast(value, type)` only. Implicit assignment, argument passing or return conversion between `char`, `rune` and integer types is not permitted.
- `char` to an integer supplies its unsigned byte value; `rune` to an integer supplies its Unicode scalar numeric value. The destination integer's signedness/width and the language's ordinary explicit numeric narrowing rules still apply.
- Integer to `char` is a checked conversion and is valid only for 0–255. Integer to `rune` is checked and valid only for U+0000–U+D7FF or U+E000–U+10FFFF.
- `char` to `rune` preserves the numeric value as U+0000–U+00FF. `rune` to `char` is checked and valid only when the scalar is at most U+00FF.
- Floating-point conversions to or from `char`/`rune` are not part of this scalar conversion contract.
- Semantic rejects out-of-range conversions when the source is a compile-time constant. A value known only at runtime requires a checked conversion operation; its runtime failure representation is an OIR contract item and must be settled before Codegen. The Semantic conversion record preserves the source and destination types.

## Length and indexing

Byte length, Unicode scalar count and grapheme count are distinct quantities. String storage length is byte length. Core `len(str)` returns UTF-8 byte length; `str[index]` uses a zero-based byte offset and yields a read-only `byte`; in-place writes through string indexing are rejected to preserve UTF-8 validity. Semantic rejects negative indexes and indexes outside the byte length when the string literal length is statically known. A runtime-computed index must be bounds-checked before memory access; the OIR contract must preserve this check. `loop(item in text)` likewise iterates bytes and infers `item` as `byte`. These operations do not promise Unicode-scalar or grapheme indexing. Scalar-aware iteration/counting and grapheme segmentation require an explicit String API and are not silently substituted for byte operations. Slicing is not defined by this contract; any future slice returning `str` must preserve UTF-8 validity and explicit byte length.

## Storage

- String payloads use a byte pointer plus explicit byte length.
- Embedded NUL is valid string data and does not terminate the logical string.
- NUL-terminated C strings are permitted only at documented interoperability boundaries.
- ASTLiteral carries `string_length` and `rune_value`; AST stream version 9 serializes both while legacy versions 1–8 remain readable. `string_value` owns the decoded literal payload and `string_length` is its exact byte length, including embedded NUL. Consumers must not substitute `strlen` for the explicit length.

## C API boundaries

- Parser source entry points use a byte pointer plus explicit `size_t` length; the source is not required to be NUL-terminated.
- Token source offsets/spans are byte-based, not Unicode scalar or grapheme positions.
- AST string payloads are owned byte buffers paired with authoritative `string_length`. `ast_literal_string_view()` exposes them as a read-only `ASTStringView` (pointer plus explicit byte length); the view is borrowed and valid only while the owning AST remains alive. It must not be freed or retained after `ast_destroy()`. A consumer that needs a longer lifetime must copy exactly `length` bytes into memory it owns. Embedded NUL bytes are preserved. C consumers must use the length and must not call `strlen` to determine the language string length.
- A C API accepting a language `str` must expose pointer-plus-length semantics and document buffer ownership/lifetime. A NUL-terminated `const char*` is not a valid general-purpose `str` ABI.
- Passing a `str` with embedded NUL to a legacy NUL-terminated API requires an explicit interoperability conversion; that conversion must reject embedded NUL unless its API contract explicitly defines a lossless alternative.
- File names, filesystem paths and other host-C parameters may remain NUL-terminated where their API contract says so; they are not Nexus `str` values.
- `wchar_t` is never the language encoding contract. Platform-specific UTF-16/UTF-32 adaptation belongs in an explicit interoperability/String module.

## UTF-8 validation

- The complete source file is UTF-8, including comments and source regions ignored by the Lexer.
- Parser input validation rejects malformed, overlong, surrogate, out-of-range and truncated UTF-8 sequences before parsing; the diagnostic points to the offending source byte.
- Decoded `str` payloads are independently validated as UTF-8. `char` payloads are bytes and are not required to form UTF-8 by themselves.
- Do not silently replace invalid input with U+FFFD during compilation.

## Literal requirements

The frontend separates raw source spelling from decoded payload. String/char decoding supports `\\`, `\'`, `\"`, `\n`, `\r`, `\t`, `\0` and exactly two-digit `\xHH`; unknown escapes are rejected. `char` accepts exactly one decoded byte and rejects raw multibyte UTF-8 source characters. `str` validates the decoded byte sequence as UTF-8; `\xHH` sequences that create malformed UTF-8 are rejected, while `\x00` is valid embedded data. Strings and rune literals additionally support `\u{H...}` with one to six hexadecimal digits. The escape must resolve to a Unicode scalar value; surrogates and values above U+10FFFF are rejected. In `str`, the scalar is encoded into UTF-8 bytes. `r'…'` contains exactly one scalar; raw UTF-8 and `\u{...}` spellings are accepted. `char` remains byte-only and does not accept `\u{...}`.

Tests cover ASCII, Turkish and multibyte text, empty strings, embedded NUL, quote/backslash/control escapes, byte escapes, rune scalar boundaries, invalid escapes, malformed UTF-8, multi-byte input rejected as a single-byte `char`, and AST round-trip length preservation. Rune tests include U+0000, U+10FFFF, surrogate rejection, out-of-range rejection, empty/multiple-scalar rejection and malformed Unicode escapes.

## Implementation sequence

1. [x] Freeze string/char escape grammar (`\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0`, `\\xHH`) and rune spelling (`r'…'`) / Unicode scalar escape (`\\u{...}`).
2. [x] Add bounded escape decoding and decoded UTF-8 validation at the C Parser/AST boundary.
3. [x] Keep raw source spans in Token; Parser owns decoded AST payload.
4. [x] Extend AST literal storage with explicit byte length and rune scalar field; update binary codec with version 9 and preserve legacy version reads.
5. [x] Decode string/char source spelling into AST-owned byte payload; explicit length preserves embedded NUL; AST debug printing uses that length.
6. [x] Validate parser-produced `char` AST invariants in Semantic: byte length exactly one, numeric value 0–255 and payload byte equality.
7. [x] Validate complete source UTF-8 before parsing, including comments; test malformed lead/continuation bytes, byte-based diagnostic positions and valid Turkish source comments.
8. [x] Validate rune AST invariants in Semantic and run the expanded rune/string Unicode escape matrix across all CI platforms (CI `49615054511`, all five jobs passed).
9. [x] Finish CI verification for explicit char/rune integer conversions; define string byte/scalar indexing and iteration units (CI `49615054511`, all five jobs passed; runtime fault representation remains an OIR contract item).
10. [x] Verify public AST C API `ASTStringView` borrowed lifetime/copy-out and independent C consumer ownership (CI `49652580511`, all five jobs passed). The test uses a separate C translation unit and public headers; it does not claim dynamic DLL loading.
11. [ ] Define Semantic runtime-check requirements for checked scalar conversions and dynamic string byte indexing before changing OIR schemas or lowering.

## Current implementation status

Lexer now recognizes `r'…'` as an append-only `TOKEN_RUNE`. Parser decodes raw UTF-8 rune literals and `\\u{...}` scalar escapes, stores the scalar in `ASTLiteral.rune_value`, encodes rune/string Unicode escapes as UTF-8 payload, and rejects invalid scalar values. AST stream v9 already carries `rune_value`; no stream version bump was needed. Semantic validates the rune scalar and its exact UTF-8 payload. The expanded regression suite passed CI run `49615054511`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all succeeded. Semantic now supports explicit char/rune-integer casts with compile-time scalar range checks, byte-oriented string indexing/foreach, known literal byte bounds and read-only byte access. The expanded CI matrix passed in run `49615054511` (5/5 jobs). Remaining work: define the Semantic runtime-check requirements and eventual OIR fault representation for runtime-known checked conversions and runtime byte-index bounds checks. The AST string-view C API ownership/lifetime path and independent C consumer regression passed CI `49652580511` (5/5 jobs). Rune/grapheme iteration and slicing remain explicit future String API design work, not implicit core behavior.

## Optional encoded-string module — reserved design

`str` remains UTF-8 in the language core. UTF-16/UTF-32 support is not a required OCC core type and may later live in an optional String module or interoperability library.

Reserved proposals only (not implemented and not currently valid source syntax): `str16`, `str32`, `to_utf16`, `to_utf32`, `from_utf16` and `from_utf32`. If introduced, `str16` length is measured in 16-bit code units and must validate surrogate pairs; `str32` length is measured in 32-bit code units and every value must be a Unicode scalar. Conversions must be explicit, length-aware and must not depend on platform `wchar_t` or perform hidden implicit conversions/allocations. Revisit this design when the optional String module is planned; do not add these names to the core type registry now.
