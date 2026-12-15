# NEXUS Flow — String / Char / Rune Contract

**Status:** Normative type decisions; Parser decoding, AST explicit byte payload, Semantic char invariants and source-wide UTF-8 validation implemented. CI run `49590637988` passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.

## Canonical types

- `str` is a UTF-8 byte sequence.
- `char` is exactly one byte, unsigned, in the range 0–255.
- `rune` is one Unicode scalar value: U+0000–U+D7FF or U+E000–U+10FFFF.
- UTF-16 surrogate values U+D800–U+DFFF are invalid runes.
- A multibyte UTF-8 source character is not one `char`; it is one `rune` and multiple bytes in `str`.

## Length and indexing

Byte length, Unicode scalar count and grapheme count are distinct quantities. String storage length is byte length. Every indexing/counting API must state its unit explicitly.

## Storage

- String payloads use a byte pointer plus explicit byte length.
- Embedded NUL is valid string data and does not terminate the logical string.
- NUL-terminated C strings are permitted only at documented interoperability boundaries.
- ASTLiteral carries `string_length` and `rune_value`; AST stream version 9 serializes both while legacy versions 1–8 remain readable. `string_value` owns the decoded literal payload and `string_length` is its exact byte length, including embedded NUL. Consumers must not substitute `strlen` for the explicit length.

## UTF-8 validation

- The complete source file is UTF-8, including comments and source regions ignored by the Lexer.
- Parser input validation rejects malformed, overlong, surrogate, out-of-range and truncated UTF-8 sequences before parsing; the diagnostic points to the offending source byte.
- Decoded `str` payloads are independently validated as UTF-8. `char` payloads are bytes and are not required to form UTF-8 by themselves.
- Do not silently replace invalid input with U+FFFD during compilation.

## Literal requirements

The frontend separates raw source spelling from decoded payload. Both string and char decoding support `\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0` and exactly two-digit `\\xHH`; unknown escapes are rejected. `char` accepts exactly one decoded byte and rejects raw multibyte UTF-8 source characters. `str` validates the decoded byte sequence as UTF-8; `\\xHH` sequences that create malformed UTF-8 are rejected, while `\\x00` is valid embedded data. Unicode escape syntax is not yet defined or accepted.

Tests must cover ASCII, Turkish and multibyte text, empty strings, embedded NUL, quote/backslash/control escapes, byte escapes, rune scalar boundaries, invalid escapes, malformed UTF-8, multi-byte input rejected as a single-byte `char`, and AST round-trip length preservation.

Rune literal spelling and Unicode escape grammar remain undefined. They must be frozen in the syntax reference before implementation; undocumented spellings must not be accepted heuristically.

## Implementation sequence

1. [x] Freeze string/char escape grammar (`\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0`, `\\xHH`); rune literal spelling remains an explicit open decision.
2. [x] Add bounded escape decoding and decoded UTF-8 validation at the C Parser/AST boundary.
3. [x] Keep raw source spans in Token; Parser owns decoded AST payload.
4. [x] Extend AST literal storage with explicit byte length and rune scalar field; update binary codec with version 9 and preserve legacy version reads.
5. [x] Decode string/char source spelling into AST-owned byte payload; explicit length preserves embedded NUL; AST debug printing uses that length.
6. [x] Validate parser-produced `char` AST invariants in Semantic: byte length exactly one, numeric value 0–255 and payload byte equality.
7. [x] Validate complete source UTF-8 before parsing, including comments; test malformed lead/continuation bytes, byte-based diagnostic positions and valid Turkish source comments.
8. [x] Add positive, negative, boundary, malformed-input and AST round-trip tests for current string/char forms.
9. Update OIR type registry only after frontend and Semantic contracts are stable.

## Current implementation gap

Lexer distinguishes string and char tokens and enforces the char source boundary. Parser validates the complete source as UTF-8 before lexing, including comments, and reports the offending byte location. It decodes the supported string/char escape set, rejects unknown escapes and independently validates decoded string payloads as UTF-8. ASTLiteral.string_value stores decoded bytes with explicit string_length; embedded NUL survives AST v9 serialization/deserialization. Semantic validates parser-produced char byte length/value/payload invariants. CI run `49590637988` passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Rune literal syntax/decoding, Unicode escapes, char/rune numeric conversion, string indexing/iteration and external API boundary rules remain open.