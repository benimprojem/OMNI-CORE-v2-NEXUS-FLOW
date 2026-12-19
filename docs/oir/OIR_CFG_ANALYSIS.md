# OIR CFG Analysis API

**Document ID:** OC2-OIR-CFG-ANALYSIS-001  
**Version:** 1.0.00  
**Status:** Implemented and validated. CI run `50495927386` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).  
**Scope:** Shared C11 reachability and block-dominance analysis for OIR consumers.

## 1. Responsibility boundary

The CFG analysis API provides immutable, invocation-local reachability and block-dominance facts. It is shared by the independent OIR Verifier and Optimizer.

It is not a replacement for the independent Verifier. It does not prove type correctness, SSA use correctness, block-parameter/edge-argument completeness, runtime-check obligations, memory/effect contracts, source maps or conversion provenance. An Optimizer must consume only an artifact already accepted by the independent Verifier and must submit every changed artifact for independent verification again.

## 2. Public interface

Header: `omnicore-sdk/src/oir/oir_cfg_analysis.h`  
Implementation: `omnicore-sdk/src/oir/oir_cfg_analysis.c`  
Library: `occ_oir_cfg_analysis`

The API exposes:

- `oir_cfg_analysis_create`: constructs facts from caller-supplied, already validated block ownership, function entry and predecessor tables.
- `oir_cfg_analysis_create_from_module`: extracts bounded CFG facts from an `OirModuleView`; it is a CFG extractor, not a complete verifier.
- `oir_cfg_analysis_is_reachable`: queries entry reachability for a one-based block ID.
- `oir_cfg_analysis_block_dominates`: queries whether one block dominates another.
- `oir_cfg_analysis_destroy`: releases the analysis object; NULL is accepted.

The returned analysis object owns its result arrays and does not retain pointers to the input module or tables. Input storage may be released after successful creation. Query operations are read-only and can be used concurrently while the object remains alive.

## 3. Table contract

All block and function IDs are one-based. Index zero in caller tables is unused.

`OirCfgAnalysisInput` contains:

- `block_function[block_count + 1]`: owning function ID for each block.
- `entry_block[function_count + 1]`: entry block ID for each function.
- `predecessors[(block_count + 1) * predecessor_words]`: row-major bit matrix. Row B contains predecessor block IDs of B.
- `predecessor_words` must equal `ceil((block_count + 1) / 64)`.

The constructor rejects missing pointers, zero or excessive dimensions, invalid ownership/entry IDs, and cross-function predecessor edges. The current maximum is 8192 blocks. Allocation and dimension failures return an OIR status and never publish a partial result.

## 4. Analysis semantics

Reachability is computed from each function entry using a bounded reverse-adjacency BFS over the predecessor matrix. Dominators are then computed by the standard iterative predecessor-intersection fixed point.

- The entry block dominates itself.
- Every reachable block is dominated by its entry block.
- An unreachable block is modeled as dominating itself only; it cannot dominate a reachable block.
- Cross-function dominance is always false.
- The analysis is deterministic for identical input tables.

The result is immutable. Callers must destroy it exactly once after all queries complete.

## 5. OIR module extraction

`oir_cfg_analysis_create_from_module` validates bounded block/instruction coverage, one final registered terminator per block, branch target operand kinds/ranges, conditional-branch condition value references, and same-function CFG edges. It then delegates to the same table-based analysis implementation.

This extractor intentionally does not repeat the Verifier's complete checks. It must not be used to bless unverified OIR. Unknown terminators, malformed ranges, unsupported terminator forms and cross-function edges fail closed.

## 6. Integration

The Verifier retains ownership of semantic/structural validation and diagnostic reporting. After its opcode, CFG and terminator checks have succeeded, it invokes the shared analysis API and consumes the resulting reachability/dominator facts for SSA-use validation and later runtime-check validation.

The Optimizer may use `create_from_module` only after independent Verifier acceptance. It must still run the independent Verifier after every pass that changes an artifact.

## 7. Tests and completion

The focused C test covers:

- diamond-graph dominance;
- entry reachability;
- unreachable-block semantics;
- invalid query IDs;
- cross-function predecessor rejection;
- invalid matrix dimensions;
- module-based forward-branch extraction.

The API is not considered integration-complete until Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI pass on the exact final commit.
