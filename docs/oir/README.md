# OCC Intermediate Representation

The OIR documentation distinguishes semantic IR rules from the legacy binary container currently used by the SDK.

## Core contracts

- [OIR format](OIR_FORMAT.md)
- [OIR module contract](OIR_MODULE.md)
- [OIR payload schemas](OIR_PAYLOAD_SCHEMAS.md)
- [OIR opcode registry](OIR_OPCODE_REGISTRY.md)
- [OIR token registry](OIR_TOKEN_REGISTRY.md)
- [OIR AST node registry](OIR_AST_NODE_REGISTRY.md)
- [OIR AST codec implementation](OIR_AST_CODEC_IMPLEMENTATION.md)
- [OIR Semantic AST](OIR_SEMANTIC_AST.md)
- [OIR lowering plan](OIR_LOWERING_PLAN.md)
- [Independent verifier specification](OIR_VERIFIER_SPEC.md)

## Historical and implementation references

- [OCC OIR Specification](occ-oir-specification.md) — runtime/task semantics and IR concepts.
- [OIR2 Binary Container Contract](oir-v2-binary-format.md) — exact binary layout and current Writer/Reader validation.
- [Legacy OIR v2 and Target Specification](legacy-oir-v2-target-specification.md) — historical architecture notes.

The OIR2 binary container is not yet the complete serialized representation for newer semantic OIR features such as CFG/SSA metadata and defer-bearing OIR 1.1 artifacts. Do not treat those semantic contracts as implemented by the legacy container.

Numbered MR-OIR tests and control-flow semantics are tracked in the [Multi-Rule Engine specification](../language/multi-rule-engine.md).


- [OIR_MEMORY_EFFECTS.md](OIR_MEMORY_EFFECTS.md) — LOAD/STORE pointer metadata, address spaces, memory ordering and interprocedural effect summary design proposal (not yet frozen).

- [OIR Optimizer Configuration](OIR_OPTIMIZER_CONFIG.md) — versioned pass request artifact (design; not implemented).
