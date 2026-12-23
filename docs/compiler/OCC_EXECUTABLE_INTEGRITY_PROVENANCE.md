# OCC Executable Integrity, Provenance and Publisher Signatures

**Document ID:** OC2-OCC-EXECUTABLE-TRUST-001  
**Version:** 1.0.00  
**Status:** Normative design; executable linker integration and verifier are not implemented.  
**Scope:** OCC-generated executable artifacts only. Nexus OS NX64 format is explicitly out of scope.

## 1. Purpose

OCC-produced executables should carry independently verifiable integrity and provenance information. A recipient must be able to determine:

- whether the executable bytes still match the digest recorded at publication;
- whether the provenance record was signed by a publisher key trusted by the recipient;
- which compiler product/version and build produced the artifact;
- when the build claims to have produced it;
- which target and artifact kind were selected;
- optionally, which organization or publisher released it.

This is an artifact trust feature, not a replacement for OS loader validation, sandboxing, antivirus, or reproducible-build verification.

## 2. Correct pipeline ownership

The digest and signature belong to the **final executable artifact**, not to OIR, assembly text, or an intermediate object file.

The intended pipeline is:

1. Codegen emits target-specific object/code material.
2. The linker resolves symbols, relocations, sections, imports/exports and final layout.
3. Any post-link transformation (strip, signing-related section insertion, packaging, compression or resource update) is completed.
4. The final artifact integrity metadata is populated and signed.
5. No subsequent tool may modify covered executable bytes. If a post-link tool must modify them, it must re-run finalization and signing with an authorized publisher key.

The linker is the natural integration point because it owns final layout and relocation. If signing is a separate release step, that step must own the finalization contract and run after every byte-changing transformation. The current OCC tree does not yet provide a completed general executable linker pipeline; this design does not claim otherwise.

## 3. Artifact metadata

The executable format's native metadata mechanism should be used where practical (for example, a dedicated read-only section or platform-native signing structure). Do not invent a new executable container merely to hold this information. If the target format cannot safely carry an embedded record, use a detached signed provenance manifest bound to the executable digest.

The canonical provenance record should contain:

- record schema/version and canonical encoding;
- digest algorithm identifier and executable digest;
- signature algorithm identifier and signature;
- OCC product name and exact compiler version;
- OCC build identifier and, when available, source revision/commit;
- build timestamp in UTC RFC 3339 form;
- target triple/target profile and artifact kind;
- optional publisher display name and legal organization name;
- stable publisher/key identifier and public-key fingerprint;
- optional build invocation/profile identifiers that do not disclose secrets.

Company/publisher fields are optional descriptive claims. Their presence alone proves nothing. They become authenticated claims only when covered by a valid signature and associated with a trusted publisher key.

Do not store passwords, private keys, access tokens, local usernames, absolute source paths, or other machine-specific secrets in the artifact.

## 4. Digest and signature construction

Initial digest algorithm: **SHA-256** (32-byte digest). Initial signature algorithm candidate: **Ed25519**. The algorithm IDs and exact canonical encoding must be frozen in the wire-format specification before implementation; unknown IDs must fail closed.

To avoid self-reference, the canonical digest calculation treats the digest and signature byte ranges in the embedded integrity record as zero bytes. All other final executable bytes, including the non-signature provenance fields and section layout, are covered. If a platform-native signature format defines a different canonical hashing rule, its published format rules take precedence and the OCC verifier must implement those exact rules rather than layering a conflicting custom digest.

After writing the digest, the signer signs a domain-separated canonical message containing the record schema, digest algorithm ID, digest, compiler/build identity, timestamp, target, artifact kind and publisher identity. The signature bytes themselves are excluded/zeroed from that signed message. This binds the provenance claims to the executable digest.

The verifier must:
1. validate the executable container and all section/range bounds before trusting offsets;
2. locate exactly one supported integrity record;
3. reject malformed, duplicate, overlapping, truncated or unknown-version records;
4. recompute the executable digest using the specified zero-range rule;
5. compare the digest;
6. verify the signature over the canonical signed message;
7. resolve the key identifier against the recipient's trust policy.

A valid digest with an invalid/untrusted signature means the bytes match the record, but the producer is not authenticated. A valid signature from an untrusted key is not automatically trusted.

## 5. Key custody, publisher identity and timestamps

- Private signing keys must never be embedded in OCC, its DLLs, source repository, target profile, project configuration or output executable.
- Signing should use an external OS key store, HSM, hardware token or protected release-signing service. Key access must be explicit and auditable.
- Development builds may be unsigned or use a clearly marked development key; they must not masquerade as official OCC releases.
- Publisher organization data is optional and supplied by a controlled release identity, not inferred from a local machine.
- A build timestamp is a signed publisher assertion, not independent proof of wall-clock time. Trusted timestamp-authority integration can be added later.
- Key rotation, revocation, compromise response, trust-root distribution and anti-rollback policy require a separate operational policy.

## 6. Reproducible builds

Embedding a wall-clock timestamp or publisher-specific signature makes byte-for-byte reproducibility harder. Keep the unsigned build payload deterministic where possible. Define a reproducible-build mode that obtains time from an explicit reproducible-build epoch (such as SOURCE_DATE_EPOCH) or omits volatile provenance fields from the deterministic artifact and places them in a detached signed manifest. Never silently substitute the current time when deterministic mode is requested.

## 7. Independent verification utility

Provide a separate C utility/library (working name `occ-verify`) that can run on a machine without OCC installed. It must validate the executable format, digest, signature, provenance record and configured publisher trust roots. It must not link OCC compiler internals or trust metadata merely because it is embedded in the file.

The utility should report distinct outcomes:
- malformed/unsupported artifact;
- digest mismatch or corruption;
- digest valid but unsigned;
- signature invalid;
- signature valid but publisher key untrusted/revoked;
- signature and publisher trust valid;
- trusted timestamp absent/present where supported.

## 8. Implementation order and completion gate

1. Finish and document the target executable/object/linker format ownership; do not assume Nexus OS NX64.
2. Select the per-format metadata mechanism and freeze canonical record encoding, byte ranges, algorithm IDs and versioning.
3. Add SHA-256 and the canonical final-artifact digest routine in C.
4. Add Ed25519 signing through a vetted, license-compatible crypto provider and protected external key interface; do not roll custom cryptography.
5. Integrate finalization after linker and every byte-changing post-link step.
6. Implement independent `occ-verify` and trust-store configuration.
7. Add tests for post-link byte tampering, digest mismatch, signature tampering, unknown algorithms/versions, malformed offsets, truncation, unsigned builds, untrusted/revoked keys, key rotation, large files and reproducible mode.
8. Keep signing optional for local development if no trusted key is configured, but release policy must be able to require a trusted signature and fail closed.

No implementation is complete until the exact final artifact is verified by the independent utility and the full test matrix passes.
