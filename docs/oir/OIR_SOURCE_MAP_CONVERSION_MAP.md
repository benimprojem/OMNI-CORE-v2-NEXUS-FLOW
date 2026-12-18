# OIR SOURCE_MAP and CONVERSION_MAP Contract

**Status:** Approved architecture; wire contract defined for implementation  
**Scope:** OIR_MODULE artifact provenance, Semantic conversion preservation, and independent Verifier cross-artifact checks  
**Compatibility:** OIR_MODULE schema 1.6 remains byte-for-byte unchanged; schema 1.7 adds scalar identity flags in the existing 12-byte type records

## 1. Design boundary

Source provenance and Semantic conversion decisions are artifact metadata, not machine execution state. They therefore live in versioned container sections rather than being appended to the OIR_MODULE payload tables.

The contract uses:

- Section ID 2, `SOURCE_MAP`, version 1.
- Section ID 14, `CONVERSION_MAP`, version 1.
- The existing OIR_MODULE schema 1.6 payload without changes. Schema 1.7 separately adds type-identity flags without changing the 12-byte type-record layout; 1.6 readers/payloads remain unchanged.

The `SOURCE_MAP` section is shared by AST, SEMANTIC_AST and OIR_MODULE artifacts. The source-unit registry and AST-node spans are established by the frontend, preserved by Semantic, and extended by lowering with OIR entity mappings.

The independent OIR Verifier receives both the OIR_MODULE artifact and its originating SEMANTIC_AST artifact. The second input is read-only provenance evidence: it lets the Verifier prove completeness against the actual Semantic conversion table and AST spans rather than trusting counts copied into a sidecar. The verifier must reject mismatched job IDs, source registries, AST identities or conversion records.

## 2. SOURCE_MAP v1 payload

All integers are unsigned little-endian unless a field is explicitly signed. There is no implicit padding. The section header version is 1.

### 2.1 Payload header — 20 bytes

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | source_count | Number of source-unit records |
| 4 | 4 | node_span_count | Number of AST-node span records |
| 8 | 4 | entity_mapping_count | Number of OIR entity mappings |
| 12 | 2 | source_record_size | Exactly 24 |
| 14 | 2 | node_span_record_size | Exactly 40 |
| 16 | 2 | entity_mapping_record_size | Exactly 16 |
| 18 | 2 | reserved | Must be zero |

The payload is the header followed by source records, node-span records, then entity-mapping records. The exact total length is derived with overflow-safe arithmetic and must match the section length.

### 2.2 Source-unit record — 24 bytes

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | source_id | Unique within the artifact |
| 4 | 4 | flags | Reserved; must be zero in v1 |
| 8 | 8 | source_length | Exact source byte length |
| 16 | 4 | ast_node_count | AST node IDs are in the range 1..count |
| 20 | 4 | reserved | Must be zero |

Source records are strictly sorted by `source_id`. Source ID zero is a valid source-unit identity (the SOURCE_UNIT schema permits every uint32_t value); it is not a null sentinel. Every mapping must resolve through the explicit source registry. A source unit with no source bytes may have length zero, but it cannot own a non-empty span.

### 2.3 AST-node span record — 40 bytes

| Offset | Width | Field |
|---:|---:|---|
| 0 | 4 | source_id |
| 4 | 4 | ast_node_id |
| 8 | 8 | start_offset |
| 16 | 8 | end_offset |
| 24 | 4 | start_line |
| 28 | 4 | start_column |
| 32 | 4 | end_line |
| 36 | 4 | end_column |

Records are strictly sorted by `(source_id, ast_node_id)`; duplicate keys are invalid. Each source and AST node reference must resolve. Node IDs are 1-based and may not exceed the source record's `ast_node_count`.

Offsets are zero-based byte offsets and satisfy:

- `start_offset <= end_offset <= source_length`.
- Lines and columns are 1-based and non-zero.
- The end line/column position is not before the start position.
- A zero-width span is valid for a source construct whose frontend contract explicitly permits it.

The span values must exactly match the source span carried by the corresponding AST node in the SEMANTIC_AST input. Nested AST spans naturally overlap; overlap between different AST nodes is therefore not an error and must not be rejected as a generic interval collision.

### 2.4 OIR entity mapping record — 16 bytes

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 2 | entity_kind | 1 = OIR instruction |
| 2 | 2 | flags | Bit 0 = SYNTHETIC; all other bits rejected |
| 4 | 4 | entity_id | OIR instruction ID |
| 8 | 4 | source_id | Source-unit ID |
| 12 | 4 | ast_node_id | Originating AST node ID |

Mappings are strictly sorted by `(entity_kind, entity_id)`. Every OIR instruction, including terminators, must have exactly one mapping. The referenced AST node must have a span record. The explicit source ID and AST node ID pair must resolve to exactly one AST-node span record.

A synthetic instruction still requires an explicit parent AST node mapping and inherits that node's span. Synthetic status does not permit a missing source ID, missing AST node, or fabricated span. Multiple OIR instructions may map to the same AST node; this is expected for lowering expansions.

For AST and SEMANTIC_AST artifacts, `entity_mapping_count` is zero. The frontend creates the source registry and AST-node span table; Semantic preserves it byte-for-byte. The lowering stage adds the instruction mappings and emits the completed section on OIR_MODULE.

An OIR_MODULE artifact with instructions must carry exactly one required SOURCE_MAP v1 section. Duplicate sections, missing mappings, duplicate mappings, unknown entity kinds, dangling references, mismatched spans, invalid line/column values and out-of-range offsets are rejected.

## 3. CONVERSION_MAP v1 payload

The section connects each Semantic conversion decision to the OIR instruction/value representation. The Verifier cross-checks it against both the OIR_MODULE payload and the originating SEMANTIC_AST artifact.

### 3.1 Payload header — 16 bytes

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | conversion_count | Number of conversion records |
| 4 | 2 | record_size | Exactly 40 |
| 6 | 2 | reserved | Must be zero |
| 8 | 4 | semantic_conversion_count | Must equal the originating SEMANTIC_AST CONVERSIONS count |
| 12 | 4 | reserved | Must be zero |

The header is followed by exactly `conversion_count` records. The total length must equal `16 + conversion_count * 40`, with overflow-safe arithmetic. The section is required on OIR_MODULE artifacts produced from SEMANTIC_AST artifacts containing conversion records; it is omitted only when the source Semantic conversion table is empty.

### 3.2 Conversion record — 40 bytes

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | node_id | Semantic AST node ID |
| 4 | 4 | operand_ordinal | Zero-based operand index used by Semantic |
| 8 | 4 | cast_instruction_id | OIR CAST instruction; zero only for IDENTITY |
| 12 | 4 | source_value_id | Source SSA value |
| 16 | 4 | result_value_id | Result SSA value |
| 20 | 4 | source_semantic_type_id | Source Semantic type ID |
| 24 | 4 | destination_semantic_type_id | Destination Semantic type ID |
| 28 | 4 | source_module_type_id | OIR_MODULE type ID of source value |
| 32 | 4 | destination_module_type_id | OIR_MODULE destination/result type ID |
| 36 | 2 | conversion_kind | Existing OIR Semantic conversion kind ID |
| 38 | 2 | flags | Exactly one of IMPLICIT or EXPLICIT |

Records are strictly sorted by `(node_id, operand_ordinal)`; duplicate keys are invalid. The record count and every record must match the originating SEMANTIC_AST CONVERSIONS section one-to-one. Missing, duplicate, extra or detached records are rejected.

For non-identity conversions:

- `cast_instruction_id` must resolve to exactly one `OIR_OP_CAST`.
- CAST operand 0 must be VALUE(`source_value_id`).
- CAST operand 1 must be TYPE(`destination_module_type_id`).
- CAST result must be `result_value_id`.
- The source SSA value type must equal `source_module_type_id`.
- The result SSA value type must equal `destination_module_type_id`.
- The CAST instruction's SOURCE_MAP origin must identify the same `node_id`.

For IDENTITY conversions, `cast_instruction_id` is zero and source/result value IDs and Semantic/module type IDs must be equal. No redundant CAST may be used to represent an identity record.

The Semantic conversion kind and flags must exactly match the originating Semantic record. Exactly one of IMPLICIT or EXPLICIT is required. Implicit narrowing is invalid. The Verifier checks widening, narrowing, signedness and hard-type rules against the resolved Semantic and OIR type descriptors; it does not trust the conversion-kind field by itself.

### 3.3 Numeric families and scalar categories

The Verifier must preserve the distinctions present in Semantic type names and metadata:

- Integer family: `i*` and `u*`, with exact width and signedness.
- Binary floating family: `f32`, `f64`, and future supported `f128`.
- Decimal floating family: `d32`, `d64`, and future supported `d128`.
- Scalar categories: ordinary integer, `char` (0..255), and `rune` (Unicode scalar values excluding surrogates).
- Boolean and bit/byte representations remain distinct from numeric integers.

A module type ID referenced by a conversion record must correspond to the Semantic type ID and representation described by the originating SEMANTIC_AST type table. Two Semantic numeric families must never become indistinguishable merely because their current OIR representation uses the same generic FLOAT kind. Until a representation is implemented and cross-validated, the lowerer must reject that conversion/type instead of silently erasing the family distinction.

Implicit mixed binary/decimal floating conversion is rejected. Explicit casts are accepted only where Semantic explicitly permits them and where any required runtime-check obligation is present and correctly linked. CHAR/RUNE conversions follow the existing scalar range-check contract; the Verifier must prove the matching CHECK/branch/TRAP obligation for a checked explicit conversion.

### 3.4 Completeness and fail-closed behavior

The Verifier receives two artifacts for this proof:

1. OIR_MODULE artifact: module payload, SOURCE_MAP and CONVERSION_MAP.
2. Originating SEMANTIC_AST artifact: AST, semantic type table, conversion table and source-unit/span provenance.

It validates:

- Both artifacts are valid, have the same job ID and compatible source identity.
- Every Semantic conversion has exactly one matching conversion-map record.
- Every OIR CAST has exactly one non-identity conversion-map record.
- Every referenced source/result SSA value, module type, Semantic type, CAST instruction and AST node exists.
- CAST operands/result and module type IDs match the record exactly.
- Conversion kind, implicit/explicit mode, numeric family, width, signedness and scalar category are legal.
- Required runtime-check obligations are present and refer to the same CAST/source node/operand/value.
- Every OIR instruction has exactly one valid source mapping and each mapping resolves to the exact AST source span.

The codec validates byte layout, record sizes, counts, canonical order and local reference ranges. Cross-artifact semantic equivalence, SSA linkage, conversion legality, source-span identity and runtime-check proof belong to the independent Verifier, not the container codec or Codegen.

A Verifier invocation that lacks the originating SEMANTIC_AST artifact cannot claim complete conversion provenance verification. It may still run the existing module-only structural checks, but the conversion/source-map proof result must be reported as incomplete and must not satisfy the Optimizer gate.

## 4. Producer and consumer responsibilities

1. Frontend AST artifact producer: emit source-unit records and AST-node spans from the original source bytes and AST source spans.
2. Semantic stage: preserve the SOURCE_MAP section unchanged while adding Semantic tables.
3. OIR lowering: preserve the source registry and AST spans, emit one instruction mapping per generated instruction, and emit one conversion mapping per Semantic conversion.
4. Independent Verifier: accept OIR_MODULE plus originating SEMANTIC_AST, validate the two sidecars against both payloads, and reject missing or inconsistent provenance.
5. Optimizer: consume only artifacts whose SOURCE_MAP and CONVERSION_MAP proofs passed the independent Verifier.

The current lowerer is intentionally narrower than the full language. It now emits checked scalar conversions for the registered SCALAR_TARGET_RANGE obligation, including the CHECK/branch/TRAP success/failure CFG and the matching OIR_MODULE obligation. It still does not lower every Semantic conversion kind or every Nexus scalar type; unsupported paths, including STRING_BYTE_INDEX_BOUNDS, remain fail-closed.

## 5. Required positive and negative fixtures

Positive fixtures:

- One source unit with exact UTF-8 byte length and multiple AST-node spans.
- Nested/overlapping AST spans accepted.
- Multiple OIR instructions mapped to one AST node.
- Synthetic instruction mapped to its parent AST node.
- Integer widening and signedness conversion with exact CAST operands/result.
- Same-family binary-float widening and same-family decimal-float widening when those types are supported.
- Explicit CHAR/RUNE conversion with the matching runtime-check obligation.
- Identity conversion without a CAST.

Negative fixtures:

- Missing/duplicate SOURCE_MAP or CONVERSION_MAP section.
- Duplicate source IDs, node-span keys, entity mappings or conversion keys.
- Dangling source ID or AST node ID; source ID zero remains a valid explicit source identity.
- Reversed/out-of-range span, zero line/column, end position before start.
- Source span that differs from the originating AST node.
- Missing instruction mapping, detached mapping or mapping to the wrong AST node.
- Missing/duplicate/extra conversion mapping compared with SEMANTIC_AST.
- CAST with wrong source value, destination TYPE operand, result value or source node.
- Illegal implicit narrowing or implicit mixed binary/decimal conversion.
- CHAR/RUNE conversion without its required range-check proof.
- Verifier invocation missing the originating SEMANTIC_AST input while claiming a complete provenance result.

## 6. Implementation status

The container registry reserves section ID 14 for CONVERSION_MAP and recognizes section IDs 13 and 14. The container round-trip test covers both metadata sections. The AST frontend source_id round-trip fix is verified by CI run `50053812766` (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 5/5).

The bounded SOURCE_MAP v1 and CONVERSION_MAP v1 C codecs, public record/view APIs, canonical-order checks and focused codec positive/negative tests are implemented; CI run `50061801658` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). The frontend emits the source registry and AST-node spans, and Semantic validates and preserves SOURCE_MAP. Lowering records every generated instruction's AST origin and emits SOURCE_MAP. The independent Verifier accepts OIR_MODULE plus the originating SEMANTIC_AST, checks source registry/span equality, compares spans to AST and requires one valid source mapping per OIR instruction. For supported scalar conversions, lowering maps Semantic type IDs to OIR type IDs, emits one CONVERSION_MAP record per Semantic conversion and links non-identity records to CAST instructions and SSA values. The independent Verifier cross-checks those records against Semantic conversions, OIR types, SSA values, CAST operands/results and source origins; it rejects unlinked CASTs, implicit narrowing and mixed binary/decimal float families. A cross-artifact negative integration fixture now mutates a codec-valid conversion record to reference a dangling source SSA value and requires Verifier rejection. Lowering function effect summaries are derived from opcode descriptor flags so MAY_TRAP instructions cannot be under-declared.

OIR_MODULE schema 1.7 preserves binary/decimal float identity and CHAR/RUNE category flags in the existing 12-byte type-record layout; schema 1.6 payloads remain unchanged. CI run `50326392401` passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. The SOURCE_MAP cross-artifact negative fixture set (three codec-valid span/source mutations) is now verified by that run.

The current CONVERSION_MAP verifier compares each record with the Semantic conversion table, verifies both Semantic-to-OIR type mappings, SSA source/result types, CAST operands/results and AST origin, and rejects unlinked CASTs, implicit narrowing and mixed binary/decimal float families. The cross-artifact negative integration fixture covers nine codec-valid mutations: dangling Semantic type, OIR type, result SSA value, non-CAST instruction, conversion kind, explicit/implicit mode, valid-but-wrong CAST destination type, valid-but-wrong CAST result SSA identity, and wrong nonzero AST origin. Dedicated float-family tests now mutate the OIR type record's binary/decimal family flag in both directions while retaining a structurally valid float type; the independent Verifier must reject the Semantic-to-OIR type identity mismatch.

CHAR/RUNE scalar guard producer-to-Verifier proof is implemented for SCALAR_TARGET_RANGE. Lowering emits CHECK/COND_BRANCH/TRAP and the success-path CAST, serializes the OIR_MODULE obligation, and preserves the Semantic conversion in CONVERSION_MAP. The independent Verifier proves CHECK shape and SSA input, exact CAST target, branch polarity, success-path dominance, failure-only TRAP placement and fault payload identity; it also binds each Semantic runtime-check record to exactly one CONVERSION_MAP entry (node_id, operand_ordinal, source_type_id, constraint_type_id) and one OIR obligation. The positive end-to-end fixture and negative mutation matrix are now present: wrong but source-map-valid AST node, operand ordinal, checked value, constraint type, subject CAST, CHECK/branch/TRAP instruction IDs, missing/extra obligations and duplicate canonical keys. Binary/decimal float-family flag mutations in both directions are also present. CI run 50363474446 passed Ubuntu build/test, Windows build/test, ASan/UBSan and Valgrind (4/5); Ubuntu CTest passed 80/80 and macOS remains queued. Semantic and OIR Verifier positive fixtures also cover nested constant `char`/`rune` CAST chains and constant ADD/SUB/MUL/DIV expressions; the Verifier follows the corresponding OIR constant CAST/arithmetic chain with overflow and division guards. STRING_BYTE_INDEX_BOUNDS remains fail-closed. The Optimizer gate stays closed until the macOS job and remaining Verifier scope decision are closed.

OIR_MODULE 1.6 payload layout remains unchanged; 1.7 type identity flags are a separately versioned extension.
