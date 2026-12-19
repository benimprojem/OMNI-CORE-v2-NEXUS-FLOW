# O2 Copy Propagation — Design Gate

**Document ID:** OC2-OIR-OPTIMIZER-O2-COPY-001  
**Version:** 1.0.00  
**Status:** Design only. Pass ID 7 is reserved; it is not implemented or registered.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

Copy propagation is the next O2 candidate after Pass 6. The current OIR opcode registry has no explicit COPY opcode. An identity CAST is not a valid substitute: CONVERSION_MAP v1 requires identity conversions to have no CAST instruction, while non-identity CAST instructions carry Semantic conversion meaning that must not be erased.

Therefore Pass 7 must not infer copy semantics from arbitrary CAST instructions or introduce a new wire opcode solely to make the pass appear implementable.

## 2. Candidate representation

The first candidate is a trivial block-parameter alias:

- A destination block parameter receives the exact same SSA value on every incoming CFG edge.
- Every incoming edge has a complete, correctly ordered edge-argument record for that parameter.
- The common source value has the exact same canonical OIR type ID as the block parameter.
- The source definition dominates the destination block and every rewritten use.
- The source is not the parameter itself and does not create an alias cycle.

The pass may then redirect later VALUE uses of the block-parameter value to the common source value. It must preserve block parameters, edge arguments, instruction IDs, value IDs, block IDs and definitions. Dead parameter/edge-argument cleanup is not part of Pass 7.

## 3. Required shared CFG analysis

This candidate cannot be implemented safely by scanning local instruction order. It requires predecessor enumeration and a dominance proof.

The shared C11 API now exists:

- `omnicore-sdk/src/oir/oir_cfg_analysis.h`
- `omnicore-sdk/src/oir/oir_cfg_analysis.c`
- `docs/oir/OIR_CFG_ANALYSIS.md`

The independent Verifier has been refactored to consume the shared reachability/dominator implementation after its own structural, opcode, CFG and terminator checks. The module-based builder extracts bounded block ownership, final terminators, branch targets and same-function edges for Optimizer consumers. It does not replace complete Verifier validation. The analysis object owns immutable facts, retains no caller pointers, and exposes reachability and block-dominance queries.

Focused tests cover diamond dominance, unreachable blocks, cross-function edges, invalid dimensions/IDs and module-based forward branches. Exact-commit Windows/Ubuntu/macOS/ASan-UBSan/Valgrind CI remains pending.

Before Pass 7 implementation, the shared API must pass that CI gate and the Optimizer must add explicit instruction-level same-block ordering checks on top of block dominance. The host must still run the independent Verifier after every changed pass output.

## 4. Initial exclusions

Pass 7 returns NO_CHANGE when any prerequisite cannot be proven, including:

- incomplete or ambiguous predecessor/edge-argument coverage;
- mismatched parameter/source type IDs;
- source value not dominating the destination block and all rewritten uses;
- cross-function edges, unsupported terminators, unreachable/exceptional CFG forms not represented by the analysis API;
- runtime-check obligations or payloads;
- external SOURCE_MAP, CONVERSION_MAP, METADATA or unknown sidecars until their value-reference interaction is explicitly covered;
- unknown opcode, operand kind, type form or analysis state.

No cast folding, conversion removal, constant propagation, memory forwarding, alias analysis or instruction deletion is included.

## 5. Tests required

- A block parameter whose every predecessor supplies the same dominating SSA value is forwarded.
- Multiple predecessor edges with different values are not forwarded.
- Missing, duplicate, reordered or malformed edge arguments are rejected or produce no-change.
- Same-type is required; signedness, float family, CHAR/RUNE and hard-type identity must remain exact.
- Source not dominating the destination/use is not forwarded.
- Multiple block parameters and multiple incoming edges preserve all unrelated IDs and records.
- Runtime obligations and sidecars cause no-change.
- Input bytes remain unchanged; output is deterministic and idempotent.
- The independent Verifier accepts every changed output.
- Windows, Ubuntu, macOS, ASan/UBSan and Valgrind pass on the exact commit.

## 6. Enablement gate

Pass ID 7 remains unregistered until the shared CFG analysis API is implemented, independently consumed by the Verifier, and covered by focused tests. O2 remains disabled until the complete O2 pass set and host-controlled Verifier chain are implemented.
