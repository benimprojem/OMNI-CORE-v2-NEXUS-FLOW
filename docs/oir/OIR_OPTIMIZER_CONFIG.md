# OIR Optimizer Configuration Artifact

**Artifact kind:** `OIR_KIND_OPTIMIZER_CONFIG = 12` (allocated append-only ID)  
**Payload schema:** 1.0  
**Status:** Artifact kind, fixed-width payload codec, complete OIR envelope writer/reader, Optimizer DLL, and initial `--o1` host orchestration implemented; additional pass scheduling remains pending.

## 1. Purpose

The Optimizer receives two independent inputs:
1. a verified OIR_MODULE artifact;
2. one optimizer configuration artifact identifying exactly one requested pass.

This keeps pass policy outside the DLL, preserves the common stage ABI and avoids overloading `OccModuleInvocationV1.flags`, which the current common ABI validator requires to be zero.

## 2. Envelope

The request is a normal OIR container:
- artifact kind: 12 (`OIR_KIND_OPTIMIZER_CONFIG`), registered in `oir.h` and the common module artifact-kind validator;
- payload schema: major 1, minor 0;
- producer stage: `OCC_STAGE_OCC_HOST`;
- validity: `OIR_VALIDITY_VALID`;
- job ID: exactly the active compilation job ID;
- exactly one required `OIR_SECTION_PAYLOAD`, version 1;
- no other sections in schema 1.0.

Unknown required sections, unsupported schema versions, wrong producer, invalid validity or mismatched job identity are rejected.

## 3. Payload v1.0

Exactly 16 bytes, little-endian:

| Offset | Width | Field | Contract |
|---:|---:|---|---|
| 0 | 4 | `request_version` | Must equal 1 |
| 4 | 4 | `optimization_level` | Integer 1–4 |
| 8 | 4 | `pass_id` | Stable pass-registry ID; 0 is identity/no-op, 1 is O1 unsigned integer ADD/SUB/MUL/DIV/REM/BIT_AND/BIT_OR/BIT_XOR/BIT_NOT and unsigned CMP_EQ/CMP_NE/CMP_LT/CMP_LE/CMP_GT/CMP_GE constant folding |
| 12 | 4 | `request_flags` | Must be zero in v1.0 |

The C codec in `oir/oir_optimizer_config.c` implements this exact layout and rejects truncated or extended payloads, nonzero reserved flags, unsupported request versions and levels outside 1–4. Its envelope writer/reader also validates artifact kind, schema, validity, producer, job ID and the single required payload section. The round-trip/boundary test is `test_oir_optimizer_config`. No native C struct is serialized directly.

## 4. Invocation contract

The Optimizer DLL descriptor:
- accepts `OIR_KIND_MODULE` and `OIR_KIND_OPTIMIZER_CONFIG`;
- requires one OIR_MODULE;
- requires exactly two total inputs;
- emits OIR_MODULE;
- declares deterministic, reentrant, stateless and diagnostic-reporting capabilities.

Input order is not semantically significant; the stage identifies artifacts by kind and rejects duplicates or missing kinds. The OIR_MODULE must be valid, match the job ID and have producer `OCC_STAGE_OIR_VERIFY`. The config must be valid, match the job ID and have producer `OCC_STAGE_OCC_HOST`.

The host creates one config artifact for each pass invocation. The initial `--o1` driver path invokes registered pass ID 1 once, then re-verifies the output with the originating SEMANTIC_AST artifact before Codegen. The stage executes exactly the requested registered pass and never selects, reorders or chains passes itself.

## 5. Versioning and compatibility

- Artifact kind 12 is appended; existing kind IDs 1–11 are unchanged.
- The module ABI structures and version remain unchanged.
- The common module artifact-kind validator now recognizes kind 12; direct descriptor/input validation is covered by `test_occ_module_api`.
- Payload schema 1.1 may append fields only through an explicitly versioned layout; schema 1.0 remains readable.
- A pass ID is never reused. Pass removal leaves its ID reserved.
- A level/pass mismatch is rejected, not silently remapped.

## 6. Initial no-op integration request

Pass ID 0 is reserved for identity/integration tests. It copies OIR_MODULE sections without changing payload or sidecars and changes only the container producer stage to `OCC_STAGE_OIR_OPTIMIZER`.

Pass ID 1 is the first production transformation: conservative unsigned integer constant folding for 8/16/32/64-bit ADD/SUB/MUL/DIV/REM/BIT_AND/BIT_OR/BIT_XOR/BIT_NOT and unsigned comparison operations in the same block, where operands are earlier constants and the result is exactly representable, plus safe one-constant absorbing identities (`x * 0`, `x & 0`, `x | all_ones`, `x % 1`) that leave the other SSA definition intact; and unsigned integer comparisons that fold to `CONST_BOOL`; and unary unsigned BIT_NOT folding. The scalar pass and DLL-level end-to-end tests cover this subset. It preserves instruction IDs, result SSA IDs and sidecar sections. It does not implement the complete O1 profile.

The independent Verifier must accept every changed output and re-emit a Verifier-produced artifact before the host may invoke another pass or Codegen. The host-side `--o1` pass orchestration is implemented. Further pass scheduling is added only as new passes become available.
