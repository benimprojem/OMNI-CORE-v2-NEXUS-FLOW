# Codebase File and Function Index

**Repository:** `benimprojem/OMNI-CORE-v2-NEXUS-FLOW`  
**Branch:** `main`  
**Path refresh base:** `5fc5a46161b151ca78890de02f8f300f54fbfdeb`  
**Scope:** `omnicore-sdk/src/`  
**Current source inventory:** 160 C/header files (116 C implementation files and 44 headers) at the path-refresh base above. The function catalogue below originated from an older 126-file snapshot and is a historical navigation aid, not a complete current inventory.  
**Purpose:** prevent duplicate files/functions, make existing implementation discoverable before adding or changing code.

## Maintenance rule

Before creating a source file or function, search this index and the current branch. Inspect the actual implementation and its callers; this index is a navigation aid, not a substitute for source review. Reuse or extend an existing implementation where appropriate. After every source change, update the file/function list, responsibilities, and snapshot commit. Never treat a stale line number or stale function entry as authoritative.

## Inventory completeness

The file/path and function catalogue below originated from the older snapshot noted above. Paths have been updated to the current `src/` layout, but new files and changed function inventories are not fully represented. Always confirm declarations and implementations in the current source before editing. The `tests/` directory is fully listed by filename, but per-test function names are pending. Header declarations are listed by filename and should be indexed separately as public API declarations. The first-pass extractor is mechanical: review macro-related or unusual declarations against source before relying on a symbol as a stable API. The OIR Verifier source now calls the existing `oir_opcode_validate_shape()` registry helper; this function is not reimplemented inside the verifier. Its independent `validate_type_records()` prerequisite pass aggregates up to 32 malformed type records; `validate_ssa_value_records()` then aggregates up to 32 malformed SSA value records; `validate_instruction_result_records()` next aggregates up to 32 instruction-to-value reverse-link mismatches. `validate_instruction_type_contract()` is the single implementation of the local constant/arithmetic type rules; `validate_instruction_type_records()` aggregates up to 32 independent failures before dependent checks. `validate_structure()` then validates block ownership, instruction coverage and function entry ownership. The second pass, `validate_ssa_definitions()`, validates the value/definition cross-reference and builds definition lookup tables. The third pass, `validate_instructions()`, reuses the shared opcode-shape registry, validates implemented opcode/type constraints and collects CFG predecessor edges. The fourth pass, `validate_terminators()`, enforces one final terminator per block and rejects instructions after a terminator. The fifth and sixth passes, `validate_dominance()` and `validate_ssa_uses()`, compute per-function reachability/dominators and then validate same-block order plus cross-block SSA dominance.

## Verified function catalogue

### `omnicore-sdk/src/module/oir_verify_stage_module.c`

`get_type()`, `get_value()`, `get_operand()`, `get_value_operand()`, `get_block_operand()`, `type_is_numeric()`, `validate_instruction_type_contract()`, `validate_instruction_type_records()`, `bit_get()`, `bit_set()`, `has_terminator()`, `validate_type_records()`, `validate_ssa_value_records()`, `validate_instruction_result_records()`, `validate_structure()`, `validate_ssa_definitions()`, `validate_instructions()`, `validate_terminators()`, `validate_dominance()`, `validate_ssa_uses()`, `validate_module()`, `find_sections()`, `report_verify_error()`, `oir_verify_process()`, `occ_get_stage_module_v1()`

### `omnicore-sdk/src/module/oir_lowering_stage_module.c`

`find_payload()`, `add_array_bytes()`, `report_lowering_error()`, `oir_lowering_process()`, `occ_get_stage_module_v1()`

### `omnicore-sdk/src/module/occ_module_loader.c`

`set_error()`, `close_library()`, `occ_module_loader_open()`, `occ_module_loader_close()`, `occ_module_loader_invoke()`

### `omnicore-sdk/src/oir/oir_module.c`

`g16()`, `g32()`, `g64()`, `p16()`, `p32()`, `p64()`, `utf8()`, `range()`, `oir_module_open()`, `oir_module_write()`

### `omnicore-sdk/src/oir/oir_lowering.c`

`rd16()`, `rd32()`, `rd64()`, `get_field()`, `get_token_id()`, `get_node()`, `get_node_ref()`, `get_string_ref()`, `find_annotation()`, `find_semantic_type()`, `oir_lower_semantic_ast_literal_return()`

### `omnicore-sdk/src/codegen/codegen.c`

`codegen_binary()`, `codegen_func_decl()`, `codegen_node()`, `codegen_run()`

### `omnicore-sdk/src/core/compilation.c`

`occ_compilation_init()`, `occ_compilation_destroy()`, `occ_compilation_begin()`, `occ_compilation_complete()`, `occ_compilation_fail()`, `occ_compilation_cancel()`, `occ_compilation_can_publish_output()`

### `omnicore-sdk/src/core/diagnostics.c`

`reserve_records()`, `reserve_text()`, `occ_diagnostics_init()`, `occ_diagnostics_destroy()`, `occ_diagnostics_add()`, `occ_diagnostics_limit_exceeded()`, `occ_diagnostics_count()`, `occ_diagnostics_count_severity()`, `occ_diagnostics_get()`, `occ_diagnostics_blocks_output()`

### `omnicore-sdk/src/lexer/lexer.c`

`peek()`, `peek_next()`, `advance()`, `match()`, `make_token()`, `error_token()`, `skip_whitespace()`, `check_keyword()`, `identifier_type()`, `lexer_next_token()`

### `omnicore-sdk/src/parser/parser.c`

`msg_init()`, `msg_destroy()`, `parser_context_init()`, `parser_init_source_ex()`, `parser_init_ex()`, `parser_mark_oom()`, `parser_status_is_terminal()`, `parser_should_fail_allocation()`, `parser_next_token()`, `parser_make_token_span()`, `error_at()`, `advance()`, `consume()`, `match()`, `check()`, `parser_is_statement_start()`, `parser_is_conditional_action_start()`, `parser_looks_like_conditional_action()`, `parser_synchronize_statement()`, `declaration()`, `parser_peek_n()`, `peek_token()`, `peek_token_ahead()`, `parse_struct_body()`, `parser_run()`, `parser_get_status()`, `parser_test_fail_allocation_at()`, `parser_add_issue()`, `parser_attach_diagnostics()`, `parser_attach_token_stream()`, `parser_print_errors()`, `parser_destroy()`, `parser_save_ir()`

### `omnicore-sdk/src/semantic/semantic.c`

`semantic_init()`, `semantic_attach_diagnostics()`, `semantic_attach_node_id_resolver()`, `semantic_finalize_result()`, `semantic_should_fail_allocation()`, `semantic_test_fail_allocation_at()`, `semantic_test_get_allocation_attempts()`, `semantic_set_result_error()`, `semantic_node_id()`, `levenshtein()`, `report_issue()`, `report_error()`, `is_primitive_type_for_result()`, `semantic_result_symbol_kind()`, `semantic_type_id()`, `semantic_define_named_type()`, `semantic_record_annotation()`, `destroy_slot()`, `enter_scope()`, `exit_scope()`, `are_types_compatible()`, `is_numeric_primitive_type()`, `is_arithmetic_binary_operator()`, `is_integer_primitive_type()`, `is_type_defined()`, `semantic_is_boolean_condition()`, `semantic_check()`, `semantic_print_errors()`, `semantic_destroy()`

### `omnicore-sdk/src/semantic/semantic_result.c`

`should_fail_allocation()`, `semantic_result_test_fail_allocation_at()`, `semantic_result_test_get_allocation_attempts()`, `reserve_array()`, `valid_utf8()`, `names_equal()`, `valid_type_kind()`, `valid_symbol_kind()`, `valid_relation_kind()`, `relation_owner_kind_matches()`, `scope_is_ancestor()`, `compare_u32()`, `semantic_result_init()`, `semantic_result_destroy()`, `semantic_result_add_scope()`, `semantic_result_intern_type()`, `semantic_result_add_symbol()`, `semantic_result_set_symbol_type()`, `semantic_result_find_visible_symbol()`, `semantic_result_set_annotation()`, `semantic_result_add_relation()`, `semantic_result_add_conversion()`, `semantic_result_finalize()`

### `omnicore-sdk/src/oir/oir.c`

`read_u16_le()`, `read_u32_le()`, `read_u64_le()`, `write_u16_le()`, `write_u32_le()`, `write_u64_le()`, `is_known_section()`, `is_valid_validity()`, `oir_artifact_open()`, `oir_artifact_get_section()`, `oir_artifact_write()`

### `omnicore-sdk/src/oir/oir_payload.c`

`read_u32_le()`, `read_u64_le()`, `write_u16_le()`, `write_u32_le()`, `write_u64_le()`, `is_valid_utf8_text()`, `oir_source_unit_open()`, `oir_source_unit_write()`

### `omnicore-sdk/src/oir/oir_module_opcode.c`

`oir_opcode_registry_count()`, `oir_opcode_validate_shape()`

### `omnicore-sdk/src/module/occ_module_api.c`

`valid_artifact_kind()`, `valid_descriptor_fields()`, `host_report_diagnostic()`, `occ_module_diagnostic_sink_init_v1()`, `occ_module_validate_descriptor_v1()`, `valid_diagnostic_sink()`, `occ_module_validate_invocation_v1()`

### `omnicore-sdk/src/module/codegen_stage_module.c`

`asm_emit()`, `valid_assembler_identifier()`, `get_value()`, `get_type()`, `value_operand()`, `immediate_operand()`, `float_immediate_operand()`, `block_operand()`, `verify_codegen_module()`, `value_offset()`, `emit_instruction()`, `emit_module_assembly()`, `report_codegen_error()`, `codegen_stage_process()`, `occ_get_stage_module_v1()`

### `omnicore-sdk/src/module/semantic_stage_module.c`

`semantic_stage_load_messages()`, `semantic_stage_messages_once()`, `semantic_stage_ensure_messages()`, `find_payload()`, `resolve_node()`, `add_size()`, `add_name()`, `required_size()`, `send_diagnostics()`, `semantic_process()`, `msg_get()`

### `omnicore-sdk/src/target/target_profile.c`

`set_error()`, `valid_id()`, `device_index()`, `memory_index()`, `duplicate_device_id()`, `duplicate_memory_id()`, `duplicate_link_id()`, `occ_target_profile_validate()`

### `omnicore-sdk/src/target/target_profile_parser.c`

`fail()`, `remove_comment()`, `read_string()`, `next_csv_token()`, `read_u32()`, `read_list()`, `parse_device_kind()`, `add_atomic_widths()`, `add_fp_formats()`, `add_cpu_flags()`, `occ_target_profile_load()`

### `omnicore-sdk/src/module/lexer_stage_module.c`

`find_payload()`, `report_diagnostics()`, `lexer_stage_process()`, `occ_get_stage_module_v1()`

### `omnicore-sdk/src/module/parser_stage_module.c`

`find_payload()`, `report_parser_diagnostics()`, `parser_stage_process()`, `occ_get_stage_module_v1()`

### `omnicore-sdk/src/oir/oir_semantic_ast.c`

`read_u32_le()`, `write_u32_le()`, `validate_scope_records()`, `oir_semantic_scopes_open()`, `oir_semantic_scopes_get()`, `oir_semantic_scopes_write()`, `is_valid_utf8_name()`, `validate_type_values()`, `validate_type_records()`, `oir_semantic_types_open()`, `oir_semantic_types_get()`, `oir_semantic_types_write()`, `validate_symbol_values()`, `validate_symbol_records()`, `oir_semantic_symbols_open()`, `oir_semantic_symbols_get()`, `oir_semantic_symbols_write()`, `validate_annotation_records()`, `oir_semantic_annotations_open()`, `oir_semantic_annotations_get()`, `oir_semantic_annotations_write()`, `validate_relation_records()`, `oir_semantic_relations_open()`, `oir_semantic_relations_get()`, `oir_semantic_relations_write()`, `validate_conversion_records()`, `oir_semantic_conversions_open()`, `oir_semantic_conversions_get()`, `oir_semantic_conversions_write()`, `semantic_ast_node_kind()`, `semantic_symbol_declaration_kind_matches()`, `semantic_relation_node_kind_matches()`, `semantic_relation_owner_kind_matches()`, `semantic_scope_is_ancestor()`, `oir_semantic_ast_validate_references()`

### `omnicore-sdk/src/oir/oir_ast_artifact.c`

`oir_ast_artifact_write_frontend_ast()`, `oir_ast_artifact_read_frontend_ast()`

### `omnicore-sdk/src/oir/oir_diagnostics.c`

`read_u16_le()`, `read_u32_le()`, `read_u64_le()`, `write_u16_le()`, `write_u32_le()`, `write_u64_le()`, `is_valid_utf8_text()`, `valid_string()`, `read_record()`, `oir_diagnostics_payload_open()`, `oir_diagnostics_payload_get()`, `oir_diagnostics_payload_write()`

### `omnicore-sdk/src/target/target_parser.c`

`set_error()`, `strip_comment()`, `parse_string()`, `parse_unsigned()`, `parse_boolean()`, `validate_array()`, `known_section()`, `known_key()`, `parse_abi()`, `parse_simd()`, `parse_spec_version()`, `target_config_load()`, `strcmp()`, `strcmp()`, `strcmp()`, `target_backend_check()`

### `omnicore-sdk/src/core/failure_store.c`

`path_format()`, `ensure_directory()`, `occ_failure_store_save()`

### `omnicore-sdk/src/driver/main.c`

`occ_print_job_diagnostics()`, `occ_validate_module_artifact()`, `occ_write_artifact_file()`, `occ_validate_assembly_artifact()`, `occ_run_codegen_stage()`, `occ_build_and_run_parser_module()`, `get_executable_dir()`, `path_join()`, `get_config_language()`, `list_targets()`, `occ_make_job_id()`, `occ_add_host_diagnostic()`, `occ_save_failure_checkpoint()`, `main()`

### `omnicore-sdk/src/oir/oir_ast_field_schema.c`

`required_field_count()`, `expected_type()`, `is_nullable_string()`, `oir_ast_field_schema_validate()`

### `omnicore-sdk/src/oir/oir_ast_frontend_index.c`

`pointer_hash()`, `insert_node()`, `oir_ast_frontend_index_lookup()`, `oir_ast_frontend_child_field_count()`, `visit_node()`, `oir_ast_frontend_index_build()`
### `omnicore-sdk/src/oir/oir_ast_frontend_reader.c`

`get_u16()`, `get_u32()`, `get_u64()`, `get_i32()`, `get_i64()`, `get_f64()`, `allocate_string()`, `free_disconnected_node()`, `cleanup_disconnected()`, `validate_scalar_ranges()`, `populate_scalar_fields()`, `set_child_pointer()`, `oir_ast_frontend_read_payload()`

### `omnicore-sdk/src/oir/oir_ast_frontend_writer.c`

`put_u16()`, `put_u32()`, `put_u64()`, `valid_utf8()`, `bounded_string_length()`, `append_tlv()`, `emit_null()`, `emit_bool()`, `emit_u32()`, `emit_i32()`, `emit_i64()`, `emit_f64()`, `emit_token()`, `emit_node_ref()`, `emit_string()`, `emit_node_fields()`, `emit_tree()`, `run_measure()`, `oir_ast_frontend_measure()`, `oir_ast_frontend_write_payload()`

### `omnicore-sdk/src/oir/oir_ast_graph.c`

`read_u32_le()`, `add_incoming()`, `oir_ast_graph_validate()`

### `omnicore-sdk/src/oir/oir_ast_map.c`

`oir_ast_node_id_from_frontend()`, `oir_ast_node_id_to_frontend()`

### `omnicore-sdk/src/oir/oir_ast_node_table.c`

`read_u16_le()`, `read_u32_le()`, `write_u16_le()`, `write_u32_le()`, `valid_utf8()`, `validate_node_fields()`, `validate_host_records()`, `oir_ast_node_table_open()`, `oir_ast_node_table_get()`, `oir_ast_node_table_get_string()`, `oir_ast_node_table_get_field()`, `oir_ast_node_table_write()`
### `omnicore-sdk/src/oir/oir_ast_tlv.c`

`read_u16_le()`, `read_u32_le()`, `write_u16_le()`, `write_u32_le()`, `value_length_is_valid()`, `oir_ast_tlv_writer_init()`, `oir_ast_tlv_write()`, `oir_ast_tlv_reader_init()`, `oir_ast_tlv_reader_next()`, `oir_ast_tlv_validate()`

### `omnicore-sdk/src/oir/oir_failure_artifact.c`

`oir_failure_artifact_write()`

### `omnicore-sdk/src/oir/oir_lowering_expr.c`

`u16()`, `u32()`, `u64()`, `node()`, `field()`, `ref()`, `token()`, `string_ref()`, `annotation_get()`, `annotation_type()`, `check_type()`, `ensure_bool_type()`, `begin_block()`, `finish_block()`, `alloc_inst()`, `lower_identifier()`, `symbol_matches_declaration()`, `lower_assignment_statement()`, `lower_literal()`, `lower_binary()`, `lower_expr()`, `lower_return_current_block()`, `lower_if_tree()`, `lower_branch()`, `oir_lower_semantic_ast_return()`

### `omnicore-sdk/src/oir/oir_semantic_ast_artifact.c`

`oir_semantic_ast_artifact_open()`

### `omnicore-sdk/src/oir/oir_semantic_ast_artifact_writer.c`

`writer_should_fail()`, `add_size()`, `count_string_bytes()`, `append_string()`, `build_type_strings()`, `build_symbol_strings()`, `build_relation_strings()`, `semantic_ast_artifact_write_impl()`, `oir_semantic_ast_artifact_write()`, `oir_semantic_ast_artifact_write_test_fail_at()`
### `omnicore-sdk/src/oir/oir_token_map.c`

`oir_token_id_from_omni()`, `oir_token_id_to_omni()`

### `omnicore-sdk/src/oir/oir_token_stream.c`

`read_u16_le()`, `read_u32_le()`, `read_u64_le()`, `write_u16_le()`, `write_u32_le()`, `write_u64_le()`, `validate_position()`, `validate_record()`, `decode_record()`, `oir_token_stream_input_from_lexer_token()`, `oir_token_stream_record_to_lexer_token()`, `oir_token_stream_open()`, `oir_token_stream_get()`, `oir_token_stream_write()`

### `omnicore-sdk/src/oir/oir_type_map.c`

`oir_type_map_primitive()`

### `omnicore-sdk/src/ast/ast.c`

`get_node_size()`, `print_indent()`, `ast_print_recursive()`, `ast_print()`, `ast_destroy_recursive()`, `ast_destroy()`, `ast_write_exact()`, `write_string()`, `ast_read_exact()`, `ast_serialize_recursive()`, `ast_serialize()`
## Complete C/header file inventory

### `omnicore-sdk/src/codegen/`

- `codegen.c` — function catalogue reviewed
- `codegen.h` — function catalogue pending
- `target_parser.c` — function catalogue pending
- `target_parser.h` — function catalogue pending

### `omnicore-sdk/src/core/`

- `compilation.c` — function catalogue reviewed
- `compilation.h` — function catalogue pending
- `diagnostics.c` — function catalogue reviewed
- `diagnostics.h` — function catalogue pending
- `failure_store.c` — function catalogue pending
- `failure_store.h` — function catalogue pending

### `omnicore-sdk/src/`

- `main.c` — function catalogue pending

### `omnicore-sdk/src/module/`

- `codegen_stage_module.c` — function catalogue reviewed
- `lexer_stage_module.c` — function catalogue reviewed
- `occ_module_api.c` — function catalogue reviewed
- `occ_module_api.h` — function catalogue pending
- `occ_module_loader.c` — function catalogue reviewed
- `occ_module_loader.h` — function catalogue pending
- `oir_lowering_stage_module.c` — function catalogue reviewed
- `oir_verify_stage_module.c` — function catalogue reviewed
- `parser_stage_module.c` — function catalogue reviewed
- `semantic_stage_module.c` — function catalogue reviewed

### `omnicore-sdk/src/oir/`

- `oir.c` — function catalogue reviewed
- `oir.h` — function catalogue pending
- `oir_ast_artifact.c` — function catalogue reviewed
- `oir_ast_artifact.h` — function catalogue pending
- `oir_ast_field_schema.c` — function catalogue pending
- `oir_ast_field_schema.h` — function catalogue pending
- `oir_ast_frontend_index.c` — function catalogue pending
- `oir_ast_frontend_index.h` — function catalogue pending
- `oir_ast_frontend_reader.c` — function catalogue pending
- `oir_ast_frontend_reader.h` — function catalogue pending
- `oir_ast_frontend_writer.c` — function catalogue pending
- `oir_ast_frontend_writer.h` — function catalogue pending
- `oir_ast_graph.c` — function catalogue pending
- `oir_ast_graph.h` — function catalogue pending
- `oir_ast_map.c` — function catalogue pending
- `oir_ast_map.h` — function catalogue pending
- `oir_ast_node_table.c` — function catalogue pending
- `oir_ast_node_table.h` — function catalogue pending
- `oir_ast_tlv.c` — function catalogue pending
- `oir_ast_tlv.h` — function catalogue pending
- `oir_diagnostics.c` — function catalogue reviewed
- `oir_diagnostics.h` — function catalogue pending
- `oir_failure_artifact.c` — function catalogue pending
- `oir_failure_artifact.h` — function catalogue pending
- `oir_lowering.c` — function catalogue reviewed
- `oir_lowering.h` — function catalogue pending
- `oir_lowering_expr.c` — function catalogue pending
- `oir_module.c` — function catalogue reviewed
- `oir_module.h` — function catalogue pending
- `oir_module_opcode.c` — function catalogue reviewed
- `oir_module_opcode.h` — function catalogue pending
- `oir_payload.c` — function catalogue reviewed
- `oir_payload.h` — function catalogue pending
- `oir_semantic_ast.c` — function catalogue reviewed
- `oir_semantic_ast.h` — function catalogue pending
- `oir_semantic_ast_artifact.c` — function catalogue pending
- `oir_semantic_ast_artifact.h` — function catalogue pending
- `oir_semantic_ast_artifact_writer.c` — function catalogue pending
- `oir_token_map.c` — function catalogue pending
- `oir_token_map.h` — function catalogue pending
- `oir_token_stream.c` — function catalogue pending
- `oir_token_stream.h` — function catalogue pending
- `oir_type_map.c` — function catalogue pending
- `oir_type_map.h` — function catalogue pending

### `omnicore-sdk/src/parser/`

- `ast.c` — function catalogue pending
- `ast.h` — function catalogue pending
- `lexer.c` — function catalogue reviewed
- `lexer.h` — function catalogue pending
- `parser.c` — function catalogue reviewed
- `parser.h` — function catalogue pending
- `semantic.c` — function catalogue reviewed
- `semantic.h` — function catalogue pending

### `omnicore-sdk/src/semantic/`

- `semantic_result.c` — function catalogue reviewed
- `semantic_result.h` — function catalogue pending

### `omnicore-sdk/src/target/`

- `target_profile.c` — function catalogue reviewed
- `target_profile.h` — function catalogue pending
- `target_profile_parser.c` — function catalogue reviewed
- `target_profile_parser.h` — function catalogue pending

### `omnicore-sdk/src/tests/`

- `sample_stage_module.c` — function catalogue pending
- `test_ast_deserialize.c` — function catalogue pending
- `test_codegen_stage_module.c` — function catalogue pending
- `test_compilation.c` — function catalogue pending
- `test_diagnostics.c` — function catalogue pending
- `test_dynamic_stage_module.c` — function catalogue pending
- `test_failure_store.c` — function catalogue pending
- `test_lexer.c` — function catalogue pending
- `test_lexer_stage_module.c` — function catalogue pending
- `test_module_abi.c` — function catalogue pending
- `test_occ_module_api.c` — function catalogue pending
- `test_occ_module_loader.c` — function catalogue pending
- `test_oir.c` — function catalogue pending
- `test_oir_ast_artifact.c` — function catalogue pending
- `test_oir_ast_field_schema.c` — function catalogue pending
- `test_oir_ast_frontend_index.c` — function catalogue pending
- `test_oir_ast_frontend_reader.c` — function catalogue pending
- `test_oir_ast_frontend_writer.c` — function catalogue pending
- `test_oir_ast_graph.c` — function catalogue pending
- `test_oir_ast_map.c` — function catalogue pending
- `test_oir_ast_node_table.c` — function catalogue pending
- `test_oir_ast_tlv.c` — function catalogue pending
- `test_oir_diagnostics.c` — function catalogue pending
- `test_oir_failure_artifact.c` — function catalogue pending
- `test_oir_lowering.c` — function catalogue pending
- `test_oir_module.c` — function catalogue pending
- `test_oir_semantic_ast.c` — function catalogue pending
- `test_oir_semantic_ast_artifact.c` — function catalogue pending
- `test_oir_semantic_ast_refs.c` — function catalogue pending
- `test_oir_source_unit.c` — function catalogue pending
- `test_oir_token_map.c` — function catalogue pending
- `test_oir_token_stream.c` — function catalogue pending
- `test_oir_type_map.c` — function catalogue pending
- `test_oir_verify_stage_module.c` — `build_module_artifact()`, `test_put_u32()`, `build_cfg_module_artifact()`, `assert_last_diagnostic_code()`, `assert_last_diagnostic_hint()`, `main()`
- `test_parser.c` — function catalogue pending
- `test_parser_ast_oir_roundtrip.c` — function catalogue pending
- `test_parser_oir_handoff.c` — function catalogue pending
- `test_parser_stage_module.c` — function catalogue pending
- `test_semantic.c` — function catalogue pending
- `test_semantic_arithmetic.c` — function catalogue pending
- `test_semantic_oom.c` — function catalogue pending
- `test_semantic_result.c` — function catalogue pending
- `test_semantic_result_integration.c` — function catalogue pending
- `test_semantic_result_oom.c` — function catalogue pending
- `test_semantic_stage_module.c` — function catalogue pending
- `test_target_parser.c` — function catalogue pending
- `test_target_profile.c` — function catalogue pending

## Module map and reuse hints

| Area | Existing responsibility / reuse target |
|---|---|
| `core/` | Compilation lifecycle, diagnostics and failure storage; `occ_diagnostics_blocks_output()` preserves the current strict warning gate (warnings/errors/fatal diagnostics block final publication) |
| `module/` | Shared stage ABI, loader and stage adapters for Lexer, Parser, Semantic, OIR Lowering, OIR Verifier and Codegen |
| `oir/` | OIR artifact/container, payloads, semantic AST records, maps, lowering, opcode registry and diagnostics |
| `parser/` | Lexer, parser/AST and semantic analysis |
| `semantic/` | Semantic result tables, symbols, types, scopes, annotations, relations and conversions |
| `target/` | Target profile model, validation and parser |
| `codegen/` | Existing code generation implementation and target parser |
| `tests/` | Unit, integration, ABI, stage-module, OIR and target-profile tests |

## Verifier-specific reuse map

- `module/oir_verify_stage_module.c`: `OirVerifyFailure` carries stable verifier diagnostic code plus available function/block/instruction/value/type IDs; `validate_module()` coordinates six validation passes; `report_verify_error()` maps codes to stable messages and code-specific `Suggested fix:` guidance through the existing diagnostic hint field, while preserving skipped-pass hints and the shared OCC ABI. `validate_ssa_uses()` also builds a use-count table; `report_unused_value_warnings()` emits advisory warning 8621 for unused SSA values only after all validity passes succeed and output capacity is confirmed, preventing duplicate diagnostics on buffer retries. It caps individual warnings at 32 and emits note 8622 for any omitted remainder. Refactor this implementation; do not create a second verifier module.
- `oir/oir_module.c` + `oir/oir_module.h`: canonical OIR_MODULE reader/writer and accessors. Reuse its accessors rather than reimplementing payload decoding.
- `oir/oir_module_opcode.c` + `oir/oir_module_opcode.h`: opcode registry and `oir_opcode_validate_shape()` for operand count/kinds and result-presence rules. The verifier reuses this helper before opcode-specific semantic/type checks; extend the registry/contract rather than duplicating opcode tables.
- `module/occ_module_api.h` + `module/occ_module_api.c`: common stage ABI and diagnostics; do not add a verifier-only ABI.
- `tests/test_oir_verify_stage_module.c`: existing verifier fixtures and tests, including exact diagnostic-code assertions for SSA use, CFG edge, function entry, SSA definition, terminator and malformed payload; extend these before introducing a parallel test harness.
- `TASKS.md` and `OIR_VERIFIER_SPEC.md`: implementation backlog and behavioral contract.

## Pending indexing

- Function-level inventory for the files under `omnicore-sdk/src/tests/`.
- Public function declarations and types exported by all `.h` files.
- Non-C sources outside `omnicore-sdk/src/` (for example, build scripts and other language components) if they become relevant to an implementation task.

## Change log

- 2026-11-02: Initial source-tree snapshot and first-pass function catalogue added. File list covers all 126 C/header files under `omnicore-sdk/src/`; function-level extraction covers all 25 non-test production C implementation files. Test implementation function names and header API declarations remain pending.
- 2026-11-02: Verifier now reuses the existing opcode shape validator; a malformed extra-operand regression case was added. No new source function or file was introduced.
- 2026-11-02: OIR Verifier adds bounded aggregation for independent SSA value-record failures (diagnostic 8614; overflow 8624), with a two-record regression fixture. Type and SSA prerequisite tables now aggregate independently; dependent passes remain skipped on prerequisite failure.

- 2026-11-02: OIR Verifier adds bounded instruction-result reverse-link aggregation (diagnostic 8614; overflow 8624), with a duplicate-result CALL regression fixture and a diagnostic message covering both value-record and instruction-link inconsistencies whose wire shape is valid at codec level. The check runs only after the SSA value table passes and skips dependent structural/instruction/CFG/terminator/dominance/use validation on failure.

- 2026-11-02: OIR Verifier extracts a shared local type-contract helper for constant/arithmetic opcodes and aggregates up to 32 independent type failures (8616); omitted failures use 8625. A two-instruction regression fixture confirms both errors are reported before dependent passes. The main instruction pass reuses the same helper; no duplicate type-rule implementation was introduced.
- 2026-11-02: Opcode type-overflow diagnostic 8625 now explicitly explains that dependent validation passes were skipped; its remediation remains specific to the omitted constant/arithmetic type contracts.

- 2026-11-02: Extended `validate_instruction_type_contract()` to NEG, CMP_EQ/NE/LT/LE/GT/GE and CAST; the aggregation preflight and main instruction pass share the same rules. Added malformed-contract regression fixtures (variants 15–17) and documented the bounded scope. LOAD/STORE and CALL remain deferred pending pointer/memory and signature models.

- 2026-11-02: Added `AST_OIR_COMPLETION_PLAN.md` as the explicit AST/semantic/lowering/OIR checklist and Codegen gate. `ROADMAP.md` and `TASKS.md` now prioritize AST contracts, semantic completeness, lowering coverage and full OIR verification before backend expansion.

- 2026-11-02: Added `NEXSUS_AST_SYNTAX_MATRIX.md`, comparing README-defined syntax against current AST tags/payloads and identifying model gaps (lambda/anonymous function, conditional action, select/scan, ruleset/apply/on, loop normalization, aggregate forms and relocate tracing). This is an initial source-backed matrix; parser/codec/semantic implementation coverage remains to be audited and tested.

- 2026-11-02: Parser grammar trace added to `NEXSUS_AST_SYNTAX_MATRIX.md`: `if/elsif/els` and conditional action are represented by AST_IF; C parser lacks select/scan, rules/apply/on, lambda/function-expression and dedicated relocate support. Unified loop has partial legacy payload (0..3) and rolling/unroll parity remains open. `TASKS.md` tracks these concrete gaps.

- 2026-11-02: AST implementation audit pins the required complete-node integration points to `ast.h`, five `ast.c` switches (size/print/destroy/serialize/deserialize), `parser.c`, lexer token dispatch and `tests/test_parser.c`. Matrix now defines the implementation sequence: select/scan → rules → lambda → relocate → loop parity; no AST-only partial node additions.

- 2026-11-02: `NEXSUS_AST_SYNTAX_MATRIX.md` now defines the concrete select/scan AST payloads, contextual parser recognition (preserving identifier compatibility), constructor/binding pattern representation, arm-local binding rules, duplicate-default validation and pointer-free codec contract. The parser, AST codec and OIR bridge are implemented; semantic exhaustiveness and lowering remain pending.


## AST / OIR select-scan implementation snapshot — 2 Kasım 2026

The C frontend now includes six append-only AST node kinds for select/scan and patterns. Existing OIR node IDs 1–80 are unchanged; IDs 81–86 are appended.

Changed production files and responsibilities:

- `omnicore-sdk/src/ast/ast.h`: `AST_SELECT`, `AST_SELECT_ARM`, `AST_SCAN`, `AST_SCAN_ARM`, `AST_PATTERN_BINDING`, `AST_PATTERN_CONSTRUCTOR` payloads.
- `omnicore-sdk/src/ast/ast.c`: `get_node_size()`, `ast_print_recursive()`, `ast_destroy_recursive()`, `ast_serialize_recursive()`, `ast_deserialize_one()` now cover all six node kinds.
- `omnicore-sdk/src/parser/parser.c`: `parser_identifier_is()`, `parse_pattern()`, `parse_select_scan()`; contextual statement dispatch preserves ordinary identifiers named `select` and `scan` outside this construct position.
- `omnicore-sdk/src/oir/oir_ast_map.h` / `oir_ast_map.c`: stable registry size 97 and appended mappings 81–97.
- `omnicore-sdk/src/oir/oir_ast_frontend_index.c`: child-field mapping and counts for select/scan/pattern nodes.
- `omnicore-sdk/src/oir/oir_ast_frontend_writer.c`: OIR scalar/string/reference emission for the six nodes.
- `omnicore-sdk/src/oir/oir_ast_frontend_reader.c`: disconnected string cleanup, scalar restoration and child ownership linking.
- `omnicore-sdk/src/oir/oir_ast_field_schema.c`: required field counts, wire types and nullable pattern names.
- `omnicore-sdk/src/tests/test_parser.c`: parse shape, duplicate default, empty constructor and AST binary round-trip regression.
- `omnicore-sdk/src/tests/test_parser_ast_oir_roundtrip.c`: select/scan OIR payload materialization and byte-canonical re-encode regression.
- `omnicore-sdk/src/tests/test_oir_ast_map.c`, `test_oir_ast_field_schema.c`: 86-node registry and field schema coverage.

The implementation is committed to `refactor/c-core-roadmap`; full CI has not yet been confirmed. Semantic pattern scopes, exhaustiveness and lowering are not claimed complete. The repository-wide C source count remains unchanged; this snapshot is an update to existing files.

- `omnicore-sdk/src/oir/oir_ast_node_table.h`: `OIR_AST_NODE_KIND_MAX` is 97; IDs 1–80 remain stable, select/scan/pattern IDs are 81–86, and rules/apply/on/lambda/relocate/unroll IDs are 87–96; array literal is 97.
- Fixture storage in `test_oir_ast_frontend_writer.c` and `test_oir_ast_frontend_reader.c` includes the new AST payload layouts.
- **Validation:** CI run `41451812569` passed Windows, Ubuntu and macOS build/test, Ubuntu ASan/UBSan and Valgrind.

## AST syntax implementation snapshot — 2 Kasım 2026

The pre-Codegen AST syntax gap set now has parser/AST/OIR representation for select/scan, ruleset and rule kinds, apply-rules, on-block, expression/block lambdas, relocate and unroll. Baseline semantic scope/type checks are now implemented for these constructs; exhaustiveness, full effect/ownership semantics and lowering remain open.

- `omnicore-sdk/src/ast/ast.h`: append-only AST kinds 81–96; payloads for `AST_RULESET_DECL`, `AST_RULE_BARRIER`, `AST_RULE_TRIGGER`, `AST_RULE_ALWAYS`, `AST_RULE_DEFAULT`, `AST_APPLY_RULES`, `AST_ON_BLOCK`, `AST_LAMBDA`, `AST_RELOCATE`, `AST_UNROLL`.
- `omnicore-sdk/src/ast/ast.c`: allocation size, printer, destroy, binary serializer and deserializer cases for all new kinds.
- `omnicore-sdk/src/parser/parser.c`: contextual rules/apply/on/unroll statement dispatch; ruleset grammar; expression/block lambda parsing; dedicated relocate construction; foreach `in` support without reserving `in` globally.
- `omnicore-sdk/src/lexer/lexer.c`: recognize `_>` before generic underscore-prefixed identifier scanning; preserve `?(count, delay ms)->target` retry metadata in `AST_NEXUS_FLOW`, consume optional `ms`, and reject overflow.
- `omnicore-sdk/src/oir/oir_ast_map.c`: OIR IDs 87–96 appended; IDs 1–86 unchanged.
- `omnicore-sdk/src/oir/oir_ast_frontend_index.c`, `oir_ast_frontend_writer.c`, `oir_ast_frontend_reader.c`, `oir_ast_field_schema.c`: child fields, scalar/string metadata and materialization registered for all ten new node kinds.
- `OIR_AST_NODE_REGISTRY.md`: stable node registry and field schema extended through ID 96.
- `omnicore-sdk/src/tests/test_parser.c`: parser shape coverage for barrier/trigger/always/default, apply, on, expression/block lambda, foreach-in, unroll, relocate and rolling retry; AST binary codec round-trip.
- `omnicore-sdk/src/semantic/semantic.c`: arm-local pattern binding scopes; ruleset symbols/signatures and trigger event names; apply argument count/type checks; on-event validation; lambda parameter scopes; relocate type compatibility; non-negative integer-literal unroll validation.
- `omnicore-sdk/src/tests/test_semantic.c`: valid/invalid pattern scope, ruleset apply/on event, duplicate binding and relocate type mismatch regressions.
- `omnicore-sdk/src/tests/test_semantic_result_integration.c`: resolver-backed scope visibility for select pattern bindings, lambda parameters and ruleset parameters.
- `omnicore-sdk/src/tests/test_oir_ast_frontend_writer.c` / `test_oir_ast_frontend_reader.c`: all-kind payload writer/reader fixtures include the new payload layouts.
- **Validation:** CI run `41462178481` passed Windows, Ubuntu and macOS build/test plus Ubuntu ASan/UBSan and Valgrind.

## Array literal AST / OIR snapshot — 2 Kasım 2026
- `AST_ARRAY_LITERAL` is appended as frontend node kind 97; existing AST enum IDs remain unchanged.
- `parse_primary()` parses empty, comma-separated and nested bracket literals into an ordered owned element chain.
- `ast.c` covers allocation, print, destroy and binary codec for the array node; parser tests cover nested matrix and empty arrays plus binary round-trip.
- OIR stable node ID 97 is registered. Frontend index, writer, reader and field schema preserve the ordered element chain; reader test verifies two ordered children.
- Remaining data-model gaps: array type declarators (`T[]`, `T[n]`), multidimensional declared dimensions, map type syntax/operations, and Vec2/3/4 semantic dimension/SIMD validation.

- `omnicore-sdk/src/semantic/semantic.c`: array literals are checked for homogeneous immediate element types and receive the generic aggregate type `array`; precise element/dimension types and explicit array declarations are still pending.
