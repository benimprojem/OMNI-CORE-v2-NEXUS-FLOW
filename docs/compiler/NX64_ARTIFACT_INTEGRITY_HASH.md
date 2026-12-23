# NX64 Artifact Integrity Hash

**Document ID:** OC2-NX64-INTEGRITY-001  
**Version:** 1.0.00  
**Status:** Normative design; binary header and Codegen implementation pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

Every finalized NX64 application artifact carries a cryptographic digest that allows an independent application to detect accidental corruption or post-generation modification. The digest is part of the NX64 binary header, not an external sidecar and not a user-supplied build setting.

The initial algorithm is **SHA-256**. The digest is exactly 32 bytes. The header must identify the algorithm explicitly with a stable numeric algorithm ID; consumers must reject unknown IDs rather than guessing.

## 2. Canonical hash procedure

The digest covers the complete final NX64 file byte sequence, including the fixed-width header, code, data, tables, and any embedded metadata.

To avoid a self-referential digest:

1. Codegen/linker completes all code/data emission, layout, relocation/fixup processing, and header fields other than the digest.
2. The 32-byte digest field is treated as 32 zero bytes.
3. SHA-256 is computed over the complete file from byte offset zero through the final byte.
4. Codegen writes the resulting 32-byte digest into the reserved header field.
5. No byte in the artifact may be changed after this finalization step. Any later transformation must restart finalization and recompute the digest.

The independent verifier performs the same operation on the received file: read the declared header schema and algorithm ID, copy/stream the file while substituting zero bytes for the digest field, compute SHA-256, and compare all 32 bytes using a constant-time comparison where practical.

The header contract must define a fixed digest offset/size for each header schema, reject overlapping/out-of-range fields, and require reserved/padding bytes to be canonical zero. The file length and all section bounds must be validated before hashing or parsing untrusted offsets.

## 3. Pipeline placement

The hash is generated only after the final NX64 artifact is complete. It must not hash the intermediate OIR artifact, assembly text, or a pre-link/pre-relocation image. If a future linker or packager modifies the NX64 bytes, it owns the final hash refresh.

The verifier is a separate utility/library and must not depend on OCC's compiler process or internal C structures. It consumes the published NX64 wire-format specification and independently validates the header, bounds, algorithm ID, and digest. The same verifier can be used after copying an artifact to another machine.

## 4. Security properties and limits

- A digest mismatch detects changed bytes, truncation, and corruption with overwhelming probability.
- SHA-256 does **not** prove who produced the file. An attacker who can modify the file can also recompute an unkeyed digest.
- Authenticity requires a separate digital-signature layer, for example a signature over a domain-separated digest using a trusted public-key identity. Private signing keys must never be embedded in the compiler or artifact.
- Signature format, key distribution, revocation, timestamping, and anti-rollback policy are future security design work; they are not implied by this hash field.
- The digest is an integrity check, not encryption, access control, or a sandbox boundary.

## 5. Compatibility and failure behavior

The digest field and algorithm identifier are mandatory for the first NX64 header schema that formally enables integrity hashing. Older experimental headers, if any, must be versioned distinctly; consumers must not silently interpret an absent or unknown digest as valid. A malformed header, unsupported algorithm, invalid field range, or digest mismatch is a hard verification failure.

The header schema version must be incremented before the field is added to a previously published wire layout. Do not serialize a compiler C struct directly; define explicit fixed-width fields and byte order.

## 6. Implementation sequence

1. Freeze the NX64 header wire layout, field offsets, byte order, and schema-version transition.
2. Implement a bounded C SHA-256 implementation or use a vetted platform-independent C implementation under an explicit license review.
3. Add final-artifact hashing after all Codegen/linker transformations.
4. Implement an independent `nxverify` utility (or standalone verifier library plus CLI) that recomputes the digest without linking OCC internals.
5. Add positive, byte-tamper, truncation, malformed-header, unknown-algorithm, empty/minimum-size, and large-file streaming tests.
6. Later, design optional digital signatures separately; do not treat the digest as a signature.

Build, test, and CI evidence is required before the feature is marked complete.
