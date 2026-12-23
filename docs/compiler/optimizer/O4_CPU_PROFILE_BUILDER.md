# O4 CPU Target Profile Builder

**Document ID:** OC2-O4-PROFILE-BUILDER-001  
**Version:** 1.1.00  
**Status:** C schema 2.2 text emitter implemented. Evidence-complete i7-7700 and i5-7300HQ candidate descriptors are populated; canonical parser/validator and runtime integration tests are registered but unrun.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

The O4 profile builder converts an existing schema 2.0 CPU identity descriptor into the schema 2.2 scheduling descriptor consumed by the existing Target Profile parser, Optimizer handoff and Pass 13 scheduler.

It is a deterministic emitter. It does not discover CPU scheduling facts, infer execution resources, calculate issue width, or manufacture evidence. The caller supplies all measured/published resource, opcode and provenance records.

## 2. C API

- `src/target/o4_profile_builder.h`
- `src/target/o4_profile_builder.c`
- CMake target: `occ_o4_profile_builder`

The API exposes:
- bounded resource input records (resource ID and per-cycle capacity);
- bounded opcode input records (stable OIR opcode ID, latency, initiation interval and resource alternatives);
- evidence input records (the exact eight-field provenance value expected by the schema 2.2 parser);
- in-memory text emission and same-directory temporary-file + atomic replacement output.

## 3. Transformation

The builder:
1. Reads the existing CPU identity descriptor as its authoritative source for SKU identity and architectural capabilities.
2. Changes `schema_minor` in `[target_info]` from 0 to 2.
3. Adds `issue_width` and `scheduling_complete = true` to the existing `[cpu]` section.
4. Emits `[resources]`, `[scheduling]` and `[scheduling_evidence]` from caller-supplied records.
5. Writes the final bytes atomically when the path API is used.

The builder preserves the source identity fields, so the i7-7700 and i5-7300HQ remain distinct profiles even when they consume a shared Kaby Lake core evidence set.

## 4. Validation boundary

The builder performs only bounded input-safety checks needed to render text safely. It deliberately does not call `occ_target_profile_parse_text`, `occ_target_profile_validate` or the Optimizer gate. The final validation stage will independently:
- parse the generated descriptor with the canonical host parser;
- verify exact evidence cardinality and fact-key matching;
- validate resource references, opcode coverage, canonical alternatives and all schema limits;
- independently reparse the exact descriptor bytes inside the Optimizer DLL;
- verify family/CPU compatibility and the complete Pass 13 opcode subset.

A successfully emitted file is not thereby an eligible O4 profile. The caller must not register or select it for O4 before the final validation gate passes.

## 5. Current data limitation

The shared Kaby Lake ledger now supplies all eight Pass 13 opcode costs, Pass13 issue_width=4 and p0/p1/p5/p6 capacities. ADD/IMUL use direct i7-7700 Kaby Lake measurements; the six simple ALU forms use explicitly caveated Skylake-family measurements plus LLVM Skylake Client scheduling-model cross-checks. Both candidate descriptors are populated with 29 evidence records each. The builder still does not discover or invent these facts; callers must supply the recorded evidence.

## 6. Current candidate descriptors

- `targets/Intel_Core_i7_7700.target`
- `targets/Intel_Core_i5_7300HQ.target`

Both descriptors use schema 2.2, four shared ALU resources, eight opcode costs, issue_width=4 and 29 provenance records. Exact-SKU native identity mapping is registered, but `scheduling_profile_available` remains disabled until the consolidated validation window. The registered `o4_kaby_lake_cpu_profiles_schema22_evidence` C test parses and structurally validates both descriptors; `o4_profile_builder_schema22_roundtrip` checks the builder-to-parser path and incomplete-evidence rejection. Both tests are registered but unrun.

## 7. Validation work deferred

No build, test, parser round-trip, Optimizer integration or CI execution is claimed in this implementation increment. Those checks are reserved for the consolidated validation window; the candidate profile assembly is complete, and only runtime validation remains.
