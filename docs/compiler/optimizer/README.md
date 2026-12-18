# OIR Optimizer

The optimizer is a separate, optional OIR stage. Its controlling design baseline is the [OIR Optimizer Pass Inventory](OPTIMIZER_PASS_INVENTORY.md).

## Status

- Pass inventory and safety contract: authored; implementation has not started.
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
