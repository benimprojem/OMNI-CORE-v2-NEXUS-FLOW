#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_semantic_ast_artifact.h"
#include "diagnostics.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static void set_section(
    OirSectionInput* section,
    uint16_t type,
    uint16_t version,
    uint32_t flags,
    const uint8_t* data,
    size_t length
) {
    section->type = type;
    section->version = version;
    section->flags = flags;
    section->data = data;
    section->length = length;
}

int main(void) {
    uint8_t tlv_bytes[16];
    uint8_t ast_payload[OIR_AST_PAYLOAD_HEADER_SIZE +
        OIR_AST_NODE_RECORD_SIZE + sizeof(tlv_bytes)];
    uint8_t scopes[OIR_SEMANTIC_SCOPES_HEADER_SIZE +
        OIR_SEMANTIC_SCOPE_RECORD_SIZE];
    uint8_t types[OIR_SEMANTIC_TYPES_HEADER_SIZE + OIR_SEMANTIC_TYPE_RECORD_SIZE + 3u];
    uint8_t symbols[OIR_SEMANTIC_SYMBOLS_HEADER_SIZE];
    uint8_t annotations[OIR_SEMANTIC_ANNOTATIONS_HEADER_SIZE +
        OIR_SEMANTIC_ANNOTATION_RECORD_SIZE];
    uint8_t relations[OIR_SEMANTIC_RELATIONS_HEADER_SIZE];
    uint8_t conversions[OIR_SEMANTIC_CONVERSIONS_HEADER_SIZE];
    uint8_t runtime_checks[OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE + OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE];
    uint8_t artifact[2048];
    uint8_t mutated_artifact[2048];
    uint8_t bad_ast[sizeof(ast_payload)];
    uint8_t zero_ref[4] = { 0u, 0u, 0u, 0u };
    OirAstTlvWriter tlv_writer;
    OirAstNodeRecord root;
    OirArtifactHeader header;
    OirSectionInput sections[8];
    OirSemanticScope root_scope = { 1u, 0u, 0u, 0u, 0u };
    OirSemanticType root_type = { 1u, OIR_SEMANTIC_TYPE_PRIMITIVE, 0u, 0u, 3u, 0u, 0u };
    OirSemanticRuntimeCheck runtime_check = { 1u, 1u, 1u, 1u,
        OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u };
    OirSemanticRuntimeCheck decoded_runtime_check;
    OirSemanticAstArtifactView view;
    OirSemanticAnnotation capture_annotation = {
        1u, 1u, 0u, 0u, OIR_SEMANTIC_VALUE_LVALUE,
        OIR_SEMANTIC_ANNOTATION_FLAG_THREAD_CAPTURE
    };
    OirSemanticAnnotation decoded_annotation;
    uint32_t incoming[1], owner_scope[2];
    uint8_t visited[1];
    OirAstGraphStackEntry stack[1];
    size_t tlv_written = 0u, ast_written = 0u, scope_written = 0u;
    size_t type_written = 0u, symbol_written = 0u, annotation_written = 0u;
    size_t runtime_check_written = 0u;
    size_t relation_written = 0u, conversion_written = 0u;
    size_t artifact_written = 0u;

    oir_ast_tlv_writer_init(&tlv_writer, tlv_bytes, sizeof(tlv_bytes));
    CHECK(oir_ast_tlv_write(&tlv_writer, 1u, OIR_AST_VALUE_NODE_REF,
        0u, zero_ref, sizeof(zero_ref)) == OIR_STATUS_OK);
    tlv_written = tlv_writer.used;

    memset(&root, 0, sizeof(root));
    root.node_id = 1u;
    root.node_kind_id = 1u; /* AST_PROGRAM */
    root.field_data_length = (uint32_t)tlv_written;
    CHECK(oir_ast_node_table_write(ast_payload, sizeof(ast_payload),
        &root, 1u, 1u, tlv_bytes, (uint32_t)tlv_written,
        NULL, 0u, &ast_written) == OIR_STATUS_OK);

    CHECK(oir_semantic_scopes_write(scopes, sizeof(scopes),
        &root_scope, 1u, &scope_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_types_write(types, sizeof(types),
        &root_type, 1u, (const uint8_t*)"u32", 3u, &type_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_symbols_write(symbols, sizeof(symbols),
        NULL, 0u, NULL, 0u, &symbol_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_annotations_write(annotations, sizeof(annotations),
        &capture_annotation, 1u, &annotation_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_relations_write(relations, sizeof(relations),
        NULL, 0u, NULL, 0u, &relation_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_conversions_write(conversions, sizeof(conversions),
        NULL, 0u, &conversion_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_runtime_checks_write(runtime_checks,
        sizeof(runtime_checks), &runtime_check, 1u,
        &runtime_check_written) == OIR_STATUS_OK);

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_SEMANTIC_AST;
    header.payload_schema_major = OIR_SEMANTIC_AST_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_SEMANTIC;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 42u;

    set_section(&sections[0], OIR_SECTION_PAYLOAD, 1u,
        OIR_SECTION_FLAG_REQUIRED, ast_payload, ast_written);
    set_section(&sections[1], OIR_SECTION_SEMANTIC_SCOPES, 1u,
        OIR_SECTION_FLAG_REQUIRED, scopes, scope_written);
    set_section(&sections[2], OIR_SECTION_SEMANTIC_TYPES, 1u,
        OIR_SECTION_FLAG_REQUIRED, types, type_written);
    set_section(&sections[3], OIR_SECTION_SEMANTIC_SYMBOLS, 1u,
        OIR_SECTION_FLAG_REQUIRED, symbols, symbol_written);
    set_section(&sections[4], OIR_SECTION_SEMANTIC_ANNOTATIONS, 1u,
        OIR_SECTION_FLAG_REQUIRED, annotations, annotation_written);
    set_section(&sections[5], OIR_SECTION_SEMANTIC_RELATIONS, 1u,
        OIR_SECTION_FLAG_REQUIRED, relations, relation_written);
    set_section(&sections[6], OIR_SECTION_SEMANTIC_CONVERSIONS, 1u,
        0u, conversions, conversion_written);
    set_section(&sections[7], OIR_SECTION_SEMANTIC_RUNTIME_CHECKS, 1u,
        0u, runtime_checks, runtime_check_written);

    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 6u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_OK);
    CHECK(view.envelope.header.job_id == 42u &&
        view.ast.node_count == 1u && view.scopes.record_count == 1u &&
        view.types.record_count == 1u && view.symbols.record_count == 0u &&
        view.annotations.record_count == 1u && view.relations.record_count == 0u &&
        view.has_conversions == 0u && view.has_runtime_checks == 0u);
    CHECK(oir_semantic_annotations_get(
        &view.annotations, 0u, &decoded_annotation) == OIR_STATUS_OK);
    CHECK(decoded_annotation.node_id == 1u &&
        decoded_annotation.flags == OIR_SEMANTIC_ANNOTATION_FLAG_THREAD_CAPTURE);

    /* Schema 1.5 carries allocation memory-domain flags; 1.4 must reject them. */
    capture_annotation.flags = OIR_SEMANTIC_ANNOTATION_FLAG_THREAD_CAPTURE |
        OIR_SEMANTIC_ANNOTATION_FLAG_MEMORY_DOMAIN_AREA;
    CHECK(oir_semantic_annotations_write(annotations, sizeof(annotations),
        &capture_annotation, 1u, &annotation_written) == OIR_STATUS_OK);
    sections[4].data = annotations;
    sections[4].length = annotation_written;
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 6u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_OK);
    CHECK(oir_semantic_annotations_get(
        &view.annotations, 0u, &decoded_annotation) == OIR_STATUS_OK);
    CHECK((decoded_annotation.flags &
        OIR_SEMANTIC_ANNOTATION_FLAG_MEMORY_DOMAIN_AREA) != 0u);
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR - 2u;
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 6u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_INVALID_SECTION);
    capture_annotation.flags = OIR_SEMANTIC_ANNOTATION_FLAG_THREAD_CAPTURE;
    CHECK(oir_semantic_annotations_write(annotations, sizeof(annotations),
        &capture_annotation, 1u, &annotation_written) == OIR_STATUS_OK);
    sections[4].data = annotations;
    sections[4].length = annotation_written;
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;

    /* Schema 1.0 remains readable when no 1.1 Group records or annotation flags are present. */
    capture_annotation.flags = 0u;
    CHECK(oir_semantic_annotations_write(annotations, sizeof(annotations),
        &capture_annotation, 1u, &annotation_written) == OIR_STATUS_OK);
    sections[4].data = annotations;
    sections[4].length = annotation_written;
    header.payload_schema_minor = 0u;
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 6u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_OK);
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;

    /* Optional conversion and runtime-check sections are accepted. */
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 7u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_OK);
    CHECK(view.has_conversions == 1u && view.conversions.record_count == 0u);
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 8u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_OK);
    CHECK(view.has_runtime_checks == 1u &&
        view.runtime_checks.record_count == 1u);
    CHECK(oir_semantic_runtime_checks_get(&view.runtime_checks, 0u,
        &decoded_runtime_check) == OIR_STATUS_OK);
    CHECK(decoded_runtime_check.node_id == 1u &&
        decoded_runtime_check.source_type_id == 1u &&
        decoded_runtime_check.constraint_type_id == 1u &&
        decoded_runtime_check.kind == OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE);

    /* Runtime-check records are a 1.6 extension and references must resolve. */
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR - 1u;
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 8u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_INVALID_SECTION);
    header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;
    runtime_checks[OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE + 8u] = 2u;
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 8u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_INVALID_SECTION);
    runtime_checks[OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE + 8u] = 1u;

    /* Missing mandatory RELATIONS section. */
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 5u, &artifact_written) == OIR_STATUS_OK);
    CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
        incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
        OIR_STATUS_INVALID_SECTION);

    /* A mandatory semantic section cannot be duplicated. */
    {
        OirSectionInput duplicate[7];
        memcpy(duplicate, sections, 6u * sizeof(sections[0]));
        duplicate[6] = sections[1];
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            duplicate, 7u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_SECTION);
    }

    /* Section versions and required flags are part of the artifact contract. */
    {
        OirSectionInput bad_sections[6];
        memcpy(bad_sections, sections, sizeof(bad_sections));
        bad_sections[1].version = 2u;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            bad_sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_SECTION);

        memcpy(bad_sections, sections, sizeof(bad_sections));
        bad_sections[1].flags = 0u;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            bad_sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_SECTION);
    }


    /* Unconsumed known optional sections may be skipped; required ones may not. */
    {
        uint8_t metadata[1] = { 0x5au };
        OirSectionInput extension_sections[7];
        memcpy(extension_sections, sections, 6u * sizeof(sections[0]));
        set_section(&extension_sections[6], OIR_SECTION_METADATA, 1u,
            OIR_SECTION_FLAG_REQUIRED, metadata, sizeof(metadata));
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            extension_sections, 7u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_UNKNOWN_REQUIRED_SECTION);

        extension_sections[6].flags = 0u;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            extension_sections, 7u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_OK);
    }

    /* Wrong artifact kind or non-final validity cannot be opened as SEMANTIC_AST. */
    {
        OirArtifactHeader bad_header = header;
        bad_header.artifact_kind = OIR_KIND_AST;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &bad_header,
            sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_HEADER);

        bad_header = header;
        bad_header.producer_stage_id = OCC_STAGE_PARSER;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &bad_header,
            sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_HEADER);

        bad_header = header;
        bad_header.validity = OIR_VALIDITY_PARTIAL;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &bad_header,
            sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) ==
            OIR_STATUS_INVALID_HEADER);
    }

    /* The embedded AST itself is validated before semantic views are published. */
    {
        OirSectionInput bad_ast_sections[6];
        memcpy(bad_ast, ast_payload, ast_written);
        /* Corrupt the root NODE_REF value to an out-of-range node ID. */
        bad_ast[OIR_AST_PAYLOAD_HEADER_SIZE + OIR_AST_NODE_RECORD_SIZE +
            OIR_AST_TLV_HEADER_SIZE] = 2u;
        memcpy(bad_ast_sections, sections, sizeof(bad_ast_sections));
        bad_ast_sections[0].data = bad_ast;
        CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
            bad_ast_sections, 6u, &artifact_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u) !=
            OIR_STATUS_OK);
    }

    /* Sweep every byte of a valid complete artifact under the same bounded reader. */
    CHECK(oir_artifact_write(artifact, sizeof(artifact), &header,
        sections, 6u, &artifact_written) == OIR_STATUS_OK);
    {
        size_t mutation_index;
        for (mutation_index = 0u; mutation_index < artifact_written;
            ++mutation_index) {
            memcpy(mutated_artifact, artifact, artifact_written);
            mutated_artifact[mutation_index] ^= 0x80u;
            (void)oir_semantic_ast_artifact_open(
                mutated_artifact, artifact_written, &view,
                incoming, 1u, visited, 1u, stack, 1u, owner_scope, 2u);
        }
    }

    /* FUNCTION_PARAMETER relations may reference the append-only
       AST_VARIADIC_PARAM node and carry no type ID. */
    {
        static const uint8_t variadic_name[] = { '.', '.', '.' };
        uint8_t variadic_ast_bytes[OIR_AST_PAYLOAD_HEADER_SIZE +
            3u * OIR_AST_NODE_RECORD_SIZE];
        uint8_t variadic_scopes_bytes[OIR_SEMANTIC_SCOPES_HEADER_SIZE +
            OIR_SEMANTIC_SCOPE_RECORD_SIZE];
        uint8_t variadic_types_bytes[OIR_SEMANTIC_TYPES_HEADER_SIZE];
        uint8_t variadic_symbols_bytes[OIR_SEMANTIC_SYMBOLS_HEADER_SIZE +
            OIR_SEMANTIC_SYMBOL_RECORD_SIZE + 3u];
        uint8_t variadic_annotations_bytes[OIR_SEMANTIC_ANNOTATIONS_HEADER_SIZE];
        uint8_t variadic_relations_bytes[OIR_SEMANTIC_RELATIONS_HEADER_SIZE +
            OIR_SEMANTIC_RELATION_RECORD_SIZE + 3u];
        OirAstNodeRecord variadic_nodes[3];
        /* Root scope has no parent, no owner node, and depth zero. */
        OirSemanticScope variadic_scope = { 1u, 0u, 0u, 0u, 0u };
        OirSemanticSymbol variadic_symbol;
        OirSemanticRelation variadic_relation;
        OirAstNodeTableView variadic_ast_view;
        OirSemanticScopesView variadic_scope_view;
        OirSemanticTypesView variadic_type_view;
        OirSemanticSymbolsView variadic_symbol_view;
        OirSemanticAnnotationsView variadic_annotation_view;
        OirSemanticRelationsView variadic_relation_view;
        uint32_t variadic_owner_scope[4];
        size_t variadic_ast_written = 0u, variadic_scope_written = 0u;
        size_t variadic_type_written = 0u, variadic_symbol_written = 0u;
        size_t variadic_annotation_written = 0u, variadic_relation_written = 0u;

        memset(variadic_nodes, 0, sizeof(variadic_nodes));
        variadic_nodes[0].node_id = 1u;
        variadic_nodes[0].node_kind_id = 1u; /* AST_PROGRAM */
        variadic_nodes[1].node_id = 2u;
        variadic_nodes[1].node_kind_id = 4u; /* AST_FUNC_DECL */
        variadic_nodes[2].node_id = 3u;
        variadic_nodes[2].node_kind_id = 104u; /* AST_VARIADIC_PARAM */
        CHECK(oir_ast_node_table_write(variadic_ast_bytes,
            sizeof(variadic_ast_bytes), variadic_nodes, 3u, 1u,
            NULL, 0u, NULL, 0u, &variadic_ast_written) == OIR_STATUS_OK);
        CHECK(oir_ast_node_table_open(variadic_ast_bytes,
            variadic_ast_written, &variadic_ast_view) == OIR_STATUS_OK);

        CHECK(oir_semantic_scopes_write(variadic_scopes_bytes,
            sizeof(variadic_scopes_bytes), &variadic_scope, 1u,
            &variadic_scope_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_scopes_open(variadic_scopes_bytes,
            variadic_scope_written, &variadic_scope_view) == OIR_STATUS_OK);
        CHECK(oir_semantic_types_write(variadic_types_bytes,
            sizeof(variadic_types_bytes), NULL, 0u, NULL, 0u,
            &variadic_type_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_types_open(variadic_types_bytes,
            variadic_type_written, &variadic_type_view) == OIR_STATUS_OK);

        memset(&variadic_symbol, 0, sizeof(variadic_symbol));
        variadic_symbol.symbol_id = 1u;
        variadic_symbol.scope_id = 1u;
        variadic_symbol.declaration_node_id = 2u;
        variadic_symbol.kind = OIR_SEMANTIC_SYMBOL_FUNCTION;
        variadic_symbol.name_length = 3u;
        variadic_symbol.first_relation = 1u;
        variadic_symbol.relation_count = 1u;
        CHECK(oir_semantic_symbols_write(variadic_symbols_bytes,
            sizeof(variadic_symbols_bytes), &variadic_symbol, 1u,
            (const uint8_t*)"log", 3u, &variadic_symbol_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_symbols_open(variadic_symbols_bytes,
            variadic_symbol_written, &variadic_symbol_view) == OIR_STATUS_OK);

        CHECK(oir_semantic_annotations_write(variadic_annotations_bytes,
            sizeof(variadic_annotations_bytes), NULL, 0u,
            &variadic_annotation_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_annotations_open(variadic_annotations_bytes,
            variadic_annotation_written,
            &variadic_annotation_view) == OIR_STATUS_OK);

        memset(&variadic_relation, 0, sizeof(variadic_relation));
        variadic_relation.owner_symbol_id = 1u;
        variadic_relation.kind = OIR_SEMANTIC_RELATION_FUNCTION_PARAMETER;
        variadic_relation.ordinal = 0u;
        variadic_relation.related_node_id = 3u;
        variadic_relation.name_length = 3u;
        variadic_relation.type_id = 0u;
        CHECK(oir_semantic_relations_write(variadic_relations_bytes,
            sizeof(variadic_relations_bytes), &variadic_relation, 1u,
            variadic_name, (uint32_t)sizeof(variadic_name),
            &variadic_relation_written) == OIR_STATUS_OK);
        CHECK(oir_semantic_relations_open(variadic_relations_bytes,
            variadic_relation_written, &variadic_relation_view) == OIR_STATUS_OK);

        CHECK(oir_semantic_ast_validate_references(
            &variadic_ast_view, &variadic_scope_view, &variadic_type_view,
            &variadic_symbol_view, &variadic_annotation_view,
            &variadic_relation_view, NULL, variadic_owner_scope,
            sizeof(variadic_owner_scope) / sizeof(variadic_owner_scope[0])) ==
            OIR_STATUS_OK);
    }

    puts("OIR SEMANTIC_AST complete artifact validation tests passed.");
    return 0;
}
