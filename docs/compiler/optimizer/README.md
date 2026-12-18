# OIR Optimizer

The optimizer is a separate, optional OIR stage. Its controlling design baseline is the [OIR Optimizer Pass Inventory](OPTIMIZER_PASS_INVENTORY.md).

## Status

- Pass inventory and safety contract: authored.
- Stage ID 9 and explicit Lowering/Optimizer producer allow-list: implemented; direct Verifier positive/negative tests are in CI.
- Optimizer config artifact kind 12, fixed 16-byte payload codec and OIR envelope writer/reader: implemented; host orchestration and DLL consumption remain pending.
- Optimizer DLL and driver pass loop: not yet implemented.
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
