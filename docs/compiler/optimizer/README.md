# OIR Optimizer

The optimizer is a separate, optional OIR stage. Its controlling design baseline is the [OIR Optimizer Pass Inventory](OPTIMIZER_PASS_INVENTORY.md).

## Status

- Pass inventory and safety contract: authored.
- Stage ID 9, module ID `0x00010007` and explicit Lowering/Optimizer producer allow-list: implemented.
- Optimizer config artifact kind 12, fixed 16-byte payload codec and OIR envelope writer/reader: implemented.
- Separate `occ_oir_optimizer_stage` DLL: implemented. Pass ID 0 is the identity/no-op integration path; pass ID 1 runs conservative O1 unsigned integer constant folding and safe absorbing identities. The stage ABI test exercises the real pass end-to-end. The driver integration baseline passed Ubuntu, Windows, ASan/UBSan and Valgrind on CI run `50385054180`; macOS remained queued. Later scalar-pass extensions are under a separate CI run.
- Host driver: `--o1` now invokes the Optimizer DLL and independently re-verifies its output using the originating SEMANTIC_AST evidence before Codegen. The end-to-end CLI test passes on Ubuntu and ASan/UBSan; Windows and Valgrind pass; macOS remains queued.
- `--o2`–`--o4` remain explicitly rejected until their pass inventories are implemented.
- Input and output verification: mandatory before the optimizer consumes OIR and after each artifact-changing pass.
- Memory-sensitive optimization: disabled until Semantic ownership/lifetime and alias provenance are represented and independently verified.
- ZONE 64-byte alignment: candidate policy only; not a cache-placement or L2/L3 residency guarantee.

## Existing design notes

The following documents are retained as historical or exploratory notes. They are not proof that the described techniques are implemented or approved:

- [AST optimization strategies](ast-optimization-strategies.md)
- [Compile-time format conversion](compile-time-format-conversion.md)
- [Deterministic OIR optimization techniques](oir-deterministic-optimization-techniques.md)
- [Register spilling optimization](register-spilling-optimization.md)
- [SSA and register allocation](ssa-and-register-allocation.md)

The pass inventory is authoritative when an older note makes a conflicting or stronger claim.
