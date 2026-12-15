# NEXUS Flow — String / Char / Rune Contract

**Status:** Normative type decisions; frontend implementation pending.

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
- AST ownership and serialization must preserve the explicit payload length; consumers must not infer logical length with `strlen`.

## UTF-8 validation

- Source files are UTF-8.
- Reject malformed, overlong, surrogate, out-of-range and truncated UTF-8 sequences.
- Do not silently replace invalid input with U+FFFD during compilation.

## Literal requirements

The frontend must separate raw source spelling from decoded payload. The initial Lexer contract for `char` accepts raw single-byte ASCII and the escapes `\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0` and exactly two-digit `\\xHH`. Unknown escapes and multi-byte UTF-8 source characters are rejected as `char`. This is lexical validation only; decoding the byte value into the AST/Semantic representation remains pending.

Tests must cover ASCII, Turkish and multibyte text, empty strings, embedded NUL, quote/backslash/control escapes, byte escapes, rune scalar boundaries, invalid escapes, malformed UTF-8, multi-byte input rejected as a single-byte `char`, and AST round-trip length preservation.

Rune literal spelling and the exact escape grammar must be frozen in the syntax reference before parser implementation; undocumented spellings must not be accepted heuristically.

## Implementation sequence

1. Freeze escape grammar and rune literal spelling.
2. Add bounded UTF-8 and escape decoding in the C Lexer.
3. Extend Token with decoded payload metadata while preserving source spans and existing token ordinals.
4. Extend AST literal storage with explicit byte length and rune scalar value; update lifecycle, printer and binary codec together.
5. Update Semantic typing and conversion/range checks.
6. Add positive, negative, boundary, malformed-input and round-trip tests.
7. Update OIR type registry only after frontend and Semantic contracts are stable.

## Current implementation gap

The current Lexer distinguishes string and char tokens but does not decode escapes. The Parser copies the quoted source slice into ASTLiteral.string_value; ASTLiteral has no explicit byte-length field. The implementation therefore does not yet satisfy this contract.