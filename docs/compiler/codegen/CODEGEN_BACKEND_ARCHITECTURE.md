# OCC Codegen Backend Architecture

**Document ID:** OC-CODEGEN-ARCH-001  
**Version:** 1.0.00  
**Status:** Architecture baseline and implementation gate  
**Language scope:** C11 only  
**Input contract:** Verifier-accepted OIR_MODULE  
**Current backend:** x86-64 / 64-bit / little-endian / bare-metal raw / NASM text

## 1. Purpose and boundary

Codegen translates a verified OIR_MODULE into target-specific assembly or machine-code artifacts. It is downstream of AST, Semantic, OIR, independent Verifier and Optimizer. Codegen must not become a second general-purpose OIR verifier. The independent Verifier owns structural and semantic integrity checks; a backend may perform narrow capability checks and reject OIR features outside its declared support subset.

Codegen receives only an artifact produced by the independent OIR Verifier. It must reject a mismatched producer stage, job ID, artifact kind, schema, target or backend contract. It must never emit a partially valid target artifact after an error.

## 2. Existing implementation baseline

The repository already contains an initial OIR-to-NASM stage in `omnicore-sdk/src/module/codegen_stage_module.c`; this is more than a scaffold, but it is a deliberately narrow backend.

Current supported subset:

- One function per OIR module, no function parameters.
- Scalar return values: boolean, integer i32/i64, binary float f32/f64.
- Scalar producers and operations: CONST_INT, CONST_BOOL, CONST_FLOAT, CAST with same-width/same-kind hard/soft conversion, ADD, SUB, MUL, DIV, REM, NEG and CMP_EQ/NE/LT/LE/GT/GE.
- Control flow: BRANCH, COND_BRANCH, RETURN and UNREACHABLE.
- Stack-slot storage for SSA values; no register allocator.
- NASM x86-64 assembly emitted inside an OIR_ASSEMBLY 1.0 artifact.
- Entry shim calls the function and halts; return scalar is placed in the expected register representation.

Current target gate is x86_64/64-bit, little-endian, OS=none, ABI none/baremetal, output format raw. The stage descriptor is `occ-codegen-x86_64-nasm-baremetal`.

The existing test suite validates generated assembly text and artifact envelopes for integer arithmetic, floating-point operations/comparisons and multi-block conditional CFG. These are generation tests; they do not yet prove that NASM assembly, a linked image or execution on physical/virtual target hardware is correct.

## 3. Explicitly unsupported today

The current backend rejects modules outside its validator's subset. In particular, it does not yet implement:

- Multiple functions, function parameters, external calls, call conventions or symbol relocation.
- Block parameters and edge-argument lowering.
- Pointer/address-space, LOAD/STORE, memory ordering, atomics, runtime-check protocols or allocation operations.
- Arrays, aggregates, vectors, SIMD, intrinsics or target-specific Nexus primitives.
- Global/static data, TLS, exceptions, unwind metadata or debug information.
- Register allocation, spill/reload decisions, instruction scheduling or machine-level peephole optimization.
- Windows x64, System V AMD64, AAPCS64, AArch64, RISC-V, hosted OS ABIs, object formats or executable linking.
- Direct machine-code emission; current output is NASM source text.

Unsupported OIR must produce a clear diagnostic and no OIR_ASSEMBLY artifact. Do not silently lower unsupported semantics to a weaker operation.

## 4. Required backend architecture

Keep the public Codegen stage contract stable and split implementation by responsibility:

1. **Target selection:** host parses and validates target profile, then selects a backend by architecture, word size, endianness, OS, ABI and output format.
2. **Capability contract:** backend publishes a versioned capability descriptor; host checks the requested target/features before invoking it.
3. **OIR-to-machine lowering:** target-independent legalization converts verified OIR operations into a small machine-independent backend IR (MIR). MIR is internal to Codegen and is not a replacement for OIR between compiler DLLs.
4. **ABI lowering:** map function arguments, returns, preserved/clobbered registers, stack alignment, shadow space, call frames and symbol names according to the selected ABI.
5. **Instruction selection:** map MIR operations to target instructions with explicit type, width, signedness, flags and side-effect constraints.
6. **Register allocation:** begin with a deterministic allocator; model register classes, fixed/precolored registers, live intervals, call clobbers and spill slots. Keep spill/reload correctness separate from instruction selection.
7. **Frame and data layout:** compute stack frame size/alignment, local/spill slots, outgoing arguments, callee-save areas and global sections with checked arithmetic.
8. **Emission:** produce a typed OIR_ASSEMBLY or object artifact with target identity, backend identity and deterministic metadata.
9. **Artifact validation:** host validates output envelope and target identity before persistence or later linking.

Each backend is a separate C DLL with a stable explicit interface. The host must not depend on backend private structures. Backends must not own general OIR verification or mutate the input artifact.

## 5. Target/backend separation

A target profile describes a requested execution environment; it is not itself an instruction selector. A backend descriptor describes what a particular backend implementation can emit. The host must require an exact supported match for architecture, word/address width, endianness, ABI and output format.

Do not let the current x86-64 bare-metal backend claim hosted x86-64 support merely because the ISA matches. System V AMD64 and Microsoft x64 have different calling conventions, preserved registers, stack rules, object formats and symbol policies. AArch64/RISC-V need independent backends and ABI lowering.

Bare-metal must remain a first-class target with no OS runtime dependency. Hosted targets must explicitly opt into their OS ABI and runtime contract.

## 6. Correctness and fail-closed rules

- Every Codegen input is an independently verified OIR artifact.
- Backend capability mismatch, unknown opcode/type/effect, unsupported runtime obligation or missing lowering rule fails closed.
- No output artifact is published on any error or unsupported operation.
- Arithmetic trap/overflow/division semantics must match OIR exactly; target instructions may not be used where they silently change semantics.
- Floating-point NaN, signed-zero, rounding and unordered comparison behavior require explicit tests.
- Register allocation must preserve SSA value identity and all live values across calls/branches.
- ABI tests must cover argument registers, stack arguments, return values, callee-save restoration, stack alignment and symbol visibility.
- Generated assembly must be assembled by the declared assembler; object files must be inspected and linked before runtime claims are made.
- Test source, generated assembly, object, linked image and runtime result are separate evidence levels. Never present text-pattern tests as machine-code correctness.

## 7. Implementation sequence

1. Freeze the current x86-64 bare-metal subset and add an explicit backend capability descriptor.
2. Separate target/backend matching from the legacy `target_backend_check` shortcut.
3. Define the internal MIR data model and verifier for MIR.
4. Add function parameter and block-parameter/edge-argument lowering.
5. Add ABI-neutral function lowering, then a separately tested BareMetal64 calling convention.
6. Add deterministic register allocation and spill/reload.
7. Add hosted x86-64 ABIs as separate backend profiles (System V AMD64 and Microsoft x64).
8. Add AArch64 and RISC-V as independent backend DLLs only after their ABI specifications and test toolchains are available.
9. Add object emission/linking and end-to-end executable tests.
10. Retire the legacy AST-to-assembly path only after the OIR path covers its required behavior and regression tests.

## 8. Completion gate

A backend is complete only when its capability descriptor, C API, lowering rules, ABI contract, tests, assembler/object/linker integration, end-to-end tests, documentation and independent artifact validation all pass. The current x86-64 bare-metal NASM subset remains an initial backend, not a general Codegen implementation.
