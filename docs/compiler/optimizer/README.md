# OIR Optimizer

The optimizer is a separate, optional OIR stage. Its controlling design baseline is the [OIR Optimizer Pass Inventory](OPTIMIZER_PASS_INVENTORY.md).

## Status

- Pass inventory and safety contract: authored.
- Stage ID 9, module ID `0x00010007` and explicit Lowering/Optimizer producer allow-list: implemented.
- Optimizer config artifact kind 12, fixed 16-byte payload codec and OIR envelope writer/reader: implemented.
- Separate `occ_oir_optimizer_stage` DLL: implemented. Pass ID 0 is the identity/no-op integration path; pass ID 1 runs conservative O1 unsigned integer constant folding and safe absorbing identities. The stage ABI test exercises the real pass end-to-end. The driver integration baseline passed Ubuntu, Windows, ASan/UBSan and Valgrind on CI run `50385054180`; macOS remained queued. Later scalar-pass extensions are under a separate CI run.
- Host driver: `--o1` now invokes the Optimizer DLL and independently re-verifies its output using the originating SEMANTIC_AST evidence before Codegen. The end-to-end CLI test passes on Ubuntu and ASan/UBSan; Windows and Valgrind pass; macOS remains queued.
- `--o2` runs cumulative Pass 1–9; `--o3` runs Pass 1–12; `--o4` runs Pass 1–13 with the target-aware scheduler. O4 remains fail-closed until an evidence-complete schema 2.2 CPU scheduling profile is available. Pass 13 currently covers only eight single-instruction 64-bit integer arithmetic/bitwise operations; comparisons remain unchanged until a multi-instruction boolean-lowering model exists.
- Input and output verification: mandatory before the optimizer consumes OIR and after each artifact-changing pass.
- Memory-sensitive optimization: disabled until Semantic ownership/lifetime and alias provenance are represented and independently verified.
- ZONE 64-byte alignment: candidate policy only; not a cache-placement or L2/L3 residency guarantee.

## O4 target-aware scheduling

- [O4 Resource Eligibility Model](O4_RESOURCE_ELIGIBILITY_MODEL.md)
- [O4 Target Profile Handoff](O4_TARGET_PROFILE_HANDOFF_DESIGN.md)
- [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md)
- [Kaby Lake Shared Core Evidence](O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md)
- [i7-7700 Profile Evidence](O4_I7_7700_PROFILE_EVIDENCE.md)
- [i5-7300HQ Profile Evidence](O4_I5_7300HQ_PROFILE_EVIDENCE.md)

## Existing design notes

The following documents are retained as historical or exploratory notes. They are not proof that the described techniques are implemented or approved:

- [AST optimization strategies](ast-optimization-strategies.md)
- [Compile-time format conversion](compile-time-format-conversion.md)
- [Deterministic OIR optimization techniques](oir-deterministic-optimization-techniques.md)
- [Register spilling optimization](register-spilling-optimization.md)
- [SSA and register allocation](ssa-and-register-allocation.md)

The pass inventory is authoritative when an older note makes a conflicting or stronger claim.
