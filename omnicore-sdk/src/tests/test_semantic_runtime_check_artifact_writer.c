#ifdef NDEBUG
#undef NDEBUG
#endif
#include "semantic.h"
#include "lexer.h"
#include "oir_ast_frontend_writer.h"
#include "oir_semantic_ast_artifact.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

typedef struct ResolverContext {
    const OirAstPointerIndexEntry* entries;
    size_t capacity;
} ResolverContext;

static uint32_t resolve_node_id(void* user_context, const ASTNode* node) {
    const ResolverContext* resolver = (const ResolverContext*)user_context;
    return oir_ast_frontend_index_lookup(resolver->entries, resolver->capacity, node);
}

int main(void) {
    static const char source[] =
        "f:main(index!u32) { v:text!str = \"abc\"; v:item!byte = text[index]; "
        "v:letter!char = cast(index, char); "
        "v:constant!char = cast(cast(65, rune), char); }";
    ParserContext* parser = parser_init_source(
        "runtime-check-writer.nxf", (const uint8_t*)source, sizeof(source) - 1u);
    OirAstPointerIndexEntry index[128];
    ResolverContext resolver;
    SemanticContext semantic;
    ASTFuncDecl* function;
    ASTNode* statement;
    ASTIndexAccess* access = NULL;
    ASTNode* scalar_cast = NULL;
    uint32_t node_count = 0u;
    OirAstFrontendRequirements requirements;
    OirAstNodeRecord* records = NULL;
    uint8_t *fields = NULL, *strings = NULL, *payload = NULL, *artifact = NULL;
    uint32_t *incoming = NULL, *owner_scope = NULL;
    uint8_t* visited = NULL;
    OirAstGraphStackEntry* graph_stack = NULL;
    OirSemanticAstArtifactView view;
    size_t payload_written = 0u, artifact_written = 0u;
    int semantic_initialized = 0;
    int result = 1;

    if (!parser) return 1;
    memset(index, 0, sizeof(index));
    if (parser_run(parser) != PARSER_STATUS_OK ||
        parser->error_count != 0 || !parser->ast_root) goto done;
    if (oir_ast_frontend_index_build((ASTNode*)parser->ast_root,
            index, 128u, &node_count) != OIR_STATUS_OK) goto done;
    resolver.entries = index;
    resolver.capacity = 128u;

    function = (ASTFuncDecl*)((ASTProgram*)parser->ast_root)->declarations;
    if (!function || !function->body || function->body->type != AST_BLOCK) goto done;
    for (statement = ((ASTBlock*)function->body)->statements;
         statement; statement = statement->next) {
        if (statement->type == AST_VAR_DECL) {
            ASTVarDecl* variable = (ASTVarDecl*)statement;
            if (variable->name && strcmp(variable->name, "item") == 0 &&
                variable->initializer &&
                variable->initializer->type == AST_INDEX_ACCESS)
                access = (ASTIndexAccess*)variable->initializer;
            if (variable->name && strcmp(variable->name, "letter") == 0 &&
                variable->initializer)
                scalar_cast = variable->initializer;
        }
    }
    if (!access) goto done;

    semantic_init(&semantic, "runtime-check-writer.nxf", NULL);
    semantic_initialized = 1;
    semantic_attach_node_id_resolver(&semantic, resolve_node_id, &resolver);
    semantic_check(&semantic, (ASTNode*)parser->ast_root);
    if (semantic.error_count != 0 ||
        semantic.result_status != SEMANTIC_RESULT_OK ||
        semantic_finalize_result(&semantic, node_count) != SEMANTIC_RESULT_OK ||
        semantic.result.runtime_check_count != 2u) goto done;

    if (oir_ast_frontend_measure((ASTNode*)parser->ast_root,
            index, 128u, node_count, &requirements) != OIR_STATUS_OK) goto done;
    records = (OirAstNodeRecord*)calloc(node_count, sizeof(*records));
    fields = (uint8_t*)malloc(requirements.field_data_length ?
        requirements.field_data_length : 1u);
    strings = (uint8_t*)malloc(requirements.string_table_length ?
        requirements.string_table_length : 1u);
    payload = (uint8_t*)malloc(requirements.payload_size);
    artifact = (uint8_t*)malloc(65536u);
    incoming = (uint32_t*)calloc(node_count, sizeof(*incoming));
    visited = (uint8_t*)calloc(node_count, sizeof(*visited));
    graph_stack = (OirAstGraphStackEntry*)calloc(node_count, sizeof(*graph_stack));
    owner_scope = (uint32_t*)calloc((size_t)node_count + 1u, sizeof(*owner_scope));
    if (!records || !fields || !strings || !payload || !artifact ||
        !incoming || !visited || !graph_stack || !owner_scope) goto done;

    if (oir_ast_frontend_write_payload((ASTNode*)parser->ast_root,
            index, 128u, node_count, records, node_count,
            fields, requirements.field_data_length,
            strings, requirements.string_table_length,
            payload, requirements.payload_size, &payload_written,
            &requirements) != OIR_STATUS_OK ||
        oir_semantic_ast_artifact_write(payload, payload_written,
            &semantic.result, 2201u, artifact, 65536u,
            &artifact_written) != OIR_STATUS_OK ||
        oir_semantic_ast_artifact_open(artifact, artifact_written, &view,
            incoming, node_count, visited, node_count,
            graph_stack, node_count, owner_scope, (size_t)node_count + 1u)
            != OIR_STATUS_OK ||
        !view.has_runtime_checks || view.runtime_checks.record_count != 2u)
        goto done;

    {
        uint32_t i, string_checks = 0u, scalar_checks = 0u;
        for (i = 0u; i < view.runtime_checks.record_count; ++i) {
            OirSemanticRuntimeCheck decoded;
            const SemanticResultRuntimeCheck* original = NULL;
            uint32_t j;
            if (oir_semantic_runtime_checks_get(&view.runtime_checks, i, &decoded)
                    != OIR_STATUS_OK)
                goto done;
            for (j = 0u; j < semantic.result.runtime_check_count; ++j) {
                const SemanticResultRuntimeCheck* candidate =
                    &semantic.result.runtime_checks[j];
                if (candidate->node_id == decoded.node_id &&
                    candidate->operand_ordinal == decoded.operand_ordinal) {
                    original = candidate;
                    break;
                }
            }
            if (!original ||
                decoded.source_type_id != original->source_type_id ||
                decoded.constraint_type_id != original->constraint_type_id ||
                decoded.kind != original->kind || decoded.reserved != 0u)
                goto done;
            if (decoded.kind == SEMANTIC_RESULT_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS) {
                if (decoded.node_id != resolve_node_id(&resolver, (ASTNode*)access))
                    goto done;
                ++string_checks;
            } else if (decoded.kind == SEMANTIC_RESULT_RUNTIME_CHECK_SCALAR_TARGET_RANGE) {
                if (!scalar_cast ||
                    decoded.node_id != resolve_node_id(&resolver, scalar_cast) ||
                    decoded.source_type_id == decoded.constraint_type_id)
                    goto done;
                ++scalar_checks;
            } else {
                goto done;
            }
        }
        if (string_checks != 1u || scalar_checks != 1u) goto done;
    }
    result = 0;

done:
    if (semantic_initialized) semantic_destroy(&semantic);
    parser_destroy(parser);
    free(records); free(fields); free(strings); free(payload); free(artifact);
    free(incoming); free(visited); free(graph_stack); free(owner_scope);
    return result;
}
