#include "module_interface.h"
#include "oir_module_interface_artifact.h"
#include "oir_semantic_ast_artifact.h"
#include "../core/diagnostics.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    goto fail; \
} } while (0)

static int test_public_export_snapshot_and_oir_roundtrip(void) {
    SemanticResult semantic;
    OccModuleInterface interface;
    OirModuleInterfaceArtifactView decoded;
    SemanticResultStatus semantic_status;
    OccModuleInterfaceStatus interface_status;
    OirStatus oir_status;
    uint32_t type_id = 0u, group_id = 0u, function_id = 0u;
    uint32_t private_id = 0u, group_scope = 0u;
    uint32_t left_parameter_id = 0u, right_parameter_id = 0u;
    uint8_t* bytes = NULL;
    size_t written = 0u;
    size_t capacity = 4096u;
    memset(&semantic, 0, sizeof(semantic));
    memset(&interface, 0, sizeof(interface));
    memset(&decoded, 0, sizeof(decoded));

    CHECK(semantic_result_init(&semantic) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_intern_type(&semantic,
        SEMANTIC_RESULT_TYPE_PRIMITIVE, 0u, "u32", 0u, 0u,
        &type_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_symbol(&semantic, 1u, 1u,
        SEMANTIC_RESULT_SYMBOL_GROUP,
        SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED,
        "Math", 0u, &group_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_scope(&semantic, 1u, 1u, 0u, 2u,
        &group_scope) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_symbol(&semantic, group_scope, 3u,
        SEMANTIC_RESULT_SYMBOL_FUNCTION,
        SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC,
        "sum", type_id, &function_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_symbol(&semantic, 1u, 4u,
        SEMANTIC_RESULT_SYMBOL_VARIABLE, 0u,
        "internal_value", type_id, &private_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_symbol(&semantic, group_scope, 6u,
        SEMANTIC_RESULT_SYMBOL_VARIABLE, 0u,
        "left", type_id, &left_parameter_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_symbol(&semantic, group_scope, 7u,
        SEMANTIC_RESULT_SYMBOL_VARIABLE, 0u,
        "right", type_id, &right_parameter_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_relation(&semantic, group_id,
        SEMANTIC_RESULT_RELATION_GROUP_MEMBER, 0u,
        function_id, 3u, "sum", type_id) == SEMANTIC_RESULT_OK);
    /* Private parameter symbols must not cause public signature relations
       to disappear from the module interface. */
    CHECK(semantic_result_add_relation(&semantic, function_id,
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER, 0u,
        left_parameter_id, 6u, "left", type_id) == SEMANTIC_RESULT_OK);
    CHECK(semantic_result_add_relation(&semantic, function_id,
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER, 1u,
        right_parameter_id, 7u, "right", type_id) == SEMANTIC_RESULT_OK);
    /* Preserve a final untyped AST_VARIADIC_PARAM marker through publication. */
    CHECK(semantic_result_add_relation(&semantic, function_id,
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER, 2u,
        0u, 8u, "...", 0u) == SEMANTIC_RESULT_OK);
    semantic_status = semantic_result_finalize(&semantic, 8u);
    CHECK(semantic_status == SEMANTIC_RESULT_OK);

    interface_status = occ_module_interface_build(
        "file:///sdk/dsplibs/math.nxf", &semantic, &interface);
    CHECK(interface_status == OCC_MODULE_INTERFACE_OK);
    CHECK(interface.symbol_count == 2u && interface.type_count == 1u);
    CHECK(interface.relation_count == 4u);
    CHECK(interface.symbols[0].source_symbol_id == group_id);
    CHECK(interface.symbols[1].source_symbol_id == function_id);
    CHECK(interface.symbols[0].source_symbol_id != private_id);
    CHECK(interface.relations[1].kind ==
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER);
    CHECK(interface.relations[1].ordinal == 0u);
    CHECK(interface.relations[1].related_source_symbol_id == 0u);
    CHECK(interface.relations[1].related_node_id == 6u);
    CHECK(interface.relations[1].type_id == type_id);
    CHECK(strcmp(interface.relations[1].name, "left") == 0);
    CHECK(interface.relations[2].ordinal == 1u);
    CHECK(interface.relations[2].related_source_symbol_id == 0u);
    CHECK(interface.relations[2].related_node_id == 7u);
    CHECK(interface.relations[2].type_id == type_id);
    CHECK(strcmp(interface.relations[2].name, "right") == 0);
    CHECK(interface.relations[3].ordinal == 2u);
    CHECK(interface.relations[3].related_node_id == 8u);
    CHECK(interface.relations[3].type_id == 0u);
    CHECK(strcmp(interface.relations[3].name, "...") == 0);

    bytes = (uint8_t*)malloc(capacity);
    CHECK(bytes != NULL);
    oir_status = oir_module_interface_artifact_write(
        &interface, 77u, bytes, capacity, &written);
    CHECK(oir_status == OIR_STATUS_OK && written > 0u);
    CHECK(oir_module_interface_artifact_open(bytes, written, &decoded) ==
        OIR_STATUS_OK);
    CHECK(decoded.envelope.header.artifact_kind == OIR_KIND_MODULE_INTERFACE);
    CHECK(decoded.envelope.header.job_id == 77u);
    CHECK(strcmp(decoded.module_interface.canonical_identity,
        "file:///sdk/dsplibs/math.nxf") == 0);
    CHECK(decoded.module_interface.symbol_count == 2u);
    CHECK(decoded.module_interface.type_count == 1u);
    CHECK(decoded.module_interface.relation_count == 4u);
    CHECK(decoded.module_interface.symbols[0].source_symbol_id == group_id);
    CHECK(strcmp(decoded.module_interface.symbols[0].name, "Math") == 0);
    CHECK((decoded.module_interface.symbols[0].flags &
        SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED) != 0u);
    CHECK(strcmp(decoded.module_interface.symbols[1].name, "sum") == 0);
    CHECK((decoded.module_interface.symbols[1].flags &
        SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC) != 0u);
    CHECK(strcmp(decoded.module_interface.types[0].name, "u32") == 0);
    CHECK(decoded.module_interface.relations[0].related_source_symbol_id ==
        function_id);
    CHECK(decoded.module_interface.relations[1].related_source_symbol_id == 0u);
    CHECK(decoded.module_interface.relations[1].related_node_id == 6u);
    CHECK(decoded.module_interface.relations[1].type_id == type_id);
    CHECK(strcmp(decoded.module_interface.relations[1].name, "left") == 0);
    CHECK(decoded.module_interface.relations[2].related_source_symbol_id == 0u);
    CHECK(decoded.module_interface.relations[2].related_node_id == 7u);
    CHECK(decoded.module_interface.relations[2].type_id == type_id);
    CHECK(strcmp(decoded.module_interface.relations[2].name, "right") == 0);
    CHECK(decoded.module_interface.relations[3].kind ==
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER);
    CHECK(decoded.module_interface.relations[3].related_node_id == 8u);
    CHECK(decoded.module_interface.relations[3].type_id == 0u);
    CHECK(strcmp(decoded.module_interface.relations[3].name, "...") == 0);

    oir_module_interface_artifact_destroy(&decoded);
    bytes[OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE] ^= 0x01u;
    CHECK(oir_module_interface_artifact_open(bytes, written, &decoded) ==
        OIR_STATUS_INVALID_SECTION);
    occ_module_interface_destroy(&interface);
    semantic_result_destroy(&semantic);
    free(bytes);
    return 1;
fail:
    oir_module_interface_artifact_destroy(&decoded);
    occ_module_interface_destroy(&interface);
    semantic_result_destroy(&semantic);
    free(bytes);
    return 0;
}


static int test_oir_projection_keeps_private_parameters(void) {
    OirSemanticAstArtifactView artifact;
    OccModuleInterface interface;
    OirSemanticScope scope = { 1u, 0u, 0u, 0u, 0u };
    OirSemanticType type;
    OirSemanticSymbol symbols[2];
    OirSemanticRelation relation;
    OirAstNodeRecord ast_nodes[3];
    uint8_t envelope_bytes[1] = { 0u };
    uint8_t scopes_bytes[OIR_SEMANTIC_SCOPES_HEADER_SIZE +
        OIR_SEMANTIC_SCOPE_RECORD_SIZE];
    uint8_t types_bytes[OIR_SEMANTIC_TYPES_HEADER_SIZE +
        OIR_SEMANTIC_TYPE_RECORD_SIZE + 3u];
    uint8_t symbols_bytes[OIR_SEMANTIC_SYMBOLS_HEADER_SIZE +
        2u * OIR_SEMANTIC_SYMBOL_RECORD_SIZE + 7u];
    uint8_t annotations_bytes[OIR_SEMANTIC_ANNOTATIONS_HEADER_SIZE];
    uint8_t relations_bytes[OIR_SEMANTIC_RELATIONS_HEADER_SIZE +
        OIR_SEMANTIC_RELATION_RECORD_SIZE + 3u];
    size_t written = 0u;
    memset(&artifact, 0, sizeof(artifact));
    memset(&interface, 0, sizeof(interface));
    memset(&type, 0, sizeof(type));
    memset(symbols, 0, sizeof(symbols));
    memset(&relation, 0, sizeof(relation));
    memset(ast_nodes, 0, sizeof(ast_nodes));

    CHECK(oir_semantic_scopes_write(scopes_bytes, sizeof(scopes_bytes),
        &scope, 1u, &written) == OIR_STATUS_OK);
    CHECK(oir_semantic_scopes_open(scopes_bytes, written,
        &artifact.scopes) == OIR_STATUS_OK);

    type.type_id = 1u;
    type.kind = OIR_SEMANTIC_TYPE_PRIMITIVE;
    type.name_offset = 0u;
    type.name_length = 3u;
    CHECK(oir_semantic_types_write(types_bytes, sizeof(types_bytes),
        &type, 1u, (const uint8_t*)"i32", 3u, &written) == OIR_STATUS_OK);
    CHECK(oir_semantic_types_open(types_bytes, written,
        &artifact.types) == OIR_STATUS_OK);

    symbols[0].symbol_id = 1u;
    symbols[0].scope_id = 1u;
    symbols[0].declaration_node_id = 2u;
    symbols[0].kind = OIR_SEMANTIC_SYMBOL_FUNCTION;
    symbols[0].flags = OIR_SEMANTIC_SYMBOL_FLAG_PUBLIC;
    symbols[0].name_offset = 0u;
    symbols[0].name_length = 4u;
    symbols[0].type_id = 1u;
    symbols[0].first_relation = 1u;
    symbols[0].relation_count = 1u;
    symbols[1].symbol_id = 2u;
    symbols[1].scope_id = 1u;
    symbols[1].declaration_node_id = 3u;
    symbols[1].kind = OIR_SEMANTIC_SYMBOL_VARIABLE;
    symbols[1].name_offset = 4u;
    symbols[1].name_length = 3u;
    symbols[1].type_id = 1u;
    CHECK(oir_semantic_symbols_write(symbols_bytes, sizeof(symbols_bytes),
        symbols, 2u, (const uint8_t*)"callarg", 7u, &written) == OIR_STATUS_OK);
    CHECK(oir_semantic_symbols_open(symbols_bytes, written,
        &artifact.symbols) == OIR_STATUS_OK);

    CHECK(oir_semantic_annotations_write(annotations_bytes,
        sizeof(annotations_bytes), NULL, 0u, &written) == OIR_STATUS_OK);
    CHECK(oir_semantic_annotations_open(annotations_bytes, written,
        &artifact.annotations) == OIR_STATUS_OK);

    relation.owner_symbol_id = 1u;
    relation.kind = OIR_SEMANTIC_RELATION_FUNCTION_PARAMETER;
    relation.ordinal = 0u;
    relation.related_symbol_id = 2u;
    relation.related_node_id = 3u;
    relation.name_offset = 0u;
    relation.name_length = 3u;
    relation.type_id = 1u;
    CHECK(oir_semantic_relations_write(relations_bytes,
        sizeof(relations_bytes), &relation, 1u,
        (const uint8_t*)"arg", 3u, &written) == OIR_STATUS_OK);
    CHECK(oir_semantic_relations_open(relations_bytes, written,
        &artifact.relations) == OIR_STATUS_OK);

    ast_nodes[0].node_id = 1u;
    ast_nodes[0].node_kind_id = 1u;
    ast_nodes[1].node_id = 2u;
    ast_nodes[1].node_kind_id = 4u;
    ast_nodes[2].node_id = 3u;
    ast_nodes[2].node_kind_id = 3u;
    artifact.envelope.bytes = envelope_bytes;
    artifact.envelope.header.artifact_kind = OIR_KIND_SEMANTIC_AST;
    artifact.envelope.header.producer_stage_id = OCC_STAGE_SEMANTIC;
    artifact.envelope.header.validity = OIR_VALIDITY_VALID;
    artifact.envelope.header.payload_schema_major = OIR_SEMANTIC_AST_SCHEMA_MAJOR;
    artifact.envelope.header.payload_schema_minor = OIR_SEMANTIC_AST_SCHEMA_MINOR;
    artifact.ast.node_records = (const uint8_t*)ast_nodes;
    artifact.ast.node_count = 3u;
    artifact.ast.root_node_id = 1u;

    CHECK(occ_module_interface_build_from_oir_view(
        "file:///lib/oir-parameter-test.nxf", &artifact, &interface) ==
        OCC_MODULE_INTERFACE_OK);
    CHECK(interface.symbol_count == 1u);
    CHECK(interface.relation_count == 1u);
    CHECK(interface.relations[0].kind ==
        SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER);
    CHECK(interface.relations[0].ordinal == 0u);
    CHECK(interface.relations[0].related_source_symbol_id == 0u);
    CHECK(interface.relations[0].related_node_id == 3u);
    CHECK(interface.relations[0].type_id == 1u);
    CHECK(strcmp(interface.relations[0].name, "arg") == 0);

    occ_module_interface_destroy(&interface);
    return 1;
fail:
    occ_module_interface_destroy(&interface);
    return 0;
}

static int test_rejects_corrupt_payload_and_nonfinalized_input(void) {
    SemanticResult semantic;
    OccModuleInterface interface;
    OirModuleInterfaceArtifactView decoded;
    uint8_t bytes[128];
    size_t written = 0u;
    memset(&semantic, 0, sizeof(semantic));
    memset(&interface, 0, sizeof(interface));
    memset(&decoded, 0, sizeof(decoded));
    CHECK(semantic_result_init(&semantic) == SEMANTIC_RESULT_OK);
    CHECK(occ_module_interface_build("module://unfinished",
        &semantic, &interface) == OCC_MODULE_INTERFACE_INVALID_SEMANTIC_RESULT);
    memset(bytes, 0, sizeof(bytes));
    CHECK(oir_module_interface_artifact_open(bytes, sizeof(bytes), &decoded) !=
        OIR_STATUS_OK);
    semantic_result_destroy(&semantic);
    occ_module_interface_destroy(&interface);
    return 1;
fail:
    oir_module_interface_artifact_destroy(&decoded);
    occ_module_interface_destroy(&interface);
    semantic_result_destroy(&semantic);
    return 0;
}

int main(void) {
    if (!test_public_export_snapshot_and_oir_roundtrip()) return 1;
    if (!test_oir_projection_keeps_private_parameters()) return 1;
    if (!test_rejects_corrupt_payload_and_nonfinalized_input()) return 1;
    return 0;
}
