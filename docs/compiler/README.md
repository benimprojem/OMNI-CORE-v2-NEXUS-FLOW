# OCC Compiler Engineering

Compiler architecture, frontend implementation, build constraints, diagnostics, module integration, target support and implementation reports.

- [Architecture](architecture/COMPILER_PIPELINE.md) — compiler pipeline and stage boundaries.
- [Frontend](frontend/README.md) — AST, parser, syntax coverage and frontend audits.
- [Build](build/COMPILER_RESOURCE_LIMITS.md) — build constraints and resource limits.
- [OCC project configuration](OCC_OCF_PROJECT_CONFIG.md) — `occ.ocf` package identity, include paths, OCM dependencies, build target and NX64 application-header metadata.
- [OCC project manifest](OCC_NXRUN_PROJECT_MANIFEST.md) — `occ.nxrun` schema, ordered batch compilation and current linker boundary.
- [Errors](errors/DIAGNOSTICS_AND_CONTEXT.md) — diagnostics and compilation context.
- [Targets](targets/TARGET_MODEL.md) — target model, hardware profile and pipeline contract.
- [Runtime CPU Detection](targets/CPU_DETECTION_AND_IDENTITY_DATABASE.md) — calling-core CPU features and identity-only CPU database.
- [Native Host Profile Creation](targets/NATIVE_HOST_PROFILE_CREATION.md) — interactive fallback, provenance and `targets/native.target` persistence.
- [Optimizer](optimizer/README.md) — OIR pass inventory, optimization levels and safety contract.
- [O4 OIR-to-Machine Lowering Contract](optimizer/O4_OIR_MACHINE_LOWERING_CONTRACT.md) — canonical single-instruction forms and multi-instruction comparison exclusion.
- [Reports](reports/CODEBASE_INDEX.md) — source index, progress and migration/specification audits.


## Native target and optimization

- [Native Target Selection and Optimization Independence](optimizer/O4_NATIVE_TARGET_AND_OPTIMIZATION.md)
