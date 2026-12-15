# NEXUS Flow — String / Char / Rune Contract

**Status:** Normative type decisions; Parser decoding, AST explicit byte payload and Semantic char invariant checks implemented. Parser/AST string-char changes pass all five CI jobs; latest Semantic invariant change awaits CI.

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
- ASTLiteral now carries `string_length` and `rune_value`; AST stream version 9 serializes both while legacy versions 1–8 remain readable. At this increment the length records the exact bytes currently stored (still raw literal spelling for string/char tokens), not yet decoded payload length. Consumers must not infer a future decoded payload length with `strlen`.

## UTF-8 validation

- Source files are UTF-8.
- Reject malformed, overlong, surrogate, out-of-range and truncated UTF-8 sequences.
- Do not silently replace invalid input with U+FFFD during compilation.

## Literal requirements

The frontend separates raw source spelling from decoded payload. Both string and char decoding support `\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0` and exactly two-digit `\\xHH`; unknown escapes are rejected. `char` accepts exactly one decoded byte and rejects raw multibyte UTF-8 source characters. `str` validates the decoded byte sequence as UTF-8; `\\xHH` sequences that create malformed UTF-8 are rejected, while `\\x00` is valid embedded data. Unicode escape syntax is not yet defined or accepted.

Tests must cover ASCII, Turkish and multibyte text, empty strings, embedded NUL, quote/backslash/control escapes, byte escapes, rune scalar boundaries, invalid escapes, malformed UTF-8, multi-byte input rejected as a single-byte `char`, and AST round-trip length preservation.

Rune literal spelling remains undefined and must be frozen in the syntax reference before implementation; undocumented spellings must not be accepted heuristically.

## Implementation sequence

1. [x] Freeze string/char escape grammar (`\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0`, `\\xHH`); rune literal spelling remains an explicit open decision.
2. [x] Add bounded escape decoding and decoded UTF-8 validation at the C Parser/AST boundary.
3. [x] Keep raw source spans in Token; Parser owns decoded AST payload.
4. [x] Extend AST literal storage with explicit byte length and rune scalar field; update binary codec with version 9 and preserve legacy version reads.
5. [x] Decode string/char source spelling into AST-owned byte payload; explicit length preserves embedded NUL; AST debug printing uses that length.
6. [x] Validate parser-produced `char` AST invariants in Semantic: byte length exactly one, numeric value 0–255 and payload byte equality. Numeric conversion/range matrix and rune scalar typing remain open.
7. [x] Add positive, negative, boundary, malformed-input and AST round-trip tests for current string/char forms.
8. Update OIR type registry only after frontend and Semantic contracts are stable.

## Current implementation gap

Lexer distinguishes string and char tokens and enforces the char source boundary. Parser decodes the supported escape set, rejects unknown escapes and validates decoded string payloads as UTF-8. ASTLiteral.string_value stores decoded bytes with explicit string_length; embedded NUL survives AST v9 serialization/deserialization. Numeric literal parsing remains unchanged. Rune literal syntax/decoding, source-wide UTF-8 validation, Unicode escapes, and string indexing/iteration semantics remain open. The decoded string/char regression set passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (run `49562275661`). The subsequent Semantic char-invariant change is awaiting CI.