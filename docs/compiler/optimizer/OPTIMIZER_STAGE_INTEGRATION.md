# OIR Optimizer Stage — Integration Design

**Document ID:** OC2-OIR-OPTIMIZER-STAGE-001  
**Status:** Stage ID 9 and module ID `0x00010007` are implemented with the Verifier producer allow-list, artifact kind 12, fixed-width config codec and isolated Optimizer DLL. The DLL supports pass ID 0 (identity), pass ID 1 (unsigned constant folding), pass ID 2 (local unsigned absorbing and identical-value identities), pass ID 3 (local unsigned SSA value forwarding), pass ID 4 (local CFG cleanup) and pass ID 5 (dead pure value elimination). The `--o1` host sequence invokes passes in dependency order (1 → 2 → 3 → 4 → 5) and independently verifies each output with the originating SEMANTIC_AST evidence. Pass 5 remaps OIR_MODULE schema 1.7 IDs and runs only for payload-only artifacts. Pass 4 collapses identical-destination branches and selects a destination for a preceding same-block `const.bool` condition (0/1), preserving instruction/value/block IDs; it declines modules with block parameters, edge arguments or runtime-check obligations. `--o2`–`--o4` remain rejected. Pass 4 is validated by cross-platform CI, ASan/UBSan and Valgrind. Pass 1's identical-SSA signed/unsigned integer comparison extension is validated by CI run `50472607128`. Local SSA value forwarding is registered as pass ID 3 and included in the O1 host sequence; its payload-only sidecar gate is conservative and its output is independently verified.  
**Related:** [Pass inventory](OPTIMIZER_PASS_INVENTORY.md), [Optimizer config artifact](../../oir/OIR_OPTIMIZER_CONFIG.md), [OIR Verifier](../../oir/OIR_VERIFIER_SPEC.md), [OCC module ABI](../../abi/OCC_MODULE_ABI.md)

## 1. Existing integration facts

The current C implementation provides the required extension points:

- `OccStageModuleV1` is the shared DLL ABI. The descriptor declares module/stage IDs, accepted artifact kinds, output kind and capabilities. The ABI is version 1.0.
- `OccModuleInvocationV1` already contains a 64-bit `flags` field, but no optimizer-specific bit assignments exist. Do not overload it until the stage-specific encoding is documented and validated.
- `OccModuleLoader` validates the loaded descriptor and requires the output artifact's producer stage to equal the invoked module's stage ID.
- `OirArtifactHeader.producer_stage_id` records the producer; it is not an optimization-pass ID.
- The diagnostics stage enum assigns IDs 1–8 to Lexer, Parser, Semantic, OIR, Codegen, OCC host, OIR Lowering and OIR Verifier. `OCC_STAGE_OIR_OPTIMIZER = 9` is now appended.
- Existing stage module IDs follow the `0x000100NN` family: Parser `0x00010001`, Lexer `0x00010002`, Semantic `0x00010003`, OIR Lowering `0x00010004`, Codegen `0x00010005`, OIR Verifier `0x00010006`. The next sequential module ID `0x00010007` has been allocated to the Optimizer.
- The Verifier now accepts only the explicit registered OIR producers: Lowering and Optimizer. The shared `occ_stage_registry.h` allow-list enforces this. Its output remains stamped `OCC_STAGE_OIR_VERIFY`.
- Codegen currently requires `OCC_STAGE_OIR_VERIFY` as its input producer.
- `OccCompilationOptions.optimization_level` is populated by the CLI. `--o1` is supported; `--o2`–`--o4` are explicitly rejected until their passes exist.
- With no optimization flag, the driver runs Lowering → Verifier → Codegen and does not load the Optimizer. With `--o1`, it runs Lowering → Verifier → Optimizer(pass 1) → Verifier → Optimizer(pass 2) → Verifier → Optimizer(pass 3) → Verifier → Optimizer(pass 4) → Verifier → Optimizer(pass 5) → Verifier → Codegen. The originating SEMANTIC_AST artifact is retained as read-only evidence for each post-pass Verifier invocation. `--stop-after-verify` persists the final verified OIR_MODULE and deliberately skips Codegen.

## 2. Allocated stable identities

Stage ID 9 and module ID `0x00010007` are allocated append-only and implemented in the Optimizer DLL:

| Identity | Allocated value | Rule |
|---|---:|---|
| Diagnostic/stage ID | 9 | Allocated as `OCC_STAGE_OIR_OPTIMIZER`; never renumber 1–8 |
| Module ID | `0x00010007` | Allocated in the Optimizer DLL; continues the existing module family |
| Module name | `occ-oir-optimizer` | Allocated in the Optimizer DLL descriptor |
| Shared library output | `occ_oir_optimizer_stage` | CMake target exists; platform filename follows current stage DLL conventions |

These values are allocated and present in the source tree.

## 3. Required host pipeline

For every selected pass, the host performs this sequence:

1. Lowering emits OIR_MODULE with producer `OCC_STAGE_OIR_LOWERING`.
2. Independent Verifier validates it and emits a verified artifact stamped `OCC_STAGE_OIR_VERIFY`.
3. Optimizer runs exactly one pass on that verified artifact and emits OIR_MODULE stamped `OCC_STAGE_OIR_OPTIMIZER`.
4. Independent Verifier accepts the registered Optimizer producer, validates the rewritten artifact and emits a verified artifact stamped `OCC_STAGE_OIR_VERIFY`.
5. The next pass, if any, consumes only that newly verified artifact.
6. Codegen consumes only the final Verifier-produced artifact.

This host-controlled one-pass-at-a-time design makes the “Verifier after every changed pass” rule enforceable. An optimizer invocation that internally chains several transformations without returning to the host verifier is not permitted in the initial integration.

## 4. Producer acceptance policy

The Verifier's OIR_MODULE producer gate accepts exactly:
- `OCC_STAGE_OIR_LOWERING` for the initial pre-optimization verification;
- `OCC_STAGE_OIR_OPTIMIZER` for a transformed artifact.

This allow-list is implemented in `omnicore-sdk/src/module/occ_stage_registry.h` and consumed by the Verifier.

It must reject:
- `OCC_STAGE_OIR_VERIFY` as an input producer (Verifier output is a host handoff, not a new transformation);
- Codegen, host, parser, semantic or arbitrary stage IDs;
- unknown future IDs until they are explicitly registered.

The Optimizer itself must accept only `OCC_STAGE_OIR_VERIFY` OIR_MODULE input. It must not accept raw Lowering output, invalid/partial artifacts or arbitrary producer IDs. Codegen continues to accept only Verifier output.

The producer-stage policy belongs in a shared stage registry/helper or an explicitly maintained allow-list with positive/negative tests. Avoid scattering numeric literals across modules.

## 5. Optimization profile transport

- CLI accepts at most one of `--o1`, `--o2`, `--o3`, `--o4`; no option means optimizer skipped.
- The host maps the selected option to `OccCompilationOptions.optimization_level`.
- The existing `OccStageDescriptorV1` and `OccModuleInvocationV1` layouts remain unchanged.
- `occ_module_validate_invocation_v1()` currently requires `invocation.flags == 0`. Do not bypass this invariant or repurpose the field without a separately versioned common-ABI change.
- **Selected transport:** a bounded, versioned `OIR_KIND_OPTIMIZER_CONFIG` artifact (append-only artifact kind ID 12). Its schema 1.0 payload carries request version, optimization level, stable pass ID and zero-reserved flags. It is a second input beside the verified OIR_MODULE; its producer must be OCC host, validity/job ID must match, and exactly one config must be supplied.
- The module API artifact-kind allow-list and `valid_artifact_kind()` now recognize kind 12; `test_occ_module_api` covers descriptor/input acceptance. Existing artifact kind IDs and OIR_MODULE payload schemas remain unchanged.
- The host chooses the dependency-ordered pass sequence from the frozen inventory: constant folding (1), local identities (2), local SSA forwarding (3), CFG cleanup (4), then DCE (5). CFG cleanup precedes DCE so a condition made unused by a branch rewrite can be removed in the same O1 run. The DLL executes one requested pass per invocation; it does not choose a different level or reorder host policy.
- Passes 1–5 are architecture-independent transformations and consume no target descriptor. Pass 1 folds eligible unsigned constants, including same-block `bit.shl`/`bit.shr` when both operands are unsigned constants (the shift-count type may differ; counts at or above the left width fold to zero); signed or dynamic shift counts remain unchanged. It also folds comparisons whose two operands reference the exact same SSA integer value: equality/less-or-equal/greater-or-equal become true, while inequality/less-than/greater-than become false, for signed and unsigned integer types; `char` and `rune` are excluded. Pass 2 applies local unsigned absorbing identities and folds identical SSA operands for `x - x` and `x XOR x` to zero; pass 3 forwards later same-block unsigned SSA uses for `x & x`, `x | x`, `x XOR 0`, `x + 0` and `x * 1`, preserving IDs and refusing block parameters, edge arguments, runtime obligations, memory-access references and external sidecars. Pass 4 collapses identical-destination conditional branches and selects the destination for a preceding same-block `const.bool` value (0/1), under a strict no-edge-metadata precondition. Pass 5 removes unused pure, non-trapping SSA definitions with deterministic ID remapping. No target-specific pass is enabled until the target model has a normalized artifact contract.

## 6. Artifact and sidecar ownership

The optimizer reads the complete verified OIR container and writes a complete new container. It must:
- preserve OIR_MODULE schema and all required sections;
- preserve unknown optional sections byte-for-byte;
- rewrite SOURCE_MAP, CONVERSION_MAP and runtime-check obligations when and only when the selected transformation has a complete section-specific mapping rule;
- reject a transformation if it cannot maintain provenance or obligations;
- preserve job identity and validity, and set producer stage to Optimizer;
- never mutate input bytes or retain host-owned buffers after return.

The independent Verifier remains read-only and revalidates the complete artifact, including Semantic cross-artifact provenance where required. The host must provide the original Semantic AST evidence to the Verifier on every post-pass verification until the provenance contract no longer requires it.

## 7. Driver integration points

The active driver work belongs in `omnicore-sdk/src/driver/main.c`:
- keep CLI parsing for the implemented `--o1` profile and reject unimplemented levels;
- set `OccCompilationOptions.optimization_level`;
- add an optimizer DLL path/name beside the existing Lowering and Verifier paths;
- implement the host-controlled ordered pass loop: Verifier → Optimizer(pass 1) → Verifier → Optimizer(pass 2) → Verifier → Optimizer(pass 3) → Verifier → Optimizer(pass 4) → Verifier → Optimizer(pass 5) → Verifier;
- validate every stage descriptor, artifact kind, producer ID, job ID, validity and OIR schema at each handoff;
- pass the same originating Semantic AST artifact to each Verifier invocation;
- skip optimizer loading entirely when no optimization level is selected;
- persist and send Codegen only the final verified artifact.

CMake work belongs in `omnicore-sdk/CMakeLists.txt`: add a distinct shared target, link only the OIR codec/diagnostic/common ABI dependencies it needs, set the standard output directory and add direct DLL invocation tests. Do not add optimizer code to the Verifier or Codegen DLL.

## 8. Verifier integration and test matrix

Positive tests:
- Lowering producer remains accepted.
- Optimizer producer is accepted after the explicit stage registration.
- A no-change pass can return a valid deterministic artifact.
- A changing pass is re-verified before the next pass.
- Codegen accepts the final Verifier-produced artifact.

Negative tests:
- raw Lowering artifact passed directly to Optimizer;
- arbitrary/unknown producer passed to Verifier;
- Verifier-produced artifact incorrectly presented as an optimizer transformation output;
- wrong job ID, invalid/partial validity, unsupported schema or artifact kind;
- changed artifact with stale SOURCE_MAP / CONVERSION_MAP / runtime-check obligation;
- Optimizer output producer ID not matching its descriptor;
- missing post-pass Verifier invocation / rejected post-pass artifact;
- duplicate or conflicting optimization-level CLI flags.

The driver test must prove that no optimizer DLL is loaded for the default unoptimized build and that a failed post-pass Verifier prevents Codegen.

## 9. Future extension gate

The initial Optimizer DLL, common stage ABI integration, producer allow-list, bounded pass configuration and one-pass host/Verifier loop are implemented. Do not enable O2–O4, add transformations that require new analyses, or change the common ABI until:
1. the new pass inventory is reconciled with the current OIR opcode/type/effect contracts;
2. required analysis ownership and invalidation rules are specified;
3. sidecar/provenance remapping is implemented for every affected section;
4. direct positive/negative tests and the host's independent post-pass Verifier gate are ready.

**Completed coding increments:** append stage ID 9 and module ID `0x00010007`; add the shared OIR producer allow-list; update the Verifier to accept Optimizer-produced OIR while rejecting Verifier/arbitrary producer IDs; add artifact kind 12 and the versioned config codec; build a separate no-op Optimizer DLL using the common ABI. Direct positive/negative tests cover producer identity, request envelope, pass rejection, output capacity and section preservation.

**Completed coding increment:** pass 4 local CFG cleanup now collapses identical-destination branches and selects a destination for a preceding same-block `const.bool` condition (0/1). Direct OIR rewrite and independent-Verifier tests pass; CI run `50464706068` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.

**Completed coding increment:** pass 1 folds same-block unsigned constant `bit.shl` and `bit.shr` operations under the documented shift-count contract. Direct tests cover left/right shifts, a count equal to the operand width, and a negative signed count remaining unchanged. CI run `50468396861` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.


## 10. O1 value-forwarding implementation (pass ID 3)

Local SSA value forwarding is implemented as a distinct pass ID 3. It supports the five registered same-block unsigned identities `x & x -> x`, `x | x -> x`, `x XOR 0 -> x`, `x + 0 -> x` and `x * 1 -> x`, only when the source is earlier-defined, has the exact canonical type ID, and the opcode descriptor is PURE and non-trapping. It resolves alias chains, rewrites VALUE references only, and preserves instruction/value/block IDs and the original payload size. It does not delete the redundant definitions; DCE remains separate.

The pass declines non-canonical instruction/operand layouts, unknown opcode shapes, cross-block/non-dominating sources, type mismatch, block parameters, edge arguments, runtime-check obligations, memory-access references and any external sidecar section. The stage wrapper explicitly leaves sidecar-bearing artifacts unchanged until section-specific SSA-reference remappers exist. The host sequence runs pass 3 after pass 2 and before pass 4 CFG cleanup and pass 5 DCE, and invokes the independent Verifier after its output.

## Host O2 orchestration

The host owns cumulative O2 order: Passes 1–5 (O1), then Pass 6 CSE, Pass 7 block-parameter copy propagation, Pass 8 SCCP, and Pass 9 constant branch simplification. After every stage DLL invocation, the host validates the Optimizer artifact envelope, invokes the independent OIR Verifier DLL with the Semantic artifact, validates the Verifier output, and passes only that verified artifact to the next pass. The exact CLI integration test `occ_cli_o2_optimizer_reverifies_every_pass` asserts Pass 1–9 numeric order, verifier-produced final artifact identity, and `--stop-after-verify` preventing Codegen. Exact CI run `50515013428` passed 89 CTests plus Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Host `--o2` is enabled; `--o3` and `--o4` remain disabled.
