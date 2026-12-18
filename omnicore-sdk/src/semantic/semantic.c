#include "semantic.h"

static void semantic_set_result_error(
    SemanticContext* ctx, SemanticResultStatus status
);
static void report_error(
    SemanticContext* ctx, ASTNode* node, ErrorCode code, const char* msg
);
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include <errno.h>
#include <stdint.h>
#include "lexer.h"
#include "../semantic/semantic_import_environment.h"

#define SEMANTIC_RECURSIVE_EFFECT_MAX_ITERATIONS 32u
#define SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES 256u
#define SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS 4096u

static int semantic_fork_clone_function_effects(
    SemanticContext* fork,
    const SemanticFunctionAllocationAlternative* source,
    SemanticFunctionAllocationAlternative** output
);
static int semantic_slot_is_nominal_type(const Slot* slot);
static uint8_t semantic_memory_domain_from_type_name(const char* type_name);
static uint8_t semantic_memory_domain_from_allocation_node(const ASTNode* origin);
static uint8_t semantic_allocation_memory_domain(
    const SemanticContext* ctx, uint64_t identity
);
static int semantic_lambda_has_capture(const ASTLambda* lambda, const char* name);
static void semantic_prepare_lambda_captures(SemanticContext* ctx, ASTLambda* lambda);
static void semantic_validate_lambda_call_arguments(
    SemanticContext* ctx, ASTNode* call_node, ASTLambda* lambda, ASTNode* arguments
);
static void semantic_validate_intr_intrinsic(SemanticContext* ctx, ASTNode* node);
static void semantic_release_all_allocations(SemanticContext* ctx);
static void semantic_release_scope_allocations(
    SemanticContext* ctx, uint32_t scope_depth
);
static void semantic_check_scope_allocations_closed(
    SemanticContext* ctx, uint32_t scope_depth, int explicitly_halted
);
static void exit_scope_internal(SemanticContext* ctx, int explicitly_halted);
static void semantic_allocation_paths_destroy(AllocationPathState* paths);
static void semantic_snapshot_allocations_destroy(ActiveAllocation* allocations);
static void semantic_released_allocations_destroy(ReleasedAllocation* releases);
static int semantic_released_allocations_contains(
    const ReleasedAllocation* list, uint64_t identity, const ASTNode* origin,
    uint32_t function_depth, uint32_t allocation_scope_depth
);
static int semantic_released_allocations_union(
    SemanticContext* ctx, const ReleasedAllocation* left,
    const ReleasedAllocation* right, ReleasedAllocation** output
);
static int semantic_allocation_path_equal(
    const AllocationPathState* left, const AllocationPathState* right
);
static int semantic_allocation_paths_clone(
    SemanticContext* ctx, const AllocationPathState* source,
    AllocationPathState** output
);
static int semantic_allocation_paths_merge(
    SemanticContext* ctx, const AllocationPathState* left,
    const AllocationPathState* right, AllocationPathState** output
);

void semantic_init(SemanticContext* ctx, const char* filename, const char* lang_file_path) {
    (void)lang_file_path; /* Reserved for the shared diagnostics localization API. */
    ctx->head = NULL;
    ctx->filename = filename;
    ctx->error_count = 0;
    ctx->error_head = NULL;
    ctx->error_tail = NULL;
    ctx->current_depth = 0;
    ctx->halted_function_depth = UINT32_MAX;
    ctx->loop_depth = 0u;
    ctx->function_depth = 0u;
    ctx->active_loop = NULL;
    ctx->control_flow_terminated = 0u;
    ctx->active_function_exit = NULL;
    ctx->current_function_slot = NULL;
    ctx->current_func_return_type = NULL;
    ctx->diagnostics = NULL;
    ctx->diagnostic_stage_id = OCC_STAGE_SEMANTIC;
    ctx->current_scope_id = 1u;
    ctx->current_group_owner = NULL;
    ctx->current_fast_exec_owner = NULL;
    ctx->expression_type_names = NULL;
    ctx->thread_blocks = NULL;
    ctx->thread_block_tail = NULL;
    ctx->active_thread_block = NULL;
    ctx->thread_capture_copy_depth = 0u;
    ctx->lambda_depth = 0u;
    ctx->lambda_capture_base_depth = 0u;
    ctx->active_lambda = NULL;
    ctx->direct_lambda_call_target = NULL;
    ctx->ownership_transfer_source = NULL;
    ctx->ownership_transfer_call = NULL;
    ctx->validating_function_parameters = NULL;
    ctx->direct_self_call_seen = 0u;
    ctx->is_speculative_fork = 0u;
    ctx->ast_enum_variant_snapshots = NULL;
    ctx->active_jump_references = NULL;
    ctx->next_borrow_identity = 0u;
    ctx->next_slot_identity = 0u;
    ctx->allocation_paths = NULL;
    ctx->next_allocation_identity = 0u;
    ctx->thread_block_depth = 0u;
    ctx->borrow_operand_depth = 0u;
    ctx->assignment_target_depth = 0u;
    ctx->relocation_source_depth = 0u;
    ctx->allocation_write_target_depth = 0u;
    ctx->assignment_borrow_guard_owner = NULL;
    ctx->initializing_slot = NULL;
    memset(&ctx->lang, 0, sizeof(ctx->lang));
    ctx->current_method_receiver_type = NULL;
    ctx->current_method_public_name = NULL;
    ctx->current_method_receiver_type_id = 0u;
    ctx->current_method_context = 0u;
    ctx->current_method_is_object = 0u;
    ctx->suppress_group_default_dispatch = 0u;
    ctx->node_id_resolver = NULL;
    ctx->import_environment = NULL;
    ctx->node_id_context = NULL;
    ctx->result_enabled = 0u;
    ctx->result_status = semantic_result_init(&ctx->result);
    ctx->test_allocation_fail_at = 0u;
    ctx->test_allocation_attempts = 0u;
}

void semantic_attach_import_environment(
    SemanticContext* ctx,
    const struct OccSemanticImportEnvironment* environment
) {
    if (!ctx) return;
    /* The caller owns the immutable environment and its backing OIR views. */
    ctx->import_environment = environment;
}

// --- Similarity Matching (ULTRA) ---
void semantic_attach_diagnostics(SemanticContext* ctx, OccDiagnosticCollector* collector, uint32_t stage_id) {
    if (!ctx) return;
    ctx->diagnostics = collector;
    ctx->diagnostic_stage_id = stage_id ? stage_id : OCC_STAGE_SEMANTIC;
}

void semantic_attach_node_id_resolver(
    SemanticContext* ctx, SemanticNodeIdResolver resolver, void* user_context
) {
    if (!ctx) return;
    ctx->node_id_resolver = resolver;
    ctx->node_id_context = user_context;
    ctx->result_enabled = (uint8_t)(
        resolver != NULL && ctx->result_status == SEMANTIC_RESULT_OK);
    ctx->current_scope_id = 1u;
}

SemanticResultStatus semantic_finalize_result(
    SemanticContext* ctx, uint32_t ast_node_count
) {
    if (!ctx) return SEMANTIC_RESULT_INVALID_ARGUMENT;
    if (!ctx->result_enabled) return SEMANTIC_RESULT_INVALID_ARGUMENT;
    if (ctx->result_status != SEMANTIC_RESULT_OK) return ctx->result_status;
    if (ctx->error_count != 0) {
        ctx->result_status = SEMANTIC_RESULT_INVALID_DATA;
        return ctx->result_status;
    }
    ctx->result_status = semantic_result_finalize(&ctx->result, ast_node_count);
    return ctx->result_status;
}

static int semantic_should_fail_allocation(SemanticContext* ctx) {
    if (!ctx || ctx->test_allocation_fail_at == 0u) return 0;
    if (ctx->test_allocation_attempts < UINT32_MAX)
        ++ctx->test_allocation_attempts;
    return ctx->test_allocation_attempts == ctx->test_allocation_fail_at;
}

static void* semantic_allocate(SemanticContext* ctx, size_t size) {
    if (semantic_should_fail_allocation(ctx)) return NULL;
    return malloc(size);
}

static void* semantic_callocate(
    SemanticContext* ctx, size_t count, size_t size
) {
    if (semantic_should_fail_allocation(ctx)) return NULL;
    return calloc(count, size);
}

static int semantic_record_jump_reference(
    SemanticContext* ctx, ASTNode* node, const char* label_name,
    int is_label
) {
    SemanticJumpReference* reference;
    if (!ctx || !node || !label_name || !label_name[0]) return 0;
    reference = (SemanticJumpReference*)semantic_callocate(
        ctx, 1u, sizeof(*reference));
    if (!reference) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to record function-local label/jump reference.");
        return 0;
    }
    reference->label_name = label_name;
    reference->node = node;
    reference->is_label = (uint8_t)(is_label != 0);
    reference->next = ctx->active_jump_references;
    ctx->active_jump_references = reference;
    return 1;
}

static int semantic_collect_function_labels(
    SemanticContext* ctx, ASTNode* node, uint32_t depth
) {
    ASTNode* current;
    if (!ctx) return 0;
    if (depth > 512u) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    for (current = node; current; current = current->next) {
        switch (current->type) {
            case AST_BLOCK:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTBlock*)current)->statements, depth + 1u))
                    return 0;
                break;
            case AST_NEXUS_LABEL: {
                ASTNexusLabel* label = (ASTNexusLabel*)current;
                if (label->label_name && label->label_name[0] &&
                    !semantic_record_jump_reference(
                        ctx, current, label->label_name, 1))
                    return 0;
                if (!semantic_collect_function_labels(
                        ctx, label->statement, depth + 1u))
                    return 0;
                break;
            }
            case AST_IF: {
                ASTIf* conditional = (ASTIf*)current;
                if (!semantic_collect_function_labels(
                        ctx, conditional->then_branch, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, conditional->else_branch, depth + 1u))
                    return 0;
                break;
            }
            case AST_LOOP:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTLoop*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_SELECT:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTSelect*)current)->arms, depth + 1u))
                    return 0;
                break;
            case AST_SELECT_ARM:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTSelectArm*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_SCAN:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTScan*)current)->arms, depth + 1u))
                    return 0;
                break;
            case AST_SCAN_ARM:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTScanArm*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_VAR_DECL:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTVarDecl*)current)->initializer, depth + 1u))
                    return 0;
                break;
            case AST_MUST_DECL:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTMustDecl*)current)->source, depth + 1u))
                    return 0;
                break;
            case AST_ASSIGNMENT:
            case AST_BINARY_EXPR: {
                ASTBinaryExpr* expression = (ASTBinaryExpr*)current;
                if (!semantic_collect_function_labels(
                        ctx, expression->left, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, expression->right, depth + 1u))
                    return 0;
                break;
            }
            case AST_FUNC_CALL: {
                ASTCall* call = (ASTCall*)current;
                if (!semantic_collect_function_labels(
                        ctx, call->callee, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, call->args, depth + 1u))
                    return 0;
                break;
            }
            case AST_NAMED_ARG:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTNamedArg*)current)->value, depth + 1u))
                    return 0;
                break;
            case AST_NEXUS_CAPTURE:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTNexusCapture*)current)->expr, depth + 1u))
                    return 0;
                break;
            case AST_NEXUS_PIPE: {
                ASTNexusFlow* pipe = (ASTNexusFlow*)current;
                if (!semantic_collect_function_labels(
                        ctx, pipe->left, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, pipe->right, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, pipe->target_block, depth + 1u))
                    return 0;
                break;
            }
            case AST_NEXUS_FLOW: {
                ASTNexusFlow* flow = (ASTNexusFlow*)current;
                if (!semantic_collect_function_labels(
                        ctx, flow->left, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, flow->right, depth + 1u) ||
                    !semantic_collect_function_labels(
                        ctx, flow->catch_block, depth + 1u))
                    return 0;
                break;
            }
            case AST_DEFER:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTDefer*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_ON_BLOCK:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTOnBlock*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_THREAD_BLOCK:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTThreadBlock*)current)->body, depth + 1u))
                    return 0;
                break;
            case AST_UNROLL:
                if (!semantic_collect_function_labels(
                        ctx, ((ASTUnroll*)current)->loop, depth + 1u))
                    return 0;
                break;
            /* Nested callables own independent label namespaces. */
            case AST_FUNC_DECL:
            case AST_EXTERN_DECL:
            case AST_METHOD:
            case AST_LAMBDA:
            case AST_GROUP_DECL:
                break;
            default:
                break;
        }
    }
    return 1;
}

static void semantic_clear_jump_references(SemanticContext* ctx) {
    SemanticJumpReference* reference;
    if (!ctx) return;
    reference = ctx->active_jump_references;
    while (reference) {
        SemanticJumpReference* next = reference->next;
        free(reference);
        reference = next;
    }
    ctx->active_jump_references = NULL;
}

static void semantic_validate_and_clear_jump_references(
    SemanticContext* ctx
) {
    SemanticJumpReference* reference;
    if (!ctx) return;
    for (reference = ctx->active_jump_references;
         reference; reference = reference->next) {
        SemanticJumpReference* candidate;
        int found = 0;
        if (reference->is_label) continue;
        for (candidate = ctx->active_jump_references;
             candidate; candidate = candidate->next) {
            if (candidate->is_label && candidate->label_name &&
                strcmp(candidate->label_name, reference->label_name) == 0) {
                found = 1;
                break;
            }
        }
        if (!found) {
            char message[320];
            (void)snprintf(message, sizeof(message),
                "Nexus jump target label '%s' is not declared in this function.",
                reference->label_name ? reference->label_name : "<missing>");
            report_error(ctx, reference->node,
                ERR_SEMANTIC_UNDEFINED, message);
        }
    }
    semantic_clear_jump_references(ctx);
}

static char indexed_element_type_buffer[64];

static char* semantic_duplicate(SemanticContext* ctx, const char* value) {
    size_t length;
    char* copy;
    if (!value) value = "";
    length = strlen(value);
    if (length == SIZE_MAX) return NULL;
    copy = (char*)semantic_allocate(ctx, length + 1u);
    if (copy) memcpy(copy, value, length + 1u);
    return copy;
}

void semantic_test_fail_allocation_at(
    SemanticContext* ctx, uint32_t allocation_index
) {
    if (!ctx) return;
    ctx->test_allocation_fail_at = allocation_index;
    ctx->test_allocation_attempts = 0u;
}

uint32_t semantic_test_get_allocation_attempts(
    const SemanticContext* ctx
) {
    return ctx ? ctx->test_allocation_attempts : 0u;
}

static void semantic_set_result_error(
    SemanticContext* ctx, SemanticResultStatus status
) {
    if (ctx && ctx->result_status == SEMANTIC_RESULT_OK &&
        status != SEMANTIC_RESULT_OK) {
        ctx->result_status = status;
    }
}

static int semantic_record_ast_enum_variant_snapshot(
    SemanticContext* ctx, ASTEnumVariant* variant
) {
    SemanticAstEnumVariantSnapshot* snapshot;
    if (!ctx || !variant) return 0;
    if (!ctx->is_speculative_fork) return 1;
    {
        size_t snapshot_count = 0u;
        for (snapshot = ctx->ast_enum_variant_snapshots; snapshot;
             snapshot = snapshot->next) {
            if (snapshot->variant == variant) return 1;
            ++snapshot_count;
        }
        if (snapshot_count >= SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            return 0;
        }
    }
    snapshot = (SemanticAstEnumVariantSnapshot*)semantic_callocate(
        ctx, 1u, sizeof(*snapshot));
    if (!snapshot) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }
    snapshot->variant = variant;
    snapshot->discriminant_value = variant->discriminant_value;
    snapshot->has_resolved_discriminant = variant->has_resolved_discriminant;
    snapshot->next = ctx->ast_enum_variant_snapshots;
    ctx->ast_enum_variant_snapshots = snapshot;
    return 1;
}

static void semantic_restore_ast_enum_variant_snapshots(
    SemanticContext* ctx
) {
    SemanticAstEnumVariantSnapshot* snapshot;
    if (!ctx) return;
    snapshot = ctx->ast_enum_variant_snapshots;
    while (snapshot) {
        SemanticAstEnumVariantSnapshot* next = snapshot->next;
        if (snapshot->variant) {
            snapshot->variant->discriminant_value =
                snapshot->discriminant_value;
            snapshot->variant->has_resolved_discriminant =
                snapshot->has_resolved_discriminant;
        }
        free(snapshot);
        snapshot = next;
    }
    ctx->ast_enum_variant_snapshots = NULL;
}

static uint32_t semantic_node_id(
    const SemanticContext* ctx, const ASTNode* node
) {
    if (!ctx || !ctx->result_enabled || !ctx->node_id_resolver || !node) return 0u;
    return ctx->node_id_resolver(ctx->node_id_context, node);
}

static const char* semantic_intern_expression_type(
    SemanticContext* ctx, const char* prefix, const char* target_type
) {
    size_t prefix_length;
    size_t target_length;
    size_t length;
    SemanticTypeName* entry;
    char* name;
    if (!ctx || !prefix || !target_type) return NULL;
    if (target_type[0] == '!') ++target_type;
    prefix_length = strlen(prefix);
    target_length = strlen(target_type);
    if (target_length > SIZE_MAX - prefix_length - 1u) return NULL;
    length = prefix_length + target_length;
    for (entry = ctx->expression_type_names; entry; entry = entry->next) {
        if (strlen(entry->name) == length &&
            memcmp(entry->name, prefix, prefix_length) == 0 &&
            memcmp(entry->name + prefix_length, target_type, target_length) == 0)
            return entry->name;
    }
    entry = (SemanticTypeName*)semantic_allocate(ctx, sizeof(*entry));
    if (!entry) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    name = (char*)semantic_allocate(ctx, length + 1u);
    if (!name) {
        free(entry);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    memcpy(name, prefix, prefix_length);
    memcpy(name + prefix_length, target_type, target_length + 1u);
    entry->name = name;
    entry->next = ctx->expression_type_names;
    ctx->expression_type_names = entry;
    return name;
}

static const char* semantic_intern_full_expression_type(
    SemanticContext* ctx, const char* value
) {
    SemanticTypeName* entry;
    size_t length;
    if (!ctx || !value) return NULL;
    length = strlen(value);
    for (entry = ctx->expression_type_names; entry; entry = entry->next) {
        if (entry->name && strlen(entry->name) == length &&
            memcmp(entry->name, value, length) == 0) return entry->name;
    }
    entry = (SemanticTypeName*)semantic_allocate(ctx, sizeof(*entry));
    if (!entry) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    entry->name = (char*)semantic_allocate(ctx, length + 1u);
    if (!entry->name) {
        free(entry);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    memcpy(entry->name, value, length + 1u);
    entry->next = ctx->expression_type_names;
    ctx->expression_type_names = entry;
    return entry->name;
}

static int levenshtein(const char* s1, const char* s2) {
    size_t input_len1 = strlen(s1), input_len2 = strlen(s2);
    int len1 = (int)(input_len1 > 127u ? 127u : input_len1);
    int len2 = (int)(input_len2 > 127u ? 127u : input_len2);
    int matrix[128][128];
    for (int i = 0; i <= len1; i++) matrix[i][0] = i;
    for (int j = 0; j <= len2; j++) matrix[0][j] = j;
    for (int i = 1; i <= len1; i++) {
        for (int j = 1; j <= len2; j++) {
            int cost = (s1[i - 1] == s2[j - 1]) ? 0 : 1;
            int a = matrix[i - 1][j] + 1;
            int b = matrix[i][j - 1] + 1;
            int c = matrix[i - 1][j - 1] + cost;
            if (a < b) matrix[i][j] = (a < c) ? a : c;
            else matrix[i][j] = (b < c) ? b : c;
        }
    }
    return matrix[len1][len2];
}

static Slot* find_best_suggestion(SemanticContext* ctx, const char* name, int* out_score) {
    Slot* current = ctx->head;
    Slot* best_slot = NULL;
    int best_score = 0;
    while (current) {
        if (!((semantic_slot_is_nominal_type(current) ||
               current->kind == SLOT_FUNC) &&
              current->group_owner &&
              current->group_owner != ctx->current_group_owner)) {
            int dist = levenshtein(name, current->name);
            size_t max_len = strlen(name) > strlen(current->name)
                ? strlen(name) : strlen(current->name);
            double denominator = max_len ? (double)max_len : 1.0;
            int score = (int)((1.0 - (double)dist / denominator) * 100);
            if (score > best_score) {
                best_score = score;
                best_slot = current;
            }
        }
        current = current->next;
    }
    *out_score = best_score;
    return (best_score > 60) ? best_slot : NULL;
}

static void report_issue(SemanticContext* ctx, ASTNode* node, ErrorCode code, const char* msg, const char* suggestion, const char* hint, int similarity, int is_warning) {
    if (ctx->diagnostics) {
        OccDiagnosticInput input = {0};
        input.code = (uint32_t)code;
        input.message_id = (uint32_t)code;
        input.stage_id = ctx->diagnostic_stage_id ? ctx->diagnostic_stage_id : OCC_STAGE_SEMANTIC;
        input.severity = is_warning ? OCC_DIAG_WARNING : OCC_DIAG_ERROR;
        if (node) {
            /* Preserve the complete parser-provided range, not only its start. */
            input.span = node->source_span;
            if (!input.span.has_location && node->line > 0 && node->col > 0) {
                input.span.start_line = (uint32_t)node->line;
                input.span.start_column = (uint32_t)node->col;
                input.span.end_line = input.span.start_line;
                input.span.end_column = input.span.start_column;
                input.span.has_location = 1u;
            }
        }
        input.message = msg ? msg : "";
        input.message_length = strlen(input.message);
        input.hint = hint ? hint : suggestion;
        input.hint_length = input.hint ? strlen(input.hint) : 0u;
        if (!occ_diagnostics_add(ctx->diagnostics, &input)) {
            if (ctx->result_status == SEMANTIC_RESULT_OK) {
                if (ctx->diagnostics->allocation_failed)
                    ctx->result_status = SEMANTIC_RESULT_OUT_OF_MEMORY;
                else if (ctx->diagnostics->limit_exceeded)
                    ctx->result_status = SEMANTIC_RESULT_LIMIT_EXCEEDED;
                else
                    ctx->result_status = SEMANTIC_RESULT_INVALID_DATA;
            }
            if (!is_warning && ctx->error_count < INT_MAX) ++ctx->error_count;
            return;
        }
    }
    Error* err = (Error*)semantic_callocate(ctx, 1u, sizeof(Error));
    if (!err) {
        if (ctx->result_status == SEMANTIC_RESULT_OK)
            ctx->result_status = SEMANTIC_RESULT_OUT_OF_MEMORY;
        if (ctx->error_count < INT_MAX) ++ctx->error_count;
        return;
    }

    err->code = code;
    err->filename = semantic_duplicate(ctx, ctx->filename ? ctx->filename : "<unknown>");
    err->line = node ? (node->line > 0 ? node->line :
        (node->source_span.has_location ? (int)node->source_span.start_line : 0)) : 0;
    err->col = node ? (node->col > 0 ? node->col :
        (node->source_span.has_location ? (int)node->source_span.start_column : 0)) : 0;
    err->message = semantic_duplicate(ctx, msg ? msg : "");
    err->suggestion = suggestion ? semantic_duplicate(ctx, suggestion) : NULL;
    err->hint = hint ? semantic_duplicate(ctx, hint) : NULL;
    err->similarity = similarity;
    err->is_warning = is_warning;

    if (!err->filename || !err->message ||
        (suggestion && !err->suggestion) || (hint && !err->hint)) {
        free(err->filename);
        free(err->message);
        free(err->suggestion);
        free(err->hint);
        free(err);
        if (ctx->result_status == SEMANTIC_RESULT_OK)
            ctx->result_status = SEMANTIC_RESULT_OUT_OF_MEMORY;
        if (ctx->error_count < INT_MAX) ++ctx->error_count;
        return;
    }

    if (ctx->error_tail) {
        ctx->error_tail->next = err;
        ctx->error_tail = err;
    } else {
        ctx->error_head = err;
        ctx->error_tail = err;
    }
    if (!is_warning && ctx->error_count < INT_MAX) ++ctx->error_count;
}

static void report_error(SemanticContext* ctx, ASTNode* node, ErrorCode code, const char* msg) {
    report_issue(ctx, node, code, msg, NULL, NULL, 0, 0);
}

static int semantic_borrow_paths_overlap(const char* left, const char* right);

/* Borrow diagnostics identify both the rejected operation and the binding
   that keeps the conflicting borrow alive. The node span points at the
   rejected expression; the hint explains the least surprising repair. */
static const Slot* semantic_find_active_borrower(
    const SemanticContext* ctx, const Slot* owner, const char* requested_path,
    const BorrowOrigin** out_origin
) {
    const Slot* current;
    if (out_origin) *out_origin = NULL;
    if (!ctx || !owner) return NULL;
    for (current = ctx->head; current; current = current->next) {
        const BorrowOrigin* origin;
        if (current->borrow_origins) {
            for (origin = current->borrow_origins; origin; origin = origin->next) {
                if (origin->owner == owner &&
                    semantic_borrow_paths_overlap(requested_path, origin->path)) {
                    if (out_origin) *out_origin = origin;
                    return current;
                }
            }
        } else if (current->borrowed_from == owner &&
                   current->borrow_kind != 0u &&
                   semantic_borrow_paths_overlap(requested_path, current->borrow_path)) {
            return current;
        }
    }
    return NULL;
}

static void report_borrow_conflict(
    SemanticContext* ctx, ASTNode* node, Slot* owner, int requested_mutable,
    const char* requested_path, const char* operation
) {
    const BorrowOrigin* active_origin = NULL;
    const Slot* active = semantic_find_active_borrower(
        ctx, owner, requested_path, &active_origin);
    uint8_t active_kind_value = active_origin ? active_origin->kind
        : (active ? active->borrow_kind : 0u);
    const char* active_path_value = active_origin ? active_origin->path
        : (active ? active->borrow_path : NULL);
    const char* active_name = active && active->name
        ? active->name : "<temporary call argument>";
    const char* active_kind = active_kind_value == 2u
        ? "exclusive mutable" : "shared";
    const char* active_path = active_path_value && active_path_value[0] ? active_path_value : "<whole value>";
    const char* requested = requested_path && requested_path[0]
        ? requested_path : "<whole value>";
    char message[640];
    char suggestion[512];
    const char* owner_name = owner && owner->name ? owner->name : "<unknown>";
    if (requested_mutable) {
        (void)snprintf(message, sizeof(message),
            "Cannot %s '%s' at path '%s': %s borrow '%s' at path '%s' "
            "is still active; the two projections overlap.",
            operation ? operation : "borrow", owner_name, requested,
            active_kind, active_name, active_path);
        (void)snprintf(suggestion, sizeof(suggestion),
            "End the scope of reference '%s' (or reassign it to a different "
            "valid owner) before borrowing this overlapping path mutably. "
            "Disjoint struct fields and distinct constant array indexes may "
            "be borrowed independently; dynamic indexes and unknown pointer "
            "provenance are treated conservatively.",
            active_name);
    } else {
        (void)snprintf(message, sizeof(message),
            "Cannot %s '%s' at path '%s': exclusive mutable borrow '%s' "
            "at path '%s' is still active; shared access would overlap it.",
            operation ? operation : "borrow", owner_name, requested,
            active_name, active_path);
        (void)snprintf(suggestion, sizeof(suggestion),
            "Use reference '%s' for this access, or end its scope before "
            "accessing the overlapping path '%s'.",
            active_name, requested);
    }
    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
        message, suggestion, suggestion, 0, 0);
}

static int semantic_slot_is_nominal_type(const Slot* slot) {
    return slot && (slot->kind == SLOT_STRUCT || slot->kind == SLOT_UNION ||
        slot->kind == SLOT_ENUM);
}

static Slot* find_slot(SemanticContext* ctx, const char* name) {
    Slot* current = ctx ? ctx->head : NULL;
    if (!name) return NULL;
    while (current) {
        if (current == ctx->initializing_slot) {
            current = current->next;
            continue;
        }
        if (strcmp(current->name, name) == 0) {
            /*
             * A nominal type declared by a Group is visible only while
             * checking members of that exact Group. A nested/sibling Group
             * must not inherit the enclosing Group's private type namespace.
             * Types without a Group owner retain ordinary lexical visibility.
             */
            if (((semantic_slot_is_nominal_type(current) ||
                  current->kind == SLOT_FUNC) &&
                 current->group_owner &&
                 current->group_owner != ctx->current_group_owner)) {
                current = current->next;
                continue;
            }
            return current;
        }
        current = current->next;
    }
    return NULL;
}

/* Detect a closure that already owns reference-capture borrows when it is
   nested inside an expression/container. Unknown/deep shapes fail closed. */
static int semantic_expression_contains_borrowed_closure(
    SemanticContext* ctx, const ASTNode* expression, uint32_t depth
) {
    const ASTNode* current;
    if (!expression) return 0;
    if (depth > 64u) return 1;
    for (current = expression; current; current = current->next) {
        switch (current->type) {
            case AST_IDENTIFIER: {
                Slot* slot = find_slot(ctx,
                    ((const ASTIdentifier*)current)->name);
                if (slot && slot->has_borrowed_closure_capture) return 1;
                break;
            }
            case AST_BINARY_EXPR:
            case AST_ASSIGNMENT: {
                const ASTBinaryExpr* binary = (const ASTBinaryExpr*)current;
                if (semantic_expression_contains_borrowed_closure(
                        ctx, binary->left, depth + 1u) ||
                    semantic_expression_contains_borrowed_closure(
                        ctx, binary->right, depth + 1u)) return 1;
                break;
            }
            case AST_UNARY_EXPR:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTUnaryExpr*)current)->operand,
                        depth + 1u)) return 1;
                break;
            case AST_CAST:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTCast*)current)->value,
                        depth + 1u)) return 1;
                break;
            case AST_FUNC_CALL: {
                const ASTCall* call = (const ASTCall*)current;
                /* Calling a closure is not itself an escape; only its
                   arguments can transport borrowed closures elsewhere. */
                if (semantic_expression_contains_borrowed_closure(
                        ctx, call->args, depth + 1u)) return 1;
                break;
            }
            case AST_MEMBER_ACCESS:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTMemberAccess*)current)->object,
                        depth + 1u)) return 1;
                break;
            case AST_INDEX_ACCESS: {
                const ASTIndexAccess* access = (const ASTIndexAccess*)current;
                if (semantic_expression_contains_borrowed_closure(
                        ctx, access->target, depth + 1u) ||
                    semantic_expression_contains_borrowed_closure(
                        ctx, access->index, depth + 1u)) return 1;
                break;
            }
            case AST_TUPLE:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTTuple*)current)->elements,
                        depth + 1u)) return 1;
                break;
            case AST_ARRAY_LITERAL:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTArrayLiteral*)current)->elements,
                        depth + 1u)) return 1;
                break;
            case AST_STRUCT_LITERAL: {
                const ASTNode* field;
                for (field = ((const ASTStructLiteral*)current)->fields;
                     field; field = field->next) {
                    if (field->type == AST_STRUCT_FIELD_INIT &&
                        semantic_expression_contains_borrowed_closure(
                            ctx, ((const ASTStructFieldInit*)field)->value,
                            depth + 1u)) return 1;
                }
                break;
            }
            case AST_NAMED_ARG:
                if (semantic_expression_contains_borrowed_closure(
                        ctx, ((const ASTNamedArg*)current)->value,
                        depth + 1u)) return 1;
                break;
            case AST_RELOCATE: {
                const ASTRelocate* relocate = (const ASTRelocate*)current;
                /* Relocation moves the closure state to its destination. Check
                   both sides so pre-transfer and post-transfer expression
                   walks can still detect a reference-capturing closure. */
                if (semantic_expression_contains_borrowed_closure(
                        ctx, relocate->source, depth + 1u) ||
                    semantic_expression_contains_borrowed_closure(
                        ctx, relocate->target, depth + 1u)) return 1;
                break;
            }
            default:
                break;
        }
    }
    return 0;
}

static int is_primitive_type_for_result(const char* name) {
    static const char* const names[] = {
        "i32", "u8", "str", "bool", "f64", "i64", "u64", "u32",
        "u16", "i16", "i8", "i128", "u128", "f32", "f128", "d32", "d64", "d128", "char", "rune", "bit", "byte",
        "8bit", "16bit", "32bit", "64bit", "128bit",
        "1byte", "2byte", "4byte", "8byte", "16byte", "Vec2", "Vec3", "Vec4",
        "void", "any"
    };
    size_t i;
    for (i = 0u; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (strcmp(name, names[i]) == 0) return 1;
    }
    return 0;
}

static uint16_t semantic_result_symbol_kind(SlotKind kind) {
    switch (kind) {
        case SLOT_VAR: return SEMANTIC_RESULT_SYMBOL_VARIABLE;
        case SLOT_FUNC: return SEMANTIC_RESULT_SYMBOL_FUNCTION;
        case SLOT_STRUCT: return SEMANTIC_RESULT_SYMBOL_STRUCT;
        case SLOT_UNION: return SEMANTIC_RESULT_SYMBOL_UNION;
        case SLOT_ENUM: return SEMANTIC_RESULT_SYMBOL_ENUM;
        case SLOT_NEWTYPE: return SEMANTIC_RESULT_SYMBOL_NEWTYPE;
        case SLOT_LABEL: return SEMANTIC_RESULT_SYMBOL_LABEL;
        case SLOT_GROUP: return SEMANTIC_RESULT_SYMBOL_GROUP;
        default: return 0u;
    }
}

static uint32_t semantic_type_id(
    SemanticContext* ctx, const char* type_name, int force_hard
) {
    const char* name = type_name;
    uint16_t flags = 0u;
    uint16_t kind;
    uint32_t referenced_symbol_id = 0u;
    uint32_t base_type_id = 0u;
    uint32_t type_id = 0u;
    Slot* declared_type = NULL;
    SemanticResultStatus status;

    if (!ctx || !ctx->result_enabled ||
        ctx->result_status != SEMANTIC_RESULT_OK ||
        !type_name || !*type_name) return 0u;
    /* area/zone are allocation-domain annotations, not source data types. */
    if (semantic_memory_domain_from_type_name(type_name) !=
        SEMANTIC_MEMORY_DOMAIN_NONE) return 0u;
    if (*name == '!') {
        flags |= SEMANTIC_RESULT_TYPE_FLAG_HARD;
        ++name;
    }
    if (force_hard) flags |= SEMANTIC_RESULT_TYPE_FLAG_HARD;
    if (!*name) return 0u;

    /* Pointer/reference layers are structural SemanticResult types.
       Each layer points to the immediately underlying type ID. */
    if (*name == '*' || *name == '&') {
        const char* layer = name;
        uint32_t underlying;
        if (*name == '&') {
            if (name[1] == '\0') return 0u;
            underlying = semantic_type_id(ctx, name + 1, 0);
            kind = SEMANTIC_RESULT_TYPE_REFERENCE;
            layer = "&";
        } else {
            size_t depth = 0u;
            while (name[depth] == '*') ++depth;
            if (name[depth] == '\0') return 0u;
            underlying = semantic_type_id(ctx, name + depth, 0);
            if (!underlying) return 0u;
            kind = SEMANTIC_RESULT_TYPE_POINTER;
            layer = "*";
            while (depth > 1u) {
                status = semantic_result_intern_type(
                    &ctx->result, kind, 0u, layer, 0u, underlying, &underlying);
                semantic_set_result_error(ctx, status);
                if (status != SEMANTIC_RESULT_OK) return 0u;
                --depth;
            }
        }
        if (!underlying) return 0u;
        status = semantic_result_intern_type(
            &ctx->result, kind, flags, layer, 0u, underlying, &type_id);
        semantic_set_result_error(ctx, status);
        return status == SEMANTIC_RESULT_OK ? type_id : 0u;
    }

    if (strcmp(name, "array") == 0 ||
        strncmp(name, "array|", 6u) == 0 ||
        strcmp(name, "map") == 0 || strcmp(name, "Map") == 0) {
        kind = SEMANTIC_RESULT_TYPE_AGGREGATE;
    } else if (strncmp(name, "f:(", 3u) == 0) {
        kind = SEMANTIC_RESULT_TYPE_FUNCTION;
    } else if (strcmp(name, "tuple") == 0) {
        kind = SEMANTIC_RESULT_TYPE_TUPLE;
    } else if (strcmp(name, "t") == 0) {
        kind = SEMANTIC_RESULT_TYPE_INFERRED;
    } else if (is_primitive_type_for_result(name)) {
        kind = SEMANTIC_RESULT_TYPE_PRIMITIVE;
    } else {
        declared_type = find_slot(ctx, name);
        if (declared_type && declared_type->symbol_id != 0u &&
            (declared_type->kind == SLOT_STRUCT ||
                declared_type->kind == SLOT_UNION ||
                declared_type->kind == SLOT_ENUM ||
                declared_type->kind == SLOT_NEWTYPE)) {
            kind = SEMANTIC_RESULT_TYPE_USER_DEFINED;
            referenced_symbol_id = declared_type->symbol_id;
            if (declared_type->type_id != 0u &&
                declared_type->type_id <= ctx->result.type_count) {
                base_type_id = ctx->result.types[
                    declared_type->type_id - 1u].base_type_id;
            }
        } else {
            kind = SEMANTIC_RESULT_TYPE_UNKNOWN;
        }
    }

    status = semantic_result_intern_type(
        &ctx->result, kind, flags, name, referenced_symbol_id, base_type_id, &type_id);
    semantic_set_result_error(ctx, status);
    return status == SEMANTIC_RESULT_OK ? type_id : 0u;
}

static int semantic_parse_unsigned_integer_literal(
    const ASTLiteral* literal, uint64_t* value_out, int* overflow_out
) {
    const char* cursor;
    unsigned base = 10u;
    uint64_t value = 0u;
    int have_digit = 0;
    int overflow = 0;

    if (!literal || literal->type != TOKEN_NUMBER ||
        !literal->string_value || !literal->string_value[0] ||
        !value_out || !overflow_out) return 0;

    cursor = literal->string_value;
    if (cursor[0] == '0' && cursor[1] != '\0') {
        if (cursor[1] == 'x' || cursor[1] == 'X') {
            base = 16u;
            cursor += 2;
        } else if (cursor[1] == 'b' || cursor[1] == 'B') {
            base = 2u;
            cursor += 2;
        } else if (cursor[1] == 'o' || cursor[1] == 'O') {
            base = 8u;
            cursor += 2;
        }
    }

    for (; *cursor; ++cursor) {
        unsigned digit;
        unsigned char ch = (unsigned char)*cursor;
        if (ch == '_') continue;
        if (ch >= '0' && ch <= '9') digit = (unsigned)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') digit = 10u + (unsigned)(ch - 'a');
        else if (ch >= 'A' && ch <= 'F') digit = 10u + (unsigned)(ch - 'A');
        else return 0;
        if (digit >= base) return 0;
        have_digit = 1;
        if (!overflow) {
            if (value > (UINT64_MAX - (uint64_t)digit) / (uint64_t)base)
                overflow = 1;
            else
                value = value * (uint64_t)base + (uint64_t)digit;
        }
    }

    if (!have_digit) return 0;
    *value_out = value;
    *overflow_out = overflow;
    return 1;
}

static int semantic_eval_integer_constant(
    const ASTNode* expression, int64_t* value_out
) {
    if (!expression || !value_out) return 0;
    if (expression->type == AST_LITERAL) {
        uint64_t value = 0u;
        int overflow = 0;
        if (!semantic_parse_unsigned_integer_literal(
                (const ASTLiteral*)expression, &value, &overflow) ||
            overflow || value > (uint64_t)INT64_MAX) return 0;
        *value_out = (int64_t)value;
        return 1;
    }
    if (expression->type == AST_CAST) {
        const ASTCast* cast = (const ASTCast*)expression;
        const ASTTypeExpr* target;
        int64_t operand;
        if (!cast->value || !cast->target_type ||
            cast->target_type->type != AST_TYPE_EXPR)
            return 0;
        target = (const ASTTypeExpr*)cast->target_type;
        if (target->kind != AST_TYPE_NAMED || !target->name ||
            (strcmp(target->name, "char") != 0 &&
             strcmp(target->name, "rune") != 0) ||
            !semantic_eval_integer_constant(cast->value, &operand))
            return 0;
        if (strcmp(target->name, "char") == 0) {
            if (operand < 0 || operand > 255) return 0;
        } else {
            if (operand < 0 || operand > 0x10ffff ||
                (operand >= 0xd800 && operand <= 0xdfff))
                return 0;
        }
        *value_out = operand;
        return 1;
    }
    if (expression->type == AST_UNARY_EXPR) {
        const ASTUnaryExpr* unary = (const ASTUnaryExpr*)expression;
        int64_t operand;
        if (unary->op == TOKEN_MINUS && unary->operand &&
            unary->operand->type == AST_LITERAL) {
            uint64_t magnitude = 0u;
            int overflow = 0;
            if (semantic_parse_unsigned_integer_literal(
                    (const ASTLiteral*)unary->operand,
                    &magnitude, &overflow) && !overflow) {
                if (magnitude == (uint64_t)INT64_MAX + 1u) {
                    *value_out = INT64_MIN;
                    return 1;
                }
                if (magnitude <= (uint64_t)INT64_MAX) {
                    *value_out = -(int64_t)magnitude;
                    return 1;
                }
                return 0;
            }
        }
        if (!semantic_eval_integer_constant(unary->operand, &operand))
            return 0;
        if (unary->op == TOKEN_PLUS) {
            *value_out = operand;
            return 1;
        }
        if (unary->op == TOKEN_MINUS) {
            if (operand == INT64_MIN) return 0;
            *value_out = -operand;
            return 1;
        }
        return 0;
    }
    if (expression->type == AST_BINARY_EXPR) {
        const ASTBinaryExpr* binary = (const ASTBinaryExpr*)expression;
        int64_t left;
        int64_t right;
        if (!semantic_eval_integer_constant(binary->left, &left) ||
            !semantic_eval_integer_constant(binary->right, &right))
            return 0;
        switch (binary->op) {
            case TOKEN_PLUS:
                if ((right > 0 && left > INT64_MAX - right) ||
                    (right < 0 && left < INT64_MIN - right)) return 0;
                *value_out = left + right;
                return 1;
            case TOKEN_MINUS:
                if ((right < 0 && left > INT64_MAX + right) ||
                    (right > 0 && left < INT64_MIN + right)) return 0;
                *value_out = left - right;
                return 1;
            case TOKEN_STAR:
                if (left == 0 || right == 0) {
                    *value_out = 0;
                    return 1;
                }
                if ((left == -1 && right == INT64_MIN) ||
                    (right == -1 && left == INT64_MIN)) return 0;
                if (left > 0) {
                    if ((right > 0 && left > INT64_MAX / right) ||
                        (right < 0 && right < INT64_MIN / left)) return 0;
                } else {
                    if ((right > 0 && left < INT64_MIN / right) ||
                        (right < 0 && left < INT64_MAX / right)) return 0;
                }
                *value_out = left * right;
                return 1;
            case TOKEN_SLASH:
                if (right == 0 || (left == INT64_MIN && right == -1))
                    return 0;
                *value_out = left / right;
                return 1;
            case TOKEN_PERCENT:
                if (right == 0 || (left == INT64_MIN && right == -1))
                    return 0;
                *value_out = left % right;
                return 1;
            default:
                return 0;
        }
    }
    return 0;
}

/*
 * Shift counts accept the complete unsigned 64-bit literal range.
 * Return values: 1 = non-negative constant, -1 = negative constant,
 * -2 = literal exceeds uint64_t, 0 = not statically known.
 */
static int semantic_eval_shift_count(
    const ASTNode* expression, uint64_t* value_out
) {
    int64_t signed_value;
    if (!expression || !value_out) return 0;

    if (expression->type == AST_LITERAL) {
        int overflow = 0;
        if (!semantic_parse_unsigned_integer_literal(
                (const ASTLiteral*)expression, value_out, &overflow))
            return 0;
        return overflow ? -2 : 1;
    }

    if (expression->type == AST_UNARY_EXPR) {
        const ASTUnaryExpr* unary = (const ASTUnaryExpr*)expression;
        if (unary->op == TOKEN_PLUS)
            return semantic_eval_shift_count(unary->operand, value_out);
        if (unary->op == TOKEN_MINUS) {
            if (unary->operand && unary->operand->type == AST_LITERAL) {
                int overflow = 0;
                if (semantic_parse_unsigned_integer_literal(
                        (const ASTLiteral*)unary->operand,
                        value_out, &overflow)) {
                    if (!overflow && *value_out == 0u) return 1;
                    return -1;
                }
            }
            if (semantic_eval_integer_constant(expression, &signed_value)) {
                if (signed_value < 0) return -1;
                *value_out = (uint64_t)signed_value;
                return 1;
            }
            return 0;
        }
    }

    if (semantic_eval_integer_constant(expression, &signed_value)) {
        if (signed_value < 0) return -1;
        *value_out = (uint64_t)signed_value;
        return 1;
    }
    return 0;
}

static int semantic_array_dimension_value(
    const ASTNode* expression, uint64_t* value_out
) {
    int64_t value;
    if (!value_out ||
        !semantic_eval_integer_constant(expression, &value) ||
        value <= 0) return 0;
    *value_out = (uint64_t)value;
    return 1;
}

static int semantic_format_array_signature(
    const ASTVarDecl* declaration, char* output, size_t output_size
) {
    const ASTArrayType* array_type;
    const ASTNode* dimension;
    size_t used = 0u;
    int written;
    const char* element_type;
    if (!declaration || !output || output_size == 0u ||
        !declaration->inline_type ||
        declaration->inline_type->type != AST_ARRAY_TYPE) return 0;
    element_type = declaration->type_name ? declaration->type_name : "*";
    if (element_type[0] == '!') ++element_type;
    written = snprintf(output, output_size, "array|%s", element_type);
    if (written < 0 || (size_t)written >= output_size) return 0;
    used = (size_t)written;
    array_type = (const ASTArrayType*)declaration->inline_type;
    for (dimension = array_type->dimensions; dimension;
         dimension = dimension->next) {
        const ASTArrayDimension* dim = (const ASTArrayDimension*)dimension;
        uint64_t extent = 0u;
        if (dim->length &&
            semantic_array_dimension_value(dim->length, &extent)) {
            written = snprintf(output + used, output_size - used,
                "[%llu]", (unsigned long long)extent);
        } else if (!dim->length) {
            written = snprintf(output + used, output_size - used, "[]");
        } else {
            written = snprintf(output + used, output_size - used, "[?]");
        }
        if (written < 0 || (size_t)written >= output_size - used)
            return 0;
        used += (size_t)written;
    }
    return 1;
}


static int is_numeric_primitive_type(const char* type_name);
static int is_arithmetic_binary_operator(OmniTokenType op);
static int is_bitwise_primitive_type(const char* type_name);
static const char* semantic_numeric_promotion_type(
    const char* left_type, const char* right_type
);
static const char* semantic_bitwise_promotion_type(
    const char* left_type, const char* right_type
);
static void semantic_record_operator_promotion(
    SemanticContext* ctx, ASTNode* operation,
    const char* source_type, const char* destination_type,
    uint32_t operand_ordinal
);

static int semantic_is_map_key_type_depth(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    Slot* type_slot;
    if (!type_name || depth > 32u) return 0;
    if (*type_name == '!') ++type_name;
    if (is_numeric_primitive_type(type_name) ||
        strcmp(type_name, "str") == 0 ||
        strcmp(type_name, "char") == 0 ||
        strcmp(type_name, "rune") == 0 ||
        strcmp(type_name, "bool") == 0) return 1;
    type_slot = find_slot(ctx, type_name);
    if (type_slot && type_slot->kind == SLOT_ENUM) return 1;
    if (type_slot && type_slot->kind == SLOT_NEWTYPE &&
        type_slot->type_name) {
        return semantic_is_map_key_type_depth(
            ctx, type_slot->type_name, depth + 1u);
    }
    return 0;
}

static int semantic_is_map_key_type(
    SemanticContext* ctx, const char* type_name
) {
    return semantic_is_map_key_type_depth(ctx, type_name, 0u);
}

static int semantic_is_map_type_name(const char* type_name) {
    if (!type_name) return 0;
    if (type_name[0] == '!') ++type_name;
    return strcmp(type_name, "map") == 0 ||
        strcmp(type_name, "Map") == 0;
}

static int semantic_is_array_type_name(const char* type_name) {
    return type_name &&
        (strcmp(type_name, "array") == 0 ||
         strncmp(type_name, "array|", 6u) == 0);
}

static uint32_t semantic_declared_type_id(
    SemanticContext* ctx, const ASTVarDecl* declaration
) {
    const ASTArrayType* array_type;
    const ASTNode* dimension;
    char shape[256];
    size_t used;
    uint32_t base_type_id = 0u;
    uint32_t type_id = 0u;
    uint16_t flags = 0u;
    SemanticResultStatus status;
    if (!ctx || !declaration) return 0u;
    if (!declaration->inline_type ||
        declaration->inline_type->type != AST_ARRAY_TYPE) {
        return semantic_type_id(ctx, declaration->type_name,
            declaration->is_hard_typed);
    }
    if (!ctx->result_enabled || ctx->result_status != SEMANTIC_RESULT_OK)
        return 0u;
    array_type = (const ASTArrayType*)declaration->inline_type;
    if (declaration->type_name) {
        base_type_id = semantic_type_id(ctx, declaration->type_name,
            declaration->is_hard_typed);
    }
    if (declaration->is_hard_typed)
        flags |= SEMANTIC_RESULT_TYPE_FLAG_HARD;
    memcpy(shape, "array", 6u);
    used = 5u;
    for (dimension = array_type->dimensions; dimension; dimension = dimension->next) {
        const ASTArrayDimension* dim = (const ASTArrayDimension*)dimension;
        int written;
        if (!dim->length) {
            written = snprintf(shape + used, sizeof(shape) - used, "[]");
        } else {
            uint64_t dimension_value = 0u;
            if (semantic_array_dimension_value(dim->length, &dimension_value)) {
                written = snprintf(shape + used, sizeof(shape) - used, "[%llu]",
                    (unsigned long long)dimension_value);
            } else {
                written = snprintf(shape + used, sizeof(shape) - used, "[?]");
            }
        }
        if (written < 0 || (size_t)written >= sizeof(shape) - used)
            return 0u;
        used += (size_t)written;
    }
    status = semantic_result_intern_type(
        &ctx->result, SEMANTIC_RESULT_TYPE_AGGREGATE, flags,
        shape, 0u, base_type_id, &type_id);
    semantic_set_result_error(ctx, status);
    return status == SEMANTIC_RESULT_OK ? type_id : 0u;
}

static Slot* add_slot(
    SemanticContext* ctx,
    const char* name,
    SlotKind kind,
    int is_const,
    const char* type_name,
    ASTNode* declaration_node,
    int is_implicit,
    int is_packed,
    int is_hard,
    uint16_t extra_symbol_flags
) {
    Slot* s = (Slot*)semantic_allocate(ctx, sizeof(Slot));
    if (!s) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    memset(s, 0, sizeof(*s));
    s->fork_owned = ctx->is_speculative_fork ? 1u : 0u;
    s->name = semantic_duplicate(ctx, name ? name : "");
    s->type_name = type_name ? semantic_duplicate(ctx, type_name) : NULL;
    if (!s->name || (type_name && !s->type_name)) {
        free(s->name);
        free(s->type_name);
        free(s);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    s->kind = kind;
    s->declaration_node = declaration_node;
    s->is_const = is_const;
    s->depth = ctx->current_depth;
    s->function_depth = ctx->function_depth;
    s->param_count = 0;
    s->param_types = NULL;
    s->fields = NULL;
    s->is_packed = is_packed;
    if (ctx->next_slot_identity == UINT64_MAX) {
        free(s->name);
        free(s->type_name);
        free(s);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return NULL;
    }
    s->semantic_identity = ++ctx->next_slot_identity;
    s->scope_id = ctx->current_scope_id;
    s->group_owner = ctx->current_group_owner;
    s->fast_exec_owner = ctx->current_fast_exec_owner;
    s->type_id = semantic_type_id(ctx, type_name, is_hard);

    if (ctx->result_enabled &&
        ctx->result_status == SEMANTIC_RESULT_OK) {
        uint32_t declaration_node_id = semantic_node_id(ctx, declaration_node);
        uint16_t result_flags = 0u;
        if (is_const && kind == SLOT_VAR &&
            (extra_symbol_flags & SEMANTIC_RESULT_SYMBOL_FLAG_IMMUTABLE) == 0u) {
            result_flags |= SEMANTIC_RESULT_SYMBOL_FLAG_CONST;
        }
        if (is_packed) result_flags |= SEMANTIC_RESULT_SYMBOL_FLAG_PACKED;
        if (is_implicit) result_flags |= SEMANTIC_RESULT_SYMBOL_FLAG_IMPLICIT;
        if (is_hard) result_flags |= SEMANTIC_RESULT_SYMBOL_FLAG_HARD;
        result_flags |= extra_symbol_flags;
        if (type_name && type_name[0] == '!') {
            result_flags |= SEMANTIC_RESULT_SYMBOL_FLAG_HARD;
        }
        if (declaration_node_id == 0u || ctx->current_scope_id == 0u) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        } else {
            SemanticResultStatus status = semantic_result_add_symbol(
                &ctx->result,
                ctx->current_scope_id,
                declaration_node_id,
                semantic_result_symbol_kind(kind),
                result_flags,
                name,
                s->type_id,
                &s->symbol_id);
            semantic_set_result_error(ctx, status);
        }
    }

    s->next = ctx->head;
    ctx->head = s;
    return s;
}

static void semantic_define_named_type(
    SemanticContext* ctx, Slot* slot, const char* type_name,
    const char* base_type_name
) {
    uint32_t base_type_id = semantic_type_id(ctx, base_type_name, 0);
    uint32_t type_id = 0u;
    SemanticResultStatus status;

    if (!ctx || !slot || !ctx->result_enabled ||
        ctx->result_status != SEMANTIC_RESULT_OK || slot->symbol_id == 0u) return;
    status = semantic_result_intern_type(
        &ctx->result,
        SEMANTIC_RESULT_TYPE_USER_DEFINED,
        0u,
        type_name,
        slot->symbol_id,
        base_type_id,
        &type_id);
    semantic_set_result_error(ctx, status);
    if (status == SEMANTIC_RESULT_OK) {
        status = semantic_result_set_symbol_type(
            &ctx->result, slot->symbol_id, type_id);
        semantic_set_result_error(ctx, status);
        if (status == SEMANTIC_RESULT_OK) slot->type_id = type_id;
    }
}

static void semantic_record_annotation(
    SemanticContext* ctx,
    ASTNode* node,
    Slot* slot,
    const char* type_name,
    uint16_t value_category
) {
    uint32_t node_id;
    uint32_t type_id;
    SemanticResultStatus status;

    if (!ctx || !ctx->result_enabled ||
        ctx->result_status != SEMANTIC_RESULT_OK || !node) return;
    node_id = semantic_node_id(ctx, node);
    type_id = slot ? slot->type_id : semantic_type_id(ctx, type_name, 0);
    if (node_id == 0u || ctx->current_scope_id == 0u) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    {
        uint16_t annotation_flags = 0u;
        if (ctx->current_method_is_object && slot &&
            slot->name && strcmp(slot->name, "self") == 0)
            annotation_flags |= SEMANTIC_RESULT_ANNOTATION_FLAG_ADDRESS_RECEIVER;
        if (ctx->active_thread_block && slot &&
            slot->kind == SLOT_VAR &&
            slot->depth <= (int)ctx->active_thread_block->capture_base_depth &&
            ctx->thread_capture_copy_depth != 0u)
            annotation_flags |= SEMANTIC_RESULT_ANNOTATION_FLAG_THREAD_CAPTURE;
        {
            uint8_t memory_domain =
                semantic_memory_domain_from_type_name(type_name);
            if (memory_domain == SEMANTIC_MEMORY_DOMAIN_NONE)
                memory_domain =
                    semantic_memory_domain_from_allocation_node(node);
            if (memory_domain == SEMANTIC_MEMORY_DOMAIN_NONE &&
                slot && slot->allocation_identity != 0u)
                memory_domain = semantic_allocation_memory_domain(
                    ctx, slot->allocation_identity);
            if (memory_domain == SEMANTIC_MEMORY_DOMAIN_AREA)
                annotation_flags |=
                    SEMANTIC_RESULT_ANNOTATION_FLAG_MEMORY_DOMAIN_AREA;
            else if (memory_domain == SEMANTIC_MEMORY_DOMAIN_ZONE)
                annotation_flags |=
                    SEMANTIC_RESULT_ANNOTATION_FLAG_MEMORY_DOMAIN_ZONE;
        }
        status = semantic_result_set_annotation(
            &ctx->result,
            node_id,
            ctx->current_scope_id,
            slot ? slot->symbol_id : 0u,
            type_id,
            value_category,
            annotation_flags);
    }
    semantic_set_result_error(ctx, status);
}

static Slot* semantic_find_borrow_slot_by_identity(
    const SemanticContext* ctx, uint64_t identity
) {
    Slot* current;
    if (!ctx || identity == 0u) return NULL;
    for (current = ctx->head; current; current = current->next)
        if (current->borrow_identity == identity) return current;
    return NULL;
}

static int semantic_slot_is_live(
    const SemanticContext* ctx, const Slot* candidate
) {
    const Slot* slot;
    if (!ctx || !candidate) return 0;
    for (slot = ctx->head; slot; slot = slot->next)
        if (slot == candidate) return 1;
    return 0;
}

static void semantic_snapshot_borrow_origins_prune_dead_owners(
    const SemanticContext* ctx, BorrowOrigin** origins
) {
    BorrowOrigin** link;
    if (!origins) return;
    link = origins;
    while (*link) {
        BorrowOrigin* current = *link;
        if (current->owner && !semantic_slot_is_live(ctx, current->owner)) {
            *link = current->next;
            free(current->path);
            free(current);
        } else {
            link = &current->next;
        }
    }
}

static void semantic_release_borrow_binding(
    SemanticContext* ctx, Slot* borrower
) {
    Slot* owner;
    BorrowOrigin* origin;
    if (!semantic_slot_is_live(ctx, borrower)) return;

    /* Release descendants first, independent of Slot list/declaration order. */
    if (ctx && borrower->borrow_identity != 0u) {
        Slot* current;
        for (current = ctx->head; current; current = current->next) {
            const BorrowOrigin* child_origin;
            int is_child = 0;
            if (current == borrower || !current->borrow_origins) continue;
            for (child_origin = current->borrow_origins; child_origin;
                 child_origin = child_origin->next) {
                if (child_origin->parent_identity ==
                    borrower->borrow_identity) {
                    is_child = 1;
                    break;
                }
            }
            if (is_child)
                semantic_release_borrow_binding(ctx, current);
        }
    }
    if (borrower->borrow_origins) {
        origin = borrower->borrow_origins;
        while (origin) {
            BorrowOrigin* next = origin->next;
            owner = origin->owner;
            if (owner && !semantic_slot_is_live(ctx, owner))
                owner = NULL;
            if (owner && origin->kind == 1u) {
                if (owner->shared_borrow_count > 0u)
                    --owner->shared_borrow_count;
            } else if (owner && origin->kind == 2u) {
                Slot* parent = origin->parent_identity
                    ? semantic_find_borrow_slot_by_identity(
                        ctx, origin->parent_identity)
                    : NULL;
                if (parent &&
                    parent->borrow_suspended_by_identity ==
                        borrower->borrow_identity) {
                    parent->borrow_suspended_by_identity = 0u;
                } else if (!parent || origin->parent_identity == 0u) {
                    owner->mutable_borrow_active = 0u;
                }
            }
            free(origin->path);
            free(origin);
            origin = next;
        }
        borrower->borrow_origins = NULL;
        borrower->borrowed_from = NULL;
        borrower->borrow_origin = NULL;
        borrower->borrow_kind = 0u;
        borrower->borrow_path = NULL;
        borrower->borrow_suspended_by_identity = 0u;
        return;
    }
    owner = borrower->borrowed_from;
    if (owner && !semantic_slot_is_live(ctx, owner)) owner = NULL;
    if (!owner) {
        free(borrower->borrow_path);
        borrower->borrow_path = NULL;
        borrower->borrow_kind = 0u;
        borrower->borrow_origin = NULL;
        borrower->borrow_suspended_by_identity = 0u;
        return;
    }
    if (borrower->borrow_kind == 1u) {
        if (owner->shared_borrow_count > 0u)
            --owner->shared_borrow_count;
    } else if (borrower->borrow_kind == 2u) {
        owner->mutable_borrow_active = 0u;
    }
    borrower->borrow_suspended_by_identity = 0u;
    borrower->borrowed_from = NULL;
    borrower->borrow_origin = NULL;
    borrower->borrow_kind = 0u;
    free(borrower->borrow_path);
    borrower->borrow_path = NULL;
}

/* Relocation moves a binding identity, not the borrow graph it participates in.
   Every incoming owner link and the borrower's stable identity must follow the
   destination Slot so existing references and parent/child reborrows stay valid. */
static int semantic_relocation_borrow_lifetime_valid(
    const SemanticContext* ctx, const Slot* source, const Slot* target
) {
    const Slot* borrower;
    const BorrowOrigin* origin;
    if (!ctx || !source || !target) return 0;
    for (origin = source->borrow_origins; origin; origin = origin->next) {
        const Slot* owner = origin->owner;
        if (owner &&
            (owner->function_depth > target->function_depth ||
             (owner->function_depth == target->function_depth &&
              owner->depth > target->depth))) return 0;
    }
    if (source->borrowed_from &&
        (source->borrowed_from->function_depth > target->function_depth ||
         (source->borrowed_from->function_depth == target->function_depth &&
          source->borrowed_from->depth > target->depth))) return 0;
    if (source->borrow_origin &&
        (source->borrow_origin->function_depth > target->function_depth ||
         (source->borrow_origin->function_depth == target->function_depth &&
          source->borrow_origin->depth > target->depth))) return 0;

    for (borrower = ctx->head; borrower; borrower = borrower->next) {
        int references_source = borrower->borrowed_from == source ||
            borrower->borrow_origin == source;
        for (origin = borrower->borrow_origins; origin && !references_source;
             origin = origin->next) {
            if (origin->owner == source) references_source = 1;
        }
        if (references_source &&
            (borrower->function_depth < target->function_depth ||
             (borrower->function_depth == target->function_depth &&
              borrower->depth < target->depth))) return 0;
    }
    return 1;
}

static void semantic_transfer_slot_borrow_state(
    SemanticContext* ctx, Slot* source, Slot* target
) {
    Slot* borrower;
    if (!ctx || !source || !target || source == target) return;
    target->borrow_identity = source->borrow_identity;
    target->borrow_origins = source->borrow_origins;
    target->borrowed_from = source->borrowed_from;
    target->borrow_origin = source->borrow_origin;
    target->borrow_path = source->borrow_path;
    target->borrow_kind = source->borrow_kind;
    target->borrow_suspended_by_identity =
        source->borrow_suspended_by_identity;
    target->shared_borrow_count = source->shared_borrow_count;
    target->mutable_borrow_active = source->mutable_borrow_active;
    target->is_initialized = source->is_initialized;
    target->is_nullable = source->is_nullable;
    target->callable_declaration = source->callable_declaration;
    target->has_borrowed_closure_capture =
        source->has_borrowed_closure_capture;

    source->borrow_identity = 0u;
    source->borrow_origins = NULL;
    source->borrowed_from = NULL;
    source->borrow_origin = NULL;
    source->borrow_path = NULL;
    source->borrow_kind = 0u;
    source->borrow_suspended_by_identity = 0u;
    source->shared_borrow_count = 0u;
    source->mutable_borrow_active = 0u;
    source->is_initialized = 0u;
    source->is_nullable = 0u;
    source->callable_declaration = NULL;
    source->has_borrowed_closure_capture = 0u;

    for (borrower = ctx->head; borrower; borrower = borrower->next) {
        BorrowOrigin* origin;
        if (borrower == source || borrower == target) continue;
        if (borrower->borrowed_from == source)
            borrower->borrowed_from = target;
        if (borrower->borrow_origin == source)
            borrower->borrow_origin = target;
        for (origin = borrower->borrow_origins; origin; origin = origin->next)
            if (origin->owner == source) origin->owner = target;
    }
}

/* Install a fully allocated replacement before releasing the old binding.
   The legacy scalar fields mirror the first origin until all consumers migrate. */
static int semantic_ensure_borrow_identity(
    SemanticContext* ctx, Slot* borrower
) {
    if (!ctx || !borrower) return 0;
    if (borrower->borrow_identity != 0u) return 1;
    if (ctx->next_borrow_identity == UINT64_MAX) return 0;
    ++ctx->next_borrow_identity;
    if (ctx->next_borrow_identity == 0u) return 0;
    borrower->borrow_identity = ctx->next_borrow_identity;
    return 1;
}

static int semantic_install_borrow_origin(
    SemanticContext* ctx, Slot* borrower, Slot* owner,
    uint8_t kind, char* owned_path
) {
    BorrowOrigin* origin;
    if (!ctx || !borrower || !owner || !owned_path ||
        (kind != 1u && kind != 2u)) return 0;
    if (!semantic_ensure_borrow_identity(ctx, borrower)) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    origin = (BorrowOrigin*)semantic_allocate(ctx, sizeof(*origin));
    if (!origin) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }
    origin->owner = owner;
    origin->borrower_identity = borrower->borrow_identity;
    origin->parent_identity = 0u;
    origin->path = owned_path;
    origin->kind = kind;
    origin->next = NULL;

    semantic_release_borrow_binding(ctx, borrower);
    borrower->borrow_origins = origin;
    borrower->borrowed_from = owner;
    borrower->borrow_kind = kind;
    borrower->borrow_path = owned_path;
    if (kind == 1u) {
        if (owner->shared_borrow_count < UINT32_MAX)
            ++owner->shared_borrow_count;
    } else {
        owner->mutable_borrow_active = 1u;
    }
    return 1;
}

/* Add another shared origin without replacing the closure's existing origins. */
static int semantic_append_borrow_origin(
    SemanticContext* ctx, Slot* borrower, Slot* owner, char* owned_path
) {
    BorrowOrigin* origin;
    BorrowOrigin** tail;
    if (!ctx || !borrower || !owner || !owned_path) return 0;
    if (!semantic_ensure_borrow_identity(ctx, borrower)) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    origin = (BorrowOrigin*)semantic_allocate(ctx, sizeof(*origin));
    if (!origin) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }
    origin->owner = owner;
    origin->borrower_identity = borrower->borrow_identity;
    origin->parent_identity = 0u;
    origin->path = owned_path;
    origin->kind = 1u;
    origin->next = NULL;
    tail = &borrower->borrow_origins;
    while (*tail) tail = &(*tail)->next;
    *tail = origin;
    if (!borrower->borrowed_from) {
        borrower->borrowed_from = owner;
        borrower->borrow_kind = 1u;
        borrower->borrow_path = owned_path;
    }
    if (owner->shared_borrow_count < UINT32_MAX)
        ++owner->shared_borrow_count;
    return 1;
}

static void destroy_slot(Slot* slot) {
    if (!slot) return;

    free(slot->name);
    free(slot->type_name);
    /* borrow_path is released by semantic_release_borrow_binding(). */

    if (slot->param_types) {
        for (int i = 0; i < slot->param_count; ++i) {
            free(slot->param_types[i]);
        }
        free(slot->param_types);
    }

    FieldInfo* field = slot->fields;
    while (field) {
        FieldInfo* next = field->next;
        free(field->name);
        free(field->type_name);
        free(field->array_type_name);
        free(field);
        field = next;
    }
    {
        SemanticFunctionAllocationAlternative* alternative =
            slot->allocation_alternatives;
        while (alternative) {
            SemanticFunctionAllocationAlternative* next_alternative =
                alternative->next;
            SemanticFunctionAllocationEffect* effect = alternative->effects;
            while (effect) {
                SemanticFunctionAllocationEffect* next_effect = effect->next;
                free(effect);
                effect = next_effect;
            }
            free(alternative);
            alternative = next_alternative;
        }
    }

    free(slot);
}

static void enter_scope(SemanticContext* ctx, ASTNode* owner_node) {
    if (ctx->result_enabled && ctx->result_status == SEMANTIC_RESULT_OK) {
        uint32_t owner_node_id = semantic_node_id(ctx, owner_node);
        uint32_t new_scope_id = 0u;
        SemanticResultStatus status;
        if (owner_node_id == 0u || ctx->current_scope_id == 0u) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        } else {
            status = semantic_result_add_scope(
                &ctx->result,
                ctx->current_scope_id,
                (uint32_t)(ctx->current_depth + 1),
                0u,
                owner_node_id,
                &new_scope_id);
            semantic_set_result_error(ctx, status);
            if (status == SEMANTIC_RESULT_OK) ctx->current_scope_id = new_scope_id;
        }
    }
    ctx->current_depth++;
}

static void exit_scope_internal(SemanticContext* ctx, int explicitly_halted) {
    if (!ctx) return;

    /* A successful ownership transfer that reaches scope exit without any
       value read is suspicious but not a semantic error. Point at the transfer. */
    {
        Slot* current;
        for (current = ctx->head; current; current = current->next) {
            if (current->depth == ctx->current_depth &&
                current->relocation_origin && !current->relocation_used) {
                report_issue(ctx, current->relocation_origin,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Relocated value is never used by its new owner.",
                    "Read or otherwise consume the destination value, or remove the unnecessary relocation.",
                    "Read or otherwise consume the destination value, or remove the unnecessary relocation.",
                    0, 1);
            }
        }
    }

    /* Release every borrow in this scope before freeing any owner Slot.
       Declaration order must not affect cleanup safety. */
    {
        Slot* current;
        for (current = ctx->head; current; current = current->next) {
            if (current->depth == ctx->current_depth)
                semantic_release_borrow_binding(ctx, current);
        }
    }

    /* A plain lexical close is not an implicit free. A matching }?; is
       an explicit table termination and may close this scope. */
    semantic_check_scope_allocations_closed(
        ctx, (uint32_t)(ctx->current_depth < 0 ? 0 : ctx->current_depth),
        explicitly_halted);
    semantic_release_scope_allocations(
        ctx, (uint32_t)(ctx->current_depth < 0 ? 0 : ctx->current_depth));

    Slot** link = &ctx->head;
    while (*link) {
        Slot* current = *link;
        if (current->depth == ctx->current_depth) {
            *link = current->next;
            destroy_slot(current);
        } else {
            link = &current->next;
        }
    }
    if (ctx->result_enabled && ctx->current_scope_id > 1u) {
        const SemanticResultScope* scope =
            &ctx->result.scopes[ctx->current_scope_id - 1u];
        if (scope->depth == (uint32_t)ctx->current_depth) {
            ctx->current_scope_id = scope->parent_scope_id;
        }
    }
    ctx->current_depth--;
}

static void exit_scope(SemanticContext* ctx) {
    exit_scope_internal(ctx, 0);
}

static int are_types_compatible(SemanticContext* ctx, const char* type1, const char* type2);

static const ASTTypeExpr* semantic_callback_type_from_slot(
    SemanticContext* ctx, const Slot* slot
);
static const char* semantic_callback_return_type(
    SemanticContext* ctx, const Slot* slot
);
static const char* get_expr_type(SemanticContext* ctx, ASTNode* node);
static const char* semantic_dereference_target_type(
    const char* type_name, int* is_shared_reference);
static int semantic_type_pattern_contains_variable(const char* pattern);
static int semantic_unify_type_pattern(
    SemanticContext* ctx, const char* pattern, const char* actual,
    const char** inferred_type
);
static const char* semantic_substitute_type_variable(
    SemanticContext* ctx, const char* pattern, const char* inferred_type
);
static ASTNode* semantic_find_type_variable_argument(
    Slot* function_slot, ASTNode* arguments, uint32_t parameter_offset,
    const char** out_pattern
);
static Slot* semantic_resolve_group_callable(
    SemanticContext* ctx, ASTMemberAccess* access,
    int* out_is_instance_call, int report_diagnostics);
static const char* semantic_resolve_imported_call(
    SemanticContext* ctx, ASTNode* call_node, int validate_arguments,
    int* out_handled
);

static FieldInfo* semantic_resolve_member(
    SemanticContext* ctx, ASTNode* node, int report_diagnostics
) {
    ASTMemberAccess* access;
    const char* object_type;
    const char* aggregate_name;
    Slot* aggregate;
    FieldInfo* field;
    if (!node || node->type != AST_MEMBER_ACCESS) return NULL;
    access = (ASTMemberAccess*)node;
    if (!access->object || !access->member_name) return NULL;
    object_type = get_expr_type(ctx, access->object);
    if (!object_type) return NULL;
    aggregate_name = object_type[0] == '!' ? object_type + 1 : object_type;
    /* Member lookup through a safe reference uses its referent aggregate.
       Raw pointers remain outside this safe-reference member path. */
    if (aggregate_name[0] == '&') {
        aggregate_name = semantic_dereference_target_type(
            aggregate_name, NULL);
        if (!aggregate_name) return NULL;
    }
    aggregate = find_slot(ctx, aggregate_name);
    if (!aggregate ||
        (aggregate->kind != SLOT_STRUCT && aggregate->kind != SLOT_UNION)) {
        if (report_diagnostics) {
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Member access requires a struct or union value.");
        }
        return NULL;
    }
    for (field = aggregate->fields; field; field = field->next) {
        if (strcmp(field->name, access->member_name) == 0) return field;
    }
    if (report_diagnostics) {
        char message[256];
        snprintf(message, sizeof(message),
            "Aggregate type '%s' has no member named '%s'.",
            aggregate_name, access->member_name);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
    return NULL;
}

/* A named function may be stored in a callback binding only when its full
   callable contract matches. Parameter names are part of the callback API
   because call sites may use named arguments. */
static int semantic_function_matches_callback_type(
    SemanticContext* ctx, const Slot* callback_slot,
    const Slot* function_slot
) {
    const ASTTypeExpr* callback_type;
    const ASTFuncDecl* function;
    const ASTNode* callback_parameter;
    const ASTNode* function_parameter;
    const char* callback_return;
    const char* function_return;
    if (!ctx || !callback_slot || !function_slot ||
        function_slot->kind != SLOT_FUNC ||
        !function_slot->declaration_node ||
        (function_slot->declaration_node->type != AST_FUNC_DECL &&
         function_slot->declaration_node->type != AST_EXTERN_DECL))
        return 0;
    callback_type = semantic_callback_type_from_slot(ctx, callback_slot);
    if (!callback_type) return 0;
    function = (const ASTFuncDecl*)function_slot->declaration_node;
    callback_return = semantic_callback_return_type(ctx, callback_slot);
    function_return = function->return_type ? function->return_type : "void";
    if (!callback_return || !function_return ||
        !are_types_compatible(ctx, callback_return, function_return) ||
        !are_types_compatible(ctx, function_return, callback_return))
        return 0;
    callback_parameter = callback_type->params;
    function_parameter = function->params;
    while (callback_parameter && function_parameter) {
        if (callback_parameter->type == AST_VARIADIC_PARAM ||
            function_parameter->type == AST_VARIADIC_PARAM) {
            if (callback_parameter->type != AST_VARIADIC_PARAM ||
                function_parameter->type != AST_VARIADIC_PARAM ||
                callback_parameter->next || function_parameter->next)
                return 0;
            callback_parameter = callback_parameter->next;
            function_parameter = function_parameter->next;
            break;
        }
        if (callback_parameter->type != AST_VAR_DECL ||
            function_parameter->type != AST_VAR_DECL) return 0;
        {
            const ASTVarDecl* expected =
                (const ASTVarDecl*)callback_parameter;
            const ASTVarDecl* actual =
                (const ASTVarDecl*)function_parameter;
            if (!expected->name || !actual->name ||
                strcmp(expected->name, actual->name) != 0 ||
                !expected->type_name || !actual->type_name ||
                !are_types_compatible(ctx, expected->type_name, actual->type_name) ||
                !are_types_compatible(ctx, actual->type_name, expected->type_name) ||
                (!!expected->initializer != !!actual->initializer))
                return 0;
        }
        callback_parameter = callback_parameter->next;
        function_parameter = function_parameter->next;
    }
    return callback_parameter == NULL && function_parameter == NULL;
}


/* Borrow validation admits only the syntactic dereference-of-identifier
   shape here; semantic_register_borrow_binding performs the tracked-origin,
   shared-only, and type-compatibility checks. */
static int semantic_is_shared_dereference_reborrow(
    SemanticContext* ctx, ASTNode* node
) {
    ASTUnaryExpr* dereference;
    (void)ctx;
    if (!node || node->type != AST_UNARY_EXPR) return 0;
    dereference = (ASTUnaryExpr*)node;
    return dereference->op == TOKEN_STAR && dereference->operand &&
        dereference->operand->type == AST_IDENTIFIER;
}

static int semantic_is_lvalue(SemanticContext* ctx, ASTNode* node) {
    if (!ctx || !node) return 0;
    if (node->type == AST_IDENTIFIER) {
        Slot* slot = find_slot(ctx, ((ASTIdentifier*)node)->name);
        return slot && slot->kind == SLOT_VAR;
    }
    if (node->type == AST_MEMBER_ACCESS) {
        ASTMemberAccess* access = (ASTMemberAccess*)node;
        return semantic_resolve_member(ctx, node, 0) != NULL &&
            semantic_is_lvalue(ctx, access->object);
    }
    if (node->type == AST_INDEX_ACCESS) {
        ASTIndexAccess* access = (ASTIndexAccess*)node;
        return semantic_is_lvalue(ctx, access->target);
    }
    if (node->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* unary = (ASTUnaryExpr*)node;
        const char* operand_type;
        const char* raw_type;
        if (unary->op != TOKEN_STAR || !unary->operand) return 0;
        operand_type = get_expr_type(ctx, unary->operand);
        raw_type = operand_type && operand_type[0] == '!'
            ? operand_type + 1 : operand_type;
        return raw_type && raw_type[0] == '*';
    }
    return 0;
}

/* Build a stable projection path for a statically identifiable lvalue.
   Empty string denotes the whole root; dynamic indexes use [*].
   Pointer dereference remains rejected until provenance-aware composition is added. */
static char* semantic_lvalue_path(SemanticContext* ctx, const ASTNode* node) {
    char* parent;
    char index_suffix[48];
    const char* suffix;
    size_t parent_length, suffix_length;
    char* result;
    if (!node) return NULL;
    if (node->type == AST_IDENTIFIER) {
        result = (char*)semantic_allocate(ctx, 1u);
        if (result) result[0] = '\0';
        else semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return result;
    }
    if (node->type == AST_MEMBER_ACCESS) {
        const ASTMemberAccess* member = (const ASTMemberAccess*)node;
        size_t member_length;
        char* member_suffix;
        if (!member->member_name || !member->member_name[0]) return NULL;
        parent = semantic_lvalue_path(ctx, member->object);
        if (!parent) return NULL;
        {
            const char* object_type = get_expr_type(ctx, member->object);
            const char* aggregate_name = object_type && object_type[0] == '!'
                ? object_type + 1 : object_type;
            Slot* aggregate;
            if (aggregate_name && aggregate_name[0] == '&')
                aggregate_name = semantic_dereference_target_type(
                    aggregate_name, NULL);
            aggregate = aggregate_name
                ? find_slot(ctx, aggregate_name) : NULL;
            int is_union_projection = aggregate && aggregate->kind == SLOT_UNION;
            member_length = is_union_projection ? 1u : strlen(member->member_name);
            if (member_length > SIZE_MAX - 2u) {
                free(parent);
                return NULL;
            }
            member_suffix = (char*)semantic_allocate(ctx, member_length + 2u);
            if (!member_suffix) {
                free(parent);
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                return NULL;
            }
            member_suffix[0] = '.';
            if (is_union_projection) {
                member_suffix[1] = '*';
                member_suffix[2] = '\0';
            } else {
                memcpy(member_suffix + 1u, member->member_name, member_length + 1u);
            }
            suffix = member_suffix;
        }
    } else if (node->type == AST_INDEX_ACCESS) {
        const ASTIndexAccess* index = (const ASTIndexAccess*)node;
        int64_t constant_index;
        parent = semantic_lvalue_path(ctx, index->target);
        if (!parent) return NULL;
        if (semantic_eval_integer_constant(index->index, &constant_index))
            (void)snprintf(index_suffix, sizeof(index_suffix), "[%lld]",
                (long long)constant_index);
        else
            (void)snprintf(index_suffix, sizeof(index_suffix), "[*]");
        suffix = index_suffix;
    } else {
        /* Pointer dereferences and computed expressions have unknown provenance. */
        return NULL;
    }
    parent_length = strlen(parent);
    suffix_length = strlen(suffix);
    if (parent_length > SIZE_MAX - suffix_length - 1u) {
        free(parent);
        if (node->type == AST_MEMBER_ACCESS) free((void*)suffix);
        return NULL;
    }
    result = (char*)semantic_allocate(ctx, parent_length + suffix_length + 1u);
    if (result) {
        memcpy(result, parent, parent_length);
        memcpy(result + parent_length, suffix, suffix_length + 1u);
    }
    if (!result) semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    free(parent);
    if (node->type == AST_MEMBER_ACCESS) free((void*)suffix);
    return result;
}

/* Resolve the containing storage owner for identifier/member/index lvalues. */
static Slot* semantic_lvalue_root_slot(SemanticContext* ctx, ASTNode* node) {
    if (!ctx || !node) return NULL;
    switch (node->type) {
        case AST_IDENTIFIER:
            return find_slot(ctx, ((ASTIdentifier*)node)->name);
        case AST_MEMBER_ACCESS:
            return semantic_lvalue_root_slot(ctx, ((ASTMemberAccess*)node)->object);
        case AST_INDEX_ACCESS:
            return semantic_lvalue_root_slot(ctx, ((ASTIndexAccess*)node)->target);
        default:
            /* Computed/raw-pointer lvalues do not prove a safe owner. */
            return NULL;
    }
}

/* Projection paths are tokenized as member (.name) and index ([N]) steps.
   A wildcard index overlaps every index; a common prefix overlaps descendants. */
static int semantic_borrow_paths_overlap(const char* left, const char* right) {
    size_t li = 0u, ri = 0u;
    if (!left || !right) return 1; /* Unknown provenance is conservative. */
    while (left[li] && right[ri]) {
        size_t lend = li, rend = ri;
        int left_index, right_index;
        if (left[li] == '.') {
            ++lend;
            while (left[lend] && left[lend] != '.' && left[lend] != '[') ++lend;
        } else if (left[li] == '[') {
            ++lend;
            while (left[lend] && left[lend] != ']') ++lend;
            if (left[lend] == ']') ++lend;
        } else return 1;
        if (right[ri] == '.') {
            ++rend;
            while (right[rend] && right[rend] != '.' && right[rend] != '[') ++rend;
        } else if (right[ri] == '[') {
            ++rend;
            while (right[rend] && right[rend] != ']') ++rend;
            if (right[rend] == ']') ++rend;
        } else return 1;
        left_index = left[li] == '[';
        right_index = right[ri] == '[';
        if (left_index != right_index) return 0;
        if (left_index) {
            size_t llen = lend - li, rlen = rend - ri;
            int left_wild = llen == 3u && left[li + 1u] == '*';
            int right_wild = rlen == 3u && right[ri + 1u] == '*';
            if (!left_wild && !right_wild &&
                (llen != rlen || memcmp(left + li, right + ri, llen) != 0))
                return 0;
        } else {
            size_t llen = lend - li, rlen = rend - ri;
            if (llen != rlen || memcmp(left + li, right + ri, llen) != 0)
                return 0;
        }
        li = lend;
        ri = rend;
    }
    /* A root or ancestor path overlaps all descendants. */
    return left[li] == '\0' || right[ri] == '\0';
}

static int semantic_borrow_conflicts(
    const SemanticContext* ctx, const Slot* owner, const char* path,
    int requested_mutable, const Slot* excluded
) {
    const Slot* current;
    if (!ctx || !owner) return 0;
    for (current = ctx->head; current; current = current->next) {
        const BorrowOrigin* origin;
        if (current == excluded) continue;
        if (current->borrow_origins) {
            for (origin = current->borrow_origins; origin; origin = origin->next) {
                if (origin->owner == owner &&
                    semantic_borrow_paths_overlap(path, origin->path) &&
                    (requested_mutable || origin->kind == 2u))
                    return 1;
            }
        } else if (current->borrowed_from == owner &&
                   current->borrow_kind != 0u &&
                   semantic_borrow_paths_overlap(path, current->borrow_path) &&
                   (requested_mutable || current->borrow_kind == 2u)) {
            return 1;
        }
    }
    return 0;
}

static uint32_t semantic_shared_borrows_on_path(
    const SemanticContext* ctx, const Slot* owner, const char* path,
    const Slot* excluded
) {
    const Slot* current;
    uint32_t count = 0u;
    if (!ctx || !owner) return 0u;
    for (current = ctx->head; current; current = current->next) {
        const BorrowOrigin* origin;
        int has_shared_match = 0;
        if (current == excluded) continue;
        if (current->borrow_origins) {
            for (origin = current->borrow_origins; origin; origin = origin->next) {
                if (origin->owner == owner && origin->kind == 1u &&
                    semantic_borrow_paths_overlap(path, origin->path)) {
                    has_shared_match = 1;
                    break;
                }
            }
        } else if (current->borrowed_from == owner &&
                   current->borrow_kind == 1u &&
                   semantic_borrow_paths_overlap(path, current->borrow_path)) {
            has_shared_match = 1;
        }
        /* A borrower with several possible origins is still one live
           reference on any particular incoming control-flow path. */
        if (has_shared_match && count < UINT32_MAX) ++count;
    }
    return count;
}

static int semantic_is_reference_type_name(const char* type_name) {
    if (!type_name) return 0;
    if (*type_name == '!') ++type_name;
    return type_name[0] == '&' && type_name[1] != '\0';
}

static int semantic_is_mut_reference_type_name(const char* type_name) {
    if (!type_name) return 0;
    if (*type_name == '!') ++type_name;
    return strncmp(type_name, "&mut", 4u) == 0;
}

static int semantic_is_raw_pointer_type_name(const char* type_name) {
    if (!type_name) return 0;
    while (*type_name == '!') ++type_name;
    return type_name[0] == '*' && type_name[1] != '\0';
}

static int semantic_type_is_raw_pointer(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    Slot* alias;
    while (type_name && *type_name == '!') ++type_name;
    if (!type_name || !*type_name || depth > 32u) return 0;
    if (semantic_is_raw_pointer_type_name(type_name)) return 1;
    alias = find_slot(ctx, type_name);
    if (alias && alias->kind == SLOT_NEWTYPE && alias->type_name)
        return semantic_type_is_raw_pointer(ctx, alias->type_name, depth + 1u);
    return 0;
}

static const char* semantic_function_type_text(
    SemanticContext* ctx, const char* type_name
) {
    Slot* alias;
    while (type_name && *type_name == '!') ++type_name;
    if (!type_name || !*type_name) return NULL;
    if (strncmp(type_name, "f:(", 3u) == 0) return type_name;
    alias = find_slot(ctx, type_name);
    if (alias && alias->kind == SLOT_NEWTYPE) {
        const char* target = alias->type_name;
        while (target && *target == '!') ++target;
        if (target && strncmp(target, "f:(", 3u) == 0) return target;
    }
    return NULL;
}

static int semantic_is_function_type_name(
    SemanticContext* ctx, const char* type_name
) {
    return semantic_function_type_text(ctx, type_name) != NULL;
}

static int semantic_expression_may_be_null(
    SemanticContext* ctx, const ASTNode* expression
) {
    if (!expression) return 0;
    if (expression->type == AST_LITERAL)
        return ((const ASTLiteral*)expression)->type == TOKEN_NULL;
    if (expression->type == AST_IDENTIFIER) {
        Slot* source = find_slot(ctx, ((const ASTIdentifier*)expression)->name);
        return source && source->is_nullable;
    }
    if (expression->type == AST_FUNC_CALL) {
        const char* result_type = get_expr_type(ctx, (ASTNode*)expression);
        return semantic_is_raw_pointer_type_name(result_type);
    }
    return 0;
}

/* Aggregate-contained safe references need field-level owner/lifetime metadata.
   Until that representation exists, reject direct references and aggregates
   (including NewType aliases) that recursively contain them. */
static int semantic_type_contains_safe_reference(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    const char* raw_type = type_name;
    Slot* type_slot;
    FieldInfo* field;
    if (!ctx || !raw_type) return 0;
    if (depth > 64u) return 1; /* Cyclic/deep type graphs fail closed. */
    while (*raw_type == '!') ++raw_type;
    if (semantic_is_reference_type_name(raw_type)) return 1;
    if (strncmp(raw_type, "f:", 2u) == 0)
        return 0; /* A function type describes parameter/return contracts; it does not store those references. */
    if (strncmp(raw_type, "array|", 6u) == 0) {
        const char* element_start = raw_type + 6u;
        size_t element_length = strcspn(element_start, "[");
        char element_type[256];
        if (element_length == 0u) return 0;
        if (element_length >= sizeof(element_type)) return 1;
        memcpy(element_type, element_start, element_length);
        element_type[element_length] = '\0';
        return semantic_type_contains_safe_reference(
            ctx, element_type, depth + 1u);
    }
    type_slot = find_slot(ctx, raw_type);
    if (!type_slot) return 0;
    if (type_slot->kind == SLOT_NEWTYPE)
        return semantic_type_contains_safe_reference(
            ctx, type_slot->type_name, depth + 1u);
    if (type_slot->kind != SLOT_STRUCT && type_slot->kind != SLOT_UNION) return 0;
    for (field = type_slot->fields; field; field = field->next) {
        if (semantic_type_contains_safe_reference(
                ctx, field->type_name, depth + 1u)) return 1;
    }
    return 0;
}


/* Allocation handles stored inside aggregates/containers need per-field or
   per-element allocation identity metadata. Until that exists, reject such
   storage rather than attributing the field to its containing allocation. */
static int semantic_type_contains_allocation_handle(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    const char* raw_type = type_name;
    Slot* type_slot;
    FieldInfo* field;
    if (!ctx || !raw_type) return 0;
    if (depth > 64u) return 1;
    while (*raw_type == '!') ++raw_type;
    if (strcmp(raw_type, "area") == 0 ||
        strcmp(raw_type, "zone") == 0) return 1;
    if (strncmp(raw_type, "f:", 2u) == 0) return 0;
    if (strncmp(raw_type, "array|", 6u) == 0) {
        const char* element_start = raw_type + 6u;
        size_t element_length = strcspn(element_start, "[");
        char element_type[256];
        if (element_length == 0u) return 0;
        if (element_length >= sizeof(element_type)) return 1;
        memcpy(element_type, element_start, element_length);
        element_type[element_length] = '\0';
        return semantic_type_contains_allocation_handle(
            ctx, element_type, depth + 1u);
    }
    type_slot = find_slot(ctx, raw_type);
    if (!type_slot) return 0;
    if (type_slot->kind == SLOT_NEWTYPE)
        return semantic_type_contains_allocation_handle(
            ctx, type_slot->type_name, depth + 1u);
    if (type_slot->kind != SLOT_STRUCT && type_slot->kind != SLOT_UNION)
        return 0;
    for (field = type_slot->fields; field; field = field->next) {
        if (semantic_type_contains_allocation_handle(
                ctx, field->type_name, depth + 1u)) return 1;
    }
    return 0;
}

static int semantic_type_is_container_storage_depth(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    const char* raw_type = type_name;
    Slot* type_slot;
    if (!ctx || !raw_type) return 0;
    if (depth > 64u) return 1;
    while (*raw_type == '!') ++raw_type;
    if (strcmp(raw_type, "any") == 0 ||
        semantic_is_array_type_name(raw_type) ||
        strcmp(raw_type, "tuple") == 0 ||
        strcmp(raw_type, "map") == 0 ||
        strcmp(raw_type, "vec") == 0) return 1;
    type_slot = find_slot(ctx, raw_type);
    if (!type_slot) return 0;
    if (type_slot->kind == SLOT_STRUCT || type_slot->kind == SLOT_UNION)
        return 1;
    if (type_slot->kind == SLOT_NEWTYPE)
        return semantic_type_is_container_storage_depth(
            ctx, type_slot->type_name, depth + 1u);
    return 0;
}

static int semantic_type_is_container_storage(
    SemanticContext* ctx, const char* type_name
) {
    return semantic_type_is_container_storage_depth(ctx, type_name, 0u);
}

/* A callback signature is not reference storage, but exposing that
   signature through an untyped/extern/variadic boundary erases its lifetime
   contract. Keep that ABI rule separate from aggregate-storage inspection. */
static int semantic_type_or_callback_contract_contains_safe_reference(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    const char* raw_type = type_name;
    Slot* type_slot;
    FieldInfo* field;
    if (!ctx || !raw_type) return 0;
    if (depth > 64u) return 1;
    while (*raw_type == '!') ++raw_type;
    if (semantic_is_reference_type_name(raw_type)) return 1;
    if (strncmp(raw_type, "f:", 2u) == 0)
        return strchr(raw_type, '&') != NULL;
    if (strncmp(raw_type, "array|", 6u) == 0) {
        const char* element_start = raw_type + 6u;
        size_t element_length = strcspn(element_start, "[");
        char element_type[256];
        if (element_length == 0u) return 0;
        if (element_length >= sizeof(element_type)) return 1;
        memcpy(element_type, element_start, element_length);
        element_type[element_length] = '\0';
        return semantic_type_or_callback_contract_contains_safe_reference(
            ctx, element_type, depth + 1u);
    }
    type_slot = find_slot(ctx, raw_type);
    if (!type_slot) return 0;
    if (type_slot->kind == SLOT_NEWTYPE)
        return semantic_type_or_callback_contract_contains_safe_reference(
            ctx, type_slot->type_name, depth + 1u);
    if (type_slot->kind != SLOT_STRUCT && type_slot->kind != SLOT_UNION)
        return 0;
    for (field = type_slot->fields; field; field = field->next) {
        if (semantic_type_or_callback_contract_contains_safe_reference(
                ctx, field->type_name, depth + 1u))
            return 1;
    }
    return 0;
}

static int semantic_type_is_any_depth(
    SemanticContext* ctx, const char* type_name, unsigned int depth
) {
    Slot* slot;
    if (!type_name || depth > 32u) return 0;
    while (*type_name == '!') ++type_name;
    if (strcmp(type_name, "any") == 0) return 1;
    slot = find_slot(ctx, type_name);
    if (slot && slot->kind == SLOT_NEWTYPE && slot->type_name)
        return semantic_type_is_any_depth(ctx, slot->type_name, depth + 1u);
    return 0;
}

static int semantic_type_is_any(
    SemanticContext* ctx, const char* type_name
) {
    return semantic_type_is_any_depth(ctx, type_name, 0u);
}

typedef struct SemanticReferenceInitEntry {
    Slot* slot;
    uint8_t is_initialized;
    uint8_t is_nullable;
    uint8_t is_moved;
    uint8_t allocation_is_base;
    ASTNode* callable_declaration;
    Slot* borrow_origin;
    uint64_t borrow_suspended_by_identity;
    uint64_t allocation_identity;
    BorrowOrigin* borrow_origins;
    uint8_t has_borrowed_closure_capture;
} SemanticReferenceInitEntry;

typedef struct SemanticReferenceInitSnapshot {
    SemanticReferenceInitEntry* entries;
    size_t count;
    AllocationPathState* allocation_paths;
    uint8_t consumed;
} SemanticReferenceInitSnapshot;

struct SemanticLoopControlFrame {
    SemanticReferenceInitSnapshot break_state;
    SemanticReferenceInitSnapshot continue_state;
    struct SemanticLoopControlFrame* parent;
    uint8_t has_break;
    uint8_t has_continue;
};

struct SemanticFunctionExitFrame {
    AllocationPathState* exit_paths;
    struct SemanticFunctionExitFrame* parent;
};

/* Safe-reference bindings are usable only after a valid initializer or
   assignment. Branch snapshots implement a conservative must-initialize
   merge: a binding is initialized after an if only when every path is. */
static void semantic_snapshot_borrow_origins_destroy(BorrowOrigin* origins) {
    while (origins) {
        BorrowOrigin* next = origins->next;
        free(origins->path);
        free(origins);
        origins = next;
    }
}

static int semantic_snapshot_borrow_origins_clone(
    SemanticContext* ctx, const BorrowOrigin* source, BorrowOrigin** output
) {
    BorrowOrigin* head = NULL;
    BorrowOrigin* tail = NULL;
    if (!output) return 0;
    *output = NULL;
    while (source) {
        BorrowOrigin* copy = (BorrowOrigin*)semantic_callocate(
            ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        copy->path = semantic_duplicate(ctx, source->path ? source->path : "");
        if (!copy->path) {
            free(copy);
            goto allocation_failure;
        }
        copy->owner = source->owner;
        copy->borrower_identity = source->borrower_identity;
        copy->parent_identity = source->parent_identity;
        copy->kind = source->kind;
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        source = source->next;
    }
    *output = head;
    return 1;

allocation_failure:
    semantic_snapshot_borrow_origins_destroy(head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static int semantic_snapshot_borrow_origins_capture_slot(
    SemanticContext* ctx, const Slot* slot, BorrowOrigin** output
) {
    BorrowOrigin legacy;
    if (slot->borrow_origins)
        return semantic_snapshot_borrow_origins_clone(
            ctx, slot->borrow_origins, output);
    if (!slot->borrowed_from || slot->borrow_kind == 0u) {
        *output = NULL;
        return 1;
    }
    memset(&legacy, 0, sizeof(legacy));
    legacy.owner = slot->borrowed_from;
    legacy.borrower_identity = slot->borrow_identity;
    legacy.parent_identity = 0u;
    legacy.path = slot->borrow_path;
    legacy.kind = slot->borrow_kind;
    return semantic_snapshot_borrow_origins_clone(ctx, &legacy, output);
}

static int semantic_snapshot_borrow_origins_union(
    SemanticContext* ctx, const BorrowOrigin* left,
    const BorrowOrigin* right, BorrowOrigin** output
) {
    BorrowOrigin* merged = NULL;
    BorrowOrigin* tail = NULL;
    const BorrowOrigin* source;
    if (!semantic_snapshot_borrow_origins_clone(ctx, left, &merged))
        return 0;
    for (tail = merged; tail && tail->next; tail = tail->next) {}
    for (source = right; source; source = source->next) {
        const BorrowOrigin* existing;
        int duplicate = 0;
        for (existing = merged; existing; existing = existing->next) {
            if (existing->owner == source->owner &&
                existing->borrower_identity == source->borrower_identity &&
                existing->parent_identity == source->parent_identity &&
                existing->kind == source->kind &&
                strcmp(existing->path ? existing->path : "",
                       source->path ? source->path : "") == 0) {
                duplicate = 1;
                break;
            }
        }
        if (duplicate) continue;
        {
            BorrowOrigin* copy = (BorrowOrigin*)semantic_callocate(
                ctx, 1u, sizeof(*copy));
            if (!copy) goto allocation_failure;
            copy->path = semantic_duplicate(
                ctx, source->path ? source->path : "");
            if (!copy->path) {
                free(copy);
                goto allocation_failure;
            }
            copy->owner = source->owner;
            copy->borrower_identity = source->borrower_identity;
            copy->parent_identity = source->parent_identity;
            copy->kind = source->kind;
            if (tail) tail->next = copy;
            else merged = copy;
            tail = copy;
        }
    }
    *output = merged;
    return 1;

allocation_failure:
    semantic_snapshot_borrow_origins_destroy(merged);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static void semantic_reference_init_snapshot_destroy(
    SemanticReferenceInitSnapshot* snapshot
);

static int semantic_reference_init_snapshot_capture_before_depth(
    SemanticContext* ctx, SemanticReferenceInitSnapshot* snapshot,
    uint32_t max_depth_exclusive
) {
    Slot* slot;
    size_t count = 0u;
    size_t index = 0u;
    if (!ctx || !snapshot ||
        ctx->result_status == SEMANTIC_RESULT_OUT_OF_MEMORY) return 0;
    snapshot->entries = NULL;
    snapshot->count = 0u;
    snapshot->allocation_paths = NULL;
    snapshot->consumed = 0u;
    if (!semantic_allocation_paths_clone(
            ctx, ctx->allocation_paths, &snapshot->allocation_paths))
        return 0;
    for (slot = ctx->head; slot; slot = slot->next) {
        if (slot->kind == SLOT_VAR && slot->depth < max_depth_exclusive) {
            if (count == SIZE_MAX) {
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                semantic_reference_init_snapshot_destroy(snapshot);
                return 0;
            }
            ++count;
        }
    }
    if (count == 0u) return 1;
    if (count > SIZE_MAX / sizeof(*snapshot->entries)) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        semantic_reference_init_snapshot_destroy(snapshot);
        return 0;
    }
    snapshot->entries = (SemanticReferenceInitEntry*)semantic_callocate(
        ctx, count, sizeof(*snapshot->entries));
    if (!snapshot->entries) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        semantic_reference_init_snapshot_destroy(snapshot);
        return 0;
    }
    snapshot->count = count;
    for (slot = ctx->head; slot; slot = slot->next) {
        if (slot->kind == SLOT_VAR && slot->depth < max_depth_exclusive) {
            snapshot->entries[index].slot = slot;
            snapshot->entries[index].allocation_identity =
                slot->allocation_identity;
            snapshot->entries[index].is_initialized = slot->is_initialized;
            snapshot->entries[index].is_nullable = slot->is_nullable;
            snapshot->entries[index].is_moved = slot->is_moved;
            snapshot->entries[index].allocation_is_base = slot->allocation_is_base;
            snapshot->entries[index].callable_declaration =
                slot->callable_declaration;
            snapshot->entries[index].has_borrowed_closure_capture =
                slot->has_borrowed_closure_capture;
            snapshot->entries[index].borrow_origin = slot->borrow_origin;
            snapshot->entries[index].borrow_suspended_by_identity =
                slot->borrow_suspended_by_identity;
            if (!semantic_snapshot_borrow_origins_capture_slot(
                    ctx, slot, &snapshot->entries[index].borrow_origins)) {
                semantic_reference_init_snapshot_destroy(snapshot);
                return 0;
            }
            ++index;
        }
    }
    return 1;
}


static int semantic_reference_init_snapshot_capture(
    SemanticContext* ctx, SemanticReferenceInitSnapshot* snapshot
) {
    return semantic_reference_init_snapshot_capture_before_depth(
        ctx, snapshot, UINT32_MAX);
}

static void semantic_validate_borrow_relationships(
    SemanticContext* ctx
) {
    Slot* slot;
    if (!ctx) return;
    for (slot = ctx->head; slot; slot = slot->next) {
        const BorrowOrigin* origin;
        if (slot->borrow_suspended_by_identity != 0u) {
            Slot* child = semantic_find_borrow_slot_by_identity(
                ctx, slot->borrow_suspended_by_identity);
            int linked = 0;
            if (child && child != slot && child->borrow_identity != 0u) {
                for (origin = child->borrow_origins; origin;
                     origin = origin->next) {
                    if (origin->parent_identity == slot->borrow_identity &&
                        origin->kind == 2u) {
                        linked = 1;
                        break;
                    }
                }
            }
            if (!linked) {
                report_error(ctx, slot->declaration_node,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Mutable reference suspension has no matching live child relationship after control-flow restoration.");
            }
        }
        for (origin = slot->borrow_origins; origin; origin = origin->next) {
            Slot* parent;
            const BorrowOrigin* parent_origin;
            int parent_owns_same_storage = 0;
            if (origin->kind == 2u &&
                origin->borrower_identity != slot->borrow_identity) {
                report_error(ctx, slot->declaration_node,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Mutable borrow origin identity does not match its owning reference binding after control-flow restoration.");
            }
            if (origin->parent_identity == 0u) continue;
            parent = semantic_find_borrow_slot_by_identity(
                ctx, origin->parent_identity);
            if (parent && parent->borrow_suspended_by_identity ==
                    slot->borrow_identity) {
                for (parent_origin = parent->borrow_origins;
                     parent_origin; parent_origin = parent_origin->next) {
                    if (parent_origin->kind == 2u &&
                        parent_origin->owner == origin->owner) {
                        parent_owns_same_storage = 1;
                        break;
                    }
                }
            }
            if (!parent_owns_same_storage) {
                report_error(ctx, slot->declaration_node,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Mutable child borrow refers to a missing, resumed, or incompatible parent after control-flow restoration.");
            }
        }
    }
}

static void semantic_reference_init_snapshot_restore_take(
    SemanticContext* ctx, SemanticReferenceInitSnapshot* snapshot
) {
    size_t index;
    if (!ctx || !snapshot || snapshot->consumed) return;

    /* OOM fallback: the snapshot already owns a complete pre-operation graph.
       Move it back into the context without requesting another allocation. */
    for (index = 0u; index < snapshot->count; ++index) {
        Slot* slot = snapshot->entries[index].slot;
        if (semantic_slot_is_live(ctx, slot))
            semantic_release_borrow_binding(ctx, slot);
    }
    for (index = 0u; index < snapshot->count; ++index) {
        Slot* slot = snapshot->entries[index].slot;
        BorrowOrigin* restored = snapshot->entries[index].borrow_origins;
        const BorrowOrigin* origin;
        snapshot->entries[index].borrow_origins = NULL;
        if (!semantic_slot_is_live(ctx, slot)) {
            semantic_snapshot_borrow_origins_destroy(restored);
            continue;
        }
        semantic_snapshot_borrow_origins_prune_dead_owners(ctx, &restored);
        slot->borrow_origins = restored;
        slot->borrowed_from = NULL;
        slot->borrow_origin = NULL;
        slot->borrow_path = NULL;
        slot->borrow_kind = 0u;
        slot->borrow_suspended_by_identity = 0u;
        if (restored) {
            slot->borrowed_from = restored->owner;
            slot->borrow_kind = restored->kind;
            slot->borrow_path = restored->path;
            for (origin = restored; origin; origin = origin->next) {
                if (!origin->owner ||
                    !semantic_slot_is_live(ctx, origin->owner)) continue;
                if (origin->kind == 1u &&
                    origin->owner->shared_borrow_count < UINT32_MAX)
                    ++origin->owner->shared_borrow_count;
                else if (origin->kind == 2u)
                    origin->owner->mutable_borrow_active = 1u;
            }
        }
        slot->borrow_origin =
            semantic_slot_is_live(ctx, snapshot->entries[index].borrow_origin)
                ? snapshot->entries[index].borrow_origin : NULL;
        slot->borrow_suspended_by_identity =
            snapshot->entries[index].borrow_suspended_by_identity;
        slot->is_initialized = snapshot->entries[index].is_initialized;
        slot->is_nullable = snapshot->entries[index].is_nullable;
        slot->is_moved = snapshot->entries[index].is_moved;
        slot->allocation_is_base = snapshot->entries[index].allocation_is_base;
        slot->allocation_identity =
            snapshot->entries[index].allocation_identity;
        slot->callable_declaration =
            snapshot->entries[index].callable_declaration;
        slot->has_borrowed_closure_capture =
            snapshot->entries[index].has_borrowed_closure_capture;
    }
    semantic_release_all_allocations(ctx);
    ctx->allocation_paths = snapshot->allocation_paths;
    snapshot->allocation_paths = NULL;
    snapshot->consumed = 1u;
    semantic_validate_borrow_relationships(ctx);
}

static void semantic_reference_init_snapshot_restore(
    SemanticContext* ctx, SemanticReferenceInitSnapshot* snapshot
) {
    BorrowOrigin** restored_sets = NULL;
    AllocationPathState* restored_paths = NULL;
    size_t index;
    if (!ctx || !snapshot || snapshot->consumed) return;
    if (!semantic_allocation_paths_clone(
            ctx, snapshot->allocation_paths, &restored_paths)) {
        semantic_reference_init_snapshot_restore_take(ctx, snapshot);
        return;
    }
    if (snapshot->count == 0u) {
        semantic_release_all_allocations(ctx);
        ctx->allocation_paths = restored_paths;
        return;
    }
    if (snapshot->count > SIZE_MAX / sizeof(*restored_sets)) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        semantic_allocation_paths_destroy(restored_paths);
        semantic_reference_init_snapshot_restore_take(ctx, snapshot);
        return;
    }
    restored_sets = (BorrowOrigin**)semantic_callocate(
        ctx, snapshot->count, sizeof(*restored_sets));
    if (!restored_sets) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        semantic_allocation_paths_destroy(restored_paths);
        semantic_reference_init_snapshot_restore_take(ctx, snapshot);
        return;
    }
    for (index = 0u; index < snapshot->count; ++index) {
        if (!semantic_snapshot_borrow_origins_clone(
                ctx, snapshot->entries[index].borrow_origins,
                &restored_sets[index])) {
            size_t cleanup;
            for (cleanup = 0u; cleanup < snapshot->count; ++cleanup)
                semantic_snapshot_borrow_origins_destroy(restored_sets[cleanup]);
            free(restored_sets);
            semantic_allocation_paths_destroy(restored_paths);
            semantic_reference_init_snapshot_restore_take(ctx, snapshot);
            return;
        }
    }
    /* Tear down the complete current graph before restoring any node.
       Releasing a parent recursively releases descendants, so interleaving
       release and restore would otherwise delete children restored earlier
       in Slot-list order. */
    for (index = 0u; index < snapshot->count; ++index) {
        Slot* slot = snapshot->entries[index].slot;
        if (semantic_slot_is_live(ctx, slot))
            semantic_release_borrow_binding(ctx, slot);
    }
    for (index = 0u; index < snapshot->count; ++index) {
        Slot* slot = snapshot->entries[index].slot;
        BorrowOrigin* restored = restored_sets[index];
        const BorrowOrigin* origin;
        if (!semantic_slot_is_live(ctx, slot)) {
            semantic_snapshot_borrow_origins_destroy(restored);
            continue;
        }
        semantic_snapshot_borrow_origins_prune_dead_owners(ctx, &restored);
        slot->borrow_origins = restored;
        slot->borrowed_from = NULL;
        slot->borrow_origin = NULL;
        slot->borrow_path = NULL;
        slot->borrow_kind = 0u;
        slot->borrow_suspended_by_identity = 0u;
        if (restored) {
            slot->borrowed_from = restored->owner;
            slot->borrow_kind = restored->kind;
            slot->borrow_path = restored->path;
            for (origin = restored; origin; origin = origin->next) {
                if (!origin->owner ||
                    !semantic_slot_is_live(ctx, origin->owner)) continue;
                if (origin->kind == 1u &&
                    origin->owner->shared_borrow_count < UINT32_MAX)
                    ++origin->owner->shared_borrow_count;
                else if (origin->kind == 2u)
                    origin->owner->mutable_borrow_active = 1u;
            }
        }
        slot->borrow_origin =
            semantic_slot_is_live(ctx, snapshot->entries[index].borrow_origin)
                ? snapshot->entries[index].borrow_origin : NULL;
        slot->borrow_suspended_by_identity =
            snapshot->entries[index].borrow_suspended_by_identity;
        slot->is_initialized = snapshot->entries[index].is_initialized;
        slot->is_nullable = snapshot->entries[index].is_nullable;
        slot->is_moved = snapshot->entries[index].is_moved;
        slot->allocation_is_base = snapshot->entries[index].allocation_is_base;
        slot->allocation_identity =
            snapshot->entries[index].allocation_identity;
        slot->callable_declaration =
            snapshot->entries[index].callable_declaration;
        slot->has_borrowed_closure_capture =
            snapshot->entries[index].has_borrowed_closure_capture;
    }
    free(restored_sets);
    semantic_release_all_allocations(ctx);
    ctx->allocation_paths = restored_paths;
    semantic_validate_borrow_relationships(ctx);
}
static int semantic_snapshot_borrow_origins_have_mutable(
    const BorrowOrigin* origins
) {
    for (; origins; origins = origins->next)
        if (origins->kind == 2u) return 1;
    return 0;
}

static int semantic_snapshot_borrow_origins_equal(
    const BorrowOrigin* left, const BorrowOrigin* right
) {
    const BorrowOrigin* current;
    size_t left_count = 0u, right_count = 0u;
    for (current = left; current; current = current->next) ++left_count;
    for (current = right; current; current = current->next) ++right_count;
    if (left_count != right_count) return 0;
    for (current = left; current; current = current->next) {
        const BorrowOrigin* candidate;
        int found = 0;
        for (candidate = right; candidate; candidate = candidate->next) {
            if (current->owner == candidate->owner &&
                current->borrower_identity == candidate->borrower_identity &&
                current->parent_identity == candidate->parent_identity &&
                current->kind == candidate->kind &&
                strcmp(current->path ? current->path : "",
                       candidate->path ? candidate->path : "") == 0) {
                found = 1;
                break;
            }
        }
        if (!found) return 0;
    }
    return 1;
}

static int semantic_reference_init_snapshot_merge(
    SemanticContext* ctx, SemanticReferenceInitSnapshot* left,
    const SemanticReferenceInitSnapshot* right
) {
    SemanticReferenceInitSnapshot merged = {0};
    size_t index;
    if (!ctx || !left || !right || left->consumed || right->consumed ||
        ctx->result_status == SEMANTIC_RESULT_OUT_OF_MEMORY ||
        left->count != right->count)
        return 0;

    merged.count = left->count;
    /* Snapshot entries are positional copies of the same live Slot chain.
       Equal counts alone are insufficient: a different Slot at any position
       means the two control-flow states cannot be merged safely. */
    for (index = 0u; index < merged.count; ++index) {
        if (!left->entries[index].slot ||
            left->entries[index].slot != right->entries[index].slot) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            goto merge_failure;
        }
    }
    if (!semantic_allocation_paths_merge(
            ctx, left->allocation_paths, right->allocation_paths,
            &merged.allocation_paths))
        goto merge_failure;

    if (merged.count != 0u) {
        if (merged.count > SIZE_MAX / sizeof(*merged.entries)) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            goto merge_failure;
        }
        merged.entries = (SemanticReferenceInitEntry*)semantic_callocate(
            ctx, merged.count, sizeof(*merged.entries));
        if (!merged.entries) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            goto merge_failure;
        }
    }

    /* Build the complete merged snapshot off to the side. No caller-visible
       snapshot state changes until every required allocation succeeds. */
    for (index = 0u; index < merged.count; ++index) {
        merged.entries[index] = left->entries[index];
        merged.entries[index].borrow_origins = NULL;
        if (!semantic_snapshot_borrow_origins_clone(
                ctx, left->entries[index].borrow_origins,
                &merged.entries[index].borrow_origins))
            goto merge_failure;
    }

    for (index = 0u; index < merged.count; ++index) {
        Slot* slot = merged.entries[index].slot;
        if (slot && slot == right->entries[index].slot) {
            BorrowOrigin* union_origins = NULL;
            const BorrowOrigin* left_origins =
                merged.entries[index].borrow_origins;
            const BorrowOrigin* right_origins =
                right->entries[index].borrow_origins;
            int has_mutable_origin =
                semantic_snapshot_borrow_origins_have_mutable(left_origins) ||
                semantic_snapshot_borrow_origins_have_mutable(right_origins);
            if (has_mutable_origin) {
                if (!semantic_snapshot_borrow_origins_equal(
                        left_origins, right_origins)) {
                    report_error(ctx, slot->declaration_node,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "Mutable borrow origins and parent-child relationships must be identical on every control-flow path; end the child borrow before the branch merge.");
                }
            } else {
                if (!semantic_snapshot_borrow_origins_union(
                        ctx, left_origins, right_origins, &union_origins))
                    goto merge_failure;
                semantic_snapshot_borrow_origins_destroy(
                    merged.entries[index].borrow_origins);
                merged.entries[index].borrow_origins = union_origins;
            }
            if (merged.entries[index].borrow_origin !=
                right->entries[index].borrow_origin)
                merged.entries[index].borrow_origin = NULL;
            if (merged.entries[index].borrow_suspended_by_identity !=
                right->entries[index].borrow_suspended_by_identity) {
                report_error(ctx, slot->declaration_node,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Mutable reborrow parent/child relationships must match on every control-flow path; end the child borrow before the branch merge.");
                merged.entries[index].borrow_suspended_by_identity = 0u;
            }
            merged.entries[index].is_initialized = (uint8_t)(
                merged.entries[index].is_initialized &&
                right->entries[index].is_initialized);
            merged.entries[index].is_moved = (uint8_t)(
                merged.entries[index].is_moved || right->entries[index].is_moved);
            merged.entries[index].allocation_is_base = (uint8_t)(
                merged.entries[index].allocation_is_base &&
                right->entries[index].allocation_is_base);
            if (merged.entries[index].allocation_identity !=
                right->entries[index].allocation_identity) {
                report_error(ctx, slot->declaration_node,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Allocation handle identity differs across control-flow paths; use a single allocation identity on every path before accessing this binding.");
                merged.entries[index].allocation_identity = 0u;
            }
            merged.entries[index].is_nullable = (uint8_t)(
                merged.entries[index].is_nullable ||
                right->entries[index].is_nullable);
            if (merged.entries[index].callable_declaration !=
                right->entries[index].callable_declaration)
                merged.entries[index].callable_declaration = NULL;
            merged.entries[index].has_borrowed_closure_capture = (uint8_t)(
                merged.entries[index].has_borrowed_closure_capture ||
                right->entries[index].has_borrowed_closure_capture);
        }
    }

    {
        SemanticReferenceInitSnapshot previous = *left;
        *left = merged;
        memset(&merged, 0, sizeof(merged));
        semantic_reference_init_snapshot_destroy(&previous);
    }
    return 1;

merge_failure:
    semantic_reference_init_snapshot_destroy(&merged);
    return 0;
}

static void semantic_refine_nullable_binding_from_condition(
    SemanticContext* ctx, const ASTNode* condition, int truth_value
) {
    const ASTBinaryExpr* comparison;
    const ASTIdentifier* identifier = NULL;
    const ASTLiteral* literal = NULL;
    Slot* slot;
    int nonnull_when_true;
    int should_be_nonnull;
    if (!ctx || !condition || condition->type != AST_BINARY_EXPR) return;
    comparison = (const ASTBinaryExpr*)condition;
    if (comparison->op != TOKEN_EQ && comparison->op != TOKEN_NEQ) return;
    if (comparison->left && comparison->left->type == AST_IDENTIFIER &&
        comparison->right && comparison->right->type == AST_LITERAL) {
        identifier = (const ASTIdentifier*)comparison->left;
        literal = (const ASTLiteral*)comparison->right;
    } else if (comparison->right && comparison->right->type == AST_IDENTIFIER &&
               comparison->left && comparison->left->type == AST_LITERAL) {
        identifier = (const ASTIdentifier*)comparison->right;
        literal = (const ASTLiteral*)comparison->left;
    }
    if (!identifier || !literal || literal->type != TOKEN_NULL) return;
    slot = find_slot(ctx, identifier->name);
    if (!slot || slot->kind != SLOT_VAR ||
        (!semantic_is_raw_pointer_type_name(slot->type_name) &&
         !semantic_is_function_type_name(ctx, slot->type_name))) return;
    nonnull_when_true = comparison->op == TOKEN_NEQ;
    should_be_nonnull = truth_value ? nonnull_when_true : !nonnull_when_true;
    slot->is_nullable = (uint8_t)!should_be_nonnull;
}


static int semantic_statement_contains_break(const ASTNode* node) {
    const ASTNode* current;
    if (!node) return 0;
    if (node->type == AST_BREAK) return 1;
    /* A nested loop owns its own break statements. */
    if (node->type == AST_LOOP) return 0;
    if (node->type == AST_BLOCK) {
        for (current = ((const ASTBlock*)node)->statements; current;
             current = current->next) {
            if (semantic_statement_contains_break(current)) return 1;
        }
        return 0;
    }
    if (node->type == AST_IF) {
        const ASTIf* branch = (const ASTIf*)node;
        return semantic_statement_contains_break(branch->then_branch) ||
            semantic_statement_contains_break(branch->else_branch);
    }
    if (node->type == AST_SELECT) {
        for (current = ((const ASTSelect*)node)->arms; current;
             current = current->next) {
            if (current->type == AST_SELECT_ARM &&
                semantic_statement_contains_break(
                    ((const ASTSelectArm*)current)->body)) return 1;
        }
    } else if (node->type == AST_SCAN) {
        for (current = ((const ASTScan*)node)->arms; current;
             current = current->next) {
            if (current->type == AST_SCAN_ARM &&
                semantic_statement_contains_break(
                    ((const ASTScanArm*)current)->body)) return 1;
        }
    }
    return 0;
}

/* True when every path through a statement either returns a value or
   diverges (panic/exit/infinite loop). */
static int semantic_function_statement_terminates(const ASTNode* node) {
    const ASTNode* current;
    if (!node) return 0;
    if (node->type == AST_RETURN || node->type == AST_PANIC ||
        node->type == AST_EXIT || node->type == AST_NEXUS_HALT ||
        node->type == AST_BLOCK_HALT) return 1;
    if (node->type == AST_BLOCK) {
        for (current = ((const ASTBlock*)node)->statements; current;
             current = current->next) {
            if (semantic_function_statement_terminates(current)) return 1;
        }
        return 0;
    }
    if (node->type == AST_IF) {
        const ASTIf* branch = (const ASTIf*)node;
        return branch->else_branch &&
            semantic_function_statement_terminates(branch->then_branch) &&
            semantic_function_statement_terminates(branch->else_branch);
    }
    if (node->type == AST_SELECT) {
        const ASTSelect* select = (const ASTSelect*)node;
        int has_default = 0;
        if (!select->arms) return 0;
        for (current = select->arms; current; current = current->next) {
            const ASTSelectArm* arm;
            if (current->type != AST_SELECT_ARM) return 0;
            arm = (const ASTSelectArm*)current;
            if (arm->is_default) has_default = 1;
            if (!semantic_function_statement_terminates(arm->body)) return 0;
        }
        return has_default;
    }
    if (node->type == AST_SCAN) {
        const ASTScan* scan = (const ASTScan*)node;
        int has_else = 0;
        if (!scan->arms) return 0;
        for (current = scan->arms; current; current = current->next) {
            const ASTScanArm* arm;
            if (current->type != AST_SCAN_ARM) return 0;
            arm = (const ASTScanArm*)current;
            if (!arm->pattern) has_else = 1;
            if (!semantic_function_statement_terminates(arm->body)) return 0;
        }
        return has_else;
    }
    if (node->type == AST_LOOP) {
        const ASTLoop* loop = (const ASTLoop*)node;
        return loop->loop_type == 0 &&
            !semantic_statement_contains_break(loop->body);
    }
    return 0;
}
/* Compose one completed continue iteration with a later break iteration.
   An allocation survives the composed path only when it is active at both
   boundaries: an allocation absent after continue was already released, and
   one absent after break is released by the later iteration. */
/* A release recorded on a feasible back-edge can execute again on a later
   iteration. Ignore allocations created inside the loop body: their next
   execution is a fresh generation, not a second release of the old one. */
static void semantic_check_repeated_loop_releases(
    SemanticContext* ctx, const AllocationPathState* back_edges,
    uint32_t loop_scope_depth
) {
    const AllocationPathState* later_path;
    for (later_path = back_edges; later_path; later_path = later_path->next) {
        const ReleasedAllocation* later;
        for (later = later_path->releases; later; later = later->next) {
            const AllocationPathState* prior_path;
            int already_seen = 0;
            int repeated = 0;
            if (later->allocation_scope_depth > loop_scope_depth) continue;
            for (prior_path = back_edges; prior_path != later_path;
                 prior_path = prior_path->next) {
                if (semantic_released_allocations_contains(
                        prior_path->releases, later->identity, later->origin,
                        later->function_depth, later->allocation_scope_depth)) {
                    already_seen = 1;
                    break;
                }
            }
            if (already_seen) continue;
            for (prior_path = back_edges; prior_path && !repeated;
                 prior_path = prior_path->next) {
                const ReleasedAllocation* prior;
                for (prior = prior_path->releases; prior; prior = prior->next) {
                    if (prior->identity == later->identity &&
                        prior->function_depth == later->function_depth &&
                        prior->allocation_scope_depth <= loop_scope_depth) {
                        repeated = 1;
                        break;
                    }
                }
            }
            if (repeated) {
                report_error(ctx, (ASTNode*)later->origin,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "free() may execute again on a later loop iteration after this allocation generation was already released; guard the release or create a fresh allocation generation.");
            }
        }
    }
}

/* Compute the finite closure of allocation states reachable by taking
   one or more loop back-edges, then intersect each state with a later exit.
   Each transfer can only remove allocation identities; therefore repeated
   composition reaches a fixed point without replaying the semantic AST walk. */
static int semantic_allocation_paths_compose_backedge_then_exit(
    SemanticContext* ctx,
    const AllocationPathState* direct_exits,
    const AllocationPathState* back_edges,
    const AllocationPathState* later_exits,
    AllocationPathState** output
) {
    AllocationPathState* result = NULL;
    AllocationPathState* result_tail = NULL;
    AllocationPathState* closure = NULL;
    AllocationPathState* closure_tail = NULL;
    AllocationPathState* current;
    const AllocationPathState* back;
    if (!ctx || !output) return 0;
    *output = NULL;
    if (!semantic_allocation_paths_clone(ctx, direct_exits, &result))
        return 0;
    for (result_tail = result; result_tail && result_tail->next;
         result_tail = result_tail->next) {}

    if (!semantic_allocation_paths_clone(ctx, back_edges, &closure))
        goto allocation_failure;
    for (closure_tail = closure; closure_tail && closure_tail->next;
         closure_tail = closure_tail->next) {}

    /* Worklist closure: intersections represent sequential back-edges.
       Appended states are visited too, so A -> B -> C is represented by
       (A intersect B) intersect C, not merely by one back-edge. */
    for (current = closure; current; current = current->next) {
        for (back = back_edges; back; back = back->next) {
            AllocationPathState candidate = {0};
            ActiveAllocation* allocation_tail = NULL;
            const ActiveAllocation* allocation;
            AllocationPathState* existing;
            int duplicate = 0;
            for (allocation = current->allocations; allocation;
                 allocation = allocation->next) {
                const ActiveAllocation* match;
                ActiveAllocation* copy;
                for (match = back->allocations; match; match = match->next) {
                    if (match->identity == allocation->identity &&
                        match->function_depth == allocation->function_depth &&
                        match->scope_depth == allocation->scope_depth &&
                        match->memory_domain == allocation->memory_domain)
                        break;
                }
                if (!match) continue;
                copy = (ActiveAllocation*)semantic_callocate(
                    ctx, 1u, sizeof(*copy));
                if (!copy) {
                    semantic_snapshot_allocations_destroy(candidate.allocations);
                    goto allocation_failure;
                }
                copy->identity = allocation->identity;
                copy->origin = allocation->origin;
                copy->function_depth = allocation->function_depth;
                copy->scope_depth = allocation->scope_depth;
                copy->memory_domain = allocation->memory_domain;
                if (allocation_tail) allocation_tail->next = copy;
                else candidate.allocations = copy;
                allocation_tail = copy;
            }
            if (!semantic_released_allocations_union(
                    ctx, current->releases, back->releases,
                    &candidate.releases)) {
                semantic_snapshot_allocations_destroy(candidate.allocations);
                goto allocation_failure;
            }
            for (existing = closure; existing; existing = existing->next) {
                if (semantic_allocation_path_equal(existing, &candidate)) {
                    duplicate = 1;
                    break;
                }
            }
            if (duplicate) {
                semantic_snapshot_allocations_destroy(candidate.allocations);
                semantic_released_allocations_destroy(candidate.releases);
                continue;
            }
            {
                AllocationPathState* copy =
                    (AllocationPathState*)semantic_callocate(ctx, 1u, sizeof(*copy));
                if (!copy) {
                    semantic_snapshot_allocations_destroy(candidate.allocations);
                    semantic_released_allocations_destroy(candidate.releases);
                    goto allocation_failure;
                }
                copy->allocations = candidate.allocations;
                copy->releases = candidate.releases;
                if (closure_tail) closure_tail->next = copy;
                else closure = copy;
                closure_tail = copy;
            }
        }
    }

    /* Every non-empty sequence of back-edges may precede a later break.
       Preserve the direct-break alternative already copied into result. */
    for (current = closure; current; current = current->next) {
        const AllocationPathState* exit_path;
        for (exit_path = later_exits; exit_path; exit_path = exit_path->next) {
            AllocationPathState candidate = {0};
            ActiveAllocation* allocation_tail = NULL;
            const ActiveAllocation* allocation;
            AllocationPathState* existing;
            int duplicate = 0;
            for (allocation = current->allocations; allocation;
                 allocation = allocation->next) {
                const ActiveAllocation* match;
                ActiveAllocation* copy;
                for (match = exit_path->allocations; match;
                     match = match->next) {
                    if (match->identity == allocation->identity &&
                        match->function_depth == allocation->function_depth &&
                        match->scope_depth == allocation->scope_depth &&
                        match->memory_domain == allocation->memory_domain)
                        break;
                }
                if (!match) continue;
                copy = (ActiveAllocation*)semantic_callocate(
                    ctx, 1u, sizeof(*copy));
                if (!copy) {
                    semantic_snapshot_allocations_destroy(candidate.allocations);
                    goto allocation_failure;
                }
                copy->identity = allocation->identity;
                copy->origin = allocation->origin;
                copy->function_depth = allocation->function_depth;
                copy->scope_depth = allocation->scope_depth;
                copy->memory_domain = allocation->memory_domain;
                if (allocation_tail) allocation_tail->next = copy;
                else candidate.allocations = copy;
                allocation_tail = copy;
            }
            if (!semantic_released_allocations_union(
                    ctx, current->releases, exit_path->releases,
                    &candidate.releases)) {
                semantic_snapshot_allocations_destroy(candidate.allocations);
                goto allocation_failure;
            }
            for (existing = result; existing; existing = existing->next) {
                if (semantic_allocation_path_equal(existing, &candidate)) {
                    duplicate = 1;
                    break;
                }
            }
            if (duplicate) {
                semantic_snapshot_allocations_destroy(candidate.allocations);
                semantic_released_allocations_destroy(candidate.releases);
                continue;
            }
            {
                AllocationPathState* copy =
                    (AllocationPathState*)semantic_callocate(ctx, 1u, sizeof(*copy));
                if (!copy) {
                    semantic_snapshot_allocations_destroy(candidate.allocations);
                    semantic_released_allocations_destroy(candidate.releases);
                    goto allocation_failure;
                }
                copy->allocations = candidate.allocations;
                copy->releases = candidate.releases;
                if (result_tail) result_tail->next = copy;
                else result = copy;
                result_tail = copy;
            }
        }
    }

    semantic_allocation_paths_destroy(closure);
    *output = result;
    return 1;

allocation_failure:
    semantic_allocation_paths_destroy(closure);
    semantic_allocation_paths_destroy(result);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static int semantic_loop_record_control_path(
    SemanticContext* ctx, SemanticLoopControlFrame* frame, int is_break
) {
    SemanticReferenceInitSnapshot captured = {0};
    SemanticReferenceInitSnapshot* destination;
    uint8_t* has_path;
    if (!ctx || !frame) return 0;
    destination = is_break ? &frame->break_state : &frame->continue_state;
    has_path = is_break ? &frame->has_break : &frame->has_continue;
    if (!semantic_reference_init_snapshot_capture(ctx, &captured)) return 0;
    if (*has_path) {
        if (!semantic_reference_init_snapshot_merge(ctx, destination, &captured)) {
            semantic_reference_init_snapshot_destroy(&captured);
            return 0;
        }
        semantic_reference_init_snapshot_destroy(&captured);
    } else {
        *destination = captured;
        *has_path = 1u;
    }
    return 1;
}

static int semantic_branch_terminates_flow(const ASTNode* branch) {
    const ASTNode* statement;
    if (!branch) return 0;
    if (branch->type == AST_BLOCK) {
        statement = ((const ASTBlock*)branch)->statements;
        if (!statement) return 0;
        while (statement->next) statement = statement->next;
        return semantic_branch_terminates_flow(statement);
    }
    /* Return and table halts end the enclosing function path. break and
       continue end only the current loop iteration; their allocation state
       must still participate in the loop's post-state merge. */
    /* }?; is an explicit table halt: once its block closes, the current
       function path ends just like a direct table halt or return. */
    if (branch->type == AST_RETURN ||
        branch->type == AST_BLOCK_HALT ||
        branch->type == AST_NEXUS_HALT ||
        branch->type == AST_BREAK ||
        branch->type == AST_CONTINUE) return 1;
    if (branch->type == AST_IF) {
        const ASTIf* conditional = (const ASTIf*)branch;
        return conditional->else_branch &&
            semantic_branch_terminates_flow(conditional->then_branch) &&
            semantic_branch_terminates_flow(conditional->else_branch);
    }
    return 0;
}

static int semantic_branch_exits_loop_or_function(
    const ASTNode* branch
) {
    const ASTNode* statement;
    if (!branch) return 0;
    if (branch->type == AST_BLOCK) {
        statement = ((const ASTBlock*)branch)->statements;
        if (!statement) return 0;
        while (statement->next) statement = statement->next;
        return semantic_branch_exits_loop_or_function(statement);
    }
    if (branch->type == AST_RETURN ||
        branch->type == AST_BLOCK_HALT ||
        branch->type == AST_NEXUS_HALT ||
        branch->type == AST_BREAK) return 1;
    if (branch->type == AST_IF) {
        const ASTIf* conditional = (const ASTIf*)branch;
        return conditional->else_branch &&
            semantic_branch_exits_loop_or_function(conditional->then_branch) &&
            semantic_branch_exits_loop_or_function(conditional->else_branch);
    }
    /* A continue or a path that falls through reaches the loop back-edge. */
    return 0;
}

static void semantic_snapshot_allocations_destroy(
    ActiveAllocation* allocations
) {
    while (allocations) {
        ActiveAllocation* next = allocations->next;
        free(allocations);
        allocations = next;
    }
}

static int semantic_snapshot_allocations_clone(
    SemanticContext* ctx, const ActiveAllocation* source,
    ActiveAllocation** output
) {
    ActiveAllocation* head = NULL;
    ActiveAllocation* tail = NULL;
    if (!output) return 0;
    *output = NULL;
    while (source) {
        ActiveAllocation* copy = (ActiveAllocation*)semantic_callocate(
            ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        copy->identity = source->identity;
        copy->origin = source->origin;
        copy->function_depth = source->function_depth;
        copy->scope_depth = source->scope_depth;
        copy->memory_domain = source->memory_domain;
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        source = source->next;
    }
    *output = head;
    return 1;
allocation_failure:
    semantic_snapshot_allocations_destroy(head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static void semantic_released_allocations_destroy(ReleasedAllocation* releases) {
    while (releases) {
        ReleasedAllocation* next = releases->next;
        free(releases);
        releases = next;
    }
}

static int semantic_released_allocations_clone(
    SemanticContext* ctx, const ReleasedAllocation* source,
    ReleasedAllocation** output
) {
    ReleasedAllocation* head = NULL;
    ReleasedAllocation* tail = NULL;
    if (!output) return 0;
    *output = NULL;
    while (source) {
        ReleasedAllocation* copy = (ReleasedAllocation*)semantic_callocate(
            ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        copy->identity = source->identity;
        copy->origin = source->origin;
        copy->function_depth = source->function_depth;
        copy->allocation_scope_depth = source->allocation_scope_depth;
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        source = source->next;
    }
    *output = head;
    return 1;
allocation_failure:
    semantic_released_allocations_destroy(head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static int semantic_released_allocations_contains(
    const ReleasedAllocation* list, uint64_t identity,
    const ASTNode* origin, uint32_t function_depth,
    uint32_t allocation_scope_depth
) {
    for (; list; list = list->next)
        if (list->identity == identity && list->origin == origin &&
            list->function_depth == function_depth &&
            list->allocation_scope_depth == allocation_scope_depth) return 1;
    return 0;
}

static int semantic_released_allocations_union(
    SemanticContext* ctx, const ReleasedAllocation* left,
    const ReleasedAllocation* right, ReleasedAllocation** output
) {
    ReleasedAllocation* head = NULL;
    ReleasedAllocation* tail = NULL;
    const ReleasedAllocation* source;
    if (!semantic_released_allocations_clone(ctx, left, &head)) return 0;
    for (tail = head; tail && tail->next; tail = tail->next) {}
    for (source = right; source; source = source->next) {
        ReleasedAllocation* copy;
        if (semantic_released_allocations_contains(
                head, source->identity, source->origin,
                source->function_depth, source->allocation_scope_depth)) continue;
        copy = (ReleasedAllocation*)semantic_callocate(ctx, 1u, sizeof(*copy));
        if (!copy) {
            semantic_released_allocations_destroy(head);
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
        copy->identity = source->identity;
        copy->origin = source->origin;
        copy->function_depth = source->function_depth;
        copy->allocation_scope_depth = source->allocation_scope_depth;
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
    }
    *output = head;
    return 1;
}

static void semantic_allocation_paths_destroy(AllocationPathState* paths) {
    while (paths) {
        AllocationPathState* next = paths->next;
        semantic_snapshot_allocations_destroy(paths->allocations);
        semantic_released_allocations_destroy(paths->releases);
        free(paths);
        paths = next;
    }
}

/* NULL denotes the initial single path with no live allocations. */
static size_t semantic_allocation_paths_count(
    const AllocationPathState* paths
) {
    size_t count = 0u;
    for (; paths; paths = paths->next) {
        if (count == SIZE_MAX) return SIZE_MAX;
        ++count;
    }
    return count;
}

static int semantic_allocation_paths_clone(
    SemanticContext* ctx, const AllocationPathState* source,
    AllocationPathState** output
) {
    AllocationPathState* head = NULL;
    AllocationPathState* tail = NULL;
    if (!ctx || !output) return 0;
    *output = NULL;
    if (ctx->is_speculative_fork &&
        semantic_allocation_paths_count(source) >
            SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    if (!source) {
        head = (AllocationPathState*)semantic_callocate(ctx, 1u, sizeof(*head));
        if (!head) goto allocation_failure;
        *output = head;
        return 1;
    }
    for (; source; source = source->next) {
        AllocationPathState* copy = (AllocationPathState*)semantic_callocate(
            ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        if (!semantic_snapshot_allocations_clone(
                ctx, source->allocations, &copy->allocations) ||
            !semantic_released_allocations_clone(
                ctx, source->releases, &copy->releases)) {
            semantic_snapshot_allocations_destroy(copy->allocations);
            semantic_released_allocations_destroy(copy->releases);
            free(copy);
            goto allocation_failure;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
    }
    *output = head;
    return 1;
allocation_failure:
    semantic_allocation_paths_destroy(head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static int semantic_allocation_path_equal(
    const AllocationPathState* left, const AllocationPathState* right
) {
    const ActiveAllocation* current;
    const ReleasedAllocation* released;
    size_t left_count = 0u, right_count = 0u;
    size_t left_release_count = 0u, right_release_count = 0u;
    if (!left || !right) return left == right;
    for (current = left->allocations; current; current = current->next)
        ++left_count;
    for (current = right->allocations; current; current = current->next)
        ++right_count;
    if (left_count != right_count) return 0;
    for (current = left->allocations; current; current = current->next) {
        const ActiveAllocation* candidate;
        for (candidate = right->allocations; candidate; candidate = candidate->next)
            if (candidate->identity == current->identity &&
                candidate->function_depth == current->function_depth &&
                candidate->scope_depth == current->scope_depth &&
                candidate->memory_domain == current->memory_domain)
                break;
        if (!candidate) return 0;
    }
    for (released = left->releases; released; released = released->next)
        ++left_release_count;
    for (released = right->releases; released; released = released->next)
        ++right_release_count;
    if (left_release_count != right_release_count) return 0;
    for (released = left->releases; released; released = released->next)
        if (!semantic_released_allocations_contains(
                right->releases, released->identity, released->origin,
                released->function_depth, released->allocation_scope_depth))
            return 0;
    return 1;
}

/* Preserve each distinct branch as an independent feasible state. */
static int semantic_allocation_paths_merge(
    SemanticContext* ctx, const AllocationPathState* left,
    const AllocationPathState* right, AllocationPathState** output
) {
    AllocationPathState* head = NULL;
    AllocationPathState* tail = NULL;
    const AllocationPathState* source;
    if (!ctx || !output) return 0;
    *output = NULL;
    if (!semantic_allocation_paths_clone(ctx, left, &head)) return 0;
    if (ctx->is_speculative_fork &&
        semantic_allocation_paths_count(head) >
            SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS) {
        semantic_allocation_paths_destroy(head);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    for (tail = head; tail && tail->next; tail = tail->next) {}
    for (source = right; source; source = source->next) {
        AllocationPathState* existing;
        AllocationPathState* copy;
        int duplicate = 0;
        for (existing = head; existing; existing = existing->next) {
            if (semantic_allocation_path_equal(existing, source)) {
                duplicate = 1;
                break;
            }
        }
        if (duplicate) continue;
        if (ctx->is_speculative_fork &&
            semantic_allocation_paths_count(head) >=
                SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS) {
            semantic_allocation_paths_destroy(head);
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            return 0;
        }
        copy = (AllocationPathState*)semantic_callocate(ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        if (!semantic_snapshot_allocations_clone(
                ctx, source->allocations, &copy->allocations) ||
            !semantic_released_allocations_clone(
                ctx, source->releases, &copy->releases)) {
            semantic_snapshot_allocations_destroy(copy->allocations);
            semantic_released_allocations_destroy(copy->releases);
            free(copy);
            goto allocation_failure;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
    }
    *output = head;
    return 1;
allocation_failure:
    semantic_allocation_paths_destroy(head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static void semantic_reference_init_snapshot_destroy(
    SemanticReferenceInitSnapshot* snapshot
) {
    size_t index;
    if (!snapshot) return;
    if (snapshot->entries) {
        for (index = 0u; index < snapshot->count; ++index)
            semantic_snapshot_borrow_origins_destroy(
                snapshot->entries[index].borrow_origins);
    }
    free(snapshot->entries);
    snapshot->entries = NULL;
    snapshot->count = 0u;
    semantic_allocation_paths_destroy(snapshot->allocation_paths);
    snapshot->allocation_paths = NULL;
    snapshot->consumed = 0u;
}

static int semantic_reference_return_has_stable_origin(
    SemanticContext* ctx, ASTNode* operand
) {
    Slot* slot;
    if (!ctx || !operand) return 0;
    if (operand->type == AST_IDENTIFIER) {
        slot = find_slot(ctx, ((ASTIdentifier*)operand)->name);
        if (!slot) return 0;
        if (slot->is_parameter &&
            semantic_is_reference_type_name(slot->type_name)) return 1;
        if (slot->depth == 0) return 1;
        if (slot->borrow_origin &&
            (slot->borrow_origin->is_parameter ||
             slot->borrow_origin->depth == 0)) return 1;
        if (slot->borrow_origins) {
            const BorrowOrigin* origin;
            for (origin = slot->borrow_origins; origin; origin = origin->next) {
                if (!origin->owner || origin->owner->depth != 0) return 0;
            }
            return 1;
        }
        return slot->borrowed_from && slot->borrowed_from->depth == 0;
    }
    if (operand->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* unary = (ASTUnaryExpr*)operand;
        Slot* owner;
        if (unary->op != TOKEN_BIT_AND &&
            unary->op != TOKEN_BORROW_MUT) return 0;
        owner = semantic_lvalue_root_slot(ctx, unary->operand);
        return owner && owner->depth == 0;
    }
    return 0;
}

static const char* semantic_lvalue_description(ASTNode* node) {
    if (!node) return "<missing>";
    if (node->type == AST_IDENTIFIER)
        return ((ASTIdentifier*)node)->name
            ? ((ASTIdentifier*)node)->name : "<unnamed>";
    if (node->type == AST_MEMBER_ACCESS)
        return ((ASTMemberAccess*)node)->member_name
            ? ((ASTMemberAccess*)node)->member_name : "<member>";
    if (node->type == AST_INDEX_ACCESS) return "indexed element";
    return "<expression>";
}

static int semantic_array_known_length(
    SemanticContext* ctx, ASTNode* target, uint64_t* out_length
) {
    const ASTNode* array_expression = NULL;
    const ASTArrayType* array_type = NULL;
    if (!ctx || !target || !out_length) return 0;
    if (target->type == AST_ARRAY_LITERAL) {
        array_expression = target;
    } else if (target->type == AST_MEMBER_ACCESS) {
        const char* member_type = get_expr_type(ctx, target);
        if (member_type && semantic_is_array_type_name(member_type)) {
            const char* extent = strchr(member_type, '[');
            if (extent && extent[1] && extent[1] != ']') {
                char* end = NULL;
                unsigned long long parsed;
                errno = 0;
                parsed = strtoull(extent + 1, &end, 10);
                if (errno == 0 && end && *end == ']' && end != extent + 1) {
                    *out_length = (uint64_t)parsed;
                    return 1;
                }
            }
        }
    } else if (target->type == AST_IDENTIFIER) {
        Slot* slot = find_slot(ctx, ((ASTIdentifier*)target)->name);
        if (slot && slot->declaration_node &&
            slot->declaration_node->type == AST_VAR_DECL) {
            const ASTVarDecl* declaration =
                (const ASTVarDecl*)slot->declaration_node;
            if (declaration->initializer &&
                declaration->initializer->type == AST_ARRAY_LITERAL) {
                array_expression = declaration->initializer;
            } else if (declaration->inline_type &&
                       declaration->inline_type->type == AST_ARRAY_TYPE) {
                array_type = (const ASTArrayType*)declaration->inline_type;
            } else if (declaration->type_expr &&
                       declaration->type_expr->type == AST_TYPE_EXPR) {
                const ASTTypeExpr* type_expr =
                    (const ASTTypeExpr*)declaration->type_expr;
                while (type_expr && type_expr->kind == AST_TYPE_QUALIFIED)
                    type_expr = type_expr->child
                        ? (const ASTTypeExpr*)type_expr->child : NULL;
                if (type_expr && type_expr->kind == AST_TYPE_ARRAY &&
                    type_expr->dimensions &&
                    type_expr->dimensions->type == AST_ARRAY_TYPE) {
                    array_type = (const ASTArrayType*)type_expr->dimensions;
                }
            }
        }
    }
    if (array_expression) {
        const ASTNode* element =
            ((const ASTArrayLiteral*)array_expression)->elements;
        uint64_t count = 0u;
        for (; element; element = element->next) {
            if (count == UINT64_MAX) return 0;
            ++count;
        }
        *out_length = count;
        return 1;
    }
    if (array_type && array_type->dimensions &&
        array_type->dimensions->type == AST_ARRAY_DIMENSION) {
        const ASTArrayDimension* dimension =
            (const ASTArrayDimension*)array_type->dimensions;
        if (dimension->length)
            return semantic_array_dimension_value(dimension->length, out_length);
    }
    return 0;
}

static int semantic_string_known_byte_length(
    SemanticContext* ctx, ASTNode* target, uint64_t* out_length
) {
    const ASTNode* literal_node = NULL;
    const ASTLiteral* literal;
    if (!ctx || !target || !out_length) return 0;
    if (target->type == AST_LITERAL) {
        literal_node = target;
    } else if (target->type == AST_IDENTIFIER) {
        Slot* slot = find_slot(ctx, ((ASTIdentifier*)target)->name);
        if (slot && slot->declaration_node &&
            slot->declaration_node->type == AST_VAR_DECL) {
            const ASTVarDecl* declaration =
                (const ASTVarDecl*)slot->declaration_node;
            if (declaration->initializer &&
                declaration->initializer->type == AST_LITERAL)
                literal_node = declaration->initializer;
        }
    }
    if (!literal_node || literal_node->type != AST_LITERAL) return 0;
    literal = (const ASTLiteral*)literal_node;
    if (literal->type != TOKEN_STRING || !literal->string_value) return 0;
    *out_length = (uint64_t)literal->string_length;
    return 1;
}

static int semantic_lvalue_is_const(SemanticContext* ctx, ASTNode* node) {
    if (!node) return 0;
    if (node->type == AST_IDENTIFIER) {
        Slot* slot = find_slot(ctx, ((ASTIdentifier*)node)->name);
        return slot ? slot->is_const : 0;
    }
    if (node->type == AST_MEMBER_ACCESS) {
        ASTMemberAccess* access = (ASTMemberAccess*)node;
        FieldInfo* field = semantic_resolve_member(ctx, node, 0);
        return field && (field->is_const ||
            semantic_lvalue_is_const(ctx, access->object));
    }
    if (node->type == AST_INDEX_ACCESS) {
        ASTIndexAccess* access = (ASTIndexAccess*)node;
        return semantic_lvalue_is_const(ctx, access->target);
    }
    return 0;
}

static int is_integer_primitive_type(const char* type_name);
static const char* semantic_representation_element_type(const char* type_name);
static int semantic_vector_dimension(const char* type_name, size_t* dimension_out);
static const char* semantic_dereference_target_type(
    const char* type_name, int* is_shared_reference);

static int semantic_rune_payload_matches(const ASTLiteral* literal) {
    char expected[4];
    size_t length;
    uint32_t scalar;
    if (!literal) return 0;
    scalar = literal->rune_value;
    if (scalar > 0x10ffffu || (scalar >= 0xd800u && scalar <= 0xdfffu))
        return 0;
    if (scalar <= 0x7fu) {
        expected[0] = (char)scalar; length = 1u;
    } else if (scalar <= 0x7ffu) {
        expected[0] = (char)(0xc0u | (scalar >> 6u));
        expected[1] = (char)(0x80u | (scalar & 0x3fu)); length = 2u;
    } else if (scalar <= 0xffffu) {
        expected[0] = (char)(0xe0u | (scalar >> 12u));
        expected[1] = (char)(0x80u | ((scalar >> 6u) & 0x3fu));
        expected[2] = (char)(0x80u | (scalar & 0x3fu)); length = 3u;
    } else {
        expected[0] = (char)(0xf0u | (scalar >> 18u));
        expected[1] = (char)(0x80u | ((scalar >> 12u) & 0x3fu));
        expected[2] = (char)(0x80u | ((scalar >> 6u) & 0x3fu));
        expected[3] = (char)(0x80u | (scalar & 0x3fu)); length = 4u;
    }
    return literal->lit_type == 5 && literal->string_length == length &&
        memcmp(literal->string_value, expected, length) == 0;
}

static int semantic_is_string_type_name(const char* type_name) {
    if (!type_name) return 0;
    if (*type_name == '!') ++type_name;
    return strcmp(type_name, "str") == 0 ||
        strcmp(type_name, "string") == 0;
}

static int semantic_is_string_index_target(
    SemanticContext* ctx, ASTNode* target
) {
    const char* type_name = get_expr_type(ctx, target);
    if (!type_name) return 0;
    if (*type_name == '!') ++type_name;
    if (*type_name == '&' || strncmp(type_name, "&mut", 4u) == 0) {
        const char* referent =
            semantic_dereference_target_type(type_name, NULL);
        if (referent) type_name = referent;
    }
    return semantic_is_string_type_name(type_name);
}

static int semantic_is_char_or_rune_type(const char* type_name) {
    if (!type_name) return 0;
    if (*type_name == '!') ++type_name;
    return strcmp(type_name, "char") == 0 ||
        strcmp(type_name, "rune") == 0;
}

static int semantic_is_integer_scalar_cast_type(const char* type_name) {
    return is_integer_primitive_type(type_name) ||
        semantic_is_char_or_rune_type(type_name);
}

static int semantic_eval_char_rune_constant(
    const ASTNode* expression, int64_t* value_out
) {
    const ASTLiteral* literal;
    if (!expression || !value_out) return 0;
    if (expression->type == AST_LITERAL) {
        literal = (const ASTLiteral*)expression;
        if (literal->type == TOKEN_CHAR && literal->lit_type == 3) {
            if (literal->int_value < 0 || literal->int_value > 255)
                return 0;
            *value_out = (int64_t)literal->int_value;
            return 1;
        }
        if (literal->type == TOKEN_RUNE && literal->lit_type == 5) {
            if (literal->rune_value > 0x10ffffu ||
                (literal->rune_value >= 0xd800u &&
                 literal->rune_value <= 0xdfffu)) return 0;
            *value_out = (int64_t)literal->rune_value;
            return 1;
        }
    }
    return semantic_eval_integer_constant(expression, value_out);
}

static int semantic_scalar_cast_constant_in_range(
    const ASTNode* expression, const char* target_type
) {
    int64_t value;
    if (!semantic_is_char_or_rune_type(target_type) ||
        !semantic_eval_char_rune_constant(expression, &value)) return 1;
    if (*target_type == '!') ++target_type;
    if (strcmp(target_type, "char") == 0)
        return value >= 0 && value <= 255;
    return value >= 0 && value <= 0x10ffff &&
        !(value >= 0xd800 && value <= 0xdfff);
}

static const char* get_expr_type(SemanticContext* ctx, ASTNode* node) {
    if (!node) return NULL;
    switch (node->type) {
        case AST_LITERAL: {
            ASTLiteral* lit = (ASTLiteral*)node;
            const char* type_name = NULL;
            if (!lit->string_value) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Literal AST is missing its string value.");
                return NULL;
            }
            switch (lit->type) {
                case TOKEN_NUMBER:
                    type_name = (strchr(lit->string_value, '.') ||
                        strchr(lit->string_value, 'E') ||
                        strchr(lit->string_value, 'e')) ? "f64" : "i32";
                    break;
                case TOKEN_STRING: type_name = "str"; break;
                case TOKEN_CHAR:
                    if (lit->lit_type == 3 &&
                        (lit->string_length != 1u ||
                         lit->int_value < 0 || lit->int_value > 255 ||
                         (unsigned char)lit->string_value[0] !=
                             (unsigned char)lit->int_value)) {
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Char literal must contain exactly one decoded byte (0..255).");
                        return NULL;
                    }
                    type_name = "char";
                    break;
                case TOKEN_RUNE:
                    if (!semantic_rune_payload_matches(lit)) {
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Rune literal must contain exactly one valid Unicode scalar value.");
                        return NULL;
                    }
                    type_name = "rune";
                    break;
                case TOKEN_NULL: type_name = "null"; break;
                case TOKEN_TRUE:
                case TOKEN_FALSE: type_name = "bool"; break;
                default: break;
            }
            semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name;
        }
        case AST_IDENTIFIER: {
            ASTIdentifier* id = (ASTIdentifier*)node;
            Slot* slot = find_slot(ctx, id->name);
            semantic_record_annotation(
                ctx, node, slot, slot ? slot->type_name : NULL,
                slot && slot->kind == SLOT_FUNC
                    ? SEMANTIC_RESULT_VALUE_FUNCTION_DESIGNATOR
                    : SEMANTIC_RESULT_VALUE_LVALUE);
            return slot ? slot->type_name : NULL;
        }
        case AST_AREA:
            semantic_record_annotation(
                ctx, node, NULL, "area", SEMANTIC_RESULT_VALUE_RVALUE);
            return "area";
        case AST_ZONE:
            semantic_record_annotation(
                ctx, node, NULL, "zone", SEMANTIC_RESULT_VALUE_RVALUE);
            return "zone";
        case AST_FREE:
            semantic_record_annotation(
                ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
            return "void";
        case AST_ADDR:
        case AST_LEN:
            semantic_record_annotation(
                ctx, node, NULL, "u64", SEMANTIC_RESULT_VALUE_RVALUE);
            return "u64";
        case AST_PEEK:
            semantic_record_annotation(
                ctx, node, NULL, "u8", SEMANTIC_RESULT_VALUE_RVALUE);
            return "u8";
        case AST_POKE:
            semantic_record_annotation(
                ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
            return "void";
        case AST_INB:
            semantic_record_annotation(
                ctx, node, NULL, "u8", SEMANTIC_RESULT_VALUE_RVALUE);
            return "u8";
        case AST_OUTB:
            semantic_record_annotation(
                ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
            return "void";
        case AST_STRUCT_LITERAL: {
            ASTStructLiteral* literal = (ASTStructLiteral*)node;
            Slot* type_slot = literal->type_name
                ? find_slot(ctx, literal->type_name) : NULL;
            if (type_slot && type_slot->kind == SLOT_STRUCT) {
                semantic_record_annotation(
                    ctx, node, type_slot, type_slot->name,
                    SEMANTIC_RESULT_VALUE_RVALUE);
                return type_slot->name;
            }
            return NULL;
        }
        case AST_MEMBER_ACCESS: {
            FieldInfo* field = semantic_resolve_member(ctx, node, 0);
            const char* type_name = field
                ? (field->array_type_name ? field->array_type_name : field->type_name)
                : NULL;
            if (field) semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_LVALUE);
            return type_name;
        }
        case AST_FUNC_CALL: {
            ASTCall* call = (ASTCall*)node;
            if (call->callee && call->callee->type == AST_MEMBER_ACCESS) {
                const char* imported_result =
                    semantic_resolve_imported_call(ctx, node, 0, NULL);
                if (imported_result) {
                    semantic_record_annotation(
                        ctx, node, NULL, imported_result,
                        SEMANTIC_RESULT_VALUE_RVALUE);
                    return imported_result;
                }
            }
            Slot* slot = NULL;
            const char* result_type = NULL;
            uint32_t parameter_offset = 0u;
            if (call->callee && call->callee->type == AST_IDENTIFIER) {
                ASTIdentifier* id = (ASTIdentifier*)call->callee;
                if (id->name &&
                    (strcmp(id->name, "asmcall") == 0 ||
                     strcmp(id->name, "asmjmp") == 0)) {
                    semantic_record_annotation(
                        ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
                    return "void";
                }
                slot = find_slot(ctx, id->name);
                if (id->name && strcmp(id->name, "intr") == 0)
                    semantic_validate_intr_intrinsic(ctx, node);
            } else if (call->callee &&
                call->callee->type == AST_MEMBER_ACCESS) {
                int is_instance_call = 0;
                slot = semantic_resolve_group_callable(
                    ctx, (ASTMemberAccess*)call->callee,
                    &is_instance_call, 0);
                if (is_instance_call) parameter_offset = 1u;
            }
            result_type = slot ? slot->type_name : NULL;
            if (slot && slot->kind == SLOT_VAR &&
                semantic_callback_type_from_slot(ctx, slot)) {
                result_type = semantic_callback_return_type(ctx, slot);
            }
            if (result_type) {
                const char* normalized_result_type = result_type;
                while (*normalized_result_type == '!')
                    ++normalized_result_type;
                if (semantic_type_pattern_contains_variable(
                        normalized_result_type)) {
                    const char* parameter_pattern = NULL;
                    ASTNode* inferred_argument = semantic_find_type_variable_argument(
                        slot, call->args, parameter_offset, &parameter_pattern);
                    const char* actual_argument_type = inferred_argument
                        ? get_expr_type(ctx, inferred_argument) : NULL;
                    const char* inferred_base_type = NULL;
                    if (parameter_pattern && actual_argument_type &&
                        semantic_unify_type_pattern(
                            ctx, parameter_pattern, actual_argument_type,
                            &inferred_base_type) && inferred_base_type) {
                        result_type = semantic_substitute_type_variable(
                            ctx, result_type, inferred_base_type);
                    }
                }
            }
            semantic_record_annotation(
                ctx, node,
                slot && slot->kind == SLOT_VAR ? NULL : slot,
                result_type, SEMANTIC_RESULT_VALUE_RVALUE);
            return result_type;
        }
        case AST_CAST: {
            const ASTCast* cast = (const ASTCast*)node;
            const char* type_name =
                cast->target_type && cast->target_type->type == AST_IDENTIFIER
                    ? ((const ASTIdentifier*)cast->target_type)->name : NULL;
            semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name;
        }
        case AST_BINARY_EXPR:
        case AST_ASSIGNMENT: {
            ASTBinaryExpr* binary = (ASTBinaryExpr*)node;
            const char* type_name;
            if (node->type == AST_BINARY_EXPR &&
                (binary->op == TOKEN_EQ || binary->op == TOKEN_NEQ ||
                 binary->op == TOKEN_GT || binary->op == TOKEN_LT ||
                 binary->op == TOKEN_GTE || binary->op == TOKEN_LTE ||
                 binary->op == TOKEN_AND || binary->op == TOKEN_OR)) {
                type_name = "bool";
            } else if (node->type == AST_BINARY_EXPR &&
                (is_arithmetic_binary_operator(binary->op) ||
                 binary->op == TOKEN_BIT_AND ||
                 binary->op == TOKEN_BIT_OR ||
                 binary->op == TOKEN_BIT_XOR)) {
                const char* left_type = get_expr_type(ctx, binary->left);
                const char* right_type = get_expr_type(ctx, binary->right);
                type_name = is_arithmetic_binary_operator(binary->op)
                    ? semantic_numeric_promotion_type(left_type, right_type)
                    : semantic_bitwise_promotion_type(left_type, right_type);
                if (!type_name) type_name = left_type;
            } else {
                type_name = get_expr_type(ctx, binary->left);
            }
            semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name;
        }
        case AST_UNARY_EXPR: {
            ASTUnaryExpr* unary = (ASTUnaryExpr*)node;
            const char* operand_type = get_expr_type(ctx, unary->operand);
            const char* type_name = operand_type;
            if (unary->op == TOKEN_STAR) {
                type_name = semantic_dereference_target_type(
                    operand_type, NULL);
                /* semantic_check_node owns the single diagnostic. */
            } else if (unary->op == TOKEN_BIT_AND) {
                type_name = semantic_intern_expression_type(
                    ctx, "&", operand_type);
            } else if (unary->op == TOKEN_BORROW_MUT) {
                type_name = semantic_intern_expression_type(
                    ctx, "&mut", operand_type);
            }
            semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name;
        }
        case AST_POSTFIX_EXPR: {
            const char* type_name =
                get_expr_type(ctx, ((ASTUnaryExpr*)node)->operand);
            semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name;
        }
        case AST_INDEX_ACCESS: {
            ASTIndexAccess* access = (ASTIndexAccess*)node;
            const char* target_type = get_expr_type(ctx, access->target);
            const char* normalized_target_type = target_type;
            const char* element_type = "any";
            /* Safe references to arrays/vectors are indexable through their
               referent. Raw pointers deliberately retain their separate rules. */
            if (normalized_target_type && normalized_target_type[0] == '!') {
                ++normalized_target_type;
            }
            if (normalized_target_type &&
                (normalized_target_type[0] == '&' ||
                 strncmp(normalized_target_type, "&mut", 4u) == 0)) {
                const char* referent_type =
                    semantic_dereference_target_type(normalized_target_type, NULL);
                if (referent_type) target_type = referent_type;
            }
            size_t vector_dimension = 0u;
            const char* representation_element =
                semantic_representation_element_type(target_type);
            if (semantic_is_string_type_name(target_type)) {
                /* Nexus str indexing is byte-oriented; UTF-8 scalar iteration
                   is a separate operation and never inferred from [index]. */
                element_type = "byte";
            } else if (target_type && strcmp(target_type, "tuple") == 0) {
                const ASTTuple* tuple_expr = NULL;
                int64_t tuple_index;
                if (access->target && access->target->type == AST_TUPLE) {
                    tuple_expr=(const ASTTuple*)access->target;
                } else if (access->target &&
                    access->target->type == AST_IDENTIFIER) {
                    const ASTIdentifier* id=(const ASTIdentifier*)access->target;
                    Slot* tuple_slot=find_slot(ctx,id->name);
                    if (tuple_slot && tuple_slot->declaration_node &&
                        tuple_slot->declaration_node->type == AST_VAR_DECL) {
                        const ASTVarDecl* tuple_decl=
                            (const ASTVarDecl*)tuple_slot->declaration_node;
                        if (tuple_decl->initializer &&
                            tuple_decl->initializer->type == AST_TUPLE)
                            tuple_expr=(const ASTTuple*)tuple_decl->initializer;
                    }
                }
                if (tuple_expr &&
                    semantic_eval_integer_constant(access->index,&tuple_index)) {
                    const ASTNode* item = tuple_expr->elements;
                    if (tuple_index >= 0) {
                        while (item && tuple_index > 0) {
                            item=item->next;
                            --tuple_index;
                        }
                        if (item) element_type=get_expr_type(ctx,(ASTNode*)item);
                    }
                }
            } else if (representation_element) {
                element_type = representation_element;
            } else if (semantic_vector_dimension(
                    target_type, &vector_dimension)) {
                /* Vec2/Vec3/Vec4 components use f64 scalar representation. */
                element_type = "f64";
            } else if (target_type && strncmp(target_type, "array|", 6u) == 0) {
                const char* begin = target_type + 6u;
                const char* end = strchr(begin, '[');
                size_t length = end ? (size_t)(end - begin) : strlen(begin);
                if (length > 0u && length < sizeof(indexed_element_type_buffer)) {
                    memcpy(indexed_element_type_buffer, begin, length);
                    indexed_element_type_buffer[length] = '\0';
                    element_type = indexed_element_type_buffer;
                }
            } else if (target_type && strcmp(target_type, "array") == 0) {
                const ASTNode* array_expression = NULL;
                if (access->target->type == AST_ARRAY_LITERAL) {
                    array_expression = access->target;
                } else if (access->target->type == AST_IDENTIFIER) {
                    Slot* array_slot = find_slot(ctx,
                        ((ASTIdentifier*)access->target)->name);
                    if (array_slot && array_slot->declaration_node &&
                        array_slot->declaration_node->type == AST_VAR_DECL) {
                        const ASTVarDecl* array_decl =
                            (const ASTVarDecl*)array_slot->declaration_node;
                        if (array_decl->initializer &&
                            array_decl->initializer->type == AST_ARRAY_LITERAL)
                            array_expression = array_decl->initializer;
                    }
                }
                if (array_expression) {
                    const ASTNode* first =
                        ((const ASTArrayLiteral*)array_expression)->elements;
                    if (first) element_type = get_expr_type(ctx, (ASTNode*)first);
                }
            }
            semantic_record_annotation(
                ctx, node, NULL, element_type, SEMANTIC_RESULT_VALUE_LVALUE);
            return element_type;
        }
        case AST_NAMED_ARG: {
            ASTNamedArg* named=(ASTNamedArg*)node;
            const char* value_type=get_expr_type(ctx,named->value);
            semantic_record_annotation(ctx,node,NULL,value_type,
                SEMANTIC_RESULT_VALUE_RVALUE);
            return value_type;
        }
        case AST_TUPLE: {
            ASTNode* element=((ASTTuple*)node)->elements;
            for(;element;element=element->next) {
                if(!get_expr_type(ctx,element)) {
                    /* Unknown element expressions keep their own diagnostics. */
                }
            }
            semantic_record_annotation(
                ctx,node,NULL,"tuple",SEMANTIC_RESULT_VALUE_RVALUE);
            return "tuple";
        }
        case AST_ARRAY_LITERAL: {
            ASTNode* element=((ASTArrayLiteral*)node)->elements;
            const char* element_type=NULL;
            for(;element;element=element->next) {
                const char* current_type=get_expr_type(ctx,element);
                if(!current_type) continue;
                if(!element_type) element_type=current_type;
                else if(!are_types_compatible(ctx, element_type,current_type)) {
                    report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Array literal elements must have compatible types.");
                    return NULL;
                }
            }
            semantic_record_annotation(
                ctx,node,NULL,"array",SEMANTIC_RESULT_VALUE_RVALUE);
            return "array";
        }
        case AST_RELOCATE: {
            const char* type_name = get_expr_type(ctx, ((ASTRelocate*)node)->source);
            semantic_record_annotation(
                ctx, node, NULL, type_name ? type_name : "any",
                SEMANTIC_RESULT_VALUE_RVALUE);
            return type_name ? type_name : "any";
        }
        case AST_LAMBDA:
            semantic_record_annotation(
                ctx, node, NULL, "any", SEMANTIC_RESULT_VALUE_RVALUE);
            return "any";
        default:
            return NULL;
    }
}

/* Resolve the value type produced by one foreach iteration. For a
   multidimensional array, one dimension is consumed by the iterator. */
static const char* semantic_foreach_element_type(
    SemanticContext* ctx, ASTNode* collection,
    char* output, size_t output_size
) {
    const char* collection_type;
    const char* element_start;
    const char* first_dimension;
    const char* dimension_end;
    int written;
    ASTNode* first_element = NULL;
    if (!ctx || !collection || !output || output_size == 0u) return NULL;
    output[0] = '\0';
    if (collection->type == AST_BINARY_EXPR &&
        ((ASTBinaryExpr*)collection)->op == TOKEN_RANGE) {
        ASTBinaryExpr* range = (ASTBinaryExpr*)collection;
        return range->left ? get_expr_type(ctx, range->left) : NULL;
    }
    collection_type = get_expr_type(ctx, collection);
    /* String storage is UTF-8 bytes. Core foreach therefore yields byte;
       Unicode-scalar iteration belongs to an explicit String API. */
    if (semantic_is_string_type_name(collection_type)) return "byte";
    /* Map values are heterogeneous; the current foreach form iterates values,
       so Semantic must preserve the dynamic value type rather than infer a
       key/value pair or reject the collection. */
    if (semantic_is_map_type_name(collection_type)) return "any";
    if (collection_type && strncmp(collection_type, "array|", 6u) == 0) {
        element_start = collection_type + 6u;
        first_dimension = strchr(element_start, '[');
        if (!first_dimension) {
            written = snprintf(output, output_size, "%s", element_start);
            if (written < 0 || (size_t)written >= output_size) return NULL;
            return output;
        }
        dimension_end = strchr(first_dimension, ']');
        if (!dimension_end) return NULL;
        if (dimension_end[1] == '\0') {
            size_t length = (size_t)(first_dimension - element_start);
            if (length == 0u || length >= output_size) return NULL;
            memcpy(output, element_start, length);
            output[length] = '\0';
            return output;
        }
        written = snprintf(output, output_size, "array|%.*s%s",
            (int)(first_dimension - element_start),
            element_start, dimension_end + 1);
        if (written < 0 || (size_t)written >= output_size) return NULL;
        return output;
    }
    if (collection->type == AST_ARRAY_LITERAL) {
        first_element = ((ASTArrayLiteral*)collection)->elements;
    } else if (collection->type == AST_IDENTIFIER) {
        Slot* slot = find_slot(ctx, ((ASTIdentifier*)collection)->name);
        if (slot && slot->declaration_node &&
            slot->declaration_node->type == AST_VAR_DECL) {
            ASTVarDecl* declaration = (ASTVarDecl*)slot->declaration_node;
            if (declaration->initializer &&
                declaration->initializer->type == AST_ARRAY_LITERAL)
                first_element =
                    ((ASTArrayLiteral*)declaration->initializer)->elements;
        }
    }
    if (first_element) return get_expr_type(ctx, first_element);
    return NULL;
}


static int semantic_expression_contains_safe_reference(
    SemanticContext* ctx, const ASTNode* expression, unsigned int depth
) {
    const ASTNode* current;
    const char* expression_type;
    if (!ctx || !expression) return 0;
    if (depth > 64u) return 1;
    switch (expression->type) {
        case AST_ARRAY_LITERAL:
            for (current = ((const ASTArrayLiteral*)expression)->elements;
                 current; current = current->next) {
                if (semantic_expression_contains_safe_reference(
                        ctx, current, depth + 1u)) return 1;
            }
            return 0;
        case AST_TUPLE:
            for (current = ((const ASTTuple*)expression)->elements;
                 current; current = current->next) {
                if (semantic_expression_contains_safe_reference(
                        ctx, current, depth + 1u)) return 1;
            }
            return 0;
        case AST_STRUCT_LITERAL:
            for (current = ((const ASTStructLiteral*)expression)->fields;
                 current; current = current->next) {
                if (current->type == AST_STRUCT_FIELD_INIT &&
                    semantic_expression_contains_safe_reference(
                        ctx, ((const ASTStructFieldInit*)current)->value,
                        depth + 1u)) return 1;
            }
            return 0;
        case AST_NAMED_ARG:
            return semantic_expression_contains_safe_reference(
                ctx, ((const ASTNamedArg*)expression)->value, depth + 1u);
        case AST_RELOCATE:
            return semantic_expression_contains_safe_reference(
                ctx, ((const ASTRelocate*)expression)->source, depth + 1u);
        case AST_CAST: {
            const ASTCast* cast = (const ASTCast*)expression;
            if (cast->target_type &&
                cast->target_type->type == AST_IDENTIFIER &&
                semantic_is_raw_pointer_type_name(
                    ((const ASTIdentifier*)cast->target_type)->name)) {
                /* An explicit conversion to raw pointer is the language's
                   unsafe escape hatch; it no longer carries safe provenance. */
                return 0;
            }
            return semantic_expression_contains_safe_reference(
                ctx, cast->value, depth + 1u);
        }
        default:
            break;
    }
    expression_type = get_expr_type(ctx, (ASTNode*)expression);
    return semantic_type_contains_safe_reference(
        ctx, expression_type, 0u);
}

static int semantic_array_signatures_compatible(
    const char* expected, const char* actual
) {
    const char* expected_dim;
    const char* actual_dim;
    const char* expected_element;
    const char* actual_element;
    size_t expected_element_length;
    size_t actual_element_length;
    if (!expected || !actual ||
        strncmp(expected, "array|", 6u) != 0 ||
        strncmp(actual, "array|", 6u) != 0) return 0;
    expected_element = expected + 6u;
    actual_element = actual + 6u;
    expected_dim = strchr(expected_element, '[');
    actual_dim = strchr(actual_element, '[');
    expected_element_length = expected_dim
        ? (size_t)(expected_dim - expected_element) : strlen(expected_element);
    actual_element_length = actual_dim
        ? (size_t)(actual_dim - actual_element) : strlen(actual_element);
    if (expected_element_length != 1u || expected_element[0] != '*') {
        if (expected_element_length != actual_element_length ||
            memcmp(expected_element, actual_element,
                expected_element_length) != 0) return 0;
    }
    while (expected_dim && actual_dim) {
        const char* expected_end = strchr(expected_dim, ']');
        const char* actual_end = strchr(actual_dim, ']');
        size_t expected_length;
        size_t actual_length;
        if (!expected_end || !actual_end) return 0;
        expected_length = (size_t)(expected_end - expected_dim + 1);
        actual_length = (size_t)(actual_end - actual_dim + 1);
        /* An unspecified expected extent accepts any actual extent. */
        if (expected_length != 2u || expected_dim[1] != ']') {
            if (expected_length != actual_length ||
                memcmp(expected_dim, actual_dim, expected_length) != 0)
                return 0;
        }
        expected_dim = expected_end[1] ? expected_end + 1 : NULL;
        actual_dim = actual_end[1] ? actual_end + 1 : NULL;
        if (expected_dim && *expected_dim != '[') return 0;
        if (actual_dim && *actual_dim != '[') return 0;
    }
    return expected_dim == NULL && actual_dim == NULL;
}

static const char* semantic_dereference_target_type(
    const char* type_name, int* is_shared_reference
) {
    const char* raw_type = type_name;
    if (is_shared_reference) *is_shared_reference = 0;
    if (!raw_type) return NULL;
    if (raw_type[0] == '!') ++raw_type;
    if (strncmp(raw_type, "&mut", 4u) == 0) return raw_type + 4;
    if (raw_type[0] == '&') {
        if (is_shared_reference) *is_shared_reference = 1;
        return raw_type + 1;
    }
    if (raw_type[0] == '*') return raw_type + 1;
    return NULL;
}

static int are_types_compatible(SemanticContext* ctx, const char* type1, const char* type2) {
    const char* t1;
    const char* t2;
    if (!type1 || !type2) return 0;
    t1 = (type1[0] == '!') ? type1 + 1 : type1;
    t2 = (type2[0] == '!') ? type2 + 1 : type2;
    if (strcmp(t1, t2) == 0) return 1;
    /* any is a dynamic value destination: accept ordinary values here.
       Safe-reference erasure is rejected explicitly at the declaration or
       assignment site before this compatibility check is applied. A value
       whose source type is any is not implicitly compatible with a concrete
       destination because its runtime type is not statically guaranteed. */
    if (semantic_type_is_any(ctx, t1)) return 1;
    /* `t` is the language's implicit type variable; call-site inference
       binds it to the concrete argument/initializer type. */
    if (strcmp(t1, "t") == 0 || strcmp(t2, "t") == 0) return 1;
    if ((semantic_is_raw_pointer_type_name(t1) ||
         semantic_is_function_type_name(ctx, t1)) &&
        strcmp(t2, "null") == 0) return 1;
    {
        const char* function_t1 = semantic_function_type_text(ctx, t1);
        const char* function_t2 = semantic_function_type_text(ctx, t2);
        if (function_t1 && function_t2)
            return strcmp(function_t1, function_t2) == 0;
    }
    if (strcmp(t1, "array") == 0 &&
        semantic_is_array_type_name(t2)) return 1;
    if (strcmp(t2, "array") == 0 &&
        semantic_is_array_type_name(t1)) return 1;
    return semantic_array_signatures_compatible(t1, t2);
}

static int is_numeric_primitive_type(const char* type_name);

static int semantic_vector_dimension(
    const char* type_name, size_t* dimension_out
) {
    if (!type_name || !dimension_out) return 0;
    if (type_name[0] == '!') ++type_name;
    if (strcmp(type_name, "Vec2") == 0) *dimension_out = 2u;
    else if (strcmp(type_name, "Vec3") == 0) *dimension_out = 3u;
    else if (strcmp(type_name, "Vec4") == 0) *dimension_out = 4u;
    else return 0;
    return 1;
}

static int semantic_is_compile_time_constant_expression_depth(
    SemanticContext* ctx, const ASTNode* node, unsigned int depth
) {
    const ASTNode* current;
    if (!ctx || !node || depth > 128u) return 0;
    switch (node->type) {
        case AST_LITERAL:
            return 1;

        case AST_IDENTIFIER: {
            const Slot* slot = find_slot(ctx,
                ((const ASTIdentifier*)node)->name);
            const ASTVarDecl* declaration;
            if (!slot || !slot->is_const || !slot->declaration_node ||
                slot->declaration_node->type != AST_VAR_DECL)
                return 0;
            declaration = (const ASTVarDecl*)slot->declaration_node;
            return declaration->is_const && declaration->initializer &&
                semantic_is_compile_time_constant_expression_depth(
                    ctx, declaration->initializer, depth + 1u);
        }

        case AST_UNARY_EXPR: {
            const ASTUnaryExpr* unary = (const ASTUnaryExpr*)node;
            if (unary->op != TOKEN_PLUS && unary->op != TOKEN_MINUS &&
                unary->op != TOKEN_NOT && unary->op != TOKEN_BIT_NOT)
                return 0;
            return semantic_is_compile_time_constant_expression_depth(
                ctx, unary->operand, depth + 1u);
        }

        case AST_BINARY_EXPR: {
            const ASTBinaryExpr* binary = (const ASTBinaryExpr*)node;
            return binary->left && binary->right &&
                semantic_is_compile_time_constant_expression_depth(
                    ctx, binary->left, depth + 1u) &&
                semantic_is_compile_time_constant_expression_depth(
                    ctx, binary->right, depth + 1u);
        }

        case AST_ARRAY_LITERAL:
            for (current = ((const ASTArrayLiteral*)node)->elements;
                 current; current = current->next) {
                if (!semantic_is_compile_time_constant_expression_depth(
                        ctx, current, depth + 1u)) return 0;
            }
            return 1;

        case AST_TUPLE:
            for (current = ((const ASTTuple*)node)->elements;
                 current; current = current->next) {
                if (!semantic_is_compile_time_constant_expression_depth(
                        ctx, current, depth + 1u)) return 0;
            }
            return 1;

        case AST_STRUCT_LITERAL:
            for (current = ((const ASTStructLiteral*)node)->fields;
                 current; current = current->next) {
                const ASTStructFieldInit* field;
                if (current->type != AST_STRUCT_FIELD_INIT) return 0;
                field = (const ASTStructFieldInit*)current;
                if (!field->value ||
                    !semantic_is_compile_time_constant_expression_depth(
                        ctx, field->value, depth + 1u)) return 0;
            }
            return 1;

        case AST_CAST:
            return semantic_is_compile_time_constant_expression_depth(
                ctx, ((const ASTCast*)node)->value, depth + 1u);

        default:
            /* Calls, mutable reads, assignments, I/O and control flow are
               runtime behavior and cannot initialize a c: declaration. */
            return 0;
    }
}

static int semantic_is_compile_time_constant_expression(
    SemanticContext* ctx, const ASTNode* node
) {
    return semantic_is_compile_time_constant_expression_depth(ctx, node, 0u);
}

static void semantic_validate_vector_initializer(
    SemanticContext* ctx, ASTNode* declaration_node,
    const char* vector_type, ASTNode* initializer
) {
    size_t expected = 0u, count = 0u;
    ASTNode* element;
    if (!semantic_vector_dimension(vector_type, &expected) ||
        !initializer || initializer->type != AST_ARRAY_LITERAL) return;
    for (element = ((ASTArrayLiteral*)initializer)->elements;
         element; element = element->next) {
        const char* element_type = get_expr_type(ctx, element);
        ++count;
        if (element_type && !is_numeric_primitive_type(element_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "%s components must be numeric; element %llu has type '%s'.",
                vector_type, (unsigned long long)count, element_type);
            report_error(ctx, element, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    }
    if (count != expected) {
        char message[256];
        (void)snprintf(message, sizeof(message),
            "%s initializer requires exactly %llu numeric components; received %llu.",
            vector_type, (unsigned long long)expected,
            (unsigned long long)count);
        report_error(ctx, declaration_node, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
}

static int is_numeric_primitive_type(const char* type_name) {
    static const char* const names[] = {
        "i8", "i16", "i32", "i64", "i128",
        "u8", "u16", "u32", "u64", "u128",
        "f32", "f64", "f128", "d32", "d64", "d128"
    };
    size_t i;
    if (!type_name) return 0;
    if (type_name[0] == '!') ++type_name;
    if (strcmp(type_name, "t") == 0) return 1;
    for (i = 0u; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (strcmp(type_name, names[i]) == 0) return 1;
    }
    return 0;
}

static int is_arithmetic_binary_operator(OmniTokenType op) {
    return op == TOKEN_PLUS || op == TOKEN_MINUS ||
        op == TOKEN_STAR || op == TOKEN_SLASH ||
        op == TOKEN_PERCENT || op == TOKEN_POWER;
}

static const char* semantic_binary_operator_name(OmniTokenType op) {
    switch (op) {
        case TOKEN_PLUS: return "+";
        case TOKEN_MINUS: return "-";
        case TOKEN_STAR: return "*";
        case TOKEN_SLASH: return "/";
        case TOKEN_PERCENT: return "%";
        case TOKEN_POWER: return "^^";
        case TOKEN_ASSIGN: return "=";
        case TOKEN_FORCE_ASSIGN: return "!!=";
        case TOKEN_PLUS_EQ: return "+=";
        case TOKEN_MINUS_EQ: return "-=";
        case TOKEN_STAR_EQ: return "*=";
        case TOKEN_SLASH_EQ: return "/=";
        case TOKEN_BIT_AND_EQ: return "&=";
        case TOKEN_BIT_OR_EQ: return "|=";
        case TOKEN_BIT_XOR_EQ: return "^=";
        case TOKEN_STRING_APPEND: return ".=";
        case TOKEN_BIT_AND: return "&";
        case TOKEN_BIT_OR: return "|";
        case TOKEN_BIT_XOR: return "^";
        case TOKEN_BIT_SHL: return "<<<";
        case TOKEN_BIT_SHR: return ">>>";
        case TOKEN_EQ: return "==";
        case TOKEN_NEQ: return "!=";
        case TOKEN_GT: return ">";
        case TOKEN_LT: return "<";
        case TOKEN_GTE: return ">=";
        case TOKEN_LTE: return "<=";
        case TOKEN_AND: return "&&";
        case TOKEN_OR: return "||";
        default: return "<unknown>";
    }
}

static int is_integer_primitive_type(const char* type_name) {
    static const char* const names[] = {
        "i8", "i16", "i32", "i64", "i128", "u8", "u16", "u32", "u64", "u128"
    };
    size_t i;
    if (!type_name) return 0;
    if (type_name[0] == '!') ++type_name;
    for (i = 0u; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (strcmp(type_name, names[i]) == 0) return 1;
    }
    return 0;
}

static int is_bitwise_primitive_type(const char* type_name) {
    if (!type_name) return 0;
    if (type_name[0] == '!') ++type_name;
    static const char* const representation_types[] = {
        "8bit", "16bit", "32bit", "64bit", "128bit",
        "1byte", "2byte", "4byte", "8byte", "16byte"
    };
    size_t i;
    if (is_integer_primitive_type(type_name) ||
        strcmp(type_name, "bit") == 0 || strcmp(type_name, "byte") == 0)
        return 1;
    for (i = 0u; i < sizeof(representation_types) / sizeof(representation_types[0]); ++i) {
        if (strcmp(type_name, representation_types[i]) == 0) return 1;
    }
    return 0;
}

/*
 * Fixed-width representation indexing:
 * - Nbit is indexed by individual bit and yields "bit".
 * - Nbyte is indexed by byte and yields "byte".
 * The source spelling is retained in the AST; this helper only determines
 * the semantic element type and does not prescribe host integer endianness.
 */
static const char* semantic_representation_element_type(const char* type_name) {
    static const char* const bit_vectors[] = {
        "8bit", "16bit", "32bit", "64bit", "128bit"
    };
    static const char* const byte_blocks[] = {
        "1byte", "2byte", "4byte", "8byte", "16byte"
    };
    size_t i;
    if (!type_name) return NULL;
    if (type_name[0] == '!') ++type_name;
    for (i = 0u; i < sizeof(bit_vectors) / sizeof(bit_vectors[0]); ++i)
        if (strcmp(type_name, bit_vectors[i]) == 0) return "bit";
    for (i = 0u; i < sizeof(byte_blocks) / sizeof(byte_blocks[0]); ++i)
        if (strcmp(type_name, byte_blocks[i]) == 0) return "byte";
    return NULL;
}

static int semantic_representation_index_limit(
    const char* type_name, uint64_t* limit_out
) {
    static const struct {
        const char* name;
        uint64_t count;
    } indexed_types[] = {
        { "8bit", 8u }, { "16bit", 16u }, { "32bit", 32u },
        { "64bit", 64u }, { "128bit", 128u },
        { "1byte", 1u }, { "2byte", 2u }, { "4byte", 4u },
        { "8byte", 8u }, { "16byte", 16u }
    };
    size_t i;
    if (!type_name || !limit_out) return 0;
    if (type_name[0] == '!') ++type_name;
    for (i = 0u; i < sizeof(indexed_types) / sizeof(indexed_types[0]); ++i) {
        if (strcmp(type_name, indexed_types[i].name) == 0) {
            *limit_out = indexed_types[i].count;
            return 1;
        }
    }
    return 0;
}

static int semantic_representation_bit_width(
    const char* type_name, uint64_t* width_out
) {
    static const struct {
        const char* name;
        uint64_t bits;
    } types[] = {
        { "bit", 1u }, { "byte", 8u },
        { "8bit", 8u }, { "16bit", 16u }, { "32bit", 32u },
        { "64bit", 64u }, { "128bit", 128u },
        { "1byte", 8u }, { "2byte", 16u }, { "4byte", 32u },
        { "8byte", 64u }, { "16byte", 128u }
    };
    size_t i;
    if (!type_name || !width_out) return 0;
    if (type_name[0] == '!') ++type_name;
    for (i = 0u; i < sizeof(types) / sizeof(types[0]); ++i) {
        if (strcmp(type_name, types[i].name) == 0) {
            *width_out = types[i].bits;
            return 1;
        }
    }
    return 0;
}

static int semantic_integer_type_width(
    const char* type_name, uint64_t* width_out, int* is_unsigned_out
) {
    static const struct {
        const char* name;
        uint64_t bits;
        int is_unsigned;
    } types[] = {
        { "i8", 8u, 0 }, { "i16", 16u, 0 },
        { "i32", 32u, 0 }, { "i64", 64u, 0 }, { "i128", 128u, 0 },
        { "u8", 8u, 1 }, { "u16", 16u, 1 },
        { "u32", 32u, 1 }, { "u64", 64u, 1 }, { "u128", 128u, 1 }
    };
    size_t i;
    if (!type_name || !width_out || !is_unsigned_out) return 0;
    if (type_name[0] == '!') ++type_name;
    for (i = 0u; i < sizeof(types) / sizeof(types[0]); ++i) {
        if (strcmp(type_name, types[i].name) == 0) {
            *width_out = types[i].bits;
            *is_unsigned_out = types[i].is_unsigned;
            return 1;
        }
    }
    return 0;
}

/*
 * Shift operations accept ordinary integer values and the Nexus fixed-width
 * bit/byte representations. Representation types retain their exact width:
 * bit=1, byte=8, Nbit=N, Nbyte=8*N.
 */
static int semantic_float_family_width(
    const char* type_name, char* family_out, uint64_t* width_out
) {
    const char* name = type_name;
    if (!name || !family_out || !width_out) return 0;
    if (*name == '!') ++name;
    if ((name[0] != 'f' && name[0] != 'd') || !name[1]) return 0;
    if (strcmp(name + 1, "32") == 0) *width_out = 32u;
    else if (strcmp(name + 1, "64") == 0) *width_out = 64u;
    else if (strcmp(name + 1, "128") == 0) *width_out = 128u;
    else return 0;
    *family_out = name[0];
    return 1;
}

/* Integer promotion follows C usual arithmetic conversions:
   same-sign operands choose the wider type; mixed-sign operands choose the
   signed type only when it is wider, otherwise the wider unsigned type. */
static int semantic_fixed_bit_vector_width(
    const char* type_name, uint64_t* width_out
) {
    const char* name = type_name;
    if (!name || !width_out) return 0;
    if (*name == '!') ++name;
    if (strcmp(name, "8bit") == 0) *width_out = 8u;
    else if (strcmp(name, "16bit") == 0) *width_out = 16u;
    else if (strcmp(name, "32bit") == 0) *width_out = 32u;
    else if (strcmp(name, "64bit") == 0) *width_out = 64u;
    else if (strcmp(name, "128bit") == 0) *width_out = 128u;
    else return 0;
    return 1;
}

static const char* semantic_numeric_promotion_type(
    const char* left_type, const char* right_type
) {
    const char* left = left_type;
    const char* right = right_type;
    uint64_t left_width = 0u, right_width = 0u;
    int left_unsigned = 0, right_unsigned = 0;
    char left_family = 0, right_family = 0;
    if (!left || !right) return NULL;
    if (*left == '!') ++left;
    if (*right == '!') ++right;
    if (strcmp(left, right) == 0) {
        if (strcmp(left, "t") == 0 ||
            semantic_integer_type_width(left, &left_width, &left_unsigned) ||
            semantic_float_family_width(left, &left_family, &left_width))
            return left;
        return NULL;
    }
    if (semantic_integer_type_width(left, &left_width, &left_unsigned) &&
        semantic_integer_type_width(right, &right_width, &right_unsigned)) {
        if (left_unsigned == right_unsigned)
            return left_width >= right_width ? left : right;
        if (!left_unsigned && left_width > right_width) return left;
        if (!right_unsigned && right_width > left_width) return right;
        if (left_unsigned && left_width >= right_width) return left;
        return right;
    }
    if (semantic_float_family_width(left, &left_family, &left_width) &&
        semantic_float_family_width(right, &right_family, &right_width) &&
        left_family == right_family)
        return left_width >= right_width ? left : right;
    return NULL;
}

static const char* semantic_bitwise_promotion_type(
    const char* left_type, const char* right_type
) {
    const char* left = left_type;
    const char* right = right_type;
    if (!left || !right) return NULL;
    if (*left == '!') ++left;
    if (*right == '!') ++right;
    if (is_integer_primitive_type(left) &&
        is_integer_primitive_type(right))
        return semantic_numeric_promotion_type(left, right);
    {
        uint64_t left_bits = 0u, right_bits = 0u;
        if (semantic_fixed_bit_vector_width(left, &left_bits) &&
            semantic_fixed_bit_vector_width(right, &right_bits))
            return left_bits >= right_bits ? left : right;
    }
    if (strcmp(left, right) == 0 &&
        is_bitwise_primitive_type(left) &&
        is_bitwise_primitive_type(right)) return left;
    return NULL;
}

static void semantic_record_operator_promotion(
    SemanticContext* ctx, ASTNode* operation,
    const char* source_type, const char* destination_type,
    uint32_t operand_ordinal
) {
    ASTBinaryExpr* binary;
    ASTNode* operand;
    uint32_t node_id, operand_node_id, source_type_id=0u;
    uint32_t destination_type_id, i;
    const SemanticResultType* source_record;
    const SemanticResultType* destination_record;
    uint64_t source_width=0u,destination_width=0u;
    int source_unsigned=0,destination_unsigned=0;
    uint16_t kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
    SemanticResultStatus status;
    if(!ctx||!ctx->result_enabled||ctx->result_status!=SEMANTIC_RESULT_OK||
       !operation||!source_type||!destination_type||operand_ordinal>1u)
        return;
    if(operation->type!=AST_BINARY_EXPR) return;
    binary=(ASTBinaryExpr*)operation;
    operand=operand_ordinal==0u?binary->left:binary->right;
    if(!operand) return;
    node_id=semantic_node_id(ctx,operation);
    operand_node_id=semantic_node_id(ctx,operand);
    destination_type_id=semantic_type_id(ctx,destination_type,0);
    for(i=0u;i<ctx->result.annotation_count;i++) {
        const SemanticResultAnnotation* annotation=&ctx->result.annotations[i];
        if(annotation->node_id==operand_node_id) {
            source_type_id=annotation->resolved_type_id;
            break;
        }
    }
    if(!node_id||!operand_node_id||!source_type_id||!destination_type_id) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    if(source_type_id==destination_type_id) return;
    if(source_type_id>ctx->result.type_count||
       destination_type_id>ctx->result.type_count) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    source_record=&ctx->result.types[source_type_id-1u];
    destination_record=&ctx->result.types[destination_type_id-1u];
    if(source_record->kind==destination_record->kind&&
       (source_record->flags&(uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD)==
           (destination_record->flags&(uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD)&&
       source_record->referenced_symbol_id==destination_record->referenced_symbol_id&&
       source_record->base_type_id==destination_record->base_type_id&&
       source_record->name&&destination_record->name&&
       strcmp(source_record->name,destination_record->name)==0) {
        kind=SEMANTIC_RESULT_CONVERSION_HARD_TYPE;
    } else if(semantic_representation_bit_width(source_record->name,&source_width)&&
        semantic_representation_bit_width(destination_record->name,&destination_width)) {
        if(source_width>destination_width)
            kind=SEMANTIC_RESULT_CONVERSION_NARROWING;
        else if(source_width<destination_width)
            kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
        else
            return;
    } else if(semantic_integer_type_width(source_record->name,
            &source_width,&source_unsigned)&&
        semantic_integer_type_width(destination_record->name,
            &destination_width,&destination_unsigned)) {
        if(source_unsigned!=destination_unsigned)
            kind=SEMANTIC_RESULT_CONVERSION_SIGNEDNESS;
        else if(source_width>destination_width)
            kind=SEMANTIC_RESULT_CONVERSION_NARROWING;
        else
            kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
    } else {
        char source_family=0,destination_family=0;
        if(semantic_float_family_width(source_record->name,&source_family,&source_width)&&
           semantic_float_family_width(destination_record->name,&destination_family,&destination_width)&&
           source_family==destination_family) {
            kind=source_width>destination_width ?
                SEMANTIC_RESULT_CONVERSION_NARROWING :
                SEMANTIC_RESULT_CONVERSION_WIDENING;
        } else {
            return;
        }
    }
    status=semantic_result_add_conversion(&ctx->result,node_id,operand_ordinal,
        source_type_id,destination_type_id,kind,
        SEMANTIC_RESULT_CONVERSION_FLAG_IMPLICIT);
    semantic_set_result_error(ctx,status);
}

static int semantic_shift_value_width(
    const char* type_name, uint64_t* width_out
) {
    int is_unsigned = 0;
    if (!type_name || !width_out) return 0;
    if (semantic_representation_bit_width(type_name, width_out)) return 1;
    return semantic_integer_type_width(type_name, width_out, &is_unsigned);
}

/* The core Semantic contract permits integer shift values only.
   bit/byte storage representations require explicit conversion to an integer;
   Nbit vector shifting remains gated by its future OIR bit-vector operations. */
static int semantic_is_shift_value_type(const char* type_name) {
    if (!type_name) return 0;
    if (type_name[0] == '!') ++type_name;
    return is_integer_primitive_type(type_name);
}

/*
 * Return 1 for a proven-safe explicit representation conversion, 0 when
 * the source/target categories are not convertible, -1 for a constant value
 * outside the target range, and -2 when a runtime range check is required.
 */

static void semantic_record_runtime_check(
    SemanticContext* ctx,
    ASTNode* node,
    uint32_t operand_ordinal,
    const char* source_type,
    const char* constraint_type,
    uint16_t kind
) {
    uint32_t node_id, source_type_id, constraint_type_id;
    SemanticResultStatus status;
    if (!ctx || !ctx->result_enabled ||
        ctx->result_status != SEMANTIC_RESULT_OK ||
        !node || !source_type || !constraint_type) return;

    node_id = semantic_node_id(ctx, node);
    source_type_id = semantic_type_id(ctx, source_type, 0);
    constraint_type_id = semantic_type_id(ctx, constraint_type, 0);
    if (!node_id || !source_type_id || !constraint_type_id) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    status = semantic_result_add_runtime_check(
        &ctx->result, node_id, operand_ordinal,
        source_type_id, constraint_type_id, kind);
    semantic_set_result_error(ctx, status);
}

static void semantic_record_explicit_cast_conversion(
    SemanticContext* ctx,
    ASTNode* cast_node,
    const char* source_type,
    const char* destination_type
) {
    uint32_t node_id, source_type_id, destination_type_id;
    uint64_t source_width = 0u, destination_width = 0u;
    int source_unsigned = 0, destination_unsigned = 0;
    int source_is_integer, destination_is_integer;
    int source_is_float, destination_is_float;
    int same_representation = 0;
    char source_family = 0, destination_family = 0;
    const SemanticResultType* source_record;
    const SemanticResultType* destination_record;
    uint16_t kind = SEMANTIC_RESULT_CONVERSION_EXPLICIT_CAST;
    SemanticResultStatus status;
    if (!ctx || !ctx->result_enabled ||
        ctx->result_status != SEMANTIC_RESULT_OK ||
        !cast_node || !source_type || !destination_type) return;

    source_type_id = semantic_type_id(ctx, source_type, 0);
    destination_type_id = semantic_type_id(ctx, destination_type, 0);
    node_id = semantic_node_id(ctx, cast_node);
    if (!node_id || !source_type_id || !destination_type_id) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        return;
    }

    source_is_integer = semantic_integer_type_width(
        source_type, &source_width, &source_unsigned);
    destination_is_integer = semantic_integer_type_width(
        destination_type, &destination_width, &destination_unsigned);
    if (!source_is_integer && semantic_is_char_or_rune_type(source_type)) {
        const char* scalar_type = *source_type == '!' ? source_type + 1 : source_type;
        source_is_integer = 1;
        source_width = strcmp(scalar_type, "char") == 0 ? 8u : 32u;
        source_unsigned = 1;
    }
    if (!destination_is_integer &&
        semantic_is_char_or_rune_type(destination_type)) {
        const char* scalar_type =
            *destination_type == '!' ? destination_type + 1 : destination_type;
        destination_is_integer = 1;
        destination_width = strcmp(scalar_type, "char") == 0 ? 8u : 32u;
        destination_unsigned = 1;
    }
    source_is_float = semantic_float_family_width(
        source_type, &source_family, &source_width);
    destination_is_float = semantic_float_family_width(
        destination_type, &destination_family, &destination_width);

    source_record = &ctx->result.types[source_type_id - 1u];
    destination_record = &ctx->result.types[destination_type_id - 1u];
    same_representation = source_type_id == destination_type_id ||
        (source_record->kind == destination_record->kind &&
            (source_record->flags & (uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD) ==
                (destination_record->flags &
                    (uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD) &&
            source_record->referenced_symbol_id ==
                destination_record->referenced_symbol_id &&
            source_record->base_type_id == destination_record->base_type_id &&
            source_record->name && destination_record->name &&
            strcmp(source_record->name, destination_record->name) == 0);
    if (same_representation) {
        kind = SEMANTIC_RESULT_CONVERSION_IDENTITY;
    } else if (source_is_integer && destination_is_integer) {
        if (source_unsigned != destination_unsigned)
            kind = SEMANTIC_RESULT_CONVERSION_SIGNEDNESS;
        else if (source_width > destination_width)
            kind = SEMANTIC_RESULT_CONVERSION_NARROWING;
        else if (source_width < destination_width)
            kind = SEMANTIC_RESULT_CONVERSION_WIDENING;
    } else if (source_is_float && destination_is_float &&
        source_family == destination_family) {
        if (source_width > destination_width)
            kind = SEMANTIC_RESULT_CONVERSION_NARROWING;
        else if (source_width < destination_width)
            kind = SEMANTIC_RESULT_CONVERSION_WIDENING;
    }

    status = semantic_result_add_conversion(
        &ctx->result, node_id, 0u, source_type_id, destination_type_id,
        kind, SEMANTIC_RESULT_CONVERSION_FLAG_EXPLICIT);
    semantic_set_result_error(ctx, status);
}

static void semantic_record_return_conversion(
    SemanticContext* ctx, ASTNode* return_node, ASTNode* source_expression,
    const char* destination_type
) {
    uint32_t node_id, source_node_id, source_type_id, destination_type_id, i;
    const SemanticResultType* source_record;
    const SemanticResultType* destination_record;
    uint64_t source_width=0u, destination_width=0u;
    int source_unsigned=0, destination_unsigned=0;
    uint16_t kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
    SemanticResultStatus status;
    if (!ctx || !ctx->result_enabled ||
        ctx->result_status!=SEMANTIC_RESULT_OK || !return_node ||
        !source_expression || !destination_type) return;
    node_id=semantic_node_id(ctx,return_node);
    source_node_id=semantic_node_id(ctx,source_expression);
    destination_type_id=semantic_type_id(ctx,destination_type,0);
    source_type_id=0u;
    for(i=0u;i<ctx->result.annotation_count;i++) {
        const SemanticResultAnnotation* annotation=&ctx->result.annotations[i];
        if(annotation->node_id==source_node_id) {
            source_type_id=annotation->resolved_type_id;
            break;
        }
    }
    if(!node_id||!source_node_id||!source_type_id||!destination_type_id) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    if(source_type_id==destination_type_id) return;
    if(source_type_id>ctx->result.type_count ||
       destination_type_id>ctx->result.type_count) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    source_record=&ctx->result.types[source_type_id-1u];
    destination_record=&ctx->result.types[destination_type_id-1u];
    if(source_record->kind==destination_record->kind &&
        (source_record->flags & (uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD)==
            (destination_record->flags & (uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD) &&
        source_record->referenced_symbol_id==destination_record->referenced_symbol_id &&
        source_record->base_type_id==destination_record->base_type_id &&
        source_record->name && destination_record->name &&
        strcmp(source_record->name,destination_record->name)==0) {
        kind=SEMANTIC_RESULT_CONVERSION_HARD_TYPE;
    } else if (semantic_integer_type_width(source_record->name,
            &source_width,&source_unsigned) &&
        semantic_integer_type_width(destination_record->name,
            &destination_width,&destination_unsigned)) {
        if(source_unsigned!=destination_unsigned)
            kind=SEMANTIC_RESULT_CONVERSION_SIGNEDNESS;
        else if(source_width>destination_width)
            kind=SEMANTIC_RESULT_CONVERSION_NARROWING;
        else
            kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
    } else {
        char source_family=0,destination_family=0;
        if(semantic_float_family_width(source_record->name,&source_family,&source_width) &&
           semantic_float_family_width(destination_record->name,&destination_family,&destination_width) &&
           source_family==destination_family) {
            kind=source_width>destination_width ?
                SEMANTIC_RESULT_CONVERSION_NARROWING :
                SEMANTIC_RESULT_CONVERSION_WIDENING;
        } else {
            return;
        }
    }
    status=semantic_result_add_conversion(&ctx->result,node_id,0u,
        source_type_id,destination_type_id,kind,
        SEMANTIC_RESULT_CONVERSION_FLAG_IMPLICIT);
    semantic_set_result_error(ctx,status);
}

static int semantic_hard_representation_coercion_status(
    ASTNode* source_expression, int is_hard_typed,
    const char* target_type, const char* source_type
) {
    uint64_t target_bits = 0u;
    uint64_t source_bits = 0u;
    int target_unsigned = 1;
    int source_unsigned = 1;
    int target_is_representation, source_is_representation;
    int target_is_float, source_is_float;
    char target_family = 0, source_family = 0;
    int64_t constant_value = 0;
    if (!source_expression || !is_hard_typed || !target_type ||
        !source_type) return 0;

    target_is_representation =
        semantic_representation_bit_width(target_type, &target_bits);
    target_is_float =
        semantic_float_family_width(target_type, &target_family, &target_bits);
    if (!target_is_representation && !target_is_float &&
        !semantic_integer_type_width(
            target_type, &target_bits, &target_unsigned)) return 0;

    source_is_representation =
        semantic_representation_bit_width(source_type, &source_bits);
    source_is_float =
        semantic_float_family_width(source_type, &source_family, &source_bits);
    if (!source_is_representation && !source_is_float &&
        !semantic_integer_type_width(
            source_type, &source_bits, &source_unsigned)) return 0;

    if (target_is_float || source_is_float) {
        if (!target_is_float || !source_is_float ||
            target_family != source_family) return 0;
        return source_bits <= target_bits ? 1 : -2;
    }

    if (semantic_eval_integer_constant(
            source_expression, &constant_value)) {
        if (target_unsigned) {
            uint64_t maximum;
            if (constant_value < 0) return -1;
            if (target_bits >= 63u) return 1;
            maximum = (UINT64_C(1) << target_bits) - UINT64_C(1);
            return (uint64_t)constant_value <= maximum ? 1 : -1;
        } else {
            int64_t minimum, maximum;
            if (target_bits >= 64u) return 1;
            minimum = -(INT64_C(1) << (target_bits - 1u));
            maximum = (INT64_C(1) << (target_bits - 1u)) - 1;
            return constant_value >= minimum && constant_value <= maximum
                ? 1 : -1;
        }
    }

    if (target_unsigned) {
        if (!source_unsigned) return -2;
        return source_bits <= target_bits ? 1 : -2;
    }
    if (source_unsigned)
        return source_bits < target_bits ? 1 : -2;
    return source_bits <= target_bits ? 1 : -2;
}

static void semantic_report_hard_representation_error(
    SemanticContext* ctx,
    ASTNode* node,
    const char* source_type,
    const char* target_type,
    int coercion_status,
    const char* context
) {
    char message[512];
    if (!ctx || !node || !source_type || !target_type) return;
    if (coercion_status == -1) {
        (void)snprintf(message, sizeof(message),
            "Cannot use source type '%s' for %s with hard representation target '%s': the constant value is outside the target range. Use an in-range value or choose a wider target representation.",
            source_type, context ? context : "assignment", target_type);
    } else if (coercion_status == -2) {
        (void)snprintf(message, sizeof(message),
            "Cannot prove source type '%s' fits hard representation target '%s' for %s. Use a source type no wider than the target or perform an explicit runtime range check before the write.",
            source_type, target_type, context ? context : "assignment");
    } else {
        return;
    }
    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
}

static void semantic_record_representation_conversion(
    SemanticContext* ctx,
    ASTNode* declaration_node,
    const Slot* destination_slot,
    const char* source_type,
    const char* destination_type
) {
    uint32_t node_id,source_type_id,destination_type_id;
    const SemanticResultType* source_record;
    const SemanticResultType* destination_record;
    uint64_t source_bits=0u,destination_bits=0u;
    int source_unsigned=0,destination_unsigned=0;
    uint16_t conversion_kind=SEMANTIC_RESULT_CONVERSION_HARD_TYPE;
    SemanticResultStatus status;
    if(!ctx||!ctx->result_enabled||ctx->result_status!=SEMANTIC_RESULT_OK||
       !declaration_node||!source_type||!destination_type) return;
    node_id=semantic_node_id(ctx,declaration_node);
    source_type_id=semantic_type_id(ctx,source_type,0);
    destination_type_id=destination_slot&&destination_slot->type_id ?
        destination_slot->type_id : semantic_type_id(ctx,destination_type,1);
    if(!node_id||!source_type_id||!destination_type_id) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    if(source_type_id==destination_type_id) return;
    if(source_type_id>ctx->result.type_count||
       destination_type_id>ctx->result.type_count) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
        return;
    }
    source_record=&ctx->result.types[source_type_id-1u];
    destination_record=&ctx->result.types[destination_type_id-1u];
    /* CONVERSIONS currently describes scalar representation changes only.
       Aggregate identity (for example Packet -> !Packet) is not a scalar cast. */
    if(source_record->kind!=SEMANTIC_RESULT_TYPE_PRIMITIVE ||
       destination_record->kind!=SEMANTIC_RESULT_TYPE_PRIMITIVE)
        return;
    if(!(source_record->kind==destination_record->kind&&
        (source_record->flags&(uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD)==
            (destination_record->flags&(uint16_t)~SEMANTIC_RESULT_TYPE_FLAG_HARD)&&
        source_record->referenced_symbol_id==destination_record->referenced_symbol_id&&
        source_record->base_type_id==destination_record->base_type_id&&
        source_record->name&&destination_record->name&&
        strcmp(source_record->name,destination_record->name)==0)) {
        int source_is_representation =
            semantic_representation_bit_width(source_record->name,&source_bits);
        int destination_is_representation =
            semantic_representation_bit_width(destination_record->name,&destination_bits);
        if(source_is_representation||destination_is_representation) {
            if((source_is_representation||semantic_integer_type_width(
                    source_record->name,&source_bits,&source_unsigned))&&
               (destination_is_representation||semantic_integer_type_width(
                    destination_record->name,&destination_bits,&destination_unsigned))) {
                if(source_bits>destination_bits)
                    conversion_kind=SEMANTIC_RESULT_CONVERSION_NARROWING;
                else if(source_bits<destination_bits)
                    conversion_kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
                else if(source_is_representation!=destination_is_representation)
                    conversion_kind=SEMANTIC_RESULT_CONVERSION_EXPLICIT_CAST;
                else
                    return;
            } else return;
        } else if(semantic_integer_type_width(source_record->name,&source_bits,&source_unsigned)&&
           semantic_integer_type_width(destination_record->name,&destination_bits,&destination_unsigned)) {
            if(source_bits<destination_bits)
                conversion_kind=SEMANTIC_RESULT_CONVERSION_WIDENING;
            else if(source_bits>destination_bits)
                conversion_kind=SEMANTIC_RESULT_CONVERSION_NARROWING;
            else if(source_unsigned!=destination_unsigned)
                conversion_kind=SEMANTIC_RESULT_CONVERSION_SIGNEDNESS;
            else return;
        } else {
            char source_family=0,destination_family=0;
            if(semantic_float_family_width(source_record->name,&source_family,&source_bits)&&
               semantic_float_family_width(destination_record->name,&destination_family,&destination_bits)&&
               source_family==destination_family&&source_bits!=destination_bits) {
                conversion_kind=source_bits>destination_bits ?
                    SEMANTIC_RESULT_CONVERSION_NARROWING :
                    SEMANTIC_RESULT_CONVERSION_WIDENING;
            } else return;
        }
    }
    status=semantic_result_add_conversion(&ctx->result,node_id,0u,
        source_type_id,destination_type_id,conversion_kind,
        SEMANTIC_RESULT_CONVERSION_FLAG_EXPLICIT);
    semantic_set_result_error(ctx,status);
}
static int is_type_defined(SemanticContext* ctx, const char* type_name) {
    if (!type_name) return 1; // Infer type or void
    if (type_name[0] == '!') type_name++; // Skip hard-type prefix

    /* Pointer/reference wrappers are valid only when their base type resolves. */
    if (type_name[0] == '&')
        return type_name[1] != '\0' && is_type_defined(ctx, type_name + 1);
    if (type_name[0] == '*') {
        while (*type_name == '*') ++type_name;
        return *type_name != '\0' && is_type_defined(ctx, type_name);
    }

    // Generic, recursive array and function types are represented in AST.
    if (semantic_is_array_type_name(type_name) ||
        strcmp(type_name, "tuple") == 0 || strcmp(type_name, "t") == 0 ||
        strncmp(type_name, "f:(", 3u) == 0)
        return 1;

    // Primitives
    if (strcmp(type_name, "i32") == 0 || strcmp(type_name, "u8") == 0 ||
        strcmp(type_name, "str") == 0 || strcmp(type_name, "bool") == 0 ||
        strcmp(type_name, "f64") == 0 || strcmp(type_name, "i64") == 0 ||
        strcmp(type_name, "u64") == 0 || strcmp(type_name, "u32") == 0 ||
        strcmp(type_name, "u16") == 0 || strcmp(type_name, "i16") == 0 ||
        strcmp(type_name, "i8") == 0 || strcmp(type_name, "i128") == 0 ||
        strcmp(type_name, "u128") == 0 || strcmp(type_name, "f32") == 0 ||
        strcmp(type_name, "f128") == 0 || strcmp(type_name, "d32") == 0 ||
        strcmp(type_name, "d64") == 0 || strcmp(type_name, "d128") == 0 ||
        strcmp(type_name, "char") == 0 || strcmp(type_name, "rune") == 0 ||
        strcmp(type_name, "bit") == 0 ||
        strcmp(type_name, "byte") == 0 ||
        strcmp(type_name, "8bit") == 0 || strcmp(type_name, "16bit") == 0 ||
        strcmp(type_name, "32bit") == 0 || strcmp(type_name, "64bit") == 0 ||
        strcmp(type_name, "128bit") == 0 || strcmp(type_name, "1byte") == 0 ||
        strcmp(type_name, "2byte") == 0 || strcmp(type_name, "4byte") == 0 ||
        strcmp(type_name, "8byte") == 0 || strcmp(type_name, "16byte") == 0 ||
        strcmp(type_name, "Vec2") == 0 || strcmp(type_name, "Vec3") == 0 ||
        strcmp(type_name, "Vec4") == 0 || strcmp(type_name, "map") == 0 ||
        strcmp(type_name, "Map") == 0 || strcmp(type_name, "void") == 0 ||
        strcmp(type_name, "any") == 0) {
        return 1;
    }

    // Check symbol table
    Slot* s = find_slot(ctx, type_name);
    if (s && (s->kind == SLOT_STRUCT || s->kind == SLOT_UNION || 
              s->kind == SLOT_ENUM || s->kind == SLOT_NEWTYPE)) {
        return 1;
    }
    return 0;
}

static void semantic_validate_type_expr(SemanticContext* ctx, ASTNode* node) {
    ASTTypeExpr* type;
    ASTNode* parameter;
    uint32_t allowed_flags = 0u;
    if (!ctx || !node) return;
    if (node->type != AST_TYPE_EXPR) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Recursive type expression contains a node that is not a type expression.");
        return;
    }
    type = (ASTTypeExpr*)node;
    if (type->kind == AST_TYPE_REFERENCE) {
        allowed_flags = AST_TYPE_FLAG_MUTABLE_REFERENCE;
    } else if (type->kind == AST_TYPE_QUALIFIED) {
        allowed_flags = AST_TYPE_FLAG_HARD_TYPED;
    }
    if ((type->flags & ~allowed_flags) != 0u) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Type expression contains flags that are not valid for its kind.");
    }
    switch (type->kind) {
        case AST_TYPE_NAMED:
            if (!type->name || !type->name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Named type expression requires a non-empty type name.");
            } else if (!is_type_defined(ctx, type->name)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Unknown type '%s' in recursive type expression.",
                    type->name);
                report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, message);
            }
            break;

        case AST_TYPE_POINTER:
        case AST_TYPE_REFERENCE:
            if (!type->child) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    type->kind == AST_TYPE_POINTER
                        ? "Pointer type expression requires a target type."
                        : "Reference type expression requires a target type.");
            } else {
                semantic_validate_type_expr(ctx, type->child);
            }
            break;

        case AST_TYPE_ARRAY:
            if (!type->child) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array type expression requires an element type.");
            } else {
                semantic_validate_type_expr(ctx, type->child);
            }
            if (!type->dimensions ||
                type->dimensions->type != AST_ARRAY_TYPE) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array type expression requires an array dimension descriptor.");
            } else {
                semantic_check(ctx, type->dimensions);
            }
            break;

        case AST_TYPE_FUNCTION:
            if (!type->child) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Function type expression requires a return type.");
            } else {
                semantic_validate_type_expr(ctx, type->child);
            }
            for (parameter = type->params; parameter; parameter = parameter->next) {
                if (parameter->type == AST_VARIADIC_PARAM) {
                    if (parameter->next) {
                        report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Variadic function type marker must be the final parameter.");
                    }
                } else if (parameter->type == AST_VAR_DECL) {
                    ASTVarDecl* declaration = (ASTVarDecl*)parameter;
                    ASTNode* previous;
                    if (!declaration->name || !declaration->name[0]) {
                        report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Function type parameter requires a non-empty name.");
                    } else {
                        for (previous = type->params; previous != parameter;
                             previous = previous->next) {
                            if (previous->type == AST_VAR_DECL) {
                                ASTVarDecl* earlier = (ASTVarDecl*)previous;
                                if (earlier->name &&
                                    strcmp(earlier->name, declaration->name) == 0) {
                                    char message[256];
                                    (void)snprintf(message, sizeof(message),
                                        "Function type parameter '%s' is declared more than once.",
                                        declaration->name);
                                    report_error(ctx, parameter,
                                        ERR_SEMANTIC_REDEFINED, message);
                                    break;
                                }
                            }
                        }
                    }
                    if (declaration->type_expr) {
                        semantic_validate_type_expr(ctx, declaration->type_expr);
                    } else if (!declaration->type_name ||
                               !is_type_defined(ctx, declaration->type_name)) {
                        char message[256];
                        (void)snprintf(message, sizeof(message),
                            "Function type parameter '%s' references an unknown type.",
                            declaration->type_name ? declaration->type_name : "<missing>");
                        report_error(ctx, parameter, ERR_SEMANTIC_UNKNOWN_TYPE, message);
                    }
                } else {
                    report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Function type parameters must be typed declarations or a final variadic marker.");
                }
            }
            break;

        case AST_TYPE_QUALIFIED:
            if (!type->child) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Qualified type expression requires an underlying type.");
            } else {
                semantic_validate_type_expr(ctx, type->child);
            }
            break;

        default:
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unknown recursive type expression kind.");
            break;
    }
}

static int semantic_is_boolean_condition(SemanticContext* ctx, ASTNode* node) {
    const char* type_name;
    if (!node) return 0;
    if (node->type == AST_LITERAL) {
        ASTLiteral* literal = (ASTLiteral*)node;
        return literal->type == TOKEN_TRUE || literal->type == TOKEN_FALSE;
    }
    if (node->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* unary = (ASTUnaryExpr*)node;
        return unary->op == TOKEN_NOT &&
            semantic_is_boolean_condition(ctx, unary->operand);
    }
    if (node->type == AST_BINARY_EXPR) {
        ASTBinaryExpr* binary = (ASTBinaryExpr*)node;
        if (binary->op == TOKEN_AND || binary->op == TOKEN_OR) {
            return semantic_is_boolean_condition(ctx, binary->left) &&
                semantic_is_boolean_condition(ctx, binary->right);
        }
        switch (binary->op) {
            case TOKEN_EQ:
            case TOKEN_NEQ:
            case TOKEN_GT:
            case TOKEN_LT:
            case TOKEN_GTE:
            case TOKEN_LTE:
                return 1;
            default:
                return 0;
        }
    }
    type_name = get_expr_type(ctx, node);
    return type_name && strcmp(type_name[0] == '!' ? type_name + 1 : type_name, "bool") == 0;
}

static void semantic_check_boolean_condition(
    SemanticContext* ctx, ASTNode* node, const char* construct_name
) {
    const char* type_name;
    if (!ctx || !node) return;
    /* These operators already report their own operand-level diagnostics. */
    if ((node->type == AST_UNARY_EXPR &&
         ((ASTUnaryExpr*)node)->op == TOKEN_NOT) ||
        (node->type == AST_BINARY_EXPR &&
         (((ASTBinaryExpr*)node)->op == TOKEN_AND ||
          ((ASTBinaryExpr*)node)->op == TOKEN_OR))) {
        return;
    }
    type_name = get_expr_type(ctx, node);
    if (!type_name) return;
    if (type_name[0] == '!') ++type_name;
    if (strcmp(type_name, "bool") == 0) return;
    {
        char message[320];
        (void)snprintf(message, sizeof(message),
            "%s condition requires bool; got '%s'.",
            construct_name ? construct_name : "Control-flow",
            type_name);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
}

static ASTNode* semantic_intrinsic_argument_value(ASTNode* argument) {
    if (!argument) return NULL;
    if (argument->type == AST_NAMED_ARG)
        return ((ASTNamedArg*)argument)->value;
    return argument;
}

static size_t semantic_intrinsic_argument_count(const ASTCall* call) {
    const ASTNode* argument;
    size_t count = 0u;
    if (!call) return 0u;
    for (argument = call->args; argument; argument = argument->next) {
        if (count == SIZE_MAX) return SIZE_MAX;
        ++count;
    }
    return count;
}

static int semantic_is_integer_value_type(
    SemanticContext* ctx, const char* type_name
) {
    const char* current = type_name;
    unsigned int depth;
    for (depth = 0u; current && depth < 16u; ++depth) {
        Slot* slot;
        if (*current == '!') ++current;
        if (is_integer_primitive_type(current)) return 1;
        slot = find_slot(ctx, current);
        if (!slot || slot->kind != SLOT_NEWTYPE || !slot->type_name)
            return 0;
        current = slot->type_name;
    }
    return 0;
}

static int semantic_is_unsigned_integer_value_type(
    SemanticContext* ctx, const char* type_name
) {
    static const char* const unsigned_names[] = {
        "u8", "u16", "u32", "u64", "u128"
    };
    const char* current = type_name;
    unsigned int depth;
    for (depth = 0u; current && depth < 16u; ++depth) {
        Slot* slot;
        size_t i;
        if (*current == '!') ++current;
        for (i = 0u; i < sizeof(unsigned_names) / sizeof(unsigned_names[0]); ++i) {
            if (strcmp(current, unsigned_names[i]) == 0) return 1;
        }
        slot = find_slot(ctx, current);
        if (!slot || slot->kind != SLOT_NEWTYPE || !slot->type_name)
            return 0;
        current = slot->type_name;
    }
    return 0;
}

static int semantic_is_integer_or_address_type(
    SemanticContext* ctx, const char* type_name
) {
    const char* current = type_name;
    unsigned int depth;
    for (depth = 0u; current && depth < 16u; ++depth) {
        Slot* slot;
        if (*current == '!') ++current;
        if (*current == '*' || *current == '&') return 1;
        if (is_integer_primitive_type(current)) return 1;
        slot = find_slot(ctx, current);
        if (!slot || slot->kind != SLOT_NEWTYPE || !slot->type_name)
            return 0;
        current = slot->type_name;
    }
    return 0;
}

static int semantic_is_lengthable_type(const char* type_name) {
    const char* type = type_name;
    if (!type) return 0;
    if (*type == '!') ++type;
    if (semantic_is_array_type_name(type)) return 1;
    if (strcmp(type, "str") == 0 || strcmp(type, "string") == 0 ||
        strcmp(type, "buffer") == 0 || strcmp(type, "Buffer") == 0 ||
        strcmp(type, "map") == 0 || strcmp(type, "Map") == 0 ||
        strcmp(type, "vec") == 0 || strcmp(type, "Vec") == 0)
        return 1;
    return 0;
}

static const char* semantic_intrinsic_expected_name(ASTNodeType type) {
    switch (type) {
        case AST_ECHO: return "echo";
        case AST_PRNT: return "prnt";
        case AST_PRMT: return "prmt";
        case AST_WRITE: return "write";
        case AST_FWRITE: return "fwrite";
        case AST_ADDR: return "addr";
        case AST_LEN: return "len";
        case AST_PEEK: return "peek";
        case AST_POKE: return "poke";
        case AST_INB: return "inb";
        case AST_OUTB: return "outb";
        /* AST_INTR is a dedicated hardware interrupt node; unlike ordinary
           named intrinsics it intentionally has no callee identifier. */
        case AST_AREA: return "area";
        case AST_ZONE: return "zone";
        case AST_FREE: return "free";
        default: return NULL;
    }
}

static void semantic_validate_intrinsic_callee(
    SemanticContext* ctx, ASTNode* node, const ASTCall* call
) {
    const char* expected = semantic_intrinsic_expected_name(node->type);
    ASTIdentifier* identifier;
    if (!expected) return;
    /*
     * Dedicated intrinsic AST node kinds already encode their canonical
     * identity. Parser-produced nodes therefore legitimately omit callee;
     * when an optional callee is present, validate it strictly.
     */
    if (!call || !call->callee) return;
    if (call->callee->type != AST_IDENTIFIER) {
        report_error(ctx, call->callee, ERR_SEMANTIC_TYPE_MISMATCH,
            "Intrinsic callee must be an identifier node.");
        return;
    }
    identifier = (ASTIdentifier*)call->callee;
    if (!identifier->name || strcmp(identifier->name, expected) != 0) {
        char message[192];
        (void)snprintf(message, sizeof(message),
            "Intrinsic AST callee must be '%s'.", expected);
        report_error(ctx, call->callee, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
}

static void semantic_validate_memory_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    ASTNode* first = semantic_intrinsic_argument_value(call->args);
    ASTNode* second = call->args && call->args->next
        ? semantic_intrinsic_argument_value(call->args->next) : NULL;
    const char* first_type = first ? get_expr_type(ctx, first) : NULL;
    const char* second_type = second ? get_expr_type(ctx, second) : NULL;
    size_t expected = (node->type == AST_POKE) ? 2u : 1u;
    const char* name = node->type == AST_ADDR ? "addr" :
        node->type == AST_LEN ? "len" :
        node->type == AST_PEEK ? "peek" : "poke";
    if (count != expected) {
        char message[192];
        (void)snprintf(message, sizeof(message),
            "%s() expects exactly %u argument%s; received %llu.",
            name, (unsigned int)expected, expected == 1u ? "" : "s",
            (unsigned long long)count);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return;
    }
    if (node->type == AST_ADDR) {
        if (first_type && !semantic_is_lvalue(ctx, first)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "addr() requires an addressable variable, field, or indexed element; got '%s'.",
                first_type);
            report_error(ctx, first, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    } else if (node->type == AST_LEN) {
        if (first_type && !semantic_is_lengthable_type(first_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "len() requires a collection, string, or buffer; got '%s'.",
                first_type);
            report_error(ctx, first, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    } else if (node->type == AST_PEEK) {
        if (first_type && strcmp(first_type, "any") != 0 &&
            !semantic_is_integer_or_address_type(ctx, first_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "peek() address must be an integer or pointer value; got '%s'.",
                first_type);
            report_error(ctx, first, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    } else if (node->type == AST_POKE) {
        if (first_type && strcmp(first_type, "any") != 0 &&
            !semantic_is_integer_or_address_type(ctx, first_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "poke() address must be an integer or pointer value; got '%s'.",
                first_type);
            report_error(ctx, first, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
        if (second_type && strcmp(second_type, "any") != 0 &&
            !semantic_is_integer_value_type(ctx, second_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "poke() value must be an integer or byte value; got '%s'.",
                second_type);
            report_error(ctx, second, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    }
}

static void semantic_validate_port_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    size_t expected = node->type == AST_OUTB ? 2u : 1u;
    ASTNode* argument = call->args;
    size_t index = 0u;
    if (count != expected) {
        char message[160];
        (void)snprintf(message, sizeof(message),
            "%s() expects exactly %u integer argument%s; received %llu.",
            node->type == AST_INB ? "inb" : "outb",
            (unsigned int)expected, expected == 1u ? "" : "s",
            (unsigned long long)count);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return;
    }
    while (argument && index < expected) {
        ASTNode* value = semantic_intrinsic_argument_value(argument);
        const char* value_type = value ? get_expr_type(ctx, value) : NULL;
        if (value_type && strcmp(value_type, "any") != 0 &&
            !semantic_is_integer_value_type(ctx, value_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "%s() argument %llu must have an integer type; got '%s'.",
                node->type == AST_INB ? "inb" : "outb",
                (unsigned long long)(index + 1u), value_type);
            report_error(ctx, value, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
        argument = argument->next;
        ++index;
    }
}

static void semantic_validate_intr_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    ASTNode* number = semantic_intrinsic_argument_value(call->args);
    const char* type = number ? get_expr_type(ctx, number) : NULL;
    if (count != 1u) {
        char message[144];
        (void)snprintf(message, sizeof(message),
            "intr() expects exactly one integer argument; received %llu.",
            (unsigned long long)count);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return;
    }
    if (type && strcmp(type, "any") != 0 &&
        !semantic_is_integer_value_type(ctx, type)) {
        report_error(ctx, number, ERR_SEMANTIC_TYPE_MISMATCH,
            "intr() interrupt number must be an integer.");
    }
}

static void semantic_validate_irq_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    ASTNode* number = semantic_intrinsic_argument_value(call->args);
    ASTNode* handler = call->args && call->args->next
        ? semantic_intrinsic_argument_value(call->args->next) : NULL;
    const char* number_type = number ? get_expr_type(ctx, number) : NULL;
    if (count != 2u) {
        char message[160];
        (void)snprintf(message, sizeof(message),
            "irq() expects exactly 2 arguments (interrupt number, handler); received %llu.",
            (unsigned long long)count);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return;
    }
    if (number_type && strcmp(number_type, "any") != 0 &&
        !semantic_is_integer_value_type(ctx, number_type)) {
        report_error(ctx, number, ERR_SEMANTIC_TYPE_MISMATCH,
            "irq() interrupt number must be an integer.");
    }
    if (!handler || (handler->type != AST_IDENTIFIER &&
                     handler->type != AST_FUNC_CALL)) {
        report_error(ctx, handler ? handler : node, ERR_SEMANTIC_TYPE_MISMATCH,
            "irq() handler must be a function identifier or callable expression.");
    } else if (handler->type == AST_IDENTIFIER) {
        ASTIdentifier* id = (ASTIdentifier*)handler;
        Slot* slot = id->name ? find_slot(ctx, id->name) : NULL;
        if (slot && slot->kind != SLOT_FUNC) {
            report_error(ctx, handler, ERR_SEMANTIC_TYPE_MISMATCH,
                "irq() handler identifier must resolve to a declared function.");
        }
    }
}

static void semantic_validate_reg_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    ASTNode* operation = semantic_intrinsic_argument_value(call->args);
    ASTNode* name = call->args && call->args->next
        ? semantic_intrinsic_argument_value(call->args->next) : NULL;
    ASTNode* value = call->args && call->args->next &&
        call->args->next->next
        ? semantic_intrinsic_argument_value(call->args->next->next) : NULL;
    if (count < 2u || count > 3u) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "reg() expects 2 or 3 arguments: operation, register name, optional value.");
        return;
    }
    if (!operation || operation->type != AST_IDENTIFIER ||
        !((ASTIdentifier*)operation)->name ||
        (strcmp(((ASTIdentifier*)operation)->name, "r") != 0 &&
         strcmp(((ASTIdentifier*)operation)->name, "w") != 0)) {
        report_error(ctx, operation ? operation : node,
            ERR_SEMANTIC_TYPE_MISMATCH,
            "reg() operation must be identifier 'r' (read) or 'w' (write).");
        return;
    }
    {
        int write = strcmp(((ASTIdentifier*)operation)->name, "w") == 0;
        if ((write && count != 3u) || (!write && count != 2u)) {
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "reg.r() requires operation/name; reg.w() requires operation/name/value.");
            return;
        }
    }
    if (!name || name->type != AST_LITERAL ||
        ((ASTLiteral*)name)->type != TOKEN_STRING ||
        !((ASTLiteral*)name)->string_value ||
        !((ASTLiteral*)name)->string_value[0]) {
        report_error(ctx, name ? name : node, ERR_SEMANTIC_TYPE_MISMATCH,
            "reg() register name must be a non-empty string literal.");
    }
    if (value) {
        const char* type = get_expr_type(ctx, value);
        if (type && strcmp(type, "any") != 0 &&
            !semantic_is_integer_value_type(ctx, type) &&
            !semantic_is_integer_or_address_type(ctx, type)) {
            report_error(ctx, value, ERR_SEMANTIC_TYPE_MISMATCH,
                "reg.w() value must be an integer or address value.");
        }
    }
}

/* A handle is definitely live only when it exists in every feasible state. */
static ActiveAllocation* semantic_find_active_allocation(
    const SemanticContext* ctx, uint64_t identity
) {
    const AllocationPathState* path;
    ActiveAllocation* first = NULL;
    if (!ctx || identity == 0u || !ctx->allocation_paths) return NULL;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* current;
        for (current = path->allocations; current; current = current->next)
            if (current->identity == identity) break;
        if (!current) return NULL;
        if (!first) first = current;
    }
    return first;
}

static uint64_t semantic_find_allocation_expression_identity(
    const SemanticContext* ctx, const ASTNode* origin
) {
    const AllocationPathState* path;
    if (!ctx || !origin) return 0u;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* current;
        for (current = path->allocations; current; current = current->next)
            if (current->origin == origin) return current->identity;
    }
    return 0u;
}

static uint8_t semantic_memory_domain_from_type_name(
    const char* type_name
) {
    while (type_name && type_name[0] == '!') ++type_name;
    if (!type_name) return SEMANTIC_MEMORY_DOMAIN_NONE;
    if (strcmp(type_name, "area") == 0) return SEMANTIC_MEMORY_DOMAIN_AREA;
    if (strcmp(type_name, "zone") == 0) return SEMANTIC_MEMORY_DOMAIN_ZONE;
    return SEMANTIC_MEMORY_DOMAIN_NONE;
}

static uint8_t semantic_memory_domain_from_allocation_node(
    const ASTNode* origin
) {
    if (!origin) return SEMANTIC_MEMORY_DOMAIN_NONE;
    if (origin->type == AST_AREA) return SEMANTIC_MEMORY_DOMAIN_AREA;
    if (origin->type == AST_ZONE) return SEMANTIC_MEMORY_DOMAIN_ZONE;
    return SEMANTIC_MEMORY_DOMAIN_NONE;
}

static uint8_t semantic_allocation_memory_domain(
    const SemanticContext* ctx, uint64_t identity
) {
    const AllocationPathState* path;
    uint8_t domain = SEMANTIC_MEMORY_DOMAIN_NONE;
    if (!ctx || identity == 0u || !ctx->allocation_paths)
        return SEMANTIC_MEMORY_DOMAIN_NONE;
    for (path = ctx->allocation_paths; path; path = path->next) {
        const ActiveAllocation* allocation;
        for (allocation = path->allocations; allocation;
             allocation = allocation->next)
            if (allocation->identity == identity) break;
        if (!allocation) return SEMANTIC_MEMORY_DOMAIN_NONE;
        if (allocation->memory_domain == SEMANTIC_MEMORY_DOMAIN_NONE)
            return SEMANTIC_MEMORY_DOMAIN_NONE;
        if (domain == SEMANTIC_MEMORY_DOMAIN_NONE)
            domain = allocation->memory_domain;
        else if (domain != allocation->memory_domain)
            return SEMANTIC_MEMORY_DOMAIN_NONE;
    }
    return domain;
}

static uint64_t semantic_register_allocation(
    SemanticContext* ctx, const ASTNode* origin, uint8_t memory_domain
) {
    AllocationPathState* path;
    uint64_t identity;
    if (!ctx || !origin) return 0u;
    identity = semantic_find_allocation_expression_identity(ctx, origin);
    if (identity != 0u) return identity;
    if (ctx->next_allocation_identity == UINT64_MAX) {
        report_error(ctx, (ASTNode*)origin, ERR_SEMANTIC_TYPE_MISMATCH,
            "Allocation identity space is exhausted; refusing to create a reusable identity.");
        return 0u;
    }
    if (!ctx->allocation_paths) {
        ctx->allocation_paths = (AllocationPathState*)semantic_callocate(
            ctx, 1u, sizeof(*ctx->allocation_paths));
        if (!ctx->allocation_paths) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0u;
        }
    }
    identity = ++ctx->next_allocation_identity;
    if (identity == 0u) {
        report_error(ctx, (ASTNode*)origin, ERR_SEMANTIC_TYPE_MISMATCH,
            "Allocation identity generation failed; refusing an ambiguous allocation.");
        return 0u;
    }
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* entry = (ActiveAllocation*)semantic_callocate(
            ctx, 1u, sizeof(*entry));
        if (!entry) {
            AllocationPathState* rollback_path;
            for (rollback_path = ctx->allocation_paths; rollback_path;
                 rollback_path = rollback_path->next) {
                ActiveAllocation** link = &rollback_path->allocations;
                while (*link) {
                    if ((*link)->identity == identity) {
                        ActiveAllocation* removed = *link;
                        *link = removed->next;
                        free(removed);
                        break;
                    }
                    link = &(*link)->next;
                }
            }
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            report_error(ctx, (ASTNode*)origin, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to record allocation lifetime metadata on every feasible path.");
            return 0u;
        }
        entry->identity = identity;
        entry->origin = origin;
        entry->function_depth = ctx->function_depth;
        entry->scope_depth = (uint32_t)(
            ctx->current_depth < 0 ? 0 : ctx->current_depth);
        entry->memory_domain = memory_domain;
        entry->next = path->allocations;
        path->allocations = entry;
    }
    return identity;
}

/* A typed area/zone parameter is an owning parameter. Its symbolic allocation
   belongs to the callee frame even though parameters are declared before the
   function body increments function_depth. */
static int semantic_is_area_zone_type_name(const char* type_name) {
    while (type_name && type_name[0] == '!') ++type_name;
    return type_name &&
        (strcmp(type_name, "area") == 0 || strcmp(type_name, "zone") == 0);
}

static int semantic_is_current_function_parameter(
    const SemanticContext* ctx, const ASTNode* node
) {
    const ASTNode* parameter;
    if (!ctx || !node) return 0;
    for (parameter = ctx->validating_function_parameters; parameter;
         parameter = parameter->next)
        if (parameter == node) return 1;
    return 0;
}

static uint64_t semantic_register_owned_parameter_allocation(
    SemanticContext* ctx, Slot* parameter_slot, ASTNode* parameter_node
) {
    AllocationPathState* path;
    uint64_t identity;
    if (!ctx || !parameter_slot || !parameter_node) return 0u;
    identity = semantic_register_allocation(
        ctx, parameter_node,
        semantic_memory_domain_from_type_name(parameter_slot->type_name));
    if (identity == 0u) return 0u;
    parameter_slot->allocation_identity = identity;
    parameter_slot->allocation_is_base = 1u;
    parameter_slot->function_depth = ctx->function_depth;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* allocation;
        for (allocation = path->allocations; allocation;
             allocation = allocation->next) {
            if (allocation->identity == identity) {
                allocation->function_depth = ctx->function_depth;
                break;
            }
        }
    }
    return identity;
}

/* Transfer is not release: remove the allocation from the caller's feasible
   states without recording a free event. Validate all paths before mutation. */
static int semantic_transfer_allocation(
    SemanticContext* ctx, uint64_t identity
) {
    AllocationPathState* path;
    if (!ctx || identity == 0u || !ctx->allocation_paths) return 0;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* allocation;
        for (allocation = path->allocations; allocation;
             allocation = allocation->next)
            if (allocation->identity == identity) break;
        if (!allocation) return 0;
    }
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation** link = &path->allocations;
        while (*link && (*link)->identity != identity)
            link = &(*link)->next;
        if (*link) {
            ActiveAllocation* removed = *link;
            *link = removed->next;
            free(removed);
        }
    }
    return 1;
}

static int semantic_pipe_source_is_argument(
    const ASTNode* source, const ASTNode* call_expression
) {
    const ASTNode* argument;
    const char* source_name;
    if (!source || source->type != AST_IDENTIFIER ||
        !call_expression || call_expression->type != AST_FUNC_CALL)
        return 0;
    {
        unsigned int matches = 0u;
        source_name = ((const ASTIdentifier*)source)->name;
        if (!source_name) return 0;
        for (argument = ((const ASTCall*)call_expression)->args;
             argument; argument = argument->next) {
            const ASTNode* value = argument;
            if (argument->type == AST_NAMED_ARG)
                value = ((const ASTNamedArg*)argument)->value;
            if (value && value->type == AST_IDENTIFIER &&
                ((const ASTIdentifier*)value)->name &&
                strcmp(source_name, ((const ASTIdentifier*)value)->name) == 0)
                ++matches;
        }
        return matches == 1u;
    }
}

static int semantic_release_allocation(
    SemanticContext* ctx, uint64_t identity, const ASTNode* release_origin
) {
    AllocationPathState* path;
    ReleasedAllocation* pending = NULL;
    ReleasedAllocation* pending_tail = NULL;
    if (!ctx || identity == 0u || !ctx->allocation_paths) return 0;
    /* Validate and stage every release event before mutating any feasible path. */
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation* current;
        ReleasedAllocation* event;
        for (current = path->allocations; current; current = current->next)
            if (current->identity == identity) break;
        if (!current) {
            semantic_released_allocations_destroy(pending);
            return 0;
        }
        event = (ReleasedAllocation*)semantic_callocate(ctx, 1u, sizeof(*event));
        if (!event) {
            semantic_released_allocations_destroy(pending);
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
        event->identity = identity;
        event->origin = release_origin;
        event->function_depth = current->function_depth;
        event->allocation_scope_depth = current->scope_depth;
        if (pending_tail) pending_tail->next = event;
        else pending = event;
        pending_tail = event;
    }
    /* Commit the staged release event and remove the active generation on
       every path. No allocation can fail after this point. */
    for (path = ctx->allocation_paths; path; path = path->next) {
        ReleasedAllocation* event = pending;
        ActiveAllocation** link = &path->allocations;
        pending = pending->next;
        event->next = path->releases;
        path->releases = event;
        while (*link) {
            ActiveAllocation* current = *link;
            if (current->identity == identity) {
                *link = current->next;
                free(current);
                break;
            }
            link = &current->next;
        }
    }
    return 1;
}

static void semantic_release_all_allocations(SemanticContext* ctx) {
    if (!ctx) return;
    semantic_allocation_paths_destroy(ctx->allocation_paths);
    ctx->allocation_paths = NULL;
}

static void semantic_check_scope_allocations_closed(
    SemanticContext* ctx, uint32_t scope_depth, int explicitly_halted
) {
    const AllocationPathState* path;
    if (!ctx || explicitly_halted) return;
    for (path = ctx->allocation_paths; path; path = path->next) {
        const ActiveAllocation* current;
        for (current = path->allocations; current; current = current->next) {
            const AllocationPathState* prior_path;
            int reported = 0;
            if (current->scope_depth != scope_depth ||
                current->function_depth != ctx->function_depth) continue;
            for (prior_path = ctx->allocation_paths;
                 prior_path != path && !reported;
                 prior_path = prior_path->next) {
                const ActiveAllocation* prior;
                for (prior = prior_path->allocations; prior; prior = prior->next)
                    if (prior->identity == current->identity) {
                        reported = 1;
                        break;
                    }
            }
            if (!reported) {
                report_issue(ctx, (ASTNode*)current->origin,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Allocation leaves its owning scope without an explicit release on at least one feasible control-flow path.",
                    "Use release(addr(value)) / free(value), or terminate the owning table with ?; or }?; on every path.",
                    "Each feasible path is checked independently; a release on another path does not close this allocation here.",
                    0, 0);
            }
        }
    }
}

static void semantic_release_scope_allocations(
    SemanticContext* ctx, uint32_t scope_depth
) {
    AllocationPathState* path;
    if (!ctx) return;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation** link = &path->allocations;
        while (*link) {
            ActiveAllocation* current = *link;
            if (current->scope_depth == scope_depth) {
                *link = current->next;
                free(current);
            } else link = &current->next;
        }
    }
}

static void semantic_check_function_allocations_closed(
    SemanticContext* ctx, uint32_t function_depth
) {
    const AllocationPathState* path;
    if (!ctx) return;
    for (path = ctx->allocation_paths; path; path = path->next) {
        const ActiveAllocation* current;
        for (current = path->allocations; current; current = current->next) {
            const AllocationPathState* prior_path;
            int reported = 0;
            if (current->function_depth != function_depth) continue;
            for (prior_path = ctx->allocation_paths;
                 prior_path != path && !reported;
                 prior_path = prior_path->next) {
                const ActiveAllocation* prior;
                for (prior = prior_path->allocations; prior; prior = prior->next)
                    if (prior->identity == current->identity) {
                        reported = 1;
                        break;
                    }
            }
            if (!reported) {
                report_issue(ctx, (ASTNode*)current->origin,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "Function exits while an allocation remains live on at least one feasible control-flow path.",
                    "Release the allocation before every ret path, or transfer it through an explicitly supported ownership contract.",
                    "A return path cannot rely on a later statement to close this allocation.",
                    0, 0);
            }
        }
    }
}

static void semantic_release_function_allocations(
    SemanticContext* ctx, uint32_t function_depth
) {
    AllocationPathState* path;
    if (!ctx) return;
    for (path = ctx->allocation_paths; path; path = path->next) {
        ActiveAllocation** link = &path->allocations;
        ReleasedAllocation** release_link = &path->releases;
        while (*link) {
            ActiveAllocation* current = *link;
            if (current->function_depth == function_depth) {
                *link = current->next;
                free(current);
            } else link = &current->next;
        }
        while (*release_link) {
            ReleasedAllocation* current = *release_link;
            if (current->function_depth == function_depth) {
                *release_link = current->next;
                free(current);
            } else release_link = &current->next;
        }
    }
}

static void semantic_release_execution_allocations(SemanticContext* ctx) {
    AllocationPathState* path;
    if (!ctx) return;
    /* A named thread block is a separate payload context even though its
       semantic walk shares the enclosing function depth. Halt must clean all
       payload-local scopes without releasing the caller's allocations. */
    if (ctx->thread_block_depth != 0u && ctx->active_thread_block &&
        ctx->lambda_depth == 0u) {
        const uint32_t base_depth =
            ctx->active_thread_block->capture_base_depth;
        for (path = ctx->allocation_paths; path; path = path->next) {
            ActiveAllocation** allocation_link = &path->allocations;
            ReleasedAllocation** release_link = &path->releases;
            while (*allocation_link) {
                ActiveAllocation* current = *allocation_link;
                if (current->function_depth == (uint32_t)ctx->function_depth &&
                    current->scope_depth > base_depth) {
                    *allocation_link = current->next;
                    free(current);
                } else {
                    allocation_link = &current->next;
                }
            }
            while (*release_link) {
                ReleasedAllocation* current = *release_link;
                if (current->function_depth == (uint32_t)ctx->function_depth &&
                    current->allocation_scope_depth > base_depth) {
                    *release_link = current->next;
                    free(current);
                } else {
                    release_link = &current->next;
                }
            }
        }
        return;
    }
    semantic_release_function_allocations(
        ctx, (uint32_t)ctx->function_depth);
}

static int semantic_expression_is_pointer_like(
    SemanticContext* ctx, ASTNode* expression
) {
    const char* type_name = expression ? get_expr_type(ctx, expression) : NULL;
    return type_name &&
        (semantic_is_raw_pointer_type_name(type_name) ||
         semantic_is_reference_type_name(type_name) ||
         strcmp(type_name, "area") == 0 ||
         strcmp(type_name, "zone") == 0);
}

static uint64_t semantic_expression_allocation_identity_depth(
    SemanticContext* ctx, ASTNode* expression, unsigned int depth,
    int address_context
) {
    Slot* slot;
    if (!ctx || !expression || depth > 64u) return 0u;
    if (expression->type == AST_IDENTIFIER) {
        if (address_context == 1) return 0u; /* &identifier addresses the handle variable itself. */
        slot = find_slot(ctx, ((ASTIdentifier*)expression)->name);
        return slot ? slot->allocation_identity : 0u;
    }
    {
        uint64_t direct = semantic_find_allocation_expression_identity(ctx, expression);
        if (direct != 0u) return direct;
    }
    switch (expression->type) {
        case AST_ADDR: {
            ASTNode* argument = semantic_intrinsic_argument_value(
                ((ASTCall*)expression)->args);
            return semantic_expression_allocation_identity_depth(
                ctx, argument, depth + 1u, 2);
        }
        case AST_RELOCATE:
            return semantic_expression_allocation_identity_depth(
                ctx, ((ASTRelocate*)expression)->target, depth + 1u, 0);
        case AST_ASSIGNMENT:
            /* Assignment expressions yield the assigned RHS value. Preserve
               its allocation identity for call/return escape validation. */
            return semantic_expression_allocation_identity_depth(
                ctx, ((ASTBinaryExpr*)expression)->right, depth + 1u, 0);
        case AST_FREE:
        case AST_LEN:
        case AST_AREA:
        case AST_ZONE:
            return 0u;
        case AST_UNARY_EXPR: {
            ASTUnaryExpr* unary = (ASTUnaryExpr*)expression;
            if (unary->op == TOKEN_BIT_AND ||
                unary->op == TOKEN_BORROW_MUT)
                return semantic_expression_allocation_identity_depth(
                    ctx, unary->operand, depth + 1u, 1);
            if (unary->op == TOKEN_PLUS)
                return semantic_expression_allocation_identity_depth(
                    ctx, unary->operand, depth + 1u, 0);
            if (unary->op != TOKEN_NOT && unary->op != TOKEN_STAR) {
                uint64_t operand_identity =
                    semantic_expression_allocation_identity_depth(
                        ctx, unary->operand, depth + 1u, 0);
                if (operand_identity != 0u) {
                    report_error(ctx, expression, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Unsupported unary transformation of an allocation-derived address; lifetime provenance cannot be proven.");
                }
                return 0u;
            }
            if (unary->op == TOKEN_STAR &&
                (address_context ||
                 semantic_expression_is_pointer_like(ctx, expression))) {
                if (unary->operand && unary->operand->type == AST_IDENTIFIER) {
                    Slot* pointer_slot = find_slot(
                        ctx, ((ASTIdentifier*)unary->operand)->name);
                    uint64_t referenced_identity = 0u;
                    if (pointer_slot) {
                        const BorrowOrigin* origin;
                        if (pointer_slot->allocation_identity != 0u)
                            return pointer_slot->allocation_identity;
                        if (pointer_slot->borrow_origin &&
                            pointer_slot->borrow_origin->allocation_identity != 0u)
                            referenced_identity =
                                pointer_slot->borrow_origin->allocation_identity;
                        for (origin = pointer_slot->borrow_origins;
                             origin; origin = origin->next) {
                            uint64_t candidate = origin->owner
                                ? origin->owner->allocation_identity : 0u;
                            if (candidate == 0u) continue;
                            if (referenced_identity != 0u &&
                                referenced_identity != candidate) {
                                report_error(ctx, expression,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Dereference has multiple possible allocation owners; lifetime provenance is ambiguous.");
                                return 0u;
                            }
                            referenced_identity = candidate;
                        }
                        if (referenced_identity != 0u)
                            return referenced_identity;
                    }
                }
                return semantic_expression_allocation_identity_depth(
                    ctx, unary->operand, depth + 1u, 0);
            }
            return 0u;
        }
        case AST_MEMBER_ACCESS:
            if (address_context ||
                semantic_expression_is_pointer_like(ctx, expression))
                return semantic_expression_allocation_identity_depth(
                    ctx, ((ASTMemberAccess*)expression)->object,
                    depth + 1u, address_context ? 2 : 0);
            return 0u;
        case AST_INDEX_ACCESS:
            if (address_context ||
                semantic_expression_is_pointer_like(ctx, expression))
                return semantic_expression_allocation_identity_depth(
                    ctx, ((ASTIndexAccess*)expression)->target,
                    depth + 1u, address_context ? 2 : 0);
            return 0u;
        case AST_CAST: {
            const char* cast_type = get_expr_type(ctx, expression);
            uint64_t source_identity =
                semantic_expression_allocation_identity_depth(
                    ctx, ((ASTCast*)expression)->value, depth + 1u, 0);
            if (source_identity == 0u) return 0u;
            if (semantic_expression_is_pointer_like(ctx, expression) ||
                semantic_is_integer_or_address_type(ctx, cast_type))
                return source_identity;
            if (cast_type && strcmp(cast_type, "bool") == 0) return 0u;
            report_error(ctx, expression, ERR_SEMANTIC_TYPE_MISMATCH,
                "Cast would erase allocation-address provenance; this conversion is not permitted while lifetime tracking is active.");
            return 0u;
        }
        case AST_BINARY_EXPR: {
            ASTBinaryExpr* binary = (ASTBinaryExpr*)expression;
            uint64_t left;
            uint64_t right;
            left = semantic_expression_allocation_identity_depth(
                ctx, binary->left, depth + 1u, 0);
            right = semantic_expression_allocation_identity_depth(
                ctx, binary->right, depth + 1u, 0);
            if (binary->op != TOKEN_PLUS && binary->op != TOKEN_MINUS) {
                const char* result_type = get_expr_type(ctx, expression);
                if (left == 0u && right == 0u) return 0u;
                if (result_type && strcmp(result_type, "bool") == 0)
                    return 0u;
                report_error(ctx, expression, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Unsupported arithmetic/bitwise transformation of an allocation-derived address; lifetime provenance cannot be proven.");
                return 0u;
            }
            if (left != 0u && right != 0u && left != right) {
                report_error(ctx, expression, ERR_SEMANTIC_TYPE_MISMATCH,
                    binary->op == TOKEN_MINUS
                        ? "Pointer subtraction combines different allocation identities; the distance is not defined within one allocation."
                        : "Pointer expression combines different allocation identities; its lifetime provenance is ambiguous.");
                return 0u;
            }
            /* Subtracting pointers within one allocation produces a numeric
               distance, not an alias. Cross-allocation subtraction is rejected
               above instead of silently erasing both identities. */
            if (binary->op == TOKEN_MINUS && left != 0u && right != 0u)
                return 0u;
            if (left == 0u && right != 0u &&
                binary->op == TOKEN_MINUS) {
                report_error(ctx, expression, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Integer-minus-pointer arithmetic is not a valid allocation-preserving operation.");
                return 0u;
            }
            return left != 0u ? left : right;
        }
        default:
            return 0u;
    }
}

static uint64_t semantic_expression_allocation_identity(
    SemanticContext* ctx, ASTNode* expression
) {
    return semantic_expression_allocation_identity_depth(ctx, expression, 0u, 0);
}

static int semantic_expression_contains_allocation_handle_depth(
    SemanticContext* ctx, const ASTNode* expression, unsigned int depth
) {
    const ASTNode* current;
    if (!ctx || !expression) return 0;
    if (depth > 64u) return 1;
    switch (expression->type) {
        case AST_AREA:
        case AST_ZONE:
            /* A fresh allocation expression is allocation-derived even before
               the call-argument walk registers its active identity. */
            return 1;
        case AST_ADDR: {
            ASTNode* argument = semantic_intrinsic_argument_value(
                ((const ASTCall*)expression)->args);
            return semantic_expression_contains_allocation_handle_depth(
                ctx, argument, depth + 1u);
        }
        case AST_ARRAY_LITERAL:
            for (current = ((const ASTArrayLiteral*)expression)->elements;
                 current; current = current->next) {
                if (semantic_expression_contains_allocation_handle_depth(
                        ctx, current, depth + 1u)) return 1;
            }
            return 0;
        case AST_TUPLE:
            for (current = ((const ASTTuple*)expression)->elements;
                 current; current = current->next) {
                if (semantic_expression_contains_allocation_handle_depth(
                        ctx, current, depth + 1u)) return 1;
            }
            return 0;
        case AST_STRUCT_LITERAL:
            for (current = ((const ASTStructLiteral*)expression)->fields;
                 current; current = current->next) {
                if (current->type == AST_STRUCT_FIELD_INIT &&
                    semantic_expression_contains_allocation_handle_depth(
                        ctx, ((const ASTStructFieldInit*)current)->value,
                        depth + 1u)) return 1;
            }
            return 0;
        case AST_NAMED_ARG:
            return semantic_expression_contains_allocation_handle_depth(
                ctx, ((const ASTNamedArg*)expression)->value, depth + 1u);
        case AST_RELOCATE:
            return semantic_expression_contains_allocation_handle_depth(
                ctx, ((const ASTRelocate*)expression)->source, depth + 1u);
        case AST_CAST:
            /* Allocation identity survives explicit pointer casts in the
               Semantic provenance model; do not erase it at storage checks. */
            return semantic_expression_contains_allocation_handle_depth(
                ctx, ((const ASTCast*)expression)->value, depth + 1u);
        default:
            return semantic_expression_allocation_identity(
                ctx, (ASTNode*)expression) != 0u;
    }
}

static int semantic_expression_contains_allocation_handle(
    SemanticContext* ctx, const ASTNode* expression
) {
    return semantic_expression_contains_allocation_handle_depth(
        ctx, expression, 0u);
}

static int semantic_expression_allocation_is_base_depth(
    SemanticContext* ctx, ASTNode* expression, unsigned int depth
) {
    Slot* slot;
    if (!ctx || !expression || depth > 64u) return 0;
    if (expression->type == AST_IDENTIFIER) {
        slot = find_slot(ctx, ((ASTIdentifier*)expression)->name);
        return slot && slot->allocation_identity != 0u &&
            slot->allocation_is_base;
    }
    if (expression->type == AST_AREA || expression->type == AST_ZONE)
        return semantic_find_allocation_expression_identity(ctx, expression) != 0u;
    if (expression->type == AST_ADDR) {
        ASTNode* argument = semantic_intrinsic_argument_value(
            ((ASTCall*)expression)->args);
        if (argument && argument->type == AST_UNARY_EXPR &&
            ((ASTUnaryExpr*)argument)->op == TOKEN_STAR)
            return semantic_expression_allocation_is_base_depth(
                ctx, ((ASTUnaryExpr*)argument)->operand, depth + 1u);
        return semantic_expression_allocation_is_base_depth(
            ctx, argument, depth + 1u);
    }
    if (expression->type == AST_RELOCATE)
        return semantic_expression_allocation_is_base_depth(
            ctx, ((ASTRelocate*)expression)->target, depth + 1u);
    if (expression->type == AST_ASSIGNMENT)
        return semantic_expression_allocation_is_base_depth(
            ctx, ((ASTBinaryExpr*)expression)->right, depth + 1u);
    if (expression->type == AST_CAST)
        return semantic_expression_allocation_is_base_depth(
            ctx, ((ASTCast*)expression)->value, depth + 1u);
    if (expression->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* unary = (ASTUnaryExpr*)expression;
        if (unary->op == TOKEN_BIT_AND && unary->operand &&
            unary->operand->type == AST_UNARY_EXPR &&
            ((ASTUnaryExpr*)unary->operand)->op == TOKEN_STAR)
            return semantic_expression_allocation_is_base_depth(
                ctx, ((ASTUnaryExpr*)unary->operand)->operand, depth + 1u);
        if (unary->op == TOKEN_STAR && unary->operand &&
            unary->operand->type == AST_IDENTIFIER) {
            const BorrowOrigin* origin;
            uint64_t identity = 0u;
            slot = find_slot(ctx, ((ASTIdentifier*)unary->operand)->name);
            if (!slot) return 0;
            /* Dereferencing an allocation pointer loads a value from memory;
               that value is not automatically the allocation's base handle. */
            if (slot->allocation_identity != 0u &&
                !slot->borrow_origin && !slot->borrow_origins)
                return 0;
            if (slot->borrow_origin &&
                slot->borrow_origin->allocation_identity != 0u)
                identity = slot->borrow_origin->allocation_identity;
            for (origin = slot->borrow_origins; origin; origin = origin->next) {
                uint64_t candidate = origin->owner
                    ? origin->owner->allocation_identity : 0u;
                if (candidate == 0u) continue;
                if (identity != 0u && identity != candidate) return 0;
                identity = candidate;
                if (!origin->owner->allocation_is_base) return 0;
            }
            if (identity == 0u) return 0;
            if (slot->borrow_origin &&
                slot->borrow_origin->allocation_identity == identity)
                return slot->borrow_origin->allocation_is_base;
            return 1;
        }
    }
    return 0;
}

static int semantic_expression_allocation_is_base(
    SemanticContext* ctx, ASTNode* expression
) {
    return semantic_expression_allocation_is_base_depth(ctx, expression, 0u);
}

static void semantic_validate_allocation_intrinsic(
    SemanticContext* ctx, ASTNode* node
) {
    ASTCall* call = (ASTCall*)node;
    size_t count = semantic_intrinsic_argument_count(call);
    ASTNode* argument = semantic_intrinsic_argument_value(call->args);
    const char* argument_type = argument ? get_expr_type(ctx, argument) : NULL;
    if (count != 1u) {
        char message[160];
        const char* name = node->type == AST_AREA ? "area" :
            node->type == AST_ZONE ? "zone" : "free";
        (void)snprintf(message, sizeof(message),
            "%s() expects exactly one argument; received %llu.",
            name, (unsigned long long)count);
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return;
    }
    if (node->type == AST_AREA || node->type == AST_ZONE) {
        const char* name = node->type == AST_AREA ? "area" : "zone";
        int64_t constant_size;
        if (argument_type && strcmp(argument_type, "any") != 0 &&
            !semantic_is_integer_value_type(ctx, argument_type)) {
            char message[256];
            (void)snprintf(message, sizeof(message),
                "%s() size must have an integer type; got '%s'.",
                name, argument_type);
            report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH, message);
        } else if (semantic_eval_integer_constant(argument, &constant_size) &&
                   constant_size <= 0) {
            char message[192];
            (void)snprintf(message, sizeof(message),
                "%s() size must be greater than zero; got %lld.",
                name, (long long)constant_size);
            report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH, message);
        }
    } else if (argument_type && strcmp(argument_type, "any") != 0 &&
               strcmp(argument_type, "area") != 0 &&
               strcmp(argument_type, "zone") != 0 &&
               !semantic_is_integer_or_address_type(ctx, argument_type)) {
        char message[256];
        (void)snprintf(message, sizeof(message),
            "free() requires an area/zone handle or address value; got '%s'.",
            argument_type);
        report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
}

static Slot* semantic_enum_slot_from_type_expr(
    SemanticContext* ctx, ASTNode* type_node, uint32_t depth
) {
    ASTTypeExpr* type;
    Slot* slot;
    if (!ctx || !type_node || type_node->type != AST_TYPE_EXPR ||
        depth > 32u) return NULL;
    type = (ASTTypeExpr*)type_node;
    if (type->kind == AST_TYPE_QUALIFIED)
        return semantic_enum_slot_from_type_expr(ctx, type->child, depth + 1u);
    if (type->kind != AST_TYPE_NAMED || !type->name || !type->name[0])
        return NULL;
    slot = find_slot(ctx, type->name);
    return slot && slot->kind == SLOT_ENUM ? slot : NULL;
}

/* Normalize the source spelling; hard-typed markers are not nominal identity. */
static Slot* semantic_enum_slot_from_type_name(
    SemanticContext* ctx, const char* type_name
) {
    Slot* slot;
    if (!ctx || !type_name || !*type_name) return NULL;
    while (*type_name == '!') ++type_name;
    if (!*type_name) return NULL;
    slot = find_slot(ctx, type_name);
    return slot && slot->kind == SLOT_ENUM ? slot : NULL;
}

static Slot* semantic_pattern_enum_slot(
    SemanticContext* ctx, const char* subject_type, ASTNode* subject
) {
    Slot* slot = NULL;
    if (!ctx) return NULL;

    /* Preserve nominal enum identity from the source type tree. The lowered
       representation string may expose only the enum's integer storage type. */
    if (subject && subject->type == AST_IDENTIFIER) {
        ASTIdentifier* identifier = (ASTIdentifier*)subject;
        Slot* value_slot = identifier->name
            ? find_slot(ctx, identifier->name) : NULL;
        if (value_slot && value_slot->declaration_node &&
            value_slot->declaration_node->type == AST_VAR_DECL) {
            ASTVarDecl* declaration =
                (ASTVarDecl*)value_slot->declaration_node;
            slot = semantic_enum_slot_from_type_expr(
                ctx, declaration->type_expr, 0u);

            if (slot) return slot;
            slot = semantic_enum_slot_from_type_name(
                ctx, declaration->type_name);

            if (slot) return slot;
        }
    } else if (subject && subject->type == AST_FUNC_CALL) {
        ASTCall* call = (ASTCall*)subject;
        if (call->callee && call->callee->type == AST_IDENTIFIER) {
            ASTIdentifier* identifier = (ASTIdentifier*)call->callee;
            Slot* function_slot = identifier->name
                ? find_slot(ctx, identifier->name) : NULL;
            if (function_slot && function_slot->declaration_node &&
                (function_slot->declaration_node->type == AST_FUNC_DECL ||
                 function_slot->declaration_node->type == AST_EXTERN_DECL)) {
                ASTFuncDecl* declaration =
                    (ASTFuncDecl*)function_slot->declaration_node;
                slot = semantic_enum_slot_from_type_expr(
                    ctx, declaration->return_type_expr, 0u);
                if (slot) return slot;
                slot = semantic_enum_slot_from_type_name(
                    ctx, declaration->return_type);
                if (slot) return slot;
            }
        } else if (call->callee &&
                   call->callee->type == AST_MEMBER_ACCESS) {
            ASTMemberAccess* access = (ASTMemberAccess*)call->callee;
            if (access->object &&
                access->object->type == AST_IDENTIFIER) {
                ASTIdentifier* identifier = (ASTIdentifier*)access->object;
                slot = identifier->name ? find_slot(ctx, identifier->name) : NULL;
                if (slot && slot->kind == SLOT_ENUM) return slot;
            }
        }
    }

    if (subject_type && subject_type[0]) {
        slot = semantic_enum_slot_from_type_name(ctx, subject_type);
        if (slot) return slot;
    }
    return NULL;
}

static ASTEnumVariant* semantic_find_enum_variant(
    Slot* enum_slot, const char* variant_name
) {
    ASTNode* current;
    const ASTEnumDecl* declaration;
    if (!enum_slot || !variant_name || !*variant_name ||
        !enum_slot->declaration_node ||
        enum_slot->declaration_node->type != AST_ENUM_DECL) return NULL;
    declaration = (const ASTEnumDecl*)enum_slot->declaration_node;
    for (current = declaration->variants; current; current = current->next) {
        ASTEnumVariant* variant;
        if (current->type != AST_ENUM_VARIANT) continue;
        variant = (ASTEnumVariant*)current;
        if (variant->name && strcmp(variant->name, variant_name) == 0)
            return variant;
    }
    return NULL;
}


/* Enum constructors use the type-qualified call form: Type.Variant(...). */
static int semantic_check_enum_constructor_call(
    SemanticContext* ctx, ASTNode* call_node, ASTCall* call
) {
    ASTMemberAccess* access;
    ASTIdentifier* type_identifier;
    Slot* enum_slot;
    ASTEnumVariant* variant;
    ASTNode* field_node;
    ASTNode* argument;
    unsigned int expected_count=0u, actual_count=0u;
    int named_arguments=0;
    if(!ctx || !call || !call->callee ||
       call->callee->type!=AST_MEMBER_ACCESS) return 0;
    access=(ASTMemberAccess*)call->callee;
    if(!access->object || access->object->type!=AST_IDENTIFIER ||
       !access->member_name) return 0;
    type_identifier=(ASTIdentifier*)access->object;
    if(!type_identifier->name) return 0;
    enum_slot=find_slot(ctx,type_identifier->name);
    if(!enum_slot || enum_slot->kind!=SLOT_ENUM) return 0;

    variant=semantic_find_enum_variant(enum_slot,access->member_name);
    if(!variant) {
        char message[256];
        (void)snprintf(message,sizeof(message),
            "Enum '%s' has no variant named '%s'.",
            enum_slot->name,access->member_name);
        report_error(ctx,call_node,ERR_SEMANTIC_TYPE_MISMATCH,message);
        return 1;
    }

    for(field_node=variant->data;field_node;field_node=field_node->next) {
        if(field_node->type==AST_VAR_DECL) ++expected_count;
    }
    for(argument=call->args;argument;argument=argument->next) {
        ++actual_count;
        if(argument->type==AST_NAMED_ARG) named_arguments=1;
    }
    if(actual_count!=expected_count) {
        char message[256];
        (void)snprintf(message,sizeof(message),
            "Enum constructor '%s.%s' expects %u payload argument(s), but got %u.",
            enum_slot->name,variant->name,expected_count,actual_count);
        report_error(ctx,call_node,ERR_SEMANTIC_ARG_COUNT,message);
    }

    if(named_arguments) {
        for(argument=call->args;argument;argument=argument->next) {
            ASTNamedArg* named;
            ASTNode* candidate;
            ASTVarDecl* matched_field=NULL;
            const char* actual_type;
            if(argument->type!=AST_NAMED_ARG) {
                report_error(ctx,argument,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Enum constructor arguments must be either all positional or all named.");
                continue;
            }
            named=(ASTNamedArg*)argument;
            if(!named->name || !named->value) {
                report_error(ctx,argument,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Enum constructor named argument requires a field name and value.");
                continue;
            }
            for(candidate=variant->data;candidate;candidate=candidate->next) {
                ASTVarDecl* field;
                if(candidate->type!=AST_VAR_DECL) continue;
                field=(ASTVarDecl*)candidate;
                if(field->name && strcmp(field->name,named->name)==0) {
                    matched_field=field;
                    break;
                }
            }
            if(!matched_field) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum variant '%s' has no payload field named '%s'.",
                    variant->name,named->name);
                report_error(ctx,argument,ERR_SEMANTIC_TYPE_MISMATCH,message);
                continue;
            }
            {
                ASTNode* previous_argument;
                for(previous_argument=call->args;previous_argument!=argument;
                    previous_argument=previous_argument->next) {
                    if(previous_argument->type==AST_NAMED_ARG &&
                       ((ASTNamedArg*)previous_argument)->name &&
                       strcmp(((ASTNamedArg*)previous_argument)->name,named->name)==0) {
                        report_error(ctx,argument,ERR_SEMANTIC_REDEFINED,
                            "Enum constructor payload field is supplied more than once.");
                        break;
                    }
                }
            }
            actual_type=get_expr_type(ctx,named->value);
            if(matched_field->type_name && actual_type &&
               !are_types_compatible(ctx, matched_field->type_name,actual_type)) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum payload '%s' expects '%s', but got '%s'.",
                    matched_field->name,matched_field->type_name,actual_type);
                report_error(ctx,named->value,ERR_SEMANTIC_ARG_TYPE,message);
            }
        }
        for(field_node=variant->data;field_node;field_node=field_node->next) {
            ASTVarDecl* required_field;
            ASTNode* supplied;
            int found=0;
            if(field_node->type!=AST_VAR_DECL) continue;
            required_field=(ASTVarDecl*)field_node;
            for(supplied=call->args;supplied;supplied=supplied->next) {
                if(supplied->type==AST_NAMED_ARG &&
                   ((ASTNamedArg*)supplied)->name && required_field->name &&
                   strcmp(((ASTNamedArg*)supplied)->name,required_field->name)==0) {
                    found=1;break;
                }
            }
            if(!found) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum constructor '%s.%s' is missing payload field '%s'.",
                    enum_slot->name,variant->name,
                    required_field->name ? required_field->name : "<unnamed>");
                report_error(ctx,call_node,ERR_SEMANTIC_ARG_COUNT,message);
            }
        }
    } else {
        ASTNode* field=variant->data;
        for(argument=call->args;argument;argument=argument->next) {
            ASTVarDecl* payload_field=NULL;
            const char* actual_type;
            while(field && field->type!=AST_VAR_DECL) field=field->next;
            if(!field) break;
            payload_field=(ASTVarDecl*)field;
            actual_type=get_expr_type(ctx,argument);
            if(payload_field->type_name && actual_type &&
               !are_types_compatible(ctx, payload_field->type_name,actual_type)) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum payload '%s' expects '%s', but got '%s'.",
                    payload_field->name ? payload_field->name : "<unnamed>",
                    payload_field->type_name,actual_type);
                report_error(ctx,argument,ERR_SEMANTIC_ARG_TYPE,message);
            }
            field=field->next;
        }
    }
    semantic_record_annotation(ctx,call->callee,enum_slot,enum_slot->name,
        SEMANTIC_RESULT_VALUE_FUNCTION_DESIGNATOR);
    semantic_record_annotation(ctx,call_node,enum_slot,enum_slot->name,
        SEMANTIC_RESULT_VALUE_RVALUE);
    return 1;
}

static void semantic_add_pattern_binding(
    SemanticContext* ctx, ASTNode* node, const char* name,
    const char* binding_type
) {
    Slot* existing;
    Slot* slot;
    if (!name || !name[0]) {
        report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
            "Pattern binding is missing its identifier.");
        return;
    }
    existing=find_slot(ctx,name);
    if(existing && existing->depth==ctx->current_depth) {
        report_error(ctx,node,ERR_SEMANTIC_REDEFINED,
            "Pattern binding is duplicated in the same arm.");
        return;
    }
    slot=add_slot(ctx,name,SLOT_VAR,0,
        binding_type && *binding_type ? binding_type : "any",
        node,1,0,0,0u);
    if (slot && slot->type_name) {
        slot->type_id = semantic_type_id(ctx,slot->type_name,0);
        if (ctx->result_enabled && slot->symbol_id != 0u &&
            slot->type_id != 0u) {
            SemanticResultStatus type_status =
                semantic_result_set_symbol_type(
                    &ctx->result,slot->symbol_id,slot->type_id);
            semantic_set_result_error(ctx,type_status);
        }
    }
    semantic_record_annotation(ctx,node,slot,
        slot ? slot->type_name : binding_type,
        SEMANTIC_RESULT_VALUE_LVALUE);
}

static const char* semantic_pattern_enum_variant_name(
    SemanticContext* ctx, ASTNode* pattern, const char* subject_type,
    ASTNode* subject
) {
    Slot* enum_slot = semantic_pattern_enum_slot(
        ctx, subject_type, subject);
    ASTNode* current;
    if(!enum_slot) return NULL;
    for(current=pattern;current;current=current->next) {
        if(current->type==AST_PATTERN_CONSTRUCTOR) {
            ASTPatternConstructor* constructor=(ASTPatternConstructor*)current;
            if(constructor->name &&
               semantic_find_enum_variant(enum_slot,constructor->name))
                return constructor->name;
        } else if(current->type==AST_PATTERN_BINDING) {
            ASTPatternBinding* binding=(ASTPatternBinding*)current;
            ASTEnumVariant* variant=binding->name
                ? semantic_find_enum_variant(enum_slot,binding->name) : NULL;
            if(variant && !variant->data) return binding->name;
        }
    }
    return NULL;
}

static int semantic_scan_arm_is_guarded(const ASTScanArm* arm) {
    return arm && arm->has_guard != 0;
}

static int semantic_pattern_is_enum_catch_all(
    Slot* enum_slot, ASTNode* pattern
) {
    ASTNode* current;
    if (!enum_slot || !pattern) return 0;
    for (current=pattern;current;current=current->next) {
        if (current->type==AST_PATTERN_BINDING) {
            ASTPatternBinding* binding=(ASTPatternBinding*)current;
            if (binding->name && binding->name[0] &&
                !semantic_find_enum_variant(enum_slot,binding->name))
                return 1;
        }
    }
    return 0;
}

static int semantic_check_enum_scan_coverage(
    SemanticContext* ctx, ASTScan* scan, const char* subject_type,
    ASTNode* subject
) {
    Slot* enum_slot=semantic_pattern_enum_slot(ctx,subject_type,subject);
    ASTNode* arm_node;
    ASTNode* prior;
    ASTNode* variant_node;
    int has_else=0;
    int has_catch_all=0;
    int exhaustive=1;
    int has_variant=0;
    if(!scan) return 0;
    for(arm_node=scan->arms;arm_node;arm_node=arm_node->next) {
        ASTScanArm* arm;
        if(arm_node->type!=AST_SCAN_ARM) continue;
        arm=(ASTScanArm*)arm_node;
        if(!arm->pattern) { has_else=1; continue; }
        if(!semantic_scan_arm_is_guarded(arm) &&
           semantic_pattern_is_enum_catch_all(enum_slot,arm->pattern))
            has_catch_all=1;
    }
    if(!enum_slot || !enum_slot->declaration_node ||
       enum_slot->declaration_node->type!=AST_ENUM_DECL) return 0;

    for(arm_node=scan->arms;arm_node;arm_node=arm_node->next) {
        ASTScanArm* arm;
        const char* current_name;
        if(arm_node->type!=AST_SCAN_ARM) continue;
        arm=(ASTScanArm*)arm_node;
        if(!arm->pattern || semantic_scan_arm_is_guarded(arm)) continue;
        current_name=semantic_pattern_enum_variant_name(
            ctx,arm->pattern,subject_type,subject);
        if(!current_name) continue;
        for(prior=scan->arms;prior && prior!=arm_node;prior=prior->next) {
            ASTScanArm* prior_arm;
            const char* prior_name;
            if(prior->type!=AST_SCAN_ARM) continue;
            prior_arm=(ASTScanArm*)prior;
            if(!prior_arm->pattern || semantic_scan_arm_is_guarded(prior_arm))
                continue;
            prior_name=semantic_pattern_enum_variant_name(
                ctx,prior_arm->pattern,subject_type,subject);
            if(prior_name && strcmp(prior_name,current_name)==0) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum variant '%s' is matched more than once in this scan.",
                    current_name);
                report_error(ctx,arm_node,ERR_SEMANTIC_REDEFINED,message);
                break;
            }
        }
    }

    if(has_else || has_catch_all) return 1;

    for(variant_node=((ASTEnumDecl*)enum_slot->declaration_node)->variants;
        variant_node;variant_node=variant_node->next) {
        ASTEnumVariant* variant;
        int covered=0;
        if(variant_node->type!=AST_ENUM_VARIANT) continue;
        variant=(ASTEnumVariant*)variant_node;
        if(!variant->name || !variant->name[0]) continue;
        has_variant=1;
        for(arm_node=scan->arms;arm_node;arm_node=arm_node->next) {
            ASTScanArm* arm;
            const char* matched;
            if(arm_node->type!=AST_SCAN_ARM) continue;
            arm=(ASTScanArm*)arm_node;
            if(!arm->pattern || semantic_scan_arm_is_guarded(arm)) continue;
            matched=semantic_pattern_enum_variant_name(
                ctx,arm->pattern,subject_type,subject);
            if(matched && strcmp(matched,variant->name)==0) {
                covered=1;
                break;
            }
        }
        if(!covered) {
            char message[256];
            exhaustive=0;
            (void)snprintf(message,sizeof(message),
                "Non-exhaustive scan for enum '%s': missing variant '%s' or an else arm.",
                enum_slot->name,variant->name);
            report_error(ctx,(ASTNode*)variant,ERR_SEMANTIC_TYPE_MISMATCH,message);
        }
    }
    return has_variant && exhaustive;
}

static void semantic_check_pattern_bindings(
    SemanticContext* ctx, ASTNode* pattern, const char* subject_type,
    ASTNode* subject
) {
    ASTNode* current;
    const char* binding_type = subject_type && *subject_type
        ? subject_type : "any";
    Slot* enum_slot = semantic_pattern_enum_slot(ctx,subject_type,subject);
    if (enum_slot && enum_slot->name) binding_type = enum_slot->name;
    for (current=pattern; current; current=current->next) {
        if (current->type==AST_PATTERN_BINDING) {
            ASTPatternBinding* binding=(ASTPatternBinding*)current;
            /* A bare enum variant is a tag match, not a new local variable. */
            if (enum_slot && binding->name) {
                ASTEnumVariant* bare_variant =
                    semantic_find_enum_variant(enum_slot,binding->name);
                if (bare_variant && !bare_variant->data) continue;
                if (bare_variant && bare_variant->data) {
                    char message[256];
                    (void)snprintf(message,sizeof(message),
                        "Enum variant '%s' carries payload and requires a constructor pattern.",
                        binding->name);
                    report_error(ctx,current,ERR_SEMANTIC_ARG_TYPE,message);
                    continue;
                }
            }
            semantic_add_pattern_binding(
                ctx,current,binding->name,binding_type);
        } else if (current->type==AST_PATTERN_CONSTRUCTOR) {
            ASTPatternConstructor* constructor=(ASTPatternConstructor*)current;
            ASTEnumVariant* variant;
            ASTNode* field_node;
            ASTNode* binding_node;
            if(!constructor->name || !constructor->name[0]) {
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Constructor pattern is missing its name.");
                continue;
            }
            if(!enum_slot) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Constructor pattern requires an enum subject; got '%s'.",
                    binding_type);
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,message);
                continue;
            }
            variant=semantic_find_enum_variant(enum_slot,constructor->name);
            if(!variant) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Enum '%s' has no variant named '%s'.",
                    enum_slot->name,constructor->name);
                report_error(ctx,current,ERR_SEMANTIC_UNKNOWN_TYPE,message);
                continue;
            }
            field_node=variant->data;
            binding_node=constructor->bindings;
            while(field_node && binding_node) {
                ASTVarDecl* field;
                ASTPatternBinding* binding;
                if(field_node->type!=AST_VAR_DECL) {
                    report_error(ctx,field_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Enum payload contains an invalid field declaration.");
                    field_node=field_node->next;
                    binding_node=binding_node->next;
                    continue;
                }
                if(binding_node->type!=AST_PATTERN_BINDING) {
                    report_error(ctx,binding_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Enum constructor payload patterns must be simple bindings.");
                    field_node=field_node->next;
                    binding_node=binding_node->next;
                    continue;
                }
                field=(ASTVarDecl*)field_node;
                binding=(ASTPatternBinding*)binding_node;
                semantic_add_pattern_binding(
                    ctx,binding_node,binding->name,
                    field->type_name && field->type_name[0]
                        ? field->type_name : "any");
                field_node=field_node->next;
                binding_node=binding_node->next;
            }
            if(field_node || binding_node) {
                char message[256];
                size_t expected=0u, actual=0u;
                ASTNode* item;
                for(item=variant->data;item;item=item->next) ++expected;
                for(item=constructor->bindings;item;item=item->next) ++actual;
                (void)snprintf(message,sizeof(message),
                    "Enum variant '%s' expects %lu payload binding(s), but pattern provides %lu.",
                    constructor->name,(unsigned long)expected,(unsigned long)actual);
                report_error(ctx,current,ERR_SEMANTIC_ARG_TYPE,message);
            }
        } else if(current->type==AST_LITERAL) {
            const char* literal_type=get_expr_type(ctx,current);
            if(subject_type && literal_type &&
               !are_types_compatible(ctx, subject_type,literal_type)) {
                char message[256];
                (void)snprintf(message,sizeof(message),
                    "Pattern literal type '%s' is incompatible with subject type '%s'.",
                    literal_type,subject_type);
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,message);
            }
        } else {
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "Pattern contains an unsupported AST node.");
        }
    }
}

static void semantic_register_rule_signature(
    SemanticContext* ctx, Slot* slot, ASTNode* params
) {
    ASTNode* current;
    int count=0,index=0;
    for(current=params;current;current=current->next) {
        if(count==INT_MAX) {
            semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
            return;
        }
        ++count;
    }
    if(!slot)return;
    slot->param_count=count;
    if(count==0)return;
    slot->param_types=(char**)semantic_callocate(ctx,(size_t)count,sizeof(char*));
    if(!slot->param_types) {
        semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
        return;
    }
    for(current=params;current;current=current->next,++index) {
        ASTVarDecl* parameter=(ASTVarDecl*)current;
        if(parameter->type_name) {
            slot->param_types[index]=semantic_duplicate(ctx,parameter->type_name);
            if(!slot->param_types[index]) {
                semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                return;
            }
        }
    }
}

static void semantic_register_rule_events(
    SemanticContext* ctx, Slot* slot, ASTNode* rules
) {
    ASTNode* rule;
    FieldInfo* tail;
    if(!slot)return;
    tail=slot->fields;
    while(tail && tail->next)tail=tail->next;
    for(rule=rules;rule;rule=rule->next) {
        ASTNode* action=NULL;
        FieldInfo* field;
        if(rule->type==AST_RULE_TRIGGER)
            action=((ASTRuleTrigger*)rule)->action;
        if(!action || action->type!=AST_IDENTIFIER)continue;
        {
            const char* name=((ASTIdentifier*)action)->name;
            FieldInfo* existing;
            int duplicate=0;
            for(existing=slot->fields;existing;existing=existing->next)
                if(existing->name && name && strcmp(existing->name,name)==0)
                    duplicate=1;
            if(duplicate) {
                report_error(ctx,rule,ERR_SEMANTIC_REDEFINED,
                    "Ruleset contains a duplicate trigger event name.");
                continue;
            }
            field=(FieldInfo*)semantic_callocate(ctx,1u,sizeof(*field));
            if(!field) {
                semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                return;
            }
            field->name=semantic_duplicate(ctx,name);
            if(!field->name) {
                free(field);
                semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                return;
            }
            if(tail)tail->next=field;else slot->fields=field;
            tail=field;
        }
    }
}

static int semantic_rule_has_event(const Slot* slot, const char* event_name) {
    const FieldInfo* field;
    if(!slot || !event_name)return 0;
    for(field=slot->fields;field;field=field->next)
        if(field->name && strcmp(field->name,event_name)==0)return 1;
    return 0;
}

static void semantic_check_rule_arguments(
    SemanticContext* ctx, ASTNode* node, const char* name,
    ASTNode* args, Slot* slot
) {
    ASTNode* arg;
    int count=0,index=0;
    if(args) semantic_check(ctx,args);
    for(arg=args;arg;arg=arg->next) {
        if(count<INT_MAX)++count;
    }
    if(!slot) {
        char message[256];
        snprintf(message,sizeof(message),"Unknown ruleset '%s'.",name?name:"");
        report_error(ctx,node,ERR_SEMANTIC_UNDEFINED,message);
        return;
    }
    if(slot->kind!=SLOT_FUNC) {
        report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
            "Applied ruleset name does not refer to a callable ruleset.");
        return;
    }
    if(count!=slot->param_count) {
        char message[256];
        snprintf(message,sizeof(message),
            "Ruleset '%s' expects %d argument(s), got %d.",
            name?name:"",slot->param_count,count);
        report_error(ctx,node,ERR_SEMANTIC_ARG_COUNT,message);
    }
    for(arg=args;arg && slot->param_types && index<slot->param_count;
        arg=arg->next,++index) {
        const char* actual=get_expr_type(ctx,arg);
        const char* expected=slot->param_types[index];
        if(actual && expected && !are_types_compatible(ctx, expected,actual)) {
            report_error(ctx,arg,ERR_SEMANTIC_ARG_TYPE,
                "Ruleset argument type does not match its parameter type.");
        }
    }
}

static void semantic_validate_array_initializer(
    SemanticContext* ctx,
    ASTNode* initializer,
    const ASTNode* dimension,
    const char* element_type
) {
    ASTNode* item;
    size_t count = 0u;
    if (!ctx || !dimension) return;
    if (!initializer || initializer->type != AST_ARRAY_LITERAL) {
        report_error(ctx, initializer ? initializer : (ASTNode*)dimension,
            ERR_SEMANTIC_TYPE_MISMATCH,
            "Array initializer nesting does not match the declared dimensions.");
        return;
    }
    for (item = ((ASTArrayLiteral*)initializer)->elements; item; item = item->next)
        ++count;
    if (dimension->type == AST_ARRAY_DIMENSION &&
        ((const ASTArrayDimension*)dimension)->length) {
        uint64_t expected_length = 0u;
        const ASTNode* length_node = ((const ASTArrayDimension*)dimension)->length;
        if (semantic_array_dimension_value(length_node, &expected_length) &&
            (uint64_t)count != expected_length) {
            report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
                "Array initializer length does not match its fixed dimension.");
        }
    }
    for (item = ((ASTArrayLiteral*)initializer)->elements; item; item = item->next) {
        if (dimension->next) {
            semantic_validate_array_initializer(ctx, item, dimension->next,
                element_type);
        } else if (item->type == AST_ARRAY_LITERAL) {
            report_error(ctx, item, ERR_SEMANTIC_TYPE_MISMATCH,
                "Array initializer has more dimensions than declared.");
        } else if (element_type) {
            const char* actual_type = get_expr_type(ctx, item);
            if (actual_type && !are_types_compatible(ctx, element_type, actual_type)) {
                report_error(ctx, item, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array initializer element does not match the declared element type.");
            }
        }
    }
}

static Slot* semantic_find_slot_by_declaration(
    SemanticContext* ctx, const ASTNode* declaration
) {
    Slot* slot = ctx ? ctx->head : NULL;
    while (slot) {
        if (slot->declaration_node == declaration) return slot;
        slot = slot->next;
    }
    return NULL;
}
static int semantic_populate_function_signature(
    SemanticContext* ctx, Slot* function_slot, ASTFuncDecl* function
) {
    int parameter_count = 0;
    int required_parameter_count = 0;
    int saw_default_parameter = 0;
    ASTNode* parameter;
    if (!ctx || !function_slot || !function) return 0;
    if (function_slot->param_count != 0 || function_slot->param_types ||
        function_slot->is_variadic) return 1;

    for (parameter = function->params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VARIADIC_PARAM) {
            if (parameter->next) {
                report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Variadic parameter must be the final function parameter.");
            }
            function_slot->is_variadic = 1;
        } else if (parameter->type == AST_VAR_DECL) {
            ASTVarDecl* variable = (ASTVarDecl*)parameter;
            ++parameter_count;
            if (variable->initializer) {
                saw_default_parameter = 1;
            } else if (saw_default_parameter) {
                report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Required parameters cannot follow parameters with default values.");
            } else {
                ++required_parameter_count;
            }
        } else {
            semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
            return 0;
        }
    }
    function_slot->param_count = parameter_count;
    function_slot->required_param_count = required_parameter_count;
    if (parameter_count == 0) return 1;

    function_slot->param_types = (char**)semantic_callocate(
        ctx, (size_t)parameter_count, sizeof(char*));
    if (!function_slot->param_types) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }

    parameter = function->params;
    {
        int index = 0;
        while (parameter) {
            if (parameter->type == AST_VARIADIC_PARAM) {
                parameter = parameter->next;
                continue;
            }
            {
                ASTVarDecl* variable = (ASTVarDecl*)parameter;
                if (variable->type_name || (variable->inline_type &&
                    variable->inline_type->type == AST_ARRAY_TYPE)) {
                    if (variable->inline_type &&
                        variable->inline_type->type == AST_ARRAY_TYPE) {
                        char array_signature[256];
                        if (!semantic_format_array_signature(
                            variable, array_signature, sizeof(array_signature))) {
                            semantic_set_result_error(
                                ctx, SEMANTIC_RESULT_INVALID_DATA);
                            return 0;
                        }
                        function_slot->param_types[index] =
                            semantic_duplicate(ctx, array_signature);
                    } else {
                        function_slot->param_types[index] =
                            semantic_duplicate(ctx, variable->type_name);
                    }
                    if (!function_slot->param_types[index]) {
                        semantic_set_result_error(
                            ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                        return 0;
                    }
                } else if (variable->initializer) {
                    const char* inferred_parameter_type =
                        get_expr_type(ctx, variable->initializer);
                    if (inferred_parameter_type && *inferred_parameter_type) {
                        function_slot->param_types[index] =
                            semantic_duplicate(ctx, inferred_parameter_type);
                        if (!function_slot->param_types[index]) {
                            semantic_set_result_error(
                                ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                            return 0;
                        }
                    }
                }
                ++index;
            }
            parameter = parameter->next;
        }
    }
    return 1;
}

static void semantic_predeclare_group_callables(
    SemanticContext* ctx, ASTGroupDecl* group, Slot* receiver_slot
) {
    ASTNode* member;
    if (!ctx || !group) return;

    for (member = group->members; member; member = member->next) {
        ASTNode* implementation_node = NULL;
        ASTFuncDecl* implementation;
        const char* implementation_name = NULL;
        Slot* function_slot;
        Slot* existing;
        int is_method_alias = 0;

        if (member->type == AST_METHOD) {
            ASTMethod* method = (ASTMethod*)member;
            implementation_node = method->implementation;
            implementation_name = method->public_name;
            is_method_alias = 1;
        } else if (member->type == AST_FUNC_DECL ||
                   member->type == AST_EXTERN_DECL) {
            /* Direct Group functions are static API members under their own names. */
            implementation_node = member;
        } else {
            continue;
        }
        if (!implementation_node ||
            (implementation_node->type != AST_FUNC_DECL &&
             implementation_node->type != AST_EXTERN_DECL)) continue;
        implementation = (ASTFuncDecl*)implementation_node;
        if (implementation->name && *implementation->name)
            implementation_name = implementation->name;
        if (!implementation_name || !*implementation_name) continue;

        existing = find_slot(ctx, implementation_name);
        if (existing && existing->declaration_node == implementation_node &&
            existing->kind == SLOT_FUNC) {
            function_slot = existing;
        } else if (existing &&
            (existing->depth == ctx->current_depth ||
             (existing->kind == SLOT_FUNC &&
              existing->group_owner == ctx->current_group_owner &&
              existing->scope_id == ctx->current_scope_id))) {
            /* The implementation declaration emits the single duplicate-name diagnostic. */
            continue;
        } else {
            function_slot = add_slot(
                ctx, implementation_name, SLOT_FUNC, 1,
                implementation->return_type, implementation_node,
                0, 0, 0,
                (implementation->is_public
                    ? SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC : 0u) |
                (implementation->is_exported
                    ? SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED : 0u));
        }
        if (!function_slot) continue;
        /*
         * Keep the implementation symbol alive at the containing lexical
         * depth so Group-qualified calls after the Group declaration can
         * resolve it. find_slot hides this symbol outside its owning Group;
         * its SemanticResult scope_id remains the actual Group scope.
         */
        if (ctx->current_depth > 0)
            function_slot->depth = ctx->current_depth - 1;
        (void)semantic_populate_function_signature(
            ctx, function_slot, implementation);

        /*
         * Only AST_METHOD aliases receive an implicit Object Group receiver.
         * Direct Group functions remain ordinary static functions.
         */
        if (is_method_alias && receiver_slot &&
            receiver_slot->kind == SLOT_STRUCT &&
            implementation->params &&
            implementation->params->type == AST_VAR_DECL) {
            ASTVarDecl* first = (ASTVarDecl*)implementation->params;
            if (first->name && strcmp(first->name, "self") == 0 &&
                (!first->type_name || !*first->type_name) &&
                function_slot->param_types &&
                function_slot->param_count > 0 &&
                !function_slot->param_types[0]) {
                function_slot->param_types[0] =
                    semantic_duplicate(ctx, receiver_slot->name);
                if (!function_slot->param_types[0])
                    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            }
        }
    }
}

static Slot* semantic_resolve_group_callable(
    SemanticContext* ctx, ASTMemberAccess* access,
    int* out_is_instance_call, int report_diagnostics
) {
    Slot* object_slot = NULL;
    Slot* nominal_slot = NULL;
    const ASTGroupDecl* group = NULL;
    const char* object_type = NULL;
    const char* nominal_name = NULL;
    const ASTNode* member;
    int is_instance_call = 0;

    if (out_is_instance_call) *out_is_instance_call = 0;
    if (!ctx || !access) return NULL;
    if (!access->object || !access->member_name || !*access->member_name) {
        if (report_diagnostics) {
            report_error(ctx, (ASTNode*)access, ERR_SEMANTIC_TYPE_MISMATCH,
                "A Group callable access requires both a receiver and a member name.");
        }
        return NULL;
    }

    if (access->object->type == AST_IDENTIFIER) {
        object_slot = find_slot(ctx, ((ASTIdentifier*)access->object)->name);
    }

    if (object_slot && object_slot->kind == SLOT_GROUP &&
        object_slot->declaration_node &&
        object_slot->declaration_node->type == AST_GROUP_DECL) {
        group = (const ASTGroupDecl*)object_slot->declaration_node;
    } else if (object_slot &&
        (object_slot->kind == SLOT_STRUCT ||
         object_slot->kind == SLOT_UNION ||
         object_slot->kind == SLOT_ENUM) &&
        object_slot->group_owner &&
        object_slot->group_owner->type == AST_GROUP_DECL &&
        ((const ASTGroupDecl*)object_slot->group_owner)->name &&
        strcmp(object_slot->name,
            ((const ASTGroupDecl*)object_slot->group_owner)->name) == 0) {
        group = (const ASTGroupDecl*)object_slot->group_owner;
    } else {
        object_type = get_expr_type(ctx, access->object);
        if (object_type && object_type[0] == '!') ++object_type;
        if (object_type && *object_type) {
            nominal_name = object_type;
            nominal_slot = find_slot(ctx, nominal_name);
            if (nominal_slot && nominal_slot->kind == SLOT_STRUCT &&
                nominal_slot->group_owner &&
                nominal_slot->group_owner->type == AST_GROUP_DECL &&
                ((const ASTGroupDecl*)nominal_slot->group_owner)->name &&
                strcmp(nominal_slot->name,
                    ((const ASTGroupDecl*)nominal_slot->group_owner)->name) == 0) {
                group = (const ASTGroupDecl*)nominal_slot->group_owner;
                is_instance_call = 1;
            }
        }
    }

    if (!group) {
        if (report_diagnostics) {
            report_error(ctx, (ASTNode*)access, ERR_SEMANTIC_TYPE_MISMATCH,
                "Method calls require a Group namespace/type or a Group-bound Struct instance.");
        }
        return NULL;
    }

    for (member = group->members; member; member = member->next) {
        const char* public_name = NULL;
        const ASTNode* implementation_node = NULL;
        Slot* implementation_slot;

        if (member->type == AST_METHOD) {
            const ASTMethod* method = (const ASTMethod*)member;
            public_name = method->public_name;
            implementation_node = method->implementation;
        } else if (member->type == AST_FUNC_DECL ||
                   member->type == AST_EXTERN_DECL) {
            const ASTFuncDecl* function = (const ASTFuncDecl*)member;
            public_name = function->name;
            implementation_node = member;
        } else {
            continue;
        }
        if (!public_name || strcmp(public_name, access->member_name) != 0)
            continue;
        if (!implementation_node ||
            (implementation_node->type != AST_FUNC_DECL &&
             implementation_node->type != AST_EXTERN_DECL)) {
            if (report_diagnostics) {
                report_error(ctx, (ASTNode*)access, ERR_SEMANTIC_TYPE_MISMATCH,
                    "The selected Group member is not a callable function or method.");
            }
            return NULL;
        }
        implementation_slot = semantic_find_slot_by_declaration(
            ctx, implementation_node);
        if (!implementation_slot || implementation_slot->kind != SLOT_FUNC) {
            if (report_diagnostics) {
                report_error(ctx, (ASTNode*)access, ERR_SEMANTIC_TYPE_MISMATCH,
                    "The Group function/method has no resolved semantic symbol.");
            }
            return NULL;
        }
        if (out_is_instance_call) *out_is_instance_call = is_instance_call;
        return implementation_slot;
    }

    if (report_diagnostics) {
        char message[256];
        snprintf(message, sizeof(message),
            "Group '%s' has no method named '%s'.",
            group->name ? group->name : "<anonymous>",
            access->member_name);
        report_error(ctx, (ASTNode*)access, ERR_SEMANTIC_TYPE_MISMATCH, message);
    }
    return NULL;
}

static int semantic_group_method_has_implicit_receiver(
    const Slot* function_slot
) {
    const ASTNode* member;
    const ASTGroupDecl* group;
    if (!function_slot || !function_slot->group_owner ||
        function_slot->group_owner->type != AST_GROUP_DECL ||
        !function_slot->declaration_node) return 0;
    group = (const ASTGroupDecl*)function_slot->group_owner;
    for (member = group->members; member; member = member->next) {
        if (member->type == AST_METHOD) {
            const ASTMethod* method = (const ASTMethod*)member;
            const ASTFuncDecl* implementation;
            if (method->implementation != function_slot->declaration_node ||
                (method->implementation->type != AST_FUNC_DECL &&
                 method->implementation->type != AST_EXTERN_DECL)) continue;
            implementation = (const ASTFuncDecl*)method->implementation;
            return implementation->params &&
                implementation->params->type == AST_VAR_DECL &&
                ((const ASTVarDecl*)implementation->params)->name &&
                strcmp(((const ASTVarDecl*)implementation->params)->name,
                    "self") == 0;
        }
    }
    return 0;
}

static const ASTTypeExpr* semantic_unwrap_type_qualifiers(
    const ASTTypeExpr* type
) {
    while (type && type->kind == AST_TYPE_QUALIFIED)
        type = type->child && type->child->type == AST_TYPE_EXPR
            ? (const ASTTypeExpr*)type->child : NULL;
    return type;
}

static const ASTTypeExpr* semantic_callback_type_from_expr(
    SemanticContext* ctx, const ASTTypeExpr* type, unsigned int depth
) {
    Slot* alias;
    const ASTNewTypeDecl* declaration;
    type = semantic_unwrap_type_qualifiers(type);
    if (!ctx || !type || depth > 32u) return NULL;
    if (type->kind == AST_TYPE_FUNCTION) return type;
    if (type->kind != AST_TYPE_NAMED || !type->name) return NULL;
    alias = find_slot(ctx, type->name);
    if (!alias || alias->kind != SLOT_NEWTYPE ||
        !alias->declaration_node ||
        alias->declaration_node->type != AST_NEWTYPE_DECL) return NULL;
    declaration = (const ASTNewTypeDecl*)alias->declaration_node;
    if (declaration->target_type_expr &&
        declaration->target_type_expr->type == AST_TYPE_EXPR) {
        return semantic_callback_type_from_expr(
            ctx, (const ASTTypeExpr*)declaration->target_type_expr,
            depth + 1u);
    }
    return NULL;
}

static const ASTTypeExpr* semantic_callback_type_from_slot(
    SemanticContext* ctx, const Slot* slot
) {
    const ASTVarDecl* variable;
    const ASTNewTypeDecl* newtype;
    const ASTTypeExpr* type = NULL;
    const char* raw_type;
    Slot* alias;
    if (!ctx || !slot) return NULL;
    if (slot->declaration_node &&
        slot->declaration_node->type == AST_VAR_DECL) {
        variable = (const ASTVarDecl*)slot->declaration_node;
        if (variable->type_expr &&
            variable->type_expr->type == AST_TYPE_EXPR) {
            type = semantic_callback_type_from_expr(
                ctx, (const ASTTypeExpr*)variable->type_expr, 0u);
            if (type) return type;
        }
    }
    raw_type = slot->type_name;
    while (raw_type && *raw_type == '!') ++raw_type;
    if (!raw_type || !*raw_type) return NULL;
    if (strncmp(raw_type, "f:(", 3u) == 0) {
        if (slot->declaration_node &&
            slot->declaration_node->type == AST_NEWTYPE_DECL) {
            newtype = (const ASTNewTypeDecl*)slot->declaration_node;
            if (newtype->target_type_expr &&
                newtype->target_type_expr->type == AST_TYPE_EXPR)
                return semantic_callback_type_from_expr(
                    ctx, (const ASTTypeExpr*)newtype->target_type_expr, 0u);
        }
        return NULL;
    }
    alias = find_slot(ctx, raw_type);
    if (alias && alias->kind == SLOT_NEWTYPE &&
        alias->declaration_node &&
        alias->declaration_node->type == AST_NEWTYPE_DECL) {
        newtype = (const ASTNewTypeDecl*)alias->declaration_node;
        if (newtype->target_type_expr &&
            newtype->target_type_expr->type == AST_TYPE_EXPR)
            return semantic_callback_type_from_expr(
                ctx, (const ASTTypeExpr*)newtype->target_type_expr, 0u);
    }
    return NULL;
}

static const char* semantic_callback_signature_text(
    SemanticContext* ctx, const Slot* slot
) {
    const char* raw_type;
    Slot* alias;
    if (!ctx || !slot) return NULL;
    raw_type = slot->type_name;
    while (raw_type && *raw_type == '!') ++raw_type;
    if (!raw_type) return NULL;
    if (strncmp(raw_type, "f:(", 3u) == 0) return raw_type;
    alias = find_slot(ctx, raw_type);
    if (alias && alias->kind == SLOT_NEWTYPE) {
        raw_type = alias->type_name;
        while (raw_type && *raw_type == '!') ++raw_type;
        if (raw_type && strncmp(raw_type, "f:(", 3u) == 0)
            return raw_type;
    }
    return NULL;
}

static const char* semantic_callback_return_type(
    SemanticContext* ctx, const Slot* slot
) {
    const char* signature = semantic_callback_signature_text(ctx, slot);
    const char* cursor;
    size_t depth = 0u;
    if (!signature || strncmp(signature, "f:(", 3u) != 0) return NULL;
    cursor = signature + 2u;
    for (; *cursor; ++cursor) {
        if (*cursor == '(') ++depth;
        else if (*cursor == ')') {
            if (depth == 1u) break;
            if (depth > 1u) --depth;
        }
    }
    if (*cursor != ')') return NULL;
    ++cursor;
    if (*cursor == '!' || *cursor == '>') ++cursor;
    return *cursor ? cursor : NULL;
}

/* Build a non-owning AST signature view for a function-valued binding.
   The parameter type strings are owned temporarily by the caller. */
static int semantic_prepare_callback_signature(
    SemanticContext* ctx, Slot* source, Slot* callback_view,
    ASTFuncDecl* callback_declaration, char*** owned_parameter_types
) {
    const ASTTypeExpr* function_type;
    ASTNode* parameter;
    uint32_t count = 0u;
    uint32_t required = 0u;
    uint32_t index = 0u;
    char** parameter_types = NULL;
    if (owned_parameter_types) *owned_parameter_types = NULL;
    if (!ctx || !source || !callback_view || !callback_declaration ||
        !owned_parameter_types) return 0;
    function_type = semantic_callback_type_from_slot(ctx, source);
    if (!function_type) return 0;
    for (parameter = function_type->params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VARIADIC_PARAM) {
            if (parameter->next) {
                report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Variadic callback parameter must be the final parameter.");
            }
        } else if (parameter->type == AST_VAR_DECL) {
            const ASTVarDecl* variable = (const ASTVarDecl*)parameter;
            if (count == UINT32_MAX) return 0;
            ++count;
            if (!variable->initializer) ++required;
        } else {
            report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                "Callback signature contains an unsupported parameter node.");
            return 0;
        }
    }
    if (count != 0u) {
        parameter_types = (char**)semantic_callocate(
            ctx, (size_t)count, sizeof(*parameter_types));
        if (!parameter_types) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
    }
    for (parameter = function_type->params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VARIADIC_PARAM) continue;
        {
            const ASTVarDecl* variable = (const ASTVarDecl*)parameter;
            if (!variable->type_name || !variable->type_name[0]) {
                uint32_t i;
                for (i = 0u; i < index; ++i) free(parameter_types[i]);
                free(parameter_types);
                report_error(ctx, parameter, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Callback parameter is missing its resolved type name.");
                return 0;
            }
            parameter_types[index] = semantic_duplicate(ctx, variable->type_name);
            if (!parameter_types[index]) {
                uint32_t i;
                for (i = 0u; i < index; ++i) free(parameter_types[i]);
                free(parameter_types);
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                return 0;
            }
            ++index;
        }
    }
    memset(callback_declaration, 0, sizeof(*callback_declaration));
    callback_declaration->base.type = AST_FUNC_DECL;
    callback_declaration->params = function_type->params;
    *callback_view = *source;
    callback_view->kind = SLOT_FUNC;
    callback_view->declaration_node = (ASTNode*)callback_declaration;
    callback_view->param_count = (int)count;
    callback_view->required_param_count = (int)required;
    callback_view->is_variadic = 0;
    for (parameter = function_type->params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VARIADIC_PARAM)
            callback_view->is_variadic = 1;
    }
    callback_view->param_types = parameter_types;
    *owned_parameter_types = parameter_types;
    return 1;
}

static void semantic_destroy_callback_parameter_types(
    char** parameter_types, uint32_t count
) {
    uint32_t index;
    if (!parameter_types) return;
    for (index = 0u; index < count; ++index) free(parameter_types[index]);
    free(parameter_types);
}

static int semantic_is_type_identifier_char(char value) {
    return (value >= 'a' && value <= 'z') ||
        (value >= 'A' && value <= 'Z') ||
        (value >= '0' && value <= '9') || value == '_';
}

static int semantic_type_pattern_contains_variable(const char* pattern) {
    const char* current;
    if (!pattern) return 0;
    while (*pattern == '!') ++pattern;
    for (current = pattern; *current; ++current) {
        if (*current == 't' &&
            (current == pattern ||
             !semantic_is_type_identifier_char(current[-1])) &&
            !semantic_is_type_identifier_char(current[1])) return 1;
    }
    return 0;
}


static int semantic_unify_function_type_pattern(
    SemanticContext* ctx, const char* pattern, const char* actual,
    const char** inferred_type
) {
    const char* p_signature = semantic_function_type_text(ctx, pattern);
    const char* a_signature = semantic_function_type_text(ctx, actual);
    const char* p_cursor;
    const char* a_cursor;
    const char* p_close;
    const char* a_close;
    size_t p_depth = 1u;
    size_t a_depth = 1u;
    if (!p_signature || !a_signature) return 0;
    p_cursor = p_signature + 3u;
    a_cursor = a_signature + 3u;
    p_close = p_cursor;
    a_close = a_cursor;
    while (*p_close && p_depth) {
        if (*p_close == '(') ++p_depth;
        else if (*p_close == ')') --p_depth;
        if (p_depth) ++p_close;
    }
    while (*a_close && a_depth) {
        if (*a_close == '(') ++a_depth;
        else if (*a_close == ')') --a_depth;
        if (a_depth) ++a_close;
    }
    if (p_depth || a_depth || *p_close != ')' || *a_close != ')')
        return 0;
    while (p_cursor < p_close || a_cursor < a_close) {
        const char* p_end = p_cursor;
        const char* a_end = a_cursor;
        const char* p_marker = NULL;
        const char* a_marker = NULL;
        size_t p_nested = 0u;
        size_t a_nested = 0u;
        size_t p_name_length;
        size_t a_name_length;
        char p_type[512];
        char a_type[512];
        size_t p_type_length;
        size_t a_type_length;
        if (p_cursor == p_close || a_cursor == a_close) return 0;
        while (p_end < p_close) {
            if (*p_end == '(') ++p_nested;
            else if (*p_end == ')' && p_nested) --p_nested;
            else if (*p_end == ',' && p_nested == 0u) break;
            ++p_end;
        }
        while (a_end < a_close) {
            if (*a_end == '(') ++a_nested;
            else if (*a_end == ')' && a_nested) --a_nested;
            else if (*a_end == ',' && a_nested == 0u) break;
            ++a_end;
        }
        if ((size_t)(p_end - p_cursor) == 3u &&
            memcmp(p_cursor, "...", 3u) == 0) {
            if ((size_t)(a_end - a_cursor) != 3u ||
                memcmp(a_cursor, "...", 3u) != 0) return 0;
        } else {
            const char* scan;
            for (scan = p_cursor; scan < p_end; ++scan)
                if (*scan == '!' || *scan == ':') { p_marker = scan; break; }
            for (scan = a_cursor; scan < a_end; ++scan)
                if (*scan == '!' || *scan == ':') { a_marker = scan; break; }
            if (!p_marker || !a_marker) return 0;
            p_name_length = (size_t)(p_marker - p_cursor);
            a_name_length = (size_t)(a_marker - a_cursor);
            if (p_name_length != a_name_length ||
                memcmp(p_cursor, a_cursor, p_name_length) != 0) return 0;
            p_type_length = (size_t)(p_end - (p_marker + 1));
            a_type_length = (size_t)(a_end - (a_marker + 1));
            if (p_type_length == 0u || a_type_length == 0u ||
                p_type_length >= sizeof(p_type) ||
                a_type_length >= sizeof(a_type)) return 0;
            memcpy(p_type, p_marker + 1, p_type_length);
            p_type[p_type_length] = '\0';
            memcpy(a_type, a_marker + 1, a_type_length);
            a_type[a_type_length] = '\0';
            if (!semantic_unify_type_pattern(
                    ctx, p_type, a_type, inferred_type)) return 0;
        }
        p_cursor = p_end < p_close ? p_end + 1 : p_close;
        a_cursor = a_end < a_close ? a_end + 1 : a_close;
    }
    if (p_cursor != p_close || a_cursor != a_close) return 0;
    {
        const char* p_return = p_close + 1;
        const char* a_return = a_close + 1;
        if (*p_return == '!' || *p_return == '>') ++p_return;
        if (*a_return == '!' || *a_return == '>') ++a_return;
        if (!*p_return || !*a_return) return 0;
        return semantic_unify_type_pattern(
            ctx, p_return, a_return, inferred_type);
    }
}

static int semantic_unify_type_pattern(
    SemanticContext* ctx, const char* pattern, const char* actual,
    const char** inferred_type
) {
    const char* pattern_dimensions;
    const char* actual_dimensions;
    char pattern_element[256];
    char actual_element[256];
    size_t pattern_length;
    size_t actual_length;
    if (!pattern || !actual || !inferred_type) return 0;
    while (*pattern == '!') ++pattern;
    while (*actual == '!') ++actual;
    if (strncmp(pattern, "f:(", 3u) == 0 ||
        semantic_function_type_text(ctx, pattern)) {
        if (!(strncmp(actual, "f:(", 3u) == 0 ||
              semantic_function_type_text(ctx, actual))) return 0;
        return semantic_unify_function_type_pattern(
            ctx, pattern, actual, inferred_type);
    }
    if (strcmp(pattern, "t") == 0) {
        /* A generic function may forward an unresolved type variable from one
           parameter into another callback parameter without binding it yet. */
        if (strcmp(actual, "t") == 0) return 1;
        if (strcmp(actual, "null") == 0 ||
            semantic_type_contains_safe_reference(ctx, actual, 0u))
            return 0;
        if (!*inferred_type) {
            *inferred_type = semantic_intern_full_expression_type(ctx, actual);
            return *inferred_type != NULL;
        }
        return are_types_compatible(ctx, *inferred_type, actual);
    }
    if (pattern[0] == '*') {
        return actual[0] == '*' &&
            semantic_unify_type_pattern(
                ctx, pattern + 1, actual + 1, inferred_type);
    }
    if (strncmp(pattern, "&mut", 4u) == 0) {
        return strncmp(actual, "&mut", 4u) == 0 &&
            semantic_unify_type_pattern(
                ctx, pattern + 4, actual + 4, inferred_type);
    }
    if (pattern[0] == '&') {
        return actual[0] == '&' && strncmp(actual, "&mut", 4u) != 0 &&
            semantic_unify_type_pattern(
                ctx, pattern + 1, actual + 1, inferred_type);
    }
    if (strncmp(pattern, "array|", 6u) == 0) {
        if (strncmp(actual, "array|", 6u) != 0) return 0;
        pattern_dimensions = strchr(pattern + 6u, '[');
        actual_dimensions = strchr(actual + 6u, '[');
        if (!pattern_dimensions || !actual_dimensions ||
            (strcmp(pattern_dimensions, "[]") != 0 &&
             strcmp(pattern_dimensions, actual_dimensions) != 0)) return 0;
        pattern_length = (size_t)(pattern_dimensions - (pattern + 6u));
        actual_length = (size_t)(actual_dimensions - (actual + 6u));
        if (pattern_length == 0u || actual_length == 0u ||
            pattern_length >= sizeof(pattern_element) ||
            actual_length >= sizeof(actual_element)) return 0;
        memcpy(pattern_element, pattern + 6u, pattern_length);
        pattern_element[pattern_length] = '\0';
        memcpy(actual_element, actual + 6u, actual_length);
        actual_element[actual_length] = '\0';
        return semantic_unify_type_pattern(
            ctx, pattern_element, actual_element, inferred_type);
    }
    if (semantic_type_pattern_contains_variable(pattern)) return 0;
    return are_types_compatible(ctx, pattern, actual);
}

static const char* semantic_substitute_type_variable(
    SemanticContext* ctx, const char* pattern, const char* inferred_type
) {
    size_t pattern_length;
    size_t inferred_length;
    size_t occurrence_count = 0u;
    size_t output_length;
    size_t read_index;
    size_t write_index = 0u;
    char* output;
    const char* result;
    if (!ctx || !pattern || !inferred_type) return NULL;
    while (*inferred_type == '!') ++inferred_type;
    pattern_length = strlen(pattern);
    inferred_length = strlen(inferred_type);
    if (!inferred_length) return NULL;
    for (read_index = 0u; read_index < pattern_length; ++read_index) {
        if (pattern[read_index] == 't' &&
            (read_index == 0u ||
             !semantic_is_type_identifier_char(pattern[read_index - 1u])) &&
            !semantic_is_type_identifier_char(pattern[read_index + 1u]))
            ++occurrence_count;
    }
    if (!occurrence_count) return pattern;
    if (inferred_length > SIZE_MAX / occurrence_count ||
        pattern_length > SIZE_MAX - occurrence_count * inferred_length)
        return NULL;
    output_length = pattern_length +
        occurrence_count * (inferred_length - 1u);
    output = (char*)semantic_allocate(ctx, output_length + 1u);
    if (!output) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return NULL;
    }
    for (read_index = 0u; read_index < pattern_length;) {
        if (pattern[read_index] == 't' &&
            (read_index == 0u ||
             !semantic_is_type_identifier_char(pattern[read_index - 1u])) &&
            !semantic_is_type_identifier_char(pattern[read_index + 1u])) {
            memcpy(output + write_index, inferred_type, inferred_length);
            write_index += inferred_length;
            ++read_index;
        } else {
            output[write_index++] = pattern[read_index++];
        }
    }
    output[write_index] = '\0';
    result = semantic_intern_full_expression_type(ctx, output);
    free(output);
    return result;
}

static Slot* semantic_find_slot_by_identity(
    SemanticContext* ctx, uint64_t semantic_identity
) {
    Slot* slot;
    if (!ctx || semantic_identity == 0u) return NULL;
    for (slot = ctx->head; slot; slot = slot->next)
        if (slot->semantic_identity == semantic_identity) return slot;
    return NULL;
}

static void semantic_function_allocation_alternatives_destroy(
    SemanticFunctionAllocationAlternative* alternatives
) {
    while (alternatives) {
        SemanticFunctionAllocationAlternative* next_alternative =
            alternatives->next;
        SemanticFunctionAllocationEffect* effect = alternatives->effects;
        while (effect) {
            SemanticFunctionAllocationEffect* next_effect = effect->next;
            free(effect);
            effect = next_effect;
        }
        free(alternatives);
        alternatives = next_alternative;
    }
}

static int semantic_allocation_path_contains(
    const AllocationPathState* path, uint64_t identity
) {
    const ActiveAllocation* allocation;
    if (!path || identity == 0u) return 0;
    for (allocation = path->allocations; allocation;
         allocation = allocation->next)
        if (allocation->identity == identity) return 1;
    return 0;
}

static int semantic_allocation_paths_contain(
    const AllocationPathState* paths, uint64_t identity
) {
    const AllocationPathState* path;
    if (!paths || identity == 0u) return 0;
    for (path = paths; path; path = path->next)
        if (!semantic_allocation_path_contains(path, identity)) return 0;
    return 1;
}

static int semantic_snapshot_has_outer_allocation_release(
    const SemanticContext* ctx,
    const SemanticReferenceInitSnapshot* before,
    const SemanticReferenceInitSnapshot* after
) {
    const Slot* target;
    if (!ctx || !before || !after) return 0;
    for (target = ctx->head; target; target = target->next) {
        const AllocationPathState* path;
        uint64_t identity = target->allocation_identity;
        int present_before = 0;
        if (identity == 0u ||
            target->function_depth >= (uint32_t)ctx->function_depth)
            continue;
        for (path = before->allocation_paths; path; path = path->next) {
            if (semantic_allocation_path_contains(path, identity)) {
                present_before = 1;
                break;
            }
        }
        if (present_before &&
            !semantic_allocation_paths_contain(after->allocation_paths, identity))
            return 1;
    }
    return 0;
}

static int semantic_function_allocation_alternatives_equal(
    const SemanticFunctionAllocationAlternative* left,
    const SemanticFunctionAllocationAlternative* right
) {
    const SemanticFunctionAllocationEffect* effect;
    const SemanticFunctionAllocationEffect* candidate;
    size_t left_count = 0u, right_count = 0u;
    if (!left || !right) return left == right;
    for (effect = left->effects; effect; effect = effect->next) ++left_count;
    for (effect = right->effects; effect; effect = effect->next) ++right_count;
    if (left_count != right_count) return 0;
    for (effect = left->effects; effect; effect = effect->next) {
        size_t matches = 0u;
        for (candidate = right->effects; candidate; candidate = candidate->next)
            if (candidate->target_slot_identity ==
                effect->target_slot_identity) ++matches;
        if (matches != 1u) return 0;
    }
    for (candidate = right->effects; candidate; candidate = candidate->next) {
        size_t matches = 0u;
        for (effect = left->effects; effect; effect = effect->next)
            if (effect->target_slot_identity ==
                candidate->target_slot_identity) ++matches;
        if (matches != 1u) return 0;
    }
    return 1;
}

static int semantic_function_allocation_alternative_add_effect(
    SemanticContext* ctx, SemanticFunctionAllocationAlternative* alternative,
    uint64_t target_slot_identity, const ASTNode* free_origin
) {
    SemanticFunctionAllocationEffect* effect;
    if (!ctx || !alternative || target_slot_identity == 0u) return 0;
    for (effect = alternative->effects; effect; effect = effect->next)
        if (effect->target_slot_identity == target_slot_identity) return 1;
    effect = (SemanticFunctionAllocationEffect*)semantic_callocate(
        ctx, 1u, sizeof(*effect));
    if (!effect) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }
    effect->target_slot_identity = target_slot_identity;
    effect->free_origin = free_origin;
    effect->next = alternative->effects;
    alternative->effects = effect;
    return 1;
}

static int semantic_function_exit_record(
    SemanticContext* ctx, SemanticFunctionExitFrame* frame
) {
    AllocationPathState* merged = NULL;
    if (!ctx || !frame) return 0;
    if (!frame->exit_paths) {
        /* The first recorded exit is a copy of the current feasible states;
           NULL here is not an additional empty alternative. */
        if (!semantic_allocation_paths_clone(
                ctx, ctx->allocation_paths, &merged)) return 0;
    } else if (!semantic_allocation_paths_merge(
                   ctx, frame->exit_paths, ctx->allocation_paths, &merged)) {
        return 0;
    }
    semantic_allocation_paths_destroy(frame->exit_paths);
    frame->exit_paths = merged;
    return 1;
}

static int semantic_capture_function_allocation_alternatives(
    SemanticContext* ctx, Slot* function_slot,
    const AllocationPathState* entry_paths,
    const AllocationPathState* exit_paths
) {
    const AllocationPathState* exit_path;
    SemanticFunctionAllocationAlternative* head = NULL;
    SemanticFunctionAllocationAlternative* tail = NULL;
    size_t alternative_count = 0u;
    if (!ctx || !function_slot) return 0;

    /* A function with no allocation-tracked exits still has one feasible,
       effect-free return alternative. */
    if (!exit_paths) {
        head = (SemanticFunctionAllocationAlternative*)semantic_callocate(
            ctx, 1u, sizeof(*head));
        if (!head) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
        semantic_function_allocation_alternatives_destroy(
            function_slot->allocation_alternatives);
        function_slot->allocation_alternatives = head;
        return 1;
    }

    for (exit_path = exit_paths; exit_path;
         exit_path = exit_path->next) {
        SemanticFunctionAllocationAlternative* alternative =
            (SemanticFunctionAllocationAlternative*)semantic_callocate(
                ctx, 1u, sizeof(*alternative));
        SemanticFunctionAllocationAlternative* existing;
        Slot* target;
        if (!alternative) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            goto capture_failure;
        }
        for (target = ctx->head; target; target = target->next) {
            const Slot* candidate;
            uint64_t identity = target->allocation_identity;
            int canonical_target = 1;
            if (target->semantic_identity == 0u || identity == 0u ||
                !target->allocation_is_base ||
                target->function_depth >= ctx->function_depth ||
                !semantic_allocation_paths_contain(entry_paths, identity) ||
                semantic_allocation_path_contains(exit_path, identity))
                continue;

            /*
             * Several visible bindings may alias one allocation identity.
             * A function summary must carry one stable owner Slot per resource,
             * otherwise applying the same release once per alias would consume
             * the allocation repeatedly. Prefer the binding with the longest
             * lifetime, then the oldest stable Slot identity.
             */
            for (candidate = ctx->head; candidate; candidate = candidate->next) {
                if (candidate == target ||
                    candidate->allocation_identity != identity ||
                    !candidate->allocation_is_base ||
                    candidate->semantic_identity == 0u ||
                    candidate->function_depth >= ctx->function_depth)
                    continue;
                if (candidate->function_depth < target->function_depth ||
                    (candidate->function_depth == target->function_depth &&
                     candidate->depth < target->depth) ||
                    (candidate->function_depth == target->function_depth &&
                     candidate->depth == target->depth &&
                     candidate->semantic_identity < target->semantic_identity)) {
                    canonical_target = 0;
                    break;
                }
            }
            if (!canonical_target) continue;
            if (!semantic_function_allocation_alternative_add_effect(
                    ctx, alternative, target->semantic_identity, NULL)) {
                semantic_function_allocation_alternatives_destroy(alternative);
                goto capture_failure;
            }
        }

        for (existing = head; existing; existing = existing->next) {
            if (semantic_function_allocation_alternatives_equal(
                    existing, alternative)) break;
        }
        if (existing) {
            semantic_function_allocation_alternatives_destroy(alternative);
        } else if (ctx->is_speculative_fork &&
                   alternative_count >=
                       SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES) {
            semantic_function_allocation_alternatives_destroy(alternative);
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            goto capture_failure;
        } else if (tail) {
            tail->next = alternative;
            tail = alternative;
        } else {
            head = tail = alternative;
        }
        if (!existing) ++alternative_count;
    }

    semantic_function_allocation_alternatives_destroy(
        function_slot->allocation_alternatives);
    function_slot->allocation_alternatives = head;
    return 1;

capture_failure:
    semantic_function_allocation_alternatives_destroy(head);
    return 0;
}

/* Cheap conservative prefilter: only direct identifier calls to this function
   qualify. Nested functions/lambdas/threads are separate execution bodies. */
static int semantic_ast_may_call_function_directly(
    const ASTNode* nodes, const char* function_name, unsigned int depth
) {
    const ASTNode* node;
    if (!nodes) return 0;
    if (depth > 128u) return 1; /* Unknown depth: let the isolated pass decide. */
    for (node = nodes; node; node = node->next) {
        switch (node->type) {
            case AST_FUNC_CALL: {
                const ASTCall* call = (const ASTCall*)node;
                if (call->callee && call->callee->type == AST_IDENTIFIER &&
                    ((const ASTIdentifier*)call->callee)->name &&
                    function_name &&
                    strcmp(((const ASTIdentifier*)call->callee)->name,
                           function_name) == 0) return 1;
                if (call->callee &&
                    call->callee->type == AST_MEMBER_ACCESS &&
                    ((const ASTMemberAccess*)call->callee)->member_name &&
                    function_name &&
                    strcmp(((const ASTMemberAccess*)call->callee)->member_name,
                           function_name) == 0) return 1;
                if (semantic_ast_may_call_function_directly(
                        call->callee, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        call->args, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_PROGRAM:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTProgram*)node)->declarations,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_BLOCK:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTBlock*)node)->statements,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_ENUM_VARIANT: {
                const ASTEnumVariant* variant = (const ASTEnumVariant*)node;
                if (semantic_ast_may_call_function_directly(
                        variant->data, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        variant->discriminant_expr, function_name,
                        depth + 1u)) return 1;
                break;
            }
            case AST_PATTERN_CONSTRUCTOR:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTPatternConstructor*)node)->bindings,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_VAR_DECL: {
                const ASTVarDecl* declaration = (const ASTVarDecl*)node;
                if (semantic_ast_may_call_function_directly(
                        declaration->initializer, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        declaration->inline_type, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        declaration->type_expr, function_name, depth + 1u))
                    return 1;
                break;
            }
            case AST_IF: {
                const ASTIf* conditional = (const ASTIf*)node;
                if (semantic_ast_may_call_function_directly(
                        conditional->condition, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        conditional->then_branch, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        conditional->else_branch, function_name, depth + 1u))
                    return 1;
                break;
            }
            case AST_LOOP: {
                const ASTLoop* loop = (const ASTLoop*)node;
                if (semantic_ast_may_call_function_directly(
                        loop->init, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        loop->condition, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        loop->increment, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        loop->body, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        loop->collection, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        loop->variable, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_BINARY_EXPR:
            case AST_ASSIGNMENT: {
                const ASTBinaryExpr* binary = (const ASTBinaryExpr*)node;
                if (semantic_ast_may_call_function_directly(
                        binary->left, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        binary->right, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_UNARY_EXPR:
            case AST_POSTFIX_EXPR:
            case AST_RETURN: {
                const ASTUnaryExpr* unary = (const ASTUnaryExpr*)node;
                if (semantic_ast_may_call_function_directly(
                        unary->operand, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_UNPACK:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTUnpack*)node)->expr,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_CAST: {
                const ASTCast* cast = (const ASTCast*)node;
                if (semantic_ast_may_call_function_directly(
                        cast->value, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        cast->target_type, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_MEMBER_ACCESS:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTMemberAccess*)node)->object,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_INDEX_ACCESS: {
                const ASTIndexAccess* access = (const ASTIndexAccess*)node;
                if (semantic_ast_may_call_function_directly(
                        access->target, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        access->index, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_TUPLE:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTTuple*)node)->elements,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_ARRAY_LITERAL:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTArrayLiteral*)node)->elements,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_STRUCT_LITERAL:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTStructLiteral*)node)->fields,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_STRUCT_FIELD_INIT:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTStructFieldInit*)node)->value,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_NEXUS_CAPTURE:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTNexusCapture*)node)->expr,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_NEXUS_PIPE:
            case AST_NEXUS_FLOW: {
                const ASTNexusFlow* flow = (const ASTNexusFlow*)node;
                if (semantic_ast_may_call_function_directly(
                        flow->left, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        flow->right, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        flow->catch_block, function_name, depth + 1u))
                    return 1;
                break;
            }
            case AST_NEXUS_LABEL:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTNexusLabel*)node)->statement,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_NEXUS_HALT:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTHalt*)node)->expr,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_NEXUS_INTENT:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTIntent*)node)->target,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_SELECT: {
                const ASTSelect* selection = (const ASTSelect*)node;
                if (semantic_ast_may_call_function_directly(
                        selection->selector, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        selection->arms, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_SELECT_ARM: {
                const ASTSelectArm* arm = (const ASTSelectArm*)node;
                if (semantic_ast_may_call_function_directly(
                        arm->pattern, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        arm->body, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_SCAN: {
                const ASTScan* scan = (const ASTScan*)node;
                if (semantic_ast_may_call_function_directly(
                        scan->subject, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        scan->arms, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_SCAN_ARM: {
                const ASTScanArm* arm = (const ASTScanArm*)node;
                if (semantic_ast_may_call_function_directly(
                        arm->pattern, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        arm->body, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_RELOCATE: {
                const ASTRelocate* relocation = (const ASTRelocate*)node;
                if (semantic_ast_may_call_function_directly(
                        relocation->source, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        relocation->target, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_UNROLL: {
                const ASTUnroll* unroll = (const ASTUnroll*)node;
                if (semantic_ast_may_call_function_directly(
                        unroll->count, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        unroll->loop, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_DEFER:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTDefer*)node)->body,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_ON_BLOCK:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTOnBlock*)node)->body,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_APPLY_RULES:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTApplyRules*)node)->args,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_RULESET_DECL:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTRulesetDecl*)node)->rules,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_RULE_BARRIER: {
                const ASTRuleBarrier* rule = (const ASTRuleBarrier*)node;
                if (semantic_ast_may_call_function_directly(
                        rule->condition, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        rule->message, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_RULE_TRIGGER: {
                const ASTRuleTrigger* rule = (const ASTRuleTrigger*)node;
                if (semantic_ast_may_call_function_directly(
                        rule->condition, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        rule->action, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_RULE_ALWAYS:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTRuleAlways*)node)->action,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_RULE_DEFAULT:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTRuleDefault*)node)->action,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_FASTEXEC_BLOCK:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTFastExecBlock*)node)->statements,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_NAMED_ARG:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTNamedArg*)node)->value,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_MUST_DECL:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTMustDecl*)node)->source,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_TYPE_EXPR: {
                const ASTTypeExpr* type = (const ASTTypeExpr*)node;
                if (semantic_ast_may_call_function_directly(
                        type->child, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        type->params, function_name, depth + 1u) ||
                    semantic_ast_may_call_function_directly(
                        type->dimensions, function_name, depth + 1u)) return 1;
                break;
            }
            case AST_ARRAY_TYPE:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTArrayType*)node)->dimensions,
                        function_name, depth + 1u)) return 1;
                break;
            case AST_ARRAY_DIMENSION:
                if (semantic_ast_may_call_function_directly(
                        ((const ASTArrayDimension*)node)->length,
                        function_name, depth + 1u)) return 1;
                break;
            /* Separate callable/execution scopes are solved when their own
               declarations are analyzed, not as direct recursion of this body. */
            case AST_FUNC_DECL:
            case AST_EXTERN_DECL:
            case AST_METHOD:
            case AST_LAMBDA:
            case AST_THREAD_BLOCK:
            case AST_GROUP_DECL:
            case AST_STRUCT_DECL:
            case AST_ENUM_DECL:
            case AST_UNION_DECL:
            case AST_NEWTYPE_DECL:
                break;
            /* Intrinsic call-shaped nodes all store their operands in ASTCall. */
            case AST_ECHO:
            case AST_SPAWN:
            case AST_SEND:
            case AST_RECEIVE:
            case AST_DONE:
            case AST_AREA:
            case AST_ADDR:
            case AST_LEN:
            case AST_PEEK:
            case AST_POKE:
            case AST_INB:
            case AST_OUTB:
            case AST_IRQ:
            case AST_INTR:
            case AST_REG:
            case AST_PRNT:
            case AST_PRMT:
            case AST_WRITE:
            case AST_FWRITE:
            case AST_TYPEOF:
            case AST_SIZEOF:
            case AST_IS_OK:
            case AST_IS_ERR:
            case AST_IS_SOME:
            case AST_IS_NONE:
            case AST_IS_NULL:
            case AST_EXIT:
            case AST_SWAP:
            case AST_ZONE:
            case AST_FREE:
            case AST_ZONE_SYNC:
            case AST_ZONE_VIEW:
            case AST_ZONE_LOCK:
            case AST_DATE:
            case AST_DATENOW:
            case AST_TIME:
            case AST_CLOCK: {
                const ASTCall* call = (const ASTCall*)node;
                if (semantic_ast_may_call_function_directly(
                        call->args, function_name, depth + 1u)) return 1;
                break;
            }
            /* Known leaf nodes cannot contain a nested call. */
            case AST_LITERAL:
            case AST_IDENTIFIER:
            case AST_BREAK:
            case AST_CONTINUE:
            case AST_NEXUS_JUMP:
            case AST_PATTERN_BINDING:
            case AST_LAMBDA_CAPTURE:
            case AST_VARIADIC_PARAM:
            case AST_USE:
            case AST_ASM_LABEL:
            case AST_ASM_BLOCK:
            case AST_LISTEN:
            case AST_AI_LOGIC:
            case AST_PANIC:
            case AST_BLOCK_HALT:
                break;
            default:
                /* Unknown AST payload: conservatively run the isolated pass. */
                return 1;
        }
    }
    return 0;
}

static size_t semantic_function_allocation_alternative_count(
    const SemanticFunctionAllocationAlternative* alternatives
) {
    size_t count = 0u;
    for (; alternatives; alternatives = alternatives->next) {
        if (count == SIZE_MAX) return SIZE_MAX;
        ++count;
    }
    return count;
}

static int semantic_function_allocation_alternative_lists_equal(
    const SemanticFunctionAllocationAlternative* left,
    const SemanticFunctionAllocationAlternative* right
) {
    const SemanticFunctionAllocationAlternative* alternative;
    const SemanticFunctionAllocationAlternative* candidate;
    if (semantic_function_allocation_alternative_count(left) !=
        semantic_function_allocation_alternative_count(right)) return 0;
    /* Require a one-to-one match: duplicate entries must not mask a missing
       alternative in the other set. */
    for (alternative = left; alternative; alternative = alternative->next) {
        size_t matches = 0u;
        for (candidate = right; candidate; candidate = candidate->next) {
            if (semantic_function_allocation_alternatives_equal(
                    alternative, candidate)) ++matches;
        }
        if (matches != 1u) return 0;
    }
    for (alternative = right; alternative; alternative = alternative->next) {
        size_t matches = 0u;
        for (candidate = left; candidate; candidate = candidate->next) {
            if (semantic_function_allocation_alternatives_equal(
                    alternative, candidate)) ++matches;
        }
        if (matches != 1u) return 0;
    }
    return 1;
}

static int semantic_function_allocation_alternatives_union(
    SemanticContext* ctx,
    const SemanticFunctionAllocationAlternative* left,
    const SemanticFunctionAllocationAlternative* right,
    SemanticFunctionAllocationAlternative** output
) {
    SemanticFunctionAllocationAlternative* head = NULL;
    SemanticFunctionAllocationAlternative* tail = NULL;
    const SemanticFunctionAllocationAlternative* source;
    size_t count = 0u;
    if (!ctx || !output) return 0;
    *output = NULL;
    for (source = left; source; source = source->next) {
        SemanticFunctionAllocationAlternative* existing;
        SemanticFunctionAllocationAlternative* copy = NULL;
        SemanticFunctionAllocationAlternative one;
        for (existing = head; existing; existing = existing->next) {
            if (semantic_function_allocation_alternatives_equal(
                    existing, source)) break;
        }
        if (existing) continue;
        if (count >= SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            goto fail;
        }
        one = *source;
        one.next = NULL;
        if (!semantic_fork_clone_function_effects(ctx, &one, &copy)) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            goto fail;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        ++count;
    }
    for (source = right; source; source = source->next) {
        SemanticFunctionAllocationAlternative* existing;
        SemanticFunctionAllocationAlternative* copy = NULL;
        SemanticFunctionAllocationAlternative one;
        for (existing = head; existing; existing = existing->next) {
            if (semantic_function_allocation_alternatives_equal(
                    existing, source)) break;
        }
        if (existing) continue;
        if (count >= SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
            goto fail;
        }
        one = *source;
        one.next = NULL;
        if (!semantic_fork_clone_function_effects(ctx, &one, &copy)) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            goto fail;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        ++count;
    }
    *output = head;
    return 1;
fail:
    semantic_function_allocation_alternatives_destroy(head);
    return 0;
}

static int semantic_run_function_allocation_effect_iteration(
    SemanticContext* iteration,
    ASTNode* body,
    Slot* function_slot,
    const AllocationPathState* entry_paths
) {
    SemanticFunctionExitFrame frame = {0};
    SemanticFunctionExitFrame* previous_exit;
    AllocationPathState* exit_paths;
    int owns_exit_paths = 1;
    if (!iteration || !body || !function_slot) return 0;
    previous_exit = iteration->active_function_exit;
    frame.parent = previous_exit;
    iteration->active_function_exit = &frame;
    iteration->current_function_slot = function_slot;
    /* The function body is its own execution frame, not an enclosing lambda
       or thread payload. Nested lambda/thread nodes establish their own marker. */
    iteration->active_lambda = NULL;
    iteration->active_thread_block = NULL;
    iteration->direct_self_call_seen = 0u;

    semantic_check(iteration, body);
    if (iteration->result_status != SEMANTIC_RESULT_OK) goto fail;
    if (!iteration->control_flow_terminated)
        semantic_check_function_allocations_closed(
            iteration, (uint32_t)iteration->function_depth);

    exit_paths = frame.exit_paths;
    frame.exit_paths = NULL;
    if (!iteration->control_flow_terminated) {
        if (exit_paths) {
            AllocationPathState* merged = NULL;
            if (!semantic_allocation_paths_merge(
                    iteration, exit_paths, iteration->allocation_paths,
                    &merged)) {
                semantic_allocation_paths_destroy(exit_paths);
                exit_paths = NULL;
                goto fail;
            }
            semantic_allocation_paths_destroy(exit_paths);
            exit_paths = merged;
        } else {
            exit_paths = iteration->allocation_paths;
            owns_exit_paths = 0;
        }
    }

    if ((exit_paths || !iteration->control_flow_terminated) &&
        !semantic_capture_function_allocation_alternatives(
            iteration, function_slot, entry_paths, exit_paths)) {
        if (iteration->result_status == SEMANTIC_RESULT_OK)
            semantic_set_result_error(
                iteration, SEMANTIC_RESULT_OUT_OF_MEMORY);
        if (owns_exit_paths)
            semantic_allocation_paths_destroy(exit_paths);
        goto fail;
    }
    if (owns_exit_paths)
        semantic_allocation_paths_destroy(exit_paths);
    semantic_allocation_paths_destroy(frame.exit_paths);
    iteration->active_function_exit = previous_exit;
    return iteration->result_status == SEMANTIC_RESULT_OK;

fail:
    semantic_allocation_paths_destroy(frame.exit_paths);
    iteration->active_function_exit = previous_exit;
    if (iteration->result_status == SEMANTIC_RESULT_OK)
        semantic_set_result_error(iteration, SEMANTIC_RESULT_OUT_OF_MEMORY);
    return 0;
}

static void semantic_recursive_effect_analysis_failure(
    SemanticContext* ctx, ASTNode* function_node, SemanticResultStatus status
) {
    if (!ctx) return;
    semantic_set_result_error(ctx, status);
    if (status == SEMANTIC_RESULT_INVALID_DATA) {
        report_error(ctx, function_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Direct-recursive allocation-effect analysis exceeded a configured bound or encountered an inconsistent fork graph; no partial summary was published.");
    } else {
        report_error(ctx, function_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Direct-recursive allocation-effect analysis could not complete because its isolated context could not be cloned or analyzed.");
    }
}

static int semantic_solve_direct_recursive_allocation_effects(
    SemanticContext* ctx,
    Slot* function_slot,
    ASTNode* function_node,
    ASTNode* body,
    const AllocationPathState* entry_paths
) {
    SemanticFunctionAllocationAlternative* candidate = NULL;
    unsigned int iteration_index;
    int recursion_seen = 0;
    if (!ctx || !function_slot || !function_node || !body ||
        !entry_paths || !function_slot->name) return 1;
    if (!semantic_ast_may_call_function_directly(
            body, function_slot->name, 0u)) return 1;

    if (semantic_function_allocation_alternative_count(
            function_slot->allocation_alternatives) >
            SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES) {
        semantic_recursive_effect_analysis_failure(
            ctx, function_node, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    if (!semantic_fork_clone_function_effects(
            ctx, function_slot->allocation_alternatives, &candidate)) {
        semantic_recursive_effect_analysis_failure(
            ctx, function_node, SEMANTIC_RESULT_OUT_OF_MEMORY);
        return 0;
    }

    for (iteration_index = 0u;
         iteration_index < SEMANTIC_RECURSIVE_EFFECT_MAX_ITERATIONS;
         ++iteration_index) {
        SemanticContext iteration;
        Slot* iteration_function;
        SemanticFunctionAllocationAlternative* next_candidate = NULL;
        SemanticFunctionAllocationAlternative* published = NULL;
        SemanticResultStatus iteration_status;
        int stable;

        if (!semantic_context_fork(ctx, &iteration)) {
            iteration_status = iteration.result_status;
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_recursive_effect_analysis_failure(
                ctx, function_node,
                iteration_status == SEMANTIC_RESULT_INVALID_DATA
                    ? SEMANTIC_RESULT_INVALID_DATA
                    : SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
        iteration.is_speculative_fork = 1u;
        iteration.direct_self_call_seen = 0u;
        iteration_function = semantic_find_slot_by_identity(
            &iteration, function_slot->semantic_identity);
        if (!iteration_function) {
            semantic_context_fork_destroy(&iteration);
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_recursive_effect_analysis_failure(
                ctx, function_node, SEMANTIC_RESULT_INVALID_DATA);
            return 0;
        }

        semantic_function_allocation_alternatives_destroy(
            iteration_function->allocation_alternatives);
        iteration_function->allocation_alternatives = NULL;
        if (!semantic_fork_clone_function_effects(
                &iteration, candidate,
                &iteration_function->allocation_alternatives)) {
            iteration_status = iteration.result_status;
            semantic_context_fork_destroy(&iteration);
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_recursive_effect_analysis_failure(
                ctx, function_node,
                iteration_status == SEMANTIC_RESULT_INVALID_DATA
                    ? SEMANTIC_RESULT_INVALID_DATA
                    : SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }

        if (!semantic_run_function_allocation_effect_iteration(
                &iteration, body, iteration_function, entry_paths)) {
            iteration_status = iteration.result_status;
            semantic_context_fork_destroy(&iteration);
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_recursive_effect_analysis_failure(
                ctx, function_node,
                iteration_status == SEMANTIC_RESULT_INVALID_DATA
                    ? SEMANTIC_RESULT_INVALID_DATA
                    : SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }

        if (iteration_index == 0u &&
            !iteration.direct_self_call_seen) {
            semantic_context_fork_destroy(&iteration);
            semantic_function_allocation_alternatives_destroy(candidate);
            return 1; /* Conservative AST prefilter was a false positive. */
        }
        recursion_seen = 1;
        if (!semantic_function_allocation_alternatives_union(
                ctx, candidate, iteration_function->allocation_alternatives,
                &next_candidate)) {
            iteration_status = ctx->result_status;
            semantic_context_fork_destroy(&iteration);
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_recursive_effect_analysis_failure(
                ctx, function_node,
                iteration_status == SEMANTIC_RESULT_INVALID_DATA
                    ? SEMANTIC_RESULT_INVALID_DATA
                    : SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 0;
        }
        stable = semantic_function_allocation_alternative_lists_equal(
            candidate, next_candidate);
        semantic_context_fork_destroy(&iteration);

        if (stable && recursion_seen) {
            if (!semantic_fork_clone_function_effects(
                    ctx, next_candidate, &published)) {
                semantic_function_allocation_alternatives_destroy(candidate);
                semantic_function_allocation_alternatives_destroy(
                    next_candidate);
                semantic_recursive_effect_analysis_failure(
                    ctx, function_node, SEMANTIC_RESULT_OUT_OF_MEMORY);
                return 0;
            }
            semantic_function_allocation_alternatives_destroy(
                function_slot->allocation_alternatives);
            function_slot->allocation_alternatives = published;
            semantic_function_allocation_alternatives_destroy(candidate);
            semantic_function_allocation_alternatives_destroy(next_candidate);
            return 1;
        }

        semantic_function_allocation_alternatives_destroy(candidate);
        candidate = next_candidate;
    }

    semantic_function_allocation_alternatives_destroy(candidate);
    semantic_recursive_effect_analysis_failure(
        ctx, function_node, SEMANTIC_RESULT_INVALID_DATA);
    return 0;
}

static int semantic_allocation_has_active_borrows(
    const SemanticContext* ctx, uint64_t identity
) {
    const Slot* slot;
    if (!ctx || identity == 0u) return 0;
    for (slot = ctx->head; slot; slot = slot->next) {
        if (slot->allocation_identity != identity) continue;
        if (slot->shared_borrow_count != 0u ||
            slot->mutable_borrow_active ||
            slot->borrow_suspended_by_identity != 0u ||
            slot->borrow_origins || slot->borrowed_from ||
            slot->borrow_origin) return 1;
    }
    return 0;
}

/* free(*reference) may consume the allocation handle through the
   sole shared borrow of the handle variable itself. This is not a borrow of
   the allocated region; any additional alias/reborrow still blocks release. */
static int semantic_free_uses_sole_handle_reference_borrow(
    const SemanticContext* ctx, uint64_t identity, const ASTNode* value
) {
    const ASTUnaryExpr* dereference;
    const Slot* borrower;
    const BorrowOrigin* origin;
    const Slot* owner;
    if (!ctx || identity == 0u || !value ||
        value->type != AST_UNARY_EXPR) return 0;
    dereference = (const ASTUnaryExpr*)value;
    if (dereference->op != TOKEN_STAR || !dereference->operand ||
        dereference->operand->type != AST_IDENTIFIER) return 0;
    borrower = find_slot((SemanticContext*)ctx,
        ((const ASTIdentifier*)dereference->operand)->name);
    if (!borrower || borrower->borrow_kind != 1u ||
        borrower->borrowed_from == NULL ||
        borrower->borrow_origins == NULL ||
        borrower->borrow_origins->next != NULL) return 0;
    origin = borrower->borrow_origins;
    owner = origin->owner;
    if (!owner || owner != borrower->borrowed_from ||
        origin->kind != 1u || origin->parent_identity != 0u ||
        owner->allocation_identity != identity ||
        owner->shared_borrow_count != 1u ||
        owner->mutable_borrow_active ||
        owner->borrow_suspended_by_identity != 0u) return 0;
    return 1;
}

static void semantic_apply_function_allocation_effects(
    SemanticContext* ctx, ASTNode* call_node, Slot* function_slot
) {
    SemanticFunctionAllocationAlternative* alternative;
    AllocationPathState* combined_head = NULL;
    AllocationPathState* combined_tail = NULL;
    const AllocationPathState* caller_path;
    size_t combined_count = 0u;
    if (ctx && function_slot &&
        ctx->current_function_slot == function_slot &&
        !ctx->active_lambda && !ctx->active_thread_block)
        ctx->direct_self_call_seen = 1u;
    if (!ctx || !function_slot || !function_slot->declaration_node ||
        function_slot->declaration_node->type != AST_FUNC_DECL ||
        !function_slot->allocation_alternatives || !ctx->allocation_paths)
        return;

    for (alternative = function_slot->allocation_alternatives;
         alternative; alternative = alternative->next) {
        SemanticFunctionAllocationEffect* effect;
        for (effect = alternative->effects; effect; effect = effect->next) {
            Slot* target = semantic_find_slot_by_identity(
                ctx, effect->target_slot_identity);
            uint64_t identity;
            if (!target) {
                report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A called function may free an outer allocation whose owner binding is no longer in scope.");
                return;
            }
            identity = target->allocation_identity;
            if (identity == 0u ||
                !semantic_find_active_allocation(ctx, identity)) {
                report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A called function may free an allocation handle that is moved, already released, or no longer active.");
                return;
            }
            if (semantic_allocation_has_active_borrows(ctx, identity)) {
                report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A called function may free an allocation that is still borrowed at this call site.");
                return;
            }
        }
    }

    for (caller_path = ctx->allocation_paths; caller_path;
         caller_path = caller_path->next) {
        for (alternative = function_slot->allocation_alternatives;
             alternative; alternative = alternative->next) {
            AllocationPathState* copy;
            if (ctx->is_speculative_fork &&
                combined_count >= SEMANTIC_RECURSIVE_EFFECT_MAX_PATHS) {
                semantic_allocation_paths_destroy(combined_head);
                semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
                return;
            }
            copy = (AllocationPathState*)semantic_callocate(
                ctx, 1u, sizeof(*copy));
            SemanticFunctionAllocationEffect* effect;
            if (!copy) goto apply_allocation_failure;
            if (!semantic_snapshot_allocations_clone(
                    ctx, caller_path->allocations, &copy->allocations) ||
                !semantic_released_allocations_clone(
                    ctx, caller_path->releases, &copy->releases)) {
                semantic_snapshot_allocations_destroy(copy->allocations);
                semantic_released_allocations_destroy(copy->releases);
                free(copy);
                goto apply_allocation_failure;
            }
            for (effect = alternative->effects; effect; effect = effect->next) {
                Slot* target = semantic_find_slot_by_identity(
                    ctx, effect->target_slot_identity);
                uint64_t identity = target ? target->allocation_identity : 0u;
                ActiveAllocation** link = &copy->allocations;
                ReleasedAllocation* release_event;
                ReleasedAllocation** release_tail;
                while (*link && (*link)->identity != identity)
                    link = &(*link)->next;
                if (!*link) {
                    semantic_snapshot_allocations_destroy(copy->allocations);
                    semantic_released_allocations_destroy(copy->releases);
                    free(copy);
                    report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "A function allocation-effect alternative is inconsistent with the caller's active allocation state.");
                    semantic_allocation_paths_destroy(combined_head);
                    return;
                }
                release_event = (ReleasedAllocation*)semantic_callocate(
                    ctx, 1u, sizeof(*release_event));
                if (!release_event) {
                    semantic_snapshot_allocations_destroy(copy->allocations);
                    semantic_released_allocations_destroy(copy->releases);
                    free(copy);
                    goto apply_allocation_failure;
                }
                release_event->identity = identity;
                release_event->origin = call_node;
                release_event->function_depth = (*link)->function_depth;
                release_event->allocation_scope_depth = (*link)->scope_depth;
                release_tail = &copy->releases;
                while (*release_tail) release_tail = &(*release_tail)->next;
                *release_tail = release_event;
                {
                    ActiveAllocation* released = *link;
                    *link = released->next;
                    free(released);
                }
            }
            if (combined_tail) combined_tail->next = copy;
            else combined_head = copy;
            combined_tail = copy;
            ++combined_count;
        }
    }

    semantic_allocation_paths_destroy(ctx->allocation_paths);
    ctx->allocation_paths = combined_head;
    return;

apply_allocation_failure:
    semantic_allocation_paths_destroy(combined_head);
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
}

static void semantic_validate_call_arguments(
    SemanticContext* ctx, ASTNode* call_node, Slot* function_slot,
    ASTNode* arguments, uint32_t parameter_offset
) {
    uint32_t argument_count = 0u;
    uint32_t positional_count = 0u;
    uint32_t expected_count;
    uint32_t minimum_count;
    ASTNode* argument;
    uint32_t argument_index = 0u;
    int call_error_baseline;
    ASTFuncDecl* declaration = NULL;
    const char* inferred_type_variable = NULL;
    typedef struct {
        Slot* owner;
        char* path;
        uint8_t is_mutable;
    } SemanticCallBorrow;
    SemanticCallBorrow* temporary_borrows = NULL;
    uint32_t temporary_borrow_count = 0u;

    if (!ctx || !function_slot) return;
    call_error_baseline = ctx->error_count;
    for (argument = arguments; argument; argument = argument->next) {
        ++argument_count;
        if (argument->type != AST_NAMED_ARG) ++positional_count;
    }

    if (function_slot->param_count < (int)parameter_offset) {
        report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Resolved method signature is inconsistent with its receiver mode.");
        return;
    }
    expected_count = (uint32_t)function_slot->param_count - parameter_offset;
    minimum_count = (uint32_t)function_slot->required_param_count > parameter_offset
        ? (uint32_t)function_slot->required_param_count - parameter_offset : 0u;
    if (function_slot->declaration_node &&
        (function_slot->declaration_node->type == AST_FUNC_DECL ||
         function_slot->declaration_node->type == AST_EXTERN_DECL)) {
        declaration = (ASTFuncDecl*)function_slot->declaration_node;
    }
    if (!function_slot->is_variadic && positional_count > expected_count) {
        char message[256];
        snprintf(message, sizeof(message), msg_get(ERR_SEMANTIC_ARG_COUNT),
            function_slot->name, (int)expected_count, (int)argument_count);
        report_error(ctx, call_node, ERR_SEMANTIC_ARG_COUNT, message);
    } else if (!declaration && argument_count < minimum_count) {
        char message[256];
        snprintf(message, sizeof(message), msg_get(ERR_SEMANTIC_ARG_COUNT),
            function_slot->name, (int)expected_count, (int)argument_count);
        report_error(ctx, call_node, ERR_SEMANTIC_ARG_COUNT, message);
    }

    if (argument_count) {
        temporary_borrows = (SemanticCallBorrow*)semantic_callocate(
            ctx, argument_count, sizeof(*temporary_borrows));
        if (!temporary_borrows) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            report_error(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to allocate temporary call-borrow tracking state.");
            return;
        }
    }

    {
        uint32_t positional_index = 0u;
        int named_arguments_started = 0;
        for (argument = arguments; argument; argument = argument->next,
             ++argument_index) {
            ASTNode* argument_value=argument;
            uint32_t parameter_index;
            const char* argument_type;
            const char* expected_type;
            ASTVarDecl* parameter = NULL;
            ASTNode* parameter_node = NULL;

            if (argument->type == AST_NAMED_ARG) {
                ASTNamedArg* named=(ASTNamedArg*)argument;
                uint32_t named_index=0u;
                int found=0;
                argument_value=named->value;
                if (declaration) {
                    uint32_t declaration_index = 0u;
                    for(parameter_node=declaration->params;parameter_node;
                        parameter_node=parameter_node->next) {
                        if(parameter_node->type==AST_VARIADIC_PARAM) break;
                        if(declaration_index++ < parameter_offset) continue;
                        if(parameter_node->type==AST_VAR_DECL &&
                           ((ASTVarDecl*)parameter_node)->name && named->name &&
                           strcmp(((ASTVarDecl*)parameter_node)->name,named->name)==0) {
                            found=1;
                            break;
                        }
                        ++named_index;
                    }
                }
                if(!found) {
                    char message[256];
                    snprintf(message,sizeof(message),
                        "Named argument '%s' does not match a parameter of '%s'.",
                        named->name?named->name:"",function_slot->name);
                    report_error(ctx,argument,ERR_SEMANTIC_ARG_TYPE,message);
                    continue;
                }
                {
                    ASTNode* previous;
                    int duplicate=0;
                    for(previous=arguments;previous!=argument;previous=previous->next) {
                        if(previous->type==AST_NAMED_ARG) {
                            ASTNamedArg* prior=(ASTNamedArg*)previous;
                            if(prior->name && named->name &&
                               strcmp(prior->name,named->name)==0) duplicate=1;
                        }
                    }
                    if(named_index<positional_index) duplicate=1;
                    if(duplicate) {
                        report_error(ctx,argument,ERR_SEMANTIC_REDEFINED,
                            "A function parameter cannot receive more than one argument.");
                        continue;
                    }
                }
                named_arguments_started=1;
                parameter_index=named_index+parameter_offset;
            } else {
                if(named_arguments_started) {
                    report_error(ctx,argument,ERR_SEMANTIC_ARG_TYPE,
                        "Positional arguments cannot follow named arguments.");
                }
                parameter_index=positional_index++ + parameter_offset;
            }
            argument_type=get_expr_type(ctx,argument_value);
            expected_type=function_slot->param_types &&
                parameter_index<(uint32_t)function_slot->param_count
                    ? function_slot->param_types[parameter_index] : NULL;

            if(declaration) {
                uint32_t current_index=0u;
                for(parameter_node=declaration->params;parameter_node;
                    parameter_node=parameter_node->next) {
                    if(parameter_node->type==AST_VARIADIC_PARAM) continue;
                    if(current_index==parameter_index) break;
                    ++current_index;
                }
                if(parameter_node && parameter_node->type==AST_VAR_DECL)
                    parameter=(ASTVarDecl*)parameter_node;
            }

            if (expected_type && semantic_type_is_any(ctx, expected_type) &&
                !(function_slot->declaration_node &&
                  function_slot->declaration_node->type == AST_EXTERN_DECL) &&
                semantic_expression_contains_allocation_handle(
                    ctx, argument_value)) {
                report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "An allocation-derived handle/address cannot cross an any parameter because the callee boundary has no allocation identity or lifetime contract.");
            }
            if (function_slot->declaration_node &&
                function_slot->declaration_node->type == AST_EXTERN_DECL &&
                semantic_expression_contains_allocation_handle(
                    ctx, argument_value)) {
                report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "An allocation-derived handle/address cannot cross an extern boundary without an explicit allocation-lifetime ABI contract.");
            }
            if (function_slot->is_variadic &&
                parameter_index >= (uint32_t)function_slot->param_count &&
                semantic_expression_contains_allocation_handle(
                    ctx, argument_value)) {
                report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "A variadic argument cannot carry an allocation-derived handle/address because the variadic contract has no allocation-lifetime tracking.");
            }
            if (expected_type &&
                !semantic_type_is_any(ctx, expected_type) &&
                !(function_slot->declaration_node &&
                  function_slot->declaration_node->type == AST_EXTERN_DECL) &&
                !(function_slot->is_variadic &&
                  parameter_index >= (uint32_t)function_slot->param_count) &&
                semantic_expression_contains_allocation_handle(
                    ctx, argument_value)) {
                uint8_t expected_domain =
                    semantic_memory_domain_from_type_name(expected_type);
                uint8_t actual_domain = semantic_allocation_memory_domain(
                    ctx, semantic_expression_allocation_identity(
                        ctx, argument_value));
                int explicit_owner_transfer =
                    ctx->ownership_transfer_source != NULL &&
                    ctx->ownership_transfer_call == call_node &&
                    function_slot->declaration_node &&
                    function_slot->declaration_node->type == AST_FUNC_DECL &&
                    ((ASTFuncDecl*)function_slot->declaration_node)->body != NULL &&
                    parameter && parameter->is_hard_typed &&
                    semantic_is_area_zone_type_name(expected_type) &&
                    expected_domain == actual_domain &&
                    semantic_pipe_source_is_argument(
                        ctx->ownership_transfer_source, call_node) &&
                    argument_value && argument_value->type == AST_IDENTIFIER &&
                    ctx->ownership_transfer_source->type == AST_IDENTIFIER &&
                    ((ASTIdentifier*)argument_value)->name &&
                    ((ASTIdentifier*)ctx->ownership_transfer_source)->name &&
                    strcmp(((ASTIdentifier*)argument_value)->name,
                           ((ASTIdentifier*)ctx->ownership_transfer_source)->name) == 0;
                /* A known memory-domain mismatch is diagnosed once by
                   the domain-specific argument diagnostic below. */
                int known_domain_mismatch =
                    expected_domain != SEMANTIC_MEMORY_DOMAIN_NONE &&
                    actual_domain != SEMANTIC_MEMORY_DOMAIN_NONE &&
                    expected_domain != actual_domain;
                if (!explicit_owner_transfer && !known_domain_mismatch) {
                    report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                        "An allocation-derived handle/address may cross a typed parameter only through an explicit -> ownership transfer to a matching area/zone parameter.");
                }
            }
            if (expected_type && semantic_type_is_any(ctx, expected_type) &&
                (semantic_expression_contains_safe_reference(
                    ctx, argument_value, 0u) ||
                 semantic_type_or_callback_contract_contains_safe_reference(
                    ctx, argument_type, 0u))) {
                report_issue(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "A safe reference cannot be passed through an any parameter because that would erase its owner and lifetime provenance.",
                    "Keep the argument typed as &T/&mut T, or pass an ordinary value/raw pointer when dynamic typing is required.",
                    "Keep the argument typed as &T/&mut T, or pass an ordinary value/raw pointer when dynamic typing is required.",
                    0, 0);
            }
            if (function_slot->declaration_node &&
                function_slot->declaration_node->type == AST_EXTERN_DECL &&
                !(expected_type && semantic_type_is_any(ctx, expected_type) &&
                  (semantic_expression_contains_safe_reference(
                       ctx, argument_value, 0u) ||
                   semantic_type_or_callback_contract_contains_safe_reference(
                       ctx, argument_type, 0u))) &&
                semantic_type_or_callback_contract_contains_safe_reference(
                    ctx, argument_type, 0u)) {
                report_issue(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "A safe reference or callback signature containing one cannot cross an extern call boundary without an explicit lifetime/ABI contract.",
                    "Pass a value or explicitly managed raw pointer, or wrap the external API with a typed Nexus Flow function that enforces the reference lifetime locally.",
                    "Pass a value or explicitly managed raw pointer, or wrap the external API with a typed Nexus Flow function that enforces the reference lifetime locally.",
                    0, 0);
            }
            if (function_slot->is_variadic &&
                parameter_index >= (uint32_t)function_slot->param_count &&
                semantic_type_or_callback_contract_contains_safe_reference(ctx, argument_type, 0u)) {
                report_issue(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                    "A variadic argument cannot carry a safe reference or a value that contains one; the variadic call contract has no element-level lifetime tracking.",
                    "Pass a value type or an explicitly managed raw pointer. Use a typed reference parameter when the callee needs a safe reference.",
                    "Pass a value type or an explicitly managed raw pointer. Use a typed reference parameter when the callee needs a safe reference.",
                    0, 0);
            }

            /* A direct &owner / &mut owner argument borrows for the duration
               of this call. Reference identifiers already carry a binding. */
            if (expected_type && argument_value &&
                argument_value->type == AST_UNARY_EXPR &&
                semantic_is_reference_type_name(expected_type)) {
                ASTUnaryExpr* borrow = (ASTUnaryExpr*)argument_value;
                if (borrow->op == TOKEN_BIT_AND ||
                    borrow->op == TOKEN_BORROW_MUT) {
                    Slot* owner = semantic_lvalue_root_slot(ctx, borrow->operand);
                    char* borrow_path = semantic_lvalue_path(ctx, borrow->operand);
                    int is_mutable = borrow->op == TOKEN_BORROW_MUT;
                    int expected_mutable =
                        semantic_is_mut_reference_type_name(expected_type);
                    int conflict = 0;
                    uint32_t k;
                    if (!owner || !semantic_is_lvalue(ctx, borrow->operand)) {
                        report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Temporary call borrow requires a safe storage lvalue with known provenance.");
                        conflict = 1;
                    } else if (is_mutable != expected_mutable) {
                        report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                            "Borrow mutability does not match the reference parameter.");
                        conflict = 1;
                    } else if (!borrow_path ||
                               semantic_borrow_conflicts(
                                   ctx, owner, borrow_path, is_mutable, NULL)) {
                        report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Temporary call borrow has unknown provenance or overlaps an active reference.");
                        conflict = 1;
                    }
                    for (k = 0u; !conflict && k < temporary_borrow_count; ++k) {
                        if (temporary_borrows[k].owner == owner &&
                            semantic_borrow_paths_overlap(
                                borrow_path, temporary_borrows[k].path) &&
                            (is_mutable || temporary_borrows[k].is_mutable)) {
                            report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH,
                                "Arguments in this call contain overlapping shared/exclusive borrows.");
                            conflict = 1;
                        }
                    }
                    if (!conflict) {
                        temporary_borrows[temporary_borrow_count].owner = owner;
                        temporary_borrows[temporary_borrow_count].path = borrow_path;
                        temporary_borrows[temporary_borrow_count].is_mutable =
                            (uint8_t)is_mutable;
                        borrow_path = NULL;
                        ++temporary_borrow_count;
                    }
                    free(borrow_path);
                }
            }

            if (argument_type && expected_type) {
                if (semantic_type_pattern_contains_variable(expected_type)) {
                    const char* inferred_base_type = NULL;
                    if (!semantic_unify_type_pattern(
                            ctx, expected_type, argument_type,
                            &inferred_base_type)) {
                        char message[384];
                        (void)snprintf(message, sizeof(message),
                            "Type variable pattern '%s' cannot match argument %u type '%s'.",
                            expected_type, (unsigned)(parameter_index + 1u),
                            argument_type);
                        report_error(ctx, argument, ERR_SEMANTIC_ARG_TYPE, message);
                    } else if (inferred_base_type) {
                        if (!inferred_type_variable)
                            inferred_type_variable = inferred_base_type;
                        else if (!are_types_compatible(
                                     ctx, inferred_type_variable,
                                     inferred_base_type)) {
                            char message[384];
                            (void)snprintf(message, sizeof(message),
                                "Type variable 't' was inferred as '%s', but argument %u requires incompatible base type '%s'.",
                                inferred_type_variable,
                                (unsigned)(parameter_index + 1u),
                                inferred_base_type);
                            report_error(ctx, argument,
                                ERR_SEMANTIC_ARG_TYPE, message);
                        }
                    }
                } else {
                    if (semantic_is_function_type_name(ctx, expected_type) &&
                        semantic_expression_may_be_null(ctx, argument_value)) {
                        report_issue(ctx, argument, ERR_SEMANTIC_ARG_TYPE,
                            "A nullable callback value cannot be passed to a non-null callback parameter.",
                            "Check the callback against null before passing it, or initialize it from a non-null callback value.",
                            "Check the callback against null before passing it, or initialize it from a non-null callback value.",
                            0, 0);
                    }
                    {
                        uint8_t expected_domain =
                            semantic_memory_domain_from_type_name(expected_type);
                        uint8_t actual_domain = semantic_allocation_memory_domain(
                            ctx, semantic_expression_allocation_identity(
                                ctx, argument_value));
                        if (expected_domain != SEMANTIC_MEMORY_DOMAIN_NONE &&
                            actual_domain != SEMANTIC_MEMORY_DOMAIN_NONE &&
                            expected_domain != actual_domain) {
                            const char* expected_name =
                                expected_domain == SEMANTIC_MEMORY_DOMAIN_AREA
                                    ? "area" : "zone";
                            const char* actual_name =
                                actual_domain == SEMANTIC_MEMORY_DOMAIN_AREA
                                    ? "area" : "zone";
                            char message[256];
                            (void)snprintf(message, sizeof(message),
                                msg_get(ERR_SEMANTIC_MEMORY_DOMAIN_MISMATCH),
                                expected_name, actual_name);
                            report_error(ctx, argument,
                                ERR_SEMANTIC_MEMORY_DOMAIN_MISMATCH, message);
                        } else if (!are_types_compatible(
                                       ctx, expected_type, argument_type)) {
                            char message[256];
                            snprintf(message, sizeof(message),
                                msg_get(ERR_SEMANTIC_ARG_TYPE),
                                (int)(parameter_index+1u),
                                expected_type, argument_type);
                            report_error(ctx, argument,
                                ERR_SEMANTIC_ARG_TYPE, message);
                        }
                    }
                }
            }
            if (parameter && parameter->inline_type &&
                parameter->inline_type->type == AST_ARRAY_TYPE &&
                argument_value && argument_value->type == AST_ARRAY_LITERAL) {
                semantic_validate_array_initializer(
                    ctx, argument_value,
                    ((ASTArrayType*)parameter->inline_type)->dimensions,
                    parameter->type_name);
            }
        }
    }

    /* Argument count alone cannot prove that named arguments supplied
       every required parameter (e.g. f(required, optional=...) called with
       only optional: value). Verify each required visible parameter by name. */
    if (declaration && ctx->error_count == call_error_baseline) {
        uint32_t visible_index;
        for (visible_index = positional_count;
             visible_index < minimum_count; ++visible_index) {
            ASTNode* parameter_node = declaration->params;
            uint32_t declaration_index = 0u;
            const char* required_name = NULL;
            int supplied = 0;
            while (parameter_node) {
                if (parameter_node->type == AST_VARIADIC_PARAM) break;
                if (declaration_index++ >= parameter_offset) {
                    if (declaration_index - 1u - parameter_offset ==
                        visible_index) {
                        if (parameter_node->type == AST_VAR_DECL)
                            required_name = ((ASTVarDecl*)parameter_node)->name;
                        break;
                    }
                }
                parameter_node = parameter_node->next;
            }
            if (required_name) {
                ASTNode* supplied_argument;
                for (supplied_argument = arguments; supplied_argument;
                     supplied_argument = supplied_argument->next) {
                    if (supplied_argument->type == AST_NAMED_ARG) {
                        ASTNamedArg* named = (ASTNamedArg*)supplied_argument;
                        if (named->name &&
                            strcmp(named->name, required_name) == 0) {
                            supplied = 1;
                            break;
                        }
                    }
                }
                if (!supplied) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Required parameter '%s' is missing from call to '%s'.",
                        required_name, function_slot->name
                            ? function_slot->name : "<callable>");
                    report_issue(ctx, call_node, ERR_SEMANTIC_ARG_COUNT,
                        message,
                        "Pass this required parameter positionally or by its declared name; only parameters with defaults may be omitted.",
                        "Pass this required parameter positionally or by its declared name; only parameters with defaults may be omitted.",
                        0, 0);
                    break;
                }
            }
        }
    }

    /* Apply callee free effects while temporary argument borrows are still
       active, so a callee cannot invalidate storage borrowed for this call. */
    semantic_apply_function_allocation_effects(ctx, call_node, function_slot);

    /* Release in reverse acquisition order, including after argument errors. */
    while (temporary_borrow_count > 0u) {
        SemanticCallBorrow* borrow =
            &temporary_borrows[--temporary_borrow_count];
        free(borrow->path);
    }
    free(temporary_borrows);
}
 
/* Imported function return types must not hide safe-reference storage or
 * callback contracts until the interface carries verified return-origin data. */
static int semantic_imported_type_contains_safe_reference(
    const OccSemanticImportEnvironment* environment,
    size_t binding_index, uint32_t source_type_id, unsigned int depth
) {
    OccSemanticImportedType type;
    OccSemanticImportEnvironmentBinding binding;
    size_t relation_count = 0u, i, symbol_index;
    int referenced_symbol_is_published = 0;
    if (!environment || source_type_id == 0u) return 0;
    if (depth > 64u) return 1;
    if (occ_semantic_import_environment_find_type(
            environment, binding_index, source_type_id, &type) !=
        OCC_SEMANTIC_IMPORT_ENV_OK)
        return 1; /* Unknown closure metadata is unsafe at this boundary. */
    if (type.kind == SEMANTIC_RESULT_TYPE_REFERENCE) return 1;
    if (type.kind == SEMANTIC_RESULT_TYPE_FUNCTION &&
        type.name && strchr(type.name, '&'))
        return 1;
    if (type.base_type_id &&
        semantic_imported_type_contains_safe_reference(
            environment, binding_index, type.base_type_id, depth + 1u))
        return 1;
    if (type.kind == SEMANTIC_RESULT_TYPE_USER_DEFINED &&
        type.referenced_symbol_id) {
        if (occ_semantic_import_environment_get_binding(
                environment, binding_index, &binding) !=
                OCC_SEMANTIC_IMPORT_ENV_OK ||
            !binding.module_interface ||
            (binding.module_interface->symbol_count &&
             !binding.module_interface->symbols))
            return 1;
        for (symbol_index = 0u;
             symbol_index < binding.module_interface->symbol_count;
             ++symbol_index) {
            if (binding.module_interface->symbols[symbol_index].source_symbol_id ==
                type.referenced_symbol_id) {
                referenced_symbol_is_published = 1;
                break;
            }
        }
        if (!referenced_symbol_is_published)
            return 1; /* A private nominal type has an incomplete public closure. */
    }
    if (type.referenced_symbol_id &&
        (type.kind == SEMANTIC_RESULT_TYPE_USER_DEFINED ||
         type.kind == SEMANTIC_RESULT_TYPE_AGGREGATE)) {
        if (occ_semantic_import_environment_get_relation_count(
                environment, binding_index, type.referenced_symbol_id,
                SEMANTIC_RESULT_RELATION_AGGREGATE_FIELD,
                &relation_count) != OCC_SEMANTIC_IMPORT_ENV_OK)
            return 1;
        for (i = 0u; i < relation_count; ++i) {
            OccSemanticImportedRelation relation;
            if (occ_semantic_import_environment_get_relation_at(
                    environment, binding_index, type.referenced_symbol_id,
                    SEMANTIC_RESULT_RELATION_AGGREGATE_FIELD,
                    i, &relation) != OCC_SEMANTIC_IMPORT_ENV_OK)
                return 1;
            if (relation.type_id &&
                semantic_imported_type_contains_safe_reference(
                    environment, binding_index, relation.type_id,
                    depth + 1u))
                return 1;
        }
    }
    return 0;
}

/* Resolve a qualified module function against the verified import catalog.
 * Temporary AST/Slot records borrow immutable interface metadata only during
 * validation; no imported memory is copied into the local symbol table. */
static const char* semantic_resolve_imported_call(
    SemanticContext* ctx, ASTNode* call_node, int validate_arguments,
    int* out_handled
) {
    ASTCall* call;
    ASTMemberAccess* access;
    ASTIdentifier* selector_node;
    size_t alias_index = 0u, namespace_index = 0u, binding_index = 0u;
    OccSemanticImportEnvironmentStatus alias_status, namespace_status;
    OccSemanticImportedSymbol symbol;
    OccSemanticImportedType return_type;
    OccSemanticImportEnvironmentBinding binding;
    size_t relation_count = 0u, i;
    OccSemanticImportedRelation* relations = NULL;
    OccSemanticImportedType* parameter_types = NULL;
    ASTVarDecl* parameters = NULL;
    Slot imported_slot;
    ASTFuncDecl imported_declaration;
    const char* result_type = NULL;
    uint8_t* ordinal_seen = NULL;
    char** param_type_names = NULL;
    int selector_recognized = 0;

    if (out_handled) *out_handled = 0;
    if (!ctx || !call_node || call_node->type != AST_FUNC_CALL ||
        !ctx->import_environment) return NULL;
    call = (ASTCall*)call_node;
    if (!call->callee || call->callee->type != AST_MEMBER_ACCESS) return NULL;
    access = (ASTMemberAccess*)call->callee;
    if (!access->object || access->object->type != AST_IDENTIFIER ||
        !access->member_name || !access->member_name[0]) return NULL;
    selector_node = (ASTIdentifier*)access->object;
    if (!selector_node->name || !selector_node->name[0]) return NULL;

    alias_status = occ_semantic_import_environment_find_alias(
        ctx->import_environment, selector_node->name, &alias_index);
    namespace_status = occ_semantic_import_environment_find_namespace(
        ctx->import_environment, selector_node->name, &namespace_index);
    if (alias_status == OCC_SEMANTIC_IMPORT_ENV_OK) {
        selector_recognized = 1;
        binding_index = alias_index;
    }
    if (alias_status == OCC_SEMANTIC_IMPORT_ENV_AMBIGUOUS ||
        namespace_status == OCC_SEMANTIC_IMPORT_ENV_AMBIGUOUS)
        selector_recognized = 1;
    if (namespace_status == OCC_SEMANTIC_IMPORT_ENV_OK) {
        if (selector_recognized && binding_index != namespace_index &&
            alias_status == OCC_SEMANTIC_IMPORT_ENV_OK) {
            if (out_handled) *out_handled = 1;
            if (validate_arguments)
                report_issue(ctx, call_node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "The selector matches both an import alias and a different namespace binding.",
                    "Use a selector that identifies exactly one imported module.",
                    "Use a selector that identifies exactly one imported module.",
                    0, 0);
            return NULL;
        }
        selector_recognized = 1;
        binding_index = namespace_index;
    }
    if (!selector_recognized) return NULL;
    if (out_handled) *out_handled = 1;
    if (find_slot(ctx, selector_node->name)) {
        if (validate_arguments)
            report_issue(ctx, call_node, ERR_SEMANTIC_REDEFINED,
                "The import selector conflicts with a local declaration in this scope chain.",
                "Rename the local declaration or choose a unique import alias/namespace.",
                "Rename the local declaration or choose a unique import alias/namespace.",
                0, 0);
        return NULL;
    }

#define IMPORT_CALL_ERROR(message_text, suggestion_text) do { \
    if (validate_arguments) report_issue(ctx, call_node, \
        ERR_SEMANTIC_TYPE_MISMATCH, (message_text), \
        (suggestion_text), (suggestion_text), 0, 0); \
    result_type = NULL; \
    goto cleanup; \
} while (0)

    if (alias_status == OCC_SEMANTIC_IMPORT_ENV_AMBIGUOUS ||
        namespace_status == OCC_SEMANTIC_IMPORT_ENV_AMBIGUOUS)
        IMPORT_CALL_ERROR(
            "The module selector is ambiguous across imported bindings.",
            "Give each imported module a unique alias and namespace selector.");
    if (occ_semantic_import_environment_get_binding(
            ctx->import_environment, binding_index, &binding) !=
        OCC_SEMANTIC_IMPORT_ENV_OK)
        IMPORT_CALL_ERROR(
            "The selected import binding is unavailable.",
            "Check the module import record and verified interface.");
    if (occ_semantic_import_environment_find_symbol(
            ctx->import_environment, binding_index, access->member_name,
            &symbol) != OCC_SEMANTIC_IMPORT_ENV_OK)
        IMPORT_CALL_ERROR(
            "The selected module does not export a unique symbol with this name.",
            "Check the spelling and ensure the declaration is PUBLIC or EXPORTED.");
    if ((symbol.flags & (SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC |
                         SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED)) == 0u)
        IMPORT_CALL_ERROR(
            "The selected module symbol is not marked PUBLIC or EXPORTED.",
            "Expose the declaration through the module's public interface.");
    if (symbol.kind != SEMANTIC_RESULT_SYMBOL_FUNCTION)
        IMPORT_CALL_ERROR(
            "The selected imported symbol is not a function.",
            "Call an exported function or use a supported exported value/type.");
    if (symbol.source_type_id == 0u ||
        occ_semantic_import_environment_find_type(
            ctx->import_environment, binding_index, symbol.source_type_id,
            &return_type) != OCC_SEMANTIC_IMPORT_ENV_OK ||
        !return_type.name || !return_type.name[0])
        IMPORT_CALL_ERROR(
            "The imported function has no valid return-type metadata.",
            "Rebuild the module interface from a finalized SemanticResult.");
    result_type = return_type.name;
    if (semantic_imported_type_contains_safe_reference(
            ctx->import_environment, binding_index,
            symbol.source_type_id, 0u))
        IMPORT_CALL_ERROR(
            "The imported function returns a safe reference or a value containing one, but its cross-module lifetime origin is not represented in the module interface.",
            "Return an owned value, or extend the module interface with verified reference-return provenance before exposing this function.");
    if (!validate_arguments) return result_type;
    if (occ_semantic_import_environment_get_relation_count(
            ctx->import_environment, binding_index, symbol.source_symbol_id,
            SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER,
            &relation_count) != OCC_SEMANTIC_IMPORT_ENV_OK)
        IMPORT_CALL_ERROR(
            "The imported function parameter metadata could not be enumerated.",
            "Rebuild the module interface and verify its relation table.");
    if (relation_count > (size_t)INT_MAX ||
        relation_count > SIZE_MAX / sizeof(*relations) ||
        relation_count > SIZE_MAX / sizeof(*parameter_types) ||
        relation_count > SIZE_MAX / sizeof(*parameters) ||
        relation_count > SIZE_MAX / sizeof(*ordinal_seen) ||
        relation_count > SIZE_MAX / sizeof(*param_type_names))
        IMPORT_CALL_ERROR(
            "The imported function signature exceeds the host size limit.",
            "Reduce the exported parameter count or rebuild the module interface.");
    if (relation_count) {
        relations = (OccSemanticImportedRelation*)calloc(
            relation_count, sizeof(*relations));
        parameter_types = (OccSemanticImportedType*)calloc(
            relation_count, sizeof(*parameter_types));
        parameters = (ASTVarDecl*)calloc(relation_count, sizeof(*parameters));
        ordinal_seen = (uint8_t*)calloc(relation_count, sizeof(*ordinal_seen));
        param_type_names = (char**)calloc(
            relation_count, sizeof(*param_type_names));
        if (!relations || !parameter_types || !parameters ||
            !ordinal_seen || !param_type_names)
            IMPORT_CALL_ERROR(
                "Unable to allocate temporary imported function signature metadata.",
                "Reduce signature complexity or available memory pressure.");
    }
    memset(&imported_slot, 0, sizeof(imported_slot));
    memset(&imported_declaration, 0, sizeof(imported_declaration));
    {
        size_t fixed_parameter_count = 0u;
        int imported_is_variadic = 0;
        for (i = 0u; i < relation_count; ++i) {
            if (occ_semantic_import_environment_get_relation_at(
                    ctx->import_environment, binding_index,
                    symbol.source_symbol_id,
                    SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER,
                    i, &relations[i]) != OCC_SEMANTIC_IMPORT_ENV_OK)
                IMPORT_CALL_ERROR(
                    "The imported function parameter metadata could not be read.",
                    "Rebuild the module interface and verify its relation table.");
            if (relations[i].ordinal >= relation_count ||
                ordinal_seen[relations[i].ordinal] ||
                !relations[i].name || !relations[i].name[0])
                IMPORT_CALL_ERROR(
                    "The imported function has duplicate, missing, or invalid parameter metadata.",
                    "Rebuild the module interface with a complete ordered function signature.");
            ordinal_seen[relations[i].ordinal] = 1u;

            /* The SemanticResult relation for AST_VARIADIC_PARAM deliberately
               has the stable name "..." and no type. Preserve it as a marker
               rather than treating it as a malformed ordinary parameter. */
            if (strcmp(relations[i].name, "...") == 0) {
                if (relations[i].type_id != 0u ||
                    relations[i].ordinal + 1u != relation_count ||
                    imported_is_variadic)
                    IMPORT_CALL_ERROR(
                        "The imported function has an invalid variadic parameter marker.",
                        "Rebuild the module interface with one final untyped variadic marker.");
                imported_is_variadic = 1;
                parameters[relations[i].ordinal].base.type =
                    AST_VARIADIC_PARAM;
                continue;
            }
            if (relations[i].type_id == 0u ||
                occ_semantic_import_environment_find_type(
                    ctx->import_environment, binding_index,
                    relations[i].type_id, &parameter_types[i]) !=
                    OCC_SEMANTIC_IMPORT_ENV_OK ||
                !parameter_types[i].name || !parameter_types[i].name[0])
                IMPORT_CALL_ERROR(
                    "The imported function has duplicate, missing, or invalid parameter metadata.",
                    "Rebuild the module interface with a complete ordered function signature.");
            parameters[relations[i].ordinal].base.type = AST_VAR_DECL;
            parameters[relations[i].ordinal].name = (char*)relations[i].name;
            parameters[relations[i].ordinal].type_name =
                (char*)parameter_types[i].name;
            param_type_names[relations[i].ordinal] =
                (char*)parameter_types[i].name;
            ++fixed_parameter_count;
        }
        for (i = 0u; i < relation_count; ++i) {
            if (!ordinal_seen[i])
                IMPORT_CALL_ERROR(
                    "The imported function parameter ordinals are not contiguous.",
                    "Rebuild the module interface with zero-based contiguous parameter ordinals.");
            if (i + 1u < relation_count)
                parameters[i].base.next = (ASTNode*)&parameters[i + 1u];
        }
        if (fixed_parameter_count > (size_t)INT_MAX)
            IMPORT_CALL_ERROR(
                "The imported function has too many fixed parameters.",
                "Reduce the exported parameter count or rebuild the module interface.");
        imported_declaration.base.type = AST_FUNC_DECL;
        imported_declaration.name = (char*)symbol.name;
        imported_declaration.params = relation_count
            ? (ASTNode*)&parameters[0] : NULL;
        imported_declaration.return_type = (char*)result_type;
        imported_slot.name = (char*)symbol.name;
        imported_slot.kind = SLOT_FUNC;
        imported_slot.type_name = (char*)result_type;
        imported_slot.declaration_node = (ASTNode*)&imported_declaration;
        imported_slot.param_count = (int)fixed_parameter_count;
        imported_slot.required_param_count = (int)fixed_parameter_count;
        imported_slot.is_variadic = imported_is_variadic;
        imported_slot.param_types = param_type_names;
    }

    /* The imported signature is now reconstructed from verified interface
       metadata. Run the same validator used by local, extern and Group calls
       while the temporary declaration and parameter arrays are still alive. */
    semantic_validate_call_arguments(
        ctx, call_node, &imported_slot, call->args, 0u);

cleanup:
    free(relations);
    free(parameter_types);
    free(parameters);
    free(ordinal_seen);
    free(param_type_names);
#undef IMPORT_CALL_ERROR
    return result_type;
}

static ASTNode* semantic_find_type_variable_argument(
    Slot* function_slot, ASTNode* arguments, uint32_t parameter_offset,
    const char** out_pattern
) {
    uint32_t parameter_index;
    ASTFuncDecl* declaration = NULL;
    ASTNode* parameter_node = NULL;
    const char* parameter_name = NULL;
    uint32_t positional_index = 0u;
    ASTNode* argument;

    if (out_pattern) *out_pattern = NULL;
    if (!function_slot || !function_slot->param_types || !arguments ||
        function_slot->param_count < (int)parameter_offset) return NULL;

    for (parameter_index = parameter_offset;
         parameter_index < (uint32_t)function_slot->param_count;
         ++parameter_index) {
        const char* expected_type = function_slot->param_types[parameter_index];
        while (expected_type && *expected_type == '!') ++expected_type;
        if (expected_type &&
            semantic_type_pattern_contains_variable(expected_type)) {
            if (out_pattern)
                *out_pattern = function_slot->param_types[parameter_index];
            break;
        }
    }
    if (parameter_index >= (uint32_t)function_slot->param_count) return NULL;

    if (function_slot->declaration_node &&
        (function_slot->declaration_node->type == AST_FUNC_DECL ||
         function_slot->declaration_node->type == AST_EXTERN_DECL)) {
        declaration = (ASTFuncDecl*)function_slot->declaration_node;
    }
    if (declaration) {
        uint32_t current_index = 0u;
        for (parameter_node = declaration->params; parameter_node;
             parameter_node = parameter_node->next) {
            if (parameter_node->type == AST_VARIADIC_PARAM) continue;
            if (current_index++ == parameter_index) break;
        }
        if (parameter_node && parameter_node->type == AST_VAR_DECL)
            parameter_name = ((ASTVarDecl*)parameter_node)->name;
    }

    for (argument = arguments; argument; argument = argument->next) {
        if (argument->type == AST_NAMED_ARG) {
            ASTNamedArg* named = (ASTNamedArg*)argument;
            if (parameter_name && named->name &&
                strcmp(parameter_name, named->name) == 0)
                return named->value;
        } else {
            if (positional_index == parameter_index - parameter_offset)
                return argument;
            ++positional_index;
        }
    }
    return NULL;
}

static const char* semantic_group_member_name(const ASTNode* member) {
    if (!member) return NULL;
    switch (member->type) {
        case AST_METHOD:
            return ((const ASTMethod*)member)->public_name;
        case AST_GROUP_DECL:
            return ((const ASTGroupDecl*)member)->name;
        case AST_STRUCT_DECL:
        case AST_UNION_DECL:
            return ((const ASTStructDecl*)member)->name;
        case AST_ENUM_DECL:
            return ((const ASTEnumDecl*)member)->name;
        case AST_FUNC_DECL:
        case AST_EXTERN_DECL:
            return ((const ASTFuncDecl*)member)->name;
        case AST_VAR_DECL:
            return ((const ASTVarDecl*)member)->name;
        case AST_NEWTYPE_DECL:
            return ((const ASTNewTypeDecl*)member)->name;
        default:
            return NULL;
    }
}

static ASTMethod* semantic_group_default_handler(
    const ASTGroupDecl* group
) {
    const ASTNode* member;
    if (!group) return NULL;
    for (member = group->members; member; member = member->next) {
        if (member->type == AST_METHOD) {
            ASTMethod* method = (ASTMethod*)member;
            if (method->public_name &&
                strcmp(method->public_name, "default") == 0 &&
                method->implementation &&
                method->implementation->type == AST_BLOCK) return method;
        }
    }
    return NULL;
}

static int semantic_array_field_has_fixed_storage(const ASTNode* inline_type) {
    const ASTArrayType* array_type;
    const ASTNode* dimension;
    if (!inline_type || inline_type->type != AST_ARRAY_TYPE) return 0;
    array_type = (const ASTArrayType*)inline_type;
    if (!array_type->dimensions) return 0;
    for (dimension = array_type->dimensions; dimension;
         dimension = dimension->next) {
        const ASTArrayDimension* item;
        if (dimension->type != AST_ARRAY_DIMENSION) return 0;
        item = (const ASTArrayDimension*)dimension;
        /* A dynamic dimension stores an indirection and breaks the
           by-value layout cycle. */
        if (!item->length) return 0;
    }
    return 1;
}

static int semantic_type_reaches_aggregate_by_value(
    SemanticContext* ctx,
    const char* type_name,
    const char* aggregate_name,
    unsigned depth
) {
    Slot* type_slot;
    FieldInfo* field;
    const char* name = type_name;
    if (!ctx || !name || !aggregate_name || depth >= 64u) return 0;
    if (*name == '!') ++name;
    /* Indirection breaks a by-value layout cycle. */
    if (*name == '*' || *name == '&' || strncmp(name, "f:(", 3u) == 0)
        return 0;
    if (strcmp(name, aggregate_name) == 0) return 1;
    type_slot = find_slot(ctx, name);
    if (!type_slot) return 0;
    if (type_slot->kind == SLOT_NEWTYPE)
        return semantic_type_reaches_aggregate_by_value(
            ctx, type_slot->type_name, aggregate_name, depth + 1u);
    if (type_slot->kind != SLOT_STRUCT && type_slot->kind != SLOT_UNION)
        return 0;
    for (field = type_slot->fields; field; field = field->next) {
        if (semantic_type_reaches_aggregate_by_value(
                ctx, field->type_name, aggregate_name, depth + 1u))
            return 1;
    }
    return 0;
}

static void semantic_validate_aggregate_field_names(
    SemanticContext* ctx,
    const char* aggregate_name,
    ASTNode* fields
) {
    ASTNode* current;
    for (current = fields; current; current = current->next) {
        ASTVarDecl* field;
        ASTNode* previous;
        if (current->type != AST_VAR_DECL) {
            report_error(ctx, current, ERR_SEMANTIC_TYPE_MISMATCH,
                "Aggregate field list contains a non-variable declaration node.");
            continue;
        }
        field = (ASTVarDecl*)current;
        if (!field->name || !field->name[0]) {
            char message[256];
            if (aggregate_name) {
                (void)snprintf(message, sizeof(message),
                    "Aggregate '%s' requires every field to have a non-empty name.",
                    aggregate_name);
            } else {
                (void)snprintf(message, sizeof(message),
                    "Anonymous aggregate requires every field to have a non-empty name.");
            }
            report_error(ctx, current, ERR_SEMANTIC_TYPE_MISMATCH, message);
            continue;
        }
        for (previous = fields; previous && previous != current;
             previous = previous->next) {
            ASTVarDecl* earlier;
            if (previous->type != AST_VAR_DECL) continue;
            earlier = (ASTVarDecl*)previous;
            if (earlier->name && strcmp(earlier->name, field->name) == 0) {
                char message[320];
                if (aggregate_name) {
                    (void)snprintf(message, sizeof(message),
                        "Aggregate '%s' declares field '%s' more than once.",
                        aggregate_name, field->name);
                } else {
                    (void)snprintf(message, sizeof(message),
                        "Anonymous aggregate declares field '%s' more than once.",
                        field->name);
                }
                report_error(ctx, current, ERR_SEMANTIC_REDEFINED, message);
                break;
            }
        }
    }
}

static void semantic_validate_group_member_names(
    SemanticContext* ctx, ASTGroupDecl* group
) {
    const ASTNode* member;
    if (!ctx || !group) return;
    for (member = group->members; member; member = member->next) {
        const char* name = semantic_group_member_name(member);
        const ASTNode* previous;
        if (!name || !*name) continue;
        for (previous = group->members; previous && previous != member;
             previous = previous->next) {
            const char* previous_name = semantic_group_member_name(previous);
            if (previous_name && strcmp(previous_name, name) == 0) {
                char message[256];
                snprintf(message, sizeof(message),
                    "Group member '%s' is declared more than once.", name);
                report_error(ctx, (ASTNode*)member, ERR_SEMANTIC_REDEFINED, message);
                break;
            }
        }
    }
}
static void semantic_register_fast_exec_labels(
    SemanticContext* ctx,
    ASTNode* statements
) {
    ASTNode* current;
    for (current = statements; current; current = current->next) {
        ASTAsmLabel* label;
        Slot* existing;
        Slot* slot;
        if (current->type != AST_ASM_LABEL) continue;
        label = (ASTAsmLabel*)current;
        if (!label->label || !label->label[0]) {
            report_error(ctx, current, ERR_SEMANTIC_TYPE_MISMATCH,
                "ASM label name cannot be empty.");
            continue;
        }
        existing = find_slot(ctx, label->label);
        if (existing && existing->kind == SLOT_LABEL &&
            existing->fast_exec_owner == ctx->current_fast_exec_owner) {
            char message[256];
            snprintf(message, sizeof(message),
                "ASM label '%s' is declared more than once in this FASTEXEC block.",
                label->label);
            report_error(ctx, current, ERR_SEMANTIC_REDEFINED, message);
            continue;
        }
        slot = add_slot(ctx, label->label, SLOT_LABEL, 0, NULL,
            current, 0, 0, 0, 0u);
        if (slot) {
            semantic_record_annotation(
                ctx, current, slot, NULL, SEMANTIC_RESULT_VALUE_UNSPECIFIED);
        }
    }
}

static Slot* semantic_find_fast_exec_label_literal(
    SemanticContext* ctx,
    const ASTLiteral* literal
) {
    size_t length;
    Slot* current;
    if (!ctx || !ctx->current_fast_exec_owner || !literal ||
        literal->type != TOKEN_STRING || !literal->string_value)
        return NULL;
    length = literal->string_length;
    if (length == 0u || memchr(literal->string_value, '\0', length) != NULL)
        return NULL;
    for (current = ctx->head; current; current = current->next) {
        if (current->kind == SLOT_LABEL &&
            current->fast_exec_owner == ctx->current_fast_exec_owner &&
            current->name && strlen(current->name) == length &&
            memcmp(current->name, literal->string_value, length) == 0)
            return current;
    }
    return NULL;
}

static int semantic_check_asm_intrinsic(
    SemanticContext* ctx,
    ASTNode* node,
    ASTCall* call
) {
    const char* intrinsic_name;
    ASTLiteral* argument;
    Slot* label_slot;
    if (!call || !call->callee || call->callee->type != AST_IDENTIFIER)
        return 0;
    intrinsic_name = ((ASTIdentifier*)call->callee)->name;
    if (!intrinsic_name ||
        (strcmp(intrinsic_name, "asmcall") != 0 &&
         strcmp(intrinsic_name, "asmjmp") != 0))
        return 0;

    if (!ctx->current_fast_exec_owner) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "asmcall/asmjmp may only be used inside a FASTEXEC block.");
    } else if (!call->args || call->args->type != AST_LITERAL ||
        ((ASTLiteral*)call->args)->type != TOKEN_STRING ||
        !((ASTLiteral*)call->args)->string_value ||
        call->args->next != NULL) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "asmcall/asmjmp requires exactly one string-literal ASM label name.");
    } else {
        argument = (ASTLiteral*)call->args;
        label_slot = semantic_find_fast_exec_label_literal(
            ctx, argument);
        if (!label_slot) {
            char message[256];
            snprintf(message, sizeof(message),
                "ASM label %s is not declared in the current FASTEXEC block.",
                argument->string_value);
            report_error(ctx, node, ERR_SEMANTIC_UNDEFINED, message);
        }
    }
    semantic_record_annotation(
        ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
    return 1;
}

static ThreadBlockEntry* semantic_find_thread_block(
    const SemanticContext* ctx, const char* name
) {
    ThreadBlockEntry* entry = ctx ? ctx->thread_blocks : NULL;
    if (!name) return NULL;
    while (entry) {
        if (entry->name && strcmp(entry->name, name) == 0) return entry;
        entry = entry->next;
    }
    return NULL;
}

static int semantic_register_thread_block(
    SemanticContext* ctx, ASTThreadBlock* block
) {
    ThreadBlockEntry* entry;
    if (!ctx || !block || !block->name || !block->name[0]) return 0;
    if (semantic_find_thread_block(ctx, block->name)) {
        char message[256];
        snprintf(message, sizeof(message),
            "Thread block '%s' is already declared; thread block names must be unique.",
            block->name);
        report_error(ctx, (ASTNode*)block, ERR_SEMANTIC_REDEFINED, message);
        return 0;
    }
    entry = (ThreadBlockEntry*)semantic_callocate(ctx, 1u, sizeof(*entry));
    if (!entry) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        report_error(ctx, (ASTNode*)block, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to register thread_block: out of memory.");
        return 0;
    }
    entry->name = semantic_duplicate(ctx, block->name);
    if (!entry->name) {
        free(entry);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        report_error(ctx, (ASTNode*)block, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to copy thread_block name: out of memory.");
        return 0;
    }
    entry->declaration = (ASTNode*)block;
    if (ctx->thread_block_tail) ctx->thread_block_tail->next = entry;
    else ctx->thread_blocks = entry;
    ctx->thread_block_tail = entry;
    return 1;
}

static int semantic_register_thread_capture(
    SemanticContext* ctx, Slot* source, ASTNode* use_node
) {
    ThreadBlockEntry* block;
    ThreadBlockCapture* capture;
    if (!ctx || !source || !use_node ||
        !(block = ctx->active_thread_block)) return 1;
    if (source->kind != SLOT_VAR ||
        (uint32_t)source->depth > block->capture_base_depth) return 1;
    if (semantic_type_contains_safe_reference(
            ctx, source->type_name, 0u) ||
        source->allocation_identity != 0u ||
        semantic_type_contains_allocation_handle(
            ctx, source->type_name, 0u)) {
        report_error(ctx, use_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Thread copy() cannot capture a safe reference or allocation-derived handle: copying the handle value does not extend or transfer the backing allocation lifetime.");
        return 0;
    }
    if (ctx->thread_capture_copy_depth == 0u) {
        char message[256];
        (void)snprintf(message, sizeof(message),
            "Thread block cannot directly access outer variable '%s'; capture its value explicitly with copy(%s).",
            source->name ? source->name : "<unnamed>",
            source->name ? source->name : "<unnamed>");
        report_error(ctx, use_node, ERR_SEMANTIC_TYPE_MISMATCH, message);
        return 0;
    }

    for (capture = block->captures; capture; capture = capture->next) {
        if ((source->symbol_id != 0u &&
             capture->symbol_id == source->symbol_id) ||
            (source->symbol_id == 0u &&
             capture->source_declaration == source->declaration_node))
            return 1;
    }

    capture = (ThreadBlockCapture*)semantic_callocate(ctx, 1u, sizeof(*capture));
    if (!capture) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        report_error(ctx, use_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to record thread_block value capture: out of memory.");
        return 0;
    }
    capture->name = semantic_duplicate(ctx, source->name ? source->name : "");
    capture->type_name = semantic_duplicate(
        ctx, source->type_name ? source->type_name : "");
    if (!capture->name || !capture->type_name) {
        free(capture->name);
        free(capture->type_name);
        free(capture);
        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
        report_error(ctx, use_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to copy thread_block capture metadata: out of memory.");
        return 0;
    }
    capture->symbol_id = source->symbol_id;
    capture->source_scope_id = source->scope_id;
    capture->source_depth = (uint32_t)source->depth;
    capture->first_use = use_node;
    capture->source_declaration = source->declaration_node;
    if (block->capture_tail) block->capture_tail->next = capture;
    else block->captures = capture;
    block->capture_tail = capture;
    ++block->capture_count;
    return 1;
}

static void semantic_validate_spawn_call(
    SemanticContext* ctx, ASTNode* node, ASTCall* call
) {
    ASTNode* argument;
    const char* name;
    if (!ctx || !call || !call->callee ||
        call->callee->type != AST_IDENTIFIER) return;
    name = ((ASTIdentifier*)call->callee)->name;
    if (!name || strcmp(name, "spawn") != 0) return;
    argument = call->args;
    if (!argument || argument->next || argument->type != AST_IDENTIFIER) {
        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
            "spawn requires exactly one identifier naming a declared thread_block.");
        return;
    }
    name = ((ASTIdentifier*)argument)->name;
    if (!name) {
        report_error(ctx, argument, ERR_SEMANTIC_UNDEFINED,
            "spawn requires a named thread_block or a declared zero-argument function.");
        return;
    }
    /* spawn accepts either a named AST_THREAD_BLOCK payload or a function
       entry point. The parser intentionally treats both as module API calls. */
    if (semantic_find_thread_block(ctx, name)) return;
    {
        Slot* target = find_slot(ctx, name);
        if (target && target->kind == SLOT_FUNC) {
            ASTNode* declaration = target->declaration_node;
            ASTFuncDecl* function = declaration && declaration->type == AST_FUNC_DECL
                ? (ASTFuncDecl*)declaration : NULL;
            if (function && !function->params) return;
            report_error(ctx, argument, ERR_SEMANTIC_TYPE_MISMATCH,
                "spawn function entry must have zero parameters; pass arguments through an explicit Thread payload or API.");
            return;
        }
    }
    {
        char message[256];
        snprintf(message, sizeof(message),
            "spawn target '%s' is neither a declared thread_block nor a zero-argument function.",
            name);
        report_error(ctx, argument, ERR_SEMANTIC_UNDEFINED, message);
    }
}

static void semantic_copy_shared_reference_binding(
    SemanticContext* ctx, Slot* target, Slot* source, ASTNode* assignment
);

/* Resolve a conservative returned-reference contract: every reachable
   return in the supported statement forms must return the same ref parameter. */
typedef struct SemanticReturnedReferenceAlias {
    const char* name;
    int parameter_index;
    struct SemanticReturnedReferenceAlias* next;
} SemanticReturnedReferenceAlias;

static int semantic_returned_reference_parameter_index(
    const char* name, const ASTNode* params,
    const SemanticReturnedReferenceAlias* aliases
) {
    const ASTNode* parameter;
    int index = 0;
    if (!name) return -1;
    for (parameter = params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VAR_DECL) {
            const ASTVarDecl* declaration = (const ASTVarDecl*)parameter;
            if (declaration->name &&
                strcmp(declaration->name, name) == 0 &&
                semantic_is_reference_type_name(declaration->type_name))
                return index;
            ++index;
        } else if (parameter->type != AST_VARIADIC_PARAM) {
            return -1;
        }
    }
    for (; aliases; aliases = aliases->next) {
        if (aliases->name && strcmp(aliases->name, name) == 0)
            return aliases->parameter_index;
    }
    return -1;
}

static void semantic_returned_reference_alias_restore(
    SemanticReturnedReferenceAlias** aliases,
    SemanticReturnedReferenceAlias* marker
) {
    while (aliases && *aliases != marker) {
        SemanticReturnedReferenceAlias* removed = *aliases;
        *aliases = removed->next;
        free(removed);
    }
}

static int semantic_scan_returned_reference_parameter(
    SemanticContext* ctx, const ASTNode* node, const ASTNode* params, int* selected, int* saw_return,
    SemanticReturnedReferenceAlias** aliases
) {
    const ASTNode* current;
    if (!node) return 1;
    for (current = node; current; current = current->next) {
        if (current->type == AST_RETURN) {
            const ASTUnaryExpr* ret = (const ASTUnaryExpr*)current;
            const char* returned_name;
            int matched;
            if (!ret->operand || ret->operand->type != AST_IDENTIFIER)
                return 0;
            returned_name = ((const ASTIdentifier*)ret->operand)->name;
            matched = semantic_returned_reference_parameter_index(
                returned_name, params, aliases ? *aliases : NULL);
            if (matched < 0 || (*saw_return && *selected != matched))
                return 0;
            *selected = matched;
            *saw_return = 1;
        } else if (current->type == AST_VAR_DECL) {
            const ASTVarDecl* declaration = (const ASTVarDecl*)current;
            if (declaration->name &&
                semantic_is_reference_type_name(declaration->type_name) &&
                declaration->initializer &&
                declaration->initializer->type == AST_IDENTIFIER) {
                int origin = semantic_returned_reference_parameter_index(
                    ((const ASTIdentifier*)declaration->initializer)->name,
                    params, aliases ? *aliases : NULL);
                if (origin >= 0) {
                    SemanticReturnedReferenceAlias* alias =
                        (SemanticReturnedReferenceAlias*)semantic_allocate(ctx, sizeof(*alias));
                    if (!alias) {
                        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                        return 0;
                    }
                    alias->name = declaration->name;
                    alias->parameter_index = origin;
                    alias->next = aliases ? *aliases : NULL;
                    if (aliases) *aliases = alias;
                    else free(alias);
                }
            }
        } else if (current->type == AST_ASSIGNMENT) {
            const ASTBinaryExpr* assignment = (const ASTBinaryExpr*)current;
            if (aliases && assignment->left &&
                assignment->left->type == AST_IDENTIFIER) {
                const char* assigned_name =
                    ((const ASTIdentifier*)assignment->left)->name;
                const SemanticReturnedReferenceAlias* alias;
                for (alias = *aliases; alias; alias = alias->next) {
                    if (alias->name && assigned_name &&
                        strcmp(alias->name, assigned_name) == 0) {
                        /* Rebinding changes the origin; without a full CFG
                           merge this function's returned-origin inference fails closed. */
                        return 0;
                    }
                }
            }
        } else if (current->type == AST_BLOCK) {
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, ((const ASTBlock*)current)->statements,
                params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_IF) {
            const ASTIf* branch = (const ASTIf*)current;
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int then_ok = semantic_scan_returned_reference_parameter(
                ctx, branch->then_branch, params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!then_ok) return 0;
            if (!semantic_scan_returned_reference_parameter(
                    ctx, branch->else_branch, params, selected, saw_return, aliases))
                return 0;
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
        } else if (current->type == AST_LOOP) {
            const ASTLoop* loop = (const ASTLoop*)current;
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, loop->body, params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_SELECT) {
            const ASTNode* arm;
            for (arm = ((const ASTSelect*)current)->arms; arm; arm = arm->next) {
                SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
                int ok = arm->type == AST_SELECT_ARM &&
                    semantic_scan_returned_reference_parameter(
                        ctx, ((const ASTSelectArm*)arm)->body,
                        params, selected, saw_return, aliases);
                if (aliases)
                    semantic_returned_reference_alias_restore(aliases, marker);
                if (!ok) return 0;
            }
        } else if (current->type == AST_SCAN) {
            const ASTNode* arm;
            for (arm = ((const ASTScan*)current)->arms; arm; arm = arm->next) {
                SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
                int ok = arm->type == AST_SCAN_ARM &&
                    semantic_scan_returned_reference_parameter(
                        ctx, ((const ASTScanArm*)arm)->body,
                        params, selected, saw_return, aliases);
                if (aliases)
                    semantic_returned_reference_alias_restore(aliases, marker);
                if (!ok) return 0;
            }
        } else if (current->type == AST_NEXUS_FLOW) {
            const ASTNexusFlow* flow = (const ASTNexusFlow*)current;
            if (!semantic_scan_returned_reference_parameter(
                    ctx, flow->right, params, selected, saw_return, aliases)) return 0;
        } else if (current->type == AST_DEFER) {
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, ((const ASTDefer*)current)->body,
                params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_ON_BLOCK) {
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, ((const ASTOnBlock*)current)->body,
                params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_THREAD_BLOCK) {
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, ((const ASTThreadBlock*)current)->body,
                params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_UNROLL) {
            SemanticReturnedReferenceAlias* marker = aliases ? *aliases : NULL;
            int ok = semantic_scan_returned_reference_parameter(
                ctx, ((const ASTUnroll*)current)->loop,
                params, selected, saw_return, aliases);
            if (aliases)
                semantic_returned_reference_alias_restore(aliases, marker);
            if (!ok) return 0;
        } else if (current->type == AST_FUNC_DECL ||
                   current->type == AST_LAMBDA) {
            continue;
        } else if (current->type == AST_RULESET_DECL ||
                   current->type == AST_RULE_TRIGGER ||
                   current->type == AST_RULE_ALWAYS ||
                   current->type == AST_RULE_DEFAULT ||
                   current->type == AST_RULE_BARRIER) {
            continue;
        }
    }
    return 1;
}

static int semantic_returned_reference_parameter(
    SemanticContext* ctx, const ASTFuncDecl* declaration
) {
    int selected = -1;
    int saw_return = 0;
    SemanticReturnedReferenceAlias* aliases = NULL;
    int ok;
    if (!declaration || !declaration->body) return -1;
    ok = semantic_scan_returned_reference_parameter(
        ctx, declaration->body, declaration->params, &selected, &saw_return, &aliases);
    semantic_returned_reference_alias_restore(&aliases, NULL);
    if (!ok || !saw_return) return -1;
    return selected;
}

static ASTNode* semantic_call_argument_for_parameter(
    const ASTCall* call, const ASTFuncDecl* declaration,
    uint32_t parameter_index, uint32_t parameter_offset
) {
    const ASTNode* parameter;
    ASTNode* argument;
    uint32_t index = 0u;
    uint32_t visible_index;
    const char* parameter_name = NULL;
    if (!call || !declaration || parameter_index < parameter_offset)
        return NULL;
    visible_index = parameter_index - parameter_offset;
    for (parameter = declaration->params; parameter; parameter = parameter->next) {
        if (parameter->type == AST_VARIADIC_PARAM) continue;
        if (index++ == parameter_index && parameter->type == AST_VAR_DECL) {
            parameter_name = ((const ASTVarDecl*)parameter)->name;
            break;
        }
    }
    if (!parameter_name) return NULL;
    {
        uint32_t positional = 0u;
        for (argument = call->args; argument; argument = argument->next) {
            if (argument->type == AST_NAMED_ARG) {
                ASTNamedArg* named = (ASTNamedArg*)argument;
                if (named->name &&
                    strcmp(named->name, parameter_name) == 0) return named->value;
            } else if (positional++ == visible_index) {
                return argument;
            }
        }
    }
    return NULL;
}

static int semantic_bind_returned_call_reference(
    SemanticContext* ctx, Slot* borrower, ASTNode* initializer
) {
    ASTCall* call;
    Slot* function;
    ASTFuncDecl* declaration;
    ASTNode* source_argument;
    ASTNode* argument_value;
    Slot* owner = NULL;
    char* borrow_path = NULL;
    int parameter_index;
    int is_mutable;
    uint32_t parameter_offset = 0u;
    if (!ctx || !borrower || !initializer ||
        initializer->type != AST_FUNC_CALL) return 0;
    call = (ASTCall*)initializer;
    if (!call->callee) return 0;
    if (call->callee->type == AST_IDENTIFIER) {
        function = find_slot(ctx, ((ASTIdentifier*)call->callee)->name);
    } else if (call->callee->type == AST_MEMBER_ACCESS) {
        int is_instance_call = 0;
        function = semantic_resolve_group_callable(
            ctx, (ASTMemberAccess*)call->callee, &is_instance_call, 0);
        if (is_instance_call) parameter_offset = 1u;
    } else {
        return 0;
    }
    if (function && function->kind == SLOT_VAR &&
        semantic_is_reference_type_name(
            semantic_callback_return_type(ctx, function))) {
        if (!function->callable_declaration ||
            function->callable_declaration->type != AST_FUNC_DECL)
            return 1;
        declaration = (ASTFuncDecl*)function->callable_declaration;
    } else {
        if (!function || function->kind != SLOT_FUNC ||
            !function->declaration_node ||
            function->declaration_node->type != AST_FUNC_DECL) return 0;
        declaration = (ASTFuncDecl*)function->declaration_node;
    }
    parameter_index = semantic_returned_reference_parameter(ctx, declaration);
    if (parameter_index < 0 || (uint32_t)parameter_index < parameter_offset)
        return 0;
    source_argument = semantic_call_argument_for_parameter(
        call, declaration, (uint32_t)parameter_index, parameter_offset);
    argument_value = source_argument;
    if (argument_value && argument_value->type == AST_NAMED_ARG)
        argument_value = ((ASTNamedArg*)argument_value)->value;
    if (!argument_value) return 0;

    if (argument_value->type == AST_IDENTIFIER) {
        Slot* source = find_slot(ctx, ((ASTIdentifier*)argument_value)->name);
        Slot* origin;
        if (!source ||
            !semantic_is_reference_type_name(source->type_name)) return 0;
        if (source->borrow_origins && source->borrow_origins->next) {
            const BorrowOrigin* possible_origin;
            for (possible_origin = source->borrow_origins; possible_origin;
                 possible_origin = possible_origin->next) {
                if (possible_origin->kind == 2u) return 0;
            }
            /* Shared aliases can safely preserve the complete possible-origin
               set; never collapse it to the first scalar compatibility view. */
            semantic_copy_shared_reference_binding(
                ctx, borrower, source, initializer);
            return 1;
        }
        if (!source->borrowed_from) {
            origin = source->borrow_origin;
            if (!origin && (source->is_parameter || source->depth == 0))
                origin = source;
            /* Returning a shared reference identifier preserves its caller
               lifetime anchor. Duplicating an untracked exclusive reference
               is not safe and remains fail-closed. */
            if (!origin ||
                semantic_is_mut_reference_type_name(source->type_name) ||
                semantic_is_mut_reference_type_name(borrower->type_name) ||
                !semantic_is_reference_type_name(borrower->type_name))
                return 0;
            if (borrower->depth < origin->depth) {
                report_issue(ctx, initializer, ERR_SEMANTIC_RETURN_MISMATCH,
                    "Returned reference would outlive the parameter or global reference from which it originates.",
                    "Keep the returned reference in a scope no longer-lived than its argument origin; do not store it in global or outer-scope state.",
                    "Keep the returned reference in a scope no longer-lived than its argument origin; do not store it in global or outer-scope state.",
                    0, 0);
                return 1;
            }
            semantic_release_borrow_binding(ctx, borrower);
            borrower->borrow_origin = origin;
            return 1;
        }
        owner = source->borrowed_from;
        borrow_path = semantic_duplicate(
            ctx, source->borrow_path ? source->borrow_path : "");
        if (!borrow_path) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            return 1;
        }
        is_mutable = source->borrow_kind == 2u;
    } else if (argument_value->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* borrow = (ASTUnaryExpr*)argument_value;
        if (borrow->op != TOKEN_BIT_AND && borrow->op != TOKEN_BORROW_MUT)
            return 0;
        owner = semantic_lvalue_root_slot(ctx, borrow->operand);
        borrow_path = semantic_lvalue_path(ctx, borrow->operand);
        is_mutable = borrow->op == TOKEN_BORROW_MUT;
    } else {
        return 0;
    }
    if (!owner || !borrow_path ||
        !semantic_is_reference_type_name(borrower->type_name) ||
        is_mutable != semantic_is_mut_reference_type_name(borrower->type_name) ||
        borrower->depth < owner->depth) {
        free(borrow_path);
        return 0;
    }
    if (semantic_borrow_conflicts(
            ctx, owner, borrow_path, is_mutable, borrower) ||
        (!is_mutable && semantic_shared_borrows_on_path(
            ctx, owner, borrow_path, borrower) == UINT32_MAX)) {
        free(borrow_path);
        return 0;
    }

    if (!semantic_install_borrow_origin(
            ctx, borrower, owner, (uint8_t)(is_mutable ? 2u : 1u),
            borrow_path)) {
        free(borrow_path);
        report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to allocate borrow-origin metadata; the previous reference binding was preserved.");
        return 1;
    }
    return 1;
}

/* Compose a member/index projection with every tracked shared origin.
   The reference variable is never substituted for its underlying owner. */
static int semantic_register_shared_projection_reborrow(
    SemanticContext* ctx, Slot* borrower, ASTNode* borrow_node,
    ASTNode* projection
) {
    Slot* source;
    ASTNode* root = projection;
    char* suffix;
    const char* projected_type;
    const char* expected_type;
    const BorrowOrigin* source_origin;
    BorrowOrigin* replacement_head = NULL;
    BorrowOrigin* replacement_tail = NULL;
    if (!ctx || !borrower || !borrow_node || !projection ||
        (projection->type != AST_MEMBER_ACCESS &&
         projection->type != AST_INDEX_ACCESS))
        return 0;
    if (semantic_is_mut_reference_type_name(borrower->type_name)) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Mutable projection reborrow requires parent-child suspension and resumption tracking; only shared projection reborrows are currently supported.");
        return 1;
    }
    while (root && root->type != AST_IDENTIFIER) {
        if (root->type == AST_MEMBER_ACCESS)
            root = ((ASTMemberAccess*)root)->object;
        else if (root->type == AST_INDEX_ACCESS)
            root = ((ASTIndexAccess*)root)->target;
        else return 0;
    }
    if (!root) return 0;
    source = find_slot(ctx, ((ASTIdentifier*)root)->name);
    if (!source || source == borrower ||
        !semantic_is_reference_type_name(source->type_name) ||
        semantic_is_mut_reference_type_name(source->type_name)) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Projection reborrow requires a distinct tracked shared-reference binding as its base.");
        return 1;
    }
    projected_type = get_expr_type(ctx, projection);
    expected_type = semantic_dereference_target_type(borrower->type_name, NULL);
    if (!projected_type || !expected_type ||
        !are_types_compatible(ctx, expected_type, projected_type)) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Projection reborrow target type does not match the referenced member or index type.");
        return 1;
    }
    suffix = semantic_lvalue_path(ctx, projection);
    if (!suffix) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to construct a stable member/index projection path for this reborrow.");
        return 1;
    }
    if (!source->borrow_origins &&
        !(source->borrowed_from && source->borrow_kind == 1u)) {
        free(suffix);
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Projection reborrow requires tracked shared storage origins; unknown or external provenance is rejected.");
        return 1;
    }
    if (!semantic_ensure_borrow_identity(ctx, borrower))
        goto allocation_failure;
    source_origin = source->borrow_origins;
    do {
        Slot* owner = source_origin ? source_origin->owner : source->borrowed_from;
        const char* base_path = source_origin
            ? (source_origin->path ? source_origin->path : "")
            : (source->borrow_path ? source->borrow_path : "");
        uint8_t kind = source_origin ? source_origin->kind : source->borrow_kind;
        size_t base_length, suffix_length;
        char* combined_path;
        BorrowOrigin* copy;
        if (!owner || kind != 1u) {
            report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Projection reborrow currently requires shared origins; mutable-parent suspension is not implemented.");
            goto fail;
        }
        base_length = strlen(base_path);
        suffix_length = strlen(suffix);
        if (base_length > SIZE_MAX - suffix_length - 1u) goto allocation_failure;
        combined_path = (char*)semantic_allocate(
            ctx, base_length + suffix_length + 1u);
        if (!combined_path) goto allocation_failure;
        memcpy(combined_path, base_path, base_length);
        memcpy(combined_path + base_length, suffix, suffix_length + 1u);
        if (semantic_borrow_conflicts(ctx, owner, combined_path, 0, borrower) ||
            semantic_shared_borrows_on_path(ctx, owner, combined_path, borrower) == UINT32_MAX) {
            report_borrow_conflict(ctx, borrow_node, owner, 0, combined_path,
                "create a shared projection reborrow of");
            free(combined_path);
            goto fail;
        }
        copy = (BorrowOrigin*)semantic_callocate(ctx, 1u, sizeof(*copy));
        if (!copy) {
            free(combined_path);
            goto allocation_failure;
        }
        copy->owner = owner;
        copy->borrower_identity = borrower->borrow_identity;
        copy->parent_identity = 0u;
        copy->path = combined_path;
        copy->kind = 1u;
        if (replacement_tail) replacement_tail->next = copy;
        else replacement_head = copy;
        replacement_tail = copy;
        if (source_origin) source_origin = source_origin->next;
        else break;
    } while (source_origin);
    free(suffix);
    if (!replacement_head) return 0;

    /* Replace the binding only after all origins pass validation. */
    semantic_release_borrow_binding(ctx, borrower);
    borrower->borrow_origins = replacement_head;
    borrower->borrowed_from = replacement_head->owner;
    borrower->borrow_kind = 1u;
    borrower->borrow_path = replacement_head->path;
    {
        BorrowOrigin* origin;
        for (origin = replacement_head; origin; origin = origin->next)
            if (origin->owner->shared_borrow_count < UINT32_MAX)
                ++origin->owner->shared_borrow_count;
    }
    return 1;

allocation_failure:
    report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
        "Unable to allocate projection-origin metadata; the previous reference binding was preserved.");
fail:
    free(suffix);
    while (replacement_head) {
        BorrowOrigin* next = replacement_head->next;
        free(replacement_head->path);
        free(replacement_head);
        replacement_head = next;
    }
    return 1;
}

/* Create a child exclusive borrow from an active mutable reference.
   The owner reservation remains held by the parent; releasing the child only
   resumes the parent, and releasing the parent recursively releases children. */
static int semantic_register_mutable_reborrow(
    SemanticContext* ctx, Slot* borrower, ASTNode* borrow_node,
    ASTNode* operand
) {
    ASTNode* root = operand;
    Slot* parent;
    const char* expected_type;
    const char* actual_type;
    const char* base_path;
    char* suffix = NULL;
    char* combined_path = NULL;
    BorrowOrigin* child_origin = NULL;
    size_t base_length, suffix_length;
    int projection = 0;

    if (!ctx || !borrower || !borrow_node || !operand) return 0;
    if (operand->type == AST_UNARY_EXPR &&
        ((ASTUnaryExpr*)operand)->op == TOKEN_STAR) {
        root = ((ASTUnaryExpr*)operand)->operand;
        if (!root || root->type != AST_IDENTIFIER) return 0;
    } else if (operand->type == AST_MEMBER_ACCESS ||
               operand->type == AST_INDEX_ACCESS) {
        projection = 1;
        while (root && root->type != AST_IDENTIFIER) {
            if (root->type == AST_MEMBER_ACCESS)
                root = ((ASTMemberAccess*)root)->object;
            else if (root->type == AST_INDEX_ACCESS)
                root = ((ASTIndexAccess*)root)->target;
            else return 0;
        }
        if (!root) return 0;
    } else {
        return 0;
    }

    parent = find_slot(ctx, ((ASTIdentifier*)root)->name);
    if (!parent || parent == borrower ||
        !semantic_is_mut_reference_type_name(parent->type_name))
        return 0;

    if (parent->borrow_suspended_by_identity != 0u) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Cannot create a mutable reborrow from a suspended parent reference; its active child must end first.");
        return 1;
    }
    if (!parent->borrow_origins || parent->borrow_origins->next ||
        parent->borrow_origins->kind != 2u ||
        !parent->borrow_origins->owner) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Mutable reborrow requires one tracked exclusive parent origin; unknown or branched provenance is rejected.");
        return 1;
    }
    if (borrower->depth < parent->depth) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Mutable child reference cannot outlive its parent reference.");
        return 1;
    }

    actual_type = get_expr_type(ctx, operand);
    expected_type = semantic_dereference_target_type(borrower->type_name, NULL);
    if (!actual_type || !expected_type ||
        !are_types_compatible(ctx, expected_type, actual_type)) {
        report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
            "Mutable reborrow target type does not match the child reference type.");
        return 1;
    }

    base_path = parent->borrow_origins->path
        ? parent->borrow_origins->path : "";
    if (projection) {
        suffix = semantic_lvalue_path(ctx, operand);
        if (!suffix) {
            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to construct a stable member/index path for mutable reborrow.");
            return 1;
        }
    } else {
        suffix = (char*)semantic_allocate(ctx, 1u);
        if (suffix) suffix[0] = '\0';
        if (!suffix) goto allocation_failure;
    }

    base_length = strlen(base_path);
    suffix_length = strlen(suffix);
    if (base_length > SIZE_MAX - suffix_length - 1u) goto allocation_failure;
    combined_path = (char*)semantic_allocate(ctx, base_length + suffix_length + 1u);
    if (!combined_path) goto allocation_failure;
    memcpy(combined_path, base_path, base_length);
    memcpy(combined_path + base_length, suffix, suffix_length + 1u);

    if (!semantic_ensure_borrow_identity(ctx, borrower) ||
        !semantic_ensure_borrow_identity(ctx, parent)) {
        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
        goto identity_failure;
    }
    child_origin = (BorrowOrigin*)semantic_callocate(ctx, 1u, sizeof(*child_origin));
    if (!child_origin) goto allocation_failure;
    child_origin->owner = parent->borrow_origins->owner;
    child_origin->borrower_identity = borrower->borrow_identity;
    child_origin->parent_identity = parent->borrow_identity;
    child_origin->path = combined_path;
    child_origin->kind = 2u;
    child_origin->next = NULL;

    /* The parent already owns the exclusive reservation. Do not acquire a
       second owner reservation for its child. Publish only after allocation. */
    semantic_release_borrow_binding(ctx, borrower);
    borrower->borrow_origins = child_origin;
    borrower->borrowed_from = child_origin->owner;
    borrower->borrow_kind = 2u;
    borrower->borrow_path = child_origin->path;
    parent->borrow_suspended_by_identity = borrower->borrow_identity;
    free(suffix);
    return 1;

allocation_failure:
    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
identity_failure:
    free(suffix);
    free(combined_path);
    free(child_origin);
    report_error(ctx, borrow_node, ERR_SEMANTIC_TYPE_MISMATCH,
        "Unable to create mutable reborrow metadata; the previous reference binding was preserved.");
    return 1;
}

static void semantic_register_borrow_binding(
    SemanticContext* ctx, Slot* borrower, ASTNode* initializer
) {
    ASTUnaryExpr* borrow;
    Slot* owner;
    int is_mutable;
    if (!ctx || !borrower || !initializer ||
        !semantic_is_reference_type_name(borrower->type_name)) return;

    if (initializer->type == AST_IDENTIFIER) {
        ASTIdentifier* source_id = (ASTIdentifier*)initializer;
        Slot* source = find_slot(ctx, source_id->name);
        if (source && source != borrower &&
            semantic_is_reference_type_name(source->type_name) &&
            are_types_compatible(ctx, borrower->type_name, source->type_name)) {
            semantic_copy_shared_reference_binding(
                ctx, borrower, source, initializer);
        } else if (source == borrower) {
            report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
                "A reference binding cannot be initialized from itself.");
        }
        return;
    }
    if (initializer->type == AST_FUNC_CALL) {
        if (semantic_bind_returned_call_reference(ctx, borrower, initializer))
            return;
        report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
            "Reference-returning call has no supported, consistent reference-parameter origin; computed and unknown origins are rejected.");
        return;
    }
    if (initializer->type != AST_UNARY_EXPR) {
        const char* initializer_type = get_expr_type(ctx, initializer);
        if (semantic_is_reference_type_name(initializer_type)) {
            report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
                "Reference initialization requires a direct borrow, a tracked shared-reference binding, or a call with a verified reference-parameter return origin.");
        }
        return;
    }
    borrow = (ASTUnaryExpr*)initializer;
    if (borrow->op != TOKEN_BIT_AND && borrow->op != TOKEN_BORROW_MUT)
        return;

    /* Shared reborrow through dereference: &*r preserves the tracked origins
       of r. Only shared-reference sources are accepted here; mutable parent
       suspension/resumption requires separate lifetime tracking. */
    if (borrow->op == TOKEN_BIT_AND && borrow->operand &&
        borrow->operand->type == AST_UNARY_EXPR) {
        ASTUnaryExpr* dereference = (ASTUnaryExpr*)borrow->operand;
        if (dereference->op == TOKEN_STAR && dereference->operand &&
            dereference->operand->type == AST_IDENTIFIER) {
            ASTIdentifier* reference_id = (ASTIdentifier*)dereference->operand;
            Slot* source = find_slot(ctx, reference_id->name);
            if (source && source != borrower &&
                semantic_is_reference_type_name(source->type_name) &&
                !semantic_is_mut_reference_type_name(source->type_name) &&
                are_types_compatible(ctx, borrower->type_name, source->type_name)) {
                semantic_copy_shared_reference_binding(
                    ctx, borrower, source, initializer);
                return;
            }
            report_error(ctx, initializer, ERR_SEMANTIC_TYPE_MISMATCH,
                "&* reborrow requires a tracked shared-reference source; mutable references and unknown origins are not supported.");
            return;
        }
    }
    /* Mutable reborrows are handled as parent/child relations before the
       generic lvalue path can mistake the reference binding for its owner. */
    if (borrow->op == TOKEN_BORROW_MUT &&
        semantic_register_mutable_reborrow(
            ctx, borrower, (ASTNode*)borrow, borrow->operand))
        return;
    /* Shared-reference member/index reborrow: compose the projection
       with the original owner paths instead of treating the reference slot
       as storage. */
    if (borrow->op == TOKEN_BIT_AND && borrow->operand &&
        (borrow->operand->type == AST_MEMBER_ACCESS ||
         borrow->operand->type == AST_INDEX_ACCESS)) {
        Slot* projection_root = semantic_lvalue_root_slot(ctx, borrow->operand);
        if (projection_root &&
            semantic_is_reference_type_name(projection_root->type_name)) {
            (void)semantic_register_shared_projection_reborrow(
                ctx, borrower, (ASTNode*)borrow, borrow->operand);
            return;
        }
    }
    /* The unary-borrow validator owns the diagnostic for non-lvalue operands.
       Only lvalues proceed to the separate provenance check below. */
    if (!semantic_is_lvalue(ctx, borrow->operand)) return;
    owner = semantic_lvalue_root_slot(ctx, borrow->operand);
    {
        char* projection_path = semantic_lvalue_path(ctx, borrow->operand);
        if (!projection_path) {
            report_error(ctx, (ASTNode*)borrow, ERR_SEMANTIC_TYPE_MISMATCH,
                "Safe borrow requires a statically identifiable storage path; pointer dereferences and computed lvalues are rejected.");
            return;
        }
        free(projection_path);
    }
    if (!owner) {
        report_error(ctx, (ASTNode*)borrow, ERR_SEMANTIC_TYPE_MISMATCH,
            "Safe borrow requires a local storage owner with statically known provenance; raw-pointer and computed lvalues are not supported.");
        return;
    }
    is_mutable = borrow->op == TOKEN_BORROW_MUT;
    if (borrower->depth < owner->depth) {
        report_error(ctx, (ASTNode*)borrow, ERR_SEMANTIC_TYPE_MISMATCH,
            "Reference binding cannot outlive its borrowed owner; the owner must be in the same or an outer scope.");
        return;
    }
    {
        char* projection_path = semantic_lvalue_path(ctx, borrow->operand);
        if (!projection_path) {
            report_error(ctx, (ASTNode*)borrow, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to allocate borrow projection metadata.");
            return;
        }
        if (semantic_borrow_conflicts(
                ctx, owner, projection_path, is_mutable, borrower) ||
            (!is_mutable && semantic_shared_borrows_on_path(
                ctx, owner, projection_path, borrower) == UINT32_MAX)) {
            report_borrow_conflict(
                ctx, (ASTNode*)borrow, owner, is_mutable, projection_path,
                is_mutable ? "create an exclusive mutable borrow of"
                           : "create a shared borrow of");
            free(projection_path);
            return;
        }
        if (!semantic_install_borrow_origin(
                ctx, borrower, owner, (uint8_t)(is_mutable ? 2u : 1u),
                projection_path)) {
            free(projection_path);
            report_error(ctx, (ASTNode*)borrow, ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to allocate borrow-origin metadata; the previous reference binding was preserved.");
            return;
        }
    }
}

static void semantic_copy_shared_reference_binding(
    SemanticContext* ctx, Slot* target, Slot* source, ASTNode* assignment
) {
    const BorrowOrigin* source_origin;
    BorrowOrigin* replacement_head = NULL;
    BorrowOrigin* replacement_tail = NULL;
    uint32_t effective_shared_count;
    if (!ctx || !target || !source || !assignment || target == source) return;
    if (!semantic_ensure_borrow_identity(ctx, target)) {
        report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
            "Unable to allocate a stable borrow identity; the previous reference binding was preserved.");
        return;
    }
    if (semantic_is_mut_reference_type_name(target->type_name)) {
        report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
            "An exclusive mutable reference cannot be copied; transfer or reborrow semantics are required.");
        return;
    }

    /* Clone every possible shared origin before touching the old target.
       This keeps reassignment atomic even when a later allocation fails. */
    if (source->borrow_origins) {
        for (source_origin = source->borrow_origins; source_origin;
             source_origin = source_origin->next) {
            BorrowOrigin* copy;
            size_t path_length;
            if (source_origin->kind == 2u) {
                report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
                    "An exclusive mutable reference cannot be copied into another binding.");
                goto fail;
            }
            if (!source_origin->owner) goto fail;
            effective_shared_count = semantic_shared_borrows_on_path(
                ctx, source_origin->owner, source_origin->path, target);
            if (semantic_borrow_conflicts(
                    ctx, source_origin->owner, source_origin->path, 0, target) ||
                effective_shared_count == UINT32_MAX) {
                report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Cannot copy this shared reference because an overlapping exclusive borrow is active or the path borrow limit was reached.");
                goto fail;
            }
            path_length = strlen(source_origin->path ? source_origin->path : "");
            copy = (BorrowOrigin*)semantic_callocate(ctx, 1u, sizeof(*copy));
            if (!copy) goto allocation_failure;
            copy->path = semantic_duplicate(
                ctx, source_origin->path ? source_origin->path : "");
            if (!copy->path) {
                free(copy);
                goto allocation_failure;
            }
            copy->owner = source_origin->owner;
            copy->borrower_identity = target->borrow_identity;
            copy->parent_identity = 0u;
            copy->kind = 1u;
            copy->next = NULL;
            if (replacement_tail) replacement_tail->next = copy;
            else replacement_head = copy;
            replacement_tail = copy;
        }
    } else if (source->borrowed_from && source->borrow_kind != 0u) {
        size_t path_length;
        BorrowOrigin* copy;
        if (source->borrow_kind == 2u) {
            report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
                "An exclusive mutable reference cannot be copied into another binding.");
            return;
        }
        effective_shared_count = semantic_shared_borrows_on_path(
            ctx, source->borrowed_from, source->borrow_path, target);
        if (semantic_borrow_conflicts(
                ctx, source->borrowed_from, source->borrow_path, 0, target) ||
            effective_shared_count == UINT32_MAX) {
            report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
                "Cannot copy this shared reference because an overlapping exclusive borrow is active or the path borrow limit was reached.");
            return;
        }
        path_length = strlen(source->borrow_path ? source->borrow_path : "");
        copy = (BorrowOrigin*)semantic_callocate(ctx, 1u, sizeof(*copy));
        if (!copy) goto allocation_failure;
        copy->path = semantic_duplicate(
            ctx, source->borrow_path ? source->borrow_path : "");
        if (!copy->path) {
            free(copy);
            goto allocation_failure;
        }
        copy->owner = source->borrowed_from;
        copy->borrower_identity = target->borrow_identity;
        copy->parent_identity = 0u;
        copy->kind = 1u;
        copy->next = NULL;
        replacement_head = replacement_tail = copy;
    }

    if (!replacement_head) {
        Slot* origin = source->borrow_origin;
        if (!origin && (source->is_parameter || source->depth == 0))
            origin = source;
        if (origin && target->depth < origin->depth) {
            char message[320];
            (void)snprintf(message, sizeof(message),
                "Cannot store reference '%s' into longer-lived binding '%s': its origin '%s' is scoped at depth %d.",
                source->name ? source->name : "<reference>",
                target->name ? target->name : "<reference>",
                origin->name ? origin->name : "<origin>", origin->depth);
            report_issue(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH, message,
                "Keep this reference in a binding whose lifetime does not exceed its parameter or global origin. Do not store a parameter-derived reference in global or outer-scope state.",
                "Keep this reference in a binding whose lifetime does not exceed its parameter or global origin. Do not store a parameter-derived reference in global or outer-scope state.",
                0, 0);
            return;
        }
        semantic_release_borrow_binding(ctx, target);
        target->borrow_origin = origin;
        return;
    }

    if (!semantic_ensure_borrow_identity(ctx, target))
        goto allocation_failure;
    semantic_release_borrow_binding(ctx, target);
    target->borrow_origins = replacement_head;
    target->borrowed_from = replacement_head->owner;
    target->borrow_kind = replacement_head->kind;
    target->borrow_path = replacement_head->path;
    for (source_origin = replacement_head; source_origin;
         source_origin = source_origin->next) {
        if (source_origin->owner->shared_borrow_count < UINT32_MAX)
            ++source_origin->owner->shared_borrow_count;
    }
    return;

allocation_failure:
    report_error(ctx, assignment, ERR_SEMANTIC_TYPE_MISMATCH,
        "Unable to allocate shared-reference origin metadata; the previous binding was preserved.");
fail:
    while (replacement_head) {
        BorrowOrigin* next = replacement_head->next;
        free(replacement_head->path);
        free(replacement_head);
        replacement_head = next;
    }
}

static void semantic_check_node(SemanticContext* ctx, ASTNode* node, int follow_siblings);

static void semantic_check_node(
    SemanticContext* ctx, ASTNode* node, int follow_siblings
) {
    if (!ctx || !node) return;
    if (ctx->result_status == SEMANTIC_RESULT_OUT_OF_MEMORY) return;
    if (ctx->halted_function_depth == (uint32_t)ctx->function_depth) return;

    switch (node->type) {
        case AST_PROGRAM:
            semantic_check(ctx, ((ASTProgram*)node)->declarations);
            break;

        case AST_MUST_DECL: {
            ASTMustDecl* immutable = (ASTMustDecl*)node;
            Slot* existing;
            if (!immutable->name || !immutable->name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "An immutable m: declaration requires a non-empty name.");
                break;
            }
            existing = find_slot(ctx, immutable->name);
            Slot* declared_slot = NULL;
            const char* value_type = NULL;
            int source_error_baseline = ctx->error_count;
            if (immutable->source) {
                /* Resolve before introducing the name: m:x = x must not
                   accidentally resolve to the declaration itself. */
                semantic_check(ctx, immutable->source);
                if (semantic_expression_contains_borrowed_closure(
                        ctx, immutable->source, 0u)) {
                    report_error(ctx, immutable->source,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "An immutable m: binding cannot store or copy a reference-capturing closure.");
                    break;
                }
                value_type = get_expr_type(ctx, immutable->source);
            }
            if (existing && existing->depth == ctx->current_depth) {
                char message[256];
                snprintf(message, sizeof(message), msg_get(ERR_SEMANTIC_REDEFINED),
                    immutable->name ? immutable->name : "<unnamed>");
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, message);
            } else if (!immutable->source) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "An immutable m: value requires an initializer expression.");
            } else {
                declared_slot = add_slot(
                    ctx, immutable->name, SLOT_VAR, 1,
                    value_type, node, 0, 0, 0,
                    SEMANTIC_RESULT_SYMBOL_FLAG_IMMUTABLE);
                if (declared_slot && value_type && *value_type) {
                    uint32_t inferred_type_id = semantic_type_id(ctx, value_type, 0);
                    declared_slot->type_id = inferred_type_id;
                    if (ctx->result_enabled &&
                        ctx->result_status == SEMANTIC_RESULT_OK &&
                        declared_slot->symbol_id != 0u &&
                        inferred_type_id != 0u) {
                        SemanticResultStatus infer_status =
                            semantic_result_set_symbol_type(
                                &ctx->result, declared_slot->symbol_id,
                                inferred_type_id);
                        semantic_set_result_error(ctx, infer_status);
                    }
                } else if (declared_slot &&
                    ctx->error_count == source_error_baseline) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "The initializer of an immutable m: value must have a determinable type.");
                }
            }
            if (declared_slot) {
                semantic_record_annotation(
                    ctx, node, declared_slot, declared_slot->type_name,
                    SEMANTIC_RESULT_VALUE_LVALUE);
            }
            break;
        }

        case AST_VAR_DECL: {
            ASTVarDecl* decl = (ASTVarDecl*)node;
            Slot* declared_slot = NULL;
            Slot* existing;
            if (!decl->name || !decl->name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Variable declaration requires a non-empty name.");
                break;
            }
            existing = find_slot(ctx, decl->name);
            int is_array = (decl->inline_type &&
                decl->inline_type->type == AST_ARRAY_TYPE);
            int is_inline = (decl->inline_type != NULL && !is_array);
            int valid_type = 0;
            int declared_type_error = 0;
            int safe_reference_storage_rejected = 0;
            int initializer_error_baseline = ctx->error_count;
            Slot* previous_initializing_slot = NULL;
            int initializing_slot_active = 0;
            const char* element_type = decl->type_name;
            if (element_type && element_type[0] == '!') ++element_type;
            if (existing && existing->depth == ctx->current_depth) {
                char buf[256];
                snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_REDEFINED), decl->name);
                report_issue(ctx, node, ERR_SEMANTIC_REDEFINED, buf, NULL,
                    "Bu ismi daha önce kullandınız.", 0, 0);
            } else {
                if (element_type && *element_type) {
                    if (semantic_is_current_function_parameter(ctx, node) &&
                        decl->is_hard_typed &&
                        semantic_is_area_zone_type_name(element_type))
                        valid_type = 1;
                    else if (is_type_defined(ctx, element_type)) valid_type = 1;
                    else if (is_inline &&
                        (strcmp(element_type, "struct") == 0 ||
                         strcmp(element_type, "union") == 0)) valid_type = 1;
                }

                if (decl->type_name && !valid_type && !decl->type_expr) {
                    char buf[256];
                    declared_type_error = 1;
                    (void)snprintf(buf, sizeof(buf),
                        "Declaration '%s' uses unknown type '%s'.",
                        decl->name ? decl->name : "<unnamed>",
                        element_type ? element_type : decl->type_name);
                    report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, buf);
                }

                {
                    char array_signature[256];
                    const char* declared_type = decl->type_name;
                    if (is_array && semantic_format_array_signature(
                        decl, array_signature, sizeof(array_signature))) {
                        declared_type = array_signature;
                    } else if (is_array) {
                        declared_type = "array";
                    }
                    declared_slot = add_slot(
                        ctx, decl->name, SLOT_VAR, decl->is_const,
                        declared_type, node, 0, 0, decl->is_hard_typed,
                        (decl->is_public ? SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC : 0u) |
                        (decl->is_exported ? SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED : 0u));
                }
            }

            {
                int type_error_baseline = ctx->error_count;
                if (decl->inline_type && !decl->type_expr)
                    semantic_check(ctx, decl->inline_type);
                if (decl->type_expr)
                    semantic_check(ctx, decl->type_expr);
                if (ctx->error_count > type_error_baseline)
                    declared_type_error = 1;
            }
            if (declared_slot && is_array &&
                semantic_type_contains_safe_reference(
                    ctx, decl->type_name, 0u)) {
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array element type contains a safe reference or an aggregate that contains one; array-held safe references have no element-level owner/lifetime metadata.",
                    "Keep safe references in local bindings. Use a value element type, or use a raw pointer only when the program explicitly accepts its unsafe lifetime contract.",
                    "Keep safe references in local bindings. Use a value element type, or use a raw pointer only when the program explicitly accepts its unsafe lifetime contract.",
                    0, 0);
            } else if (declared_slot &&
                !semantic_is_reference_type_name(declared_slot->type_name) &&
                semantic_type_contains_safe_reference(
                    ctx, declared_slot->type_name, 0u)) {
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "This binding's NewType or aggregate contains safe-reference storage, but standalone alias/aggregate reference ownership is not implemented.",
                    "Use a direct local safe-reference binding, or redesign the stored value so the reference remains outside the aggregate/container.",
                    "Use a direct local safe-reference binding, or redesign the stored value so the reference remains outside the aggregate/container.",
                    0, 0);
            }
            if (declared_slot &&
                decl->inline_type && decl->inline_type->type == AST_ARRAY_TYPE) {
                uint32_t array_type_id = semantic_declared_type_id(ctx, decl);
                if (array_type_id != 0u) {
                    declared_slot->type_id = array_type_id;
                    if (declared_slot->symbol_id != 0u) {
                        SemanticResultStatus array_status =
                            semantic_result_set_symbol_type(&ctx->result,
                                declared_slot->symbol_id, array_type_id);
                        semantic_set_result_error(ctx, array_status);
                    }
                }
            }

            if (decl->is_const && !decl->initializer) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A c: compile-time constant requires an initializer expression.");
            }

            initializer_error_baseline = ctx->error_count;
            if (decl->initializer) {
                const char* init_type;
                previous_initializing_slot = ctx->initializing_slot;
                ctx->initializing_slot = declared_slot;
                initializing_slot_active = 1;
                semantic_check(ctx, decl->initializer);
                if (decl->initializer->type != AST_LAMBDA &&
                    decl->initializer->type != AST_RELOCATE &&
                    semantic_expression_contains_borrowed_closure(
                        ctx, decl->initializer, 0u)) {
                    report_error(ctx, decl->initializer,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "A closure with reference captures cannot be copied into another binding or stored inside an aggregate/container.");
                }
                if (decl->is_const &&
                    ctx->error_count == initializer_error_baseline &&
                    !semantic_is_compile_time_constant_expression(
                        ctx, decl->initializer)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Initializer for c: must be a compile-time constant expression; runtime calls and non-constant values are not allowed.");
                }
                init_type = get_expr_type(ctx, decl->initializer);
                if (declared_slot && ctx->error_count == initializer_error_baseline) {
                    declared_slot->allocation_identity =
                        semantic_expression_allocation_identity(ctx, decl->initializer);
                    declared_slot->allocation_is_base =
                        (uint8_t)semantic_expression_allocation_is_base(
                            ctx, decl->initializer);
                }
                if (((declared_slot && semantic_type_is_any(
                        ctx, declared_slot->type_name)) ||
                     (declared_slot && semantic_is_array_type_name(
                        declared_slot->type_name)) ||
                     (declared_slot && declared_slot->type_name &&
                      strcmp(declared_slot->type_name, "tuple") == 0) ||
                     (decl->initializer->type == AST_ARRAY_LITERAL) ||
                     (decl->initializer->type == AST_STRUCT_LITERAL) ||
                     (decl->initializer->type == AST_TUPLE)) &&
                    semantic_expression_contains_allocation_handle(
                        ctx, decl->initializer)) {
                    report_issue(ctx, decl->initializer,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "Allocation handles cannot be stored inside any, arrays, tuples, or aggregate initializers because per-element/per-field allocation identity tracking is unavailable.",
                        "Keep area/zone handles in direct bindings; do not hide them inside dynamic or aggregate containers.",
                        "Keep area/zone handles in direct bindings; do not hide them inside dynamic or aggregate containers.",
                        0, 0);
                }
                if (((declared_slot && semantic_type_is_any(
                        ctx, declared_slot->type_name)) ||
                     (declared_slot && semantic_is_array_type_name(
                        declared_slot->type_name) &&
                      decl->initializer->type != AST_ARRAY_LITERAL) ||
                     (declared_slot && declared_slot->type_name &&
                      strcmp(declared_slot->type_name, "tuple") == 0) ||
                     (decl->initializer->type == AST_STRUCT_LITERAL) ||
                     (decl->initializer->type == AST_TUPLE)) &&
                    semantic_expression_contains_safe_reference(
                        ctx, decl->initializer, 0u)) {
                    safe_reference_storage_rejected = 1;
                    report_issue(ctx, decl->initializer,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "A safe reference cannot be stored in any, an array, a tuple, or an aggregate initializer because element/field-level borrow provenance is unavailable.",
                        "Keep the safe reference in a direct local binding; store only values or explicitly managed raw pointers in dynamic/aggregate containers.",
                        "Keep the safe reference in a direct local binding; store only values or explicitly managed raw pointers in dynamic/aggregate containers.",
                        0, 0);
                }
                if (!is_array && semantic_is_array_type_name(init_type) &&
                    semantic_type_contains_safe_reference(ctx, init_type, 0u)) {
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Inferred array initializer contains safe references; array-held reference provenance is not supported.",
                        "Keep each safe reference in a local binding instead of storing references inside an inferred array.",
                        "Keep each safe reference in a local binding instead of storing references inside an inferred array.",
                        0, 0);
                }
                if (is_array && decl->initializer &&
                    decl->initializer->type == AST_ARRAY_LITERAL) {
                    const ASTNode* dimensions =
                        ((ASTArrayType*)decl->inline_type)->dimensions;
                    semantic_validate_array_initializer(ctx, decl->initializer,
                        dimensions, element_type && *element_type ? element_type : NULL);
                }
                if (decl->inline_type &&
                    decl->inline_type->type == AST_ARRAY_TYPE) {
                    if (init_type && !semantic_is_array_type_name(init_type)) {
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Array declarators require an array initializer.");
                    } else if (init_type &&
                        decl->initializer->type != AST_ARRAY_LITERAL &&
                        declared_slot && declared_slot->type_name &&
                        !are_types_compatible(
                            ctx, declared_slot->type_name, init_type)) {
                        char message[384];
                        (void)snprintf(message, sizeof(message),
                            "Array initializer type '%s' does not match declared array type '%s'.",
                            init_type, declared_slot->type_name);
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            message);
                    }
                } else if (decl->type_name) {
                    int named_function_initializer = 0;
                    if (declared_slot &&
                        semantic_is_function_type_name(ctx, declared_slot->type_name) &&
                        decl->initializer->type == AST_IDENTIFIER) {
                        Slot* function_slot = find_slot(ctx,
                            ((ASTIdentifier*)decl->initializer)->name);
                        if (function_slot && function_slot->kind == SLOT_FUNC) {
                            named_function_initializer = 1;
                            if (!semantic_function_matches_callback_type(
                                    ctx, declared_slot, function_slot)) {
                                report_issue(ctx, decl->initializer,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Named function does not match the callback parameter names, parameter types, optionality, variadic contract, or return type.",
                                    "Use a function whose complete signature matches the callback type, including parameter names used by named calls.",
                                    "Use a function whose complete signature matches the callback type, including parameter names used by named calls.",
                                    0, 0);
                            } else if (function_slot->depth > declared_slot->depth) {
                                report_issue(ctx, decl->initializer,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Callback target is declared in a shorter-lived lexical scope than the callback binding.",
                                    "Keep the callback binding within the function declaration's scope, or move the function declaration to an outer scope.",
                                    "Keep the callback binding within the function declaration's scope, or move the function declaration to an outer scope.",
                                    0, 0);
                            }
                        }
                    }
                    size_t vector_dimension = 0u;
                    if (semantic_vector_dimension(decl->type_name,
                            &vector_dimension) &&
                        decl->initializer &&
                        decl->initializer->type == AST_ARRAY_LITERAL) {
                        semantic_validate_vector_initializer(
                            ctx, node, decl->type_name, decl->initializer);
                    } else if (!named_function_initializer &&
                        !declared_type_error &&
                        !safe_reference_storage_rejected && init_type &&
                        !are_types_compatible(ctx, decl->type_name, init_type)) {
                        int coercion_status =
                            semantic_hard_representation_coercion_status(
                                decl->initializer, decl->is_hard_typed,
                                decl->type_name, init_type);
                        if (coercion_status == -1 || coercion_status == -2) {
                            semantic_report_hard_representation_error(
                                ctx, node, init_type, decl->type_name,
                                coercion_status, "initializer");
                        } else if (coercion_status == 1) {
                            semantic_record_representation_conversion(
                                ctx, node, declared_slot, init_type, decl->type_name);
                        } else {
                            char buf[256];
                            snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_TYPE_MISMATCH),
                                decl->type_name, init_type);
                            report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, buf,
                                NULL, "İlgili veri tipini kontrol edin.", 0, 0);
                        }
                    } else if (!named_function_initializer && declared_slot &&
                        decl->is_hard_typed && init_type &&
                        semantic_type_id(ctx,init_type,0)!=declared_slot->type_id) {
                        semantic_record_representation_conversion(
                            ctx,node,declared_slot,init_type,decl->type_name);
                    }
                } else if (declared_slot && init_type && *init_type) {
                    char* inferred_name = semantic_duplicate(ctx, init_type);
                    uint32_t inferred_type_id = semantic_type_id(ctx, init_type, 0);
                    if (!inferred_name) {
                        semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                    } else if (ctx->result_enabled &&
                        ctx->result_status == SEMANTIC_RESULT_OK &&
                        declared_slot->symbol_id != 0u && inferred_type_id != 0u) {
                        SemanticResultStatus infer_status =
                            semantic_result_set_symbol_type(
                                &ctx->result, declared_slot->symbol_id,
                                inferred_type_id);
                        semantic_set_result_error(ctx, infer_status);
                        if (infer_status != SEMANTIC_RESULT_OK) {
                            free(inferred_name);
                            inferred_name = NULL;
                        }
                    }
                    if (inferred_name) {
                        free(declared_slot->type_name);
                        declared_slot->type_name = inferred_name;
                        declared_slot->type_id = inferred_type_id;
                    }
                }
            }

            if (declared_slot && decl->initializer &&
                ctx->error_count == initializer_error_baseline) {
                semantic_register_borrow_binding(
                    ctx, declared_slot, decl->initializer);
            }

            if (declared_slot &&
                semantic_is_reference_type_name(declared_slot->type_name)) {
                if (decl->initializer &&
                    ctx->error_count == initializer_error_baseline) {
                    declared_slot->is_initialized = 1u;
                } else if (!decl->initializer && declared_slot->depth == 0) {
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Global safe reference declaration requires an initializer; global reference storage cannot begin with an unbound value.",
                        "Initialize the global reference from a valid global/static owner. Local safe references may be declared first and assigned before their first read.",
                        "Initialize the global reference from a valid global/static owner. Local safe references may be declared first and assigned before their first read.",
                        0, 0);
                }
            } else if (declared_slot &&
                semantic_is_raw_pointer_type_name(declared_slot->type_name)) {
                if (decl->initializer &&
                    ctx->error_count == initializer_error_baseline) {
                    declared_slot->is_initialized = 1u;
                    declared_slot->is_nullable =
                        (uint8_t)semantic_expression_may_be_null(
                            ctx, decl->initializer);
                } else if (!decl->initializer && declared_slot->depth == 0) {
                    declared_slot->is_initialized = 1u;
                    declared_slot->is_nullable = 1u;
                }
            } else if (declared_slot &&
                semantic_is_function_type_name(ctx, declared_slot->type_name)) {
                if (decl->initializer &&
                    ctx->error_count == initializer_error_baseline) {
                    declared_slot->is_initialized = 1u;
                    declared_slot->is_nullable =
                        (uint8_t)semantic_expression_may_be_null(
                            ctx, decl->initializer);
                    declared_slot->callable_declaration = NULL;
                    if (decl->initializer->type == AST_IDENTIFIER) {
                        Slot* source_callback = find_slot(ctx,
                            ((ASTIdentifier*)decl->initializer)->name);
                        if (source_callback && source_callback->kind == SLOT_FUNC &&
                            semantic_function_matches_callback_type(
                                ctx, declared_slot, source_callback) &&
                            source_callback->depth <= declared_slot->depth) {
                            declared_slot->callable_declaration =
                                source_callback->declaration_node;
                        } else if (source_callback &&
                            source_callback->kind == SLOT_VAR &&
                            semantic_is_function_type_name(
                                ctx, source_callback->type_name)) {
                            declared_slot->callable_declaration =
                                source_callback->callable_declaration;
                        }
                    }
                } else if (!decl->initializer && declared_slot->depth == 0) {
                    declared_slot->is_initialized = 1u;
                    declared_slot->is_nullable = 1u;
                    declared_slot->callable_declaration = NULL;
                }
            }

            if (initializing_slot_active)
                ctx->initializing_slot = previous_initializing_slot;

            if (declared_slot) {
                semantic_record_annotation(
                    ctx, node, declared_slot, declared_slot->type_name,
                    SEMANTIC_RESULT_VALUE_LVALUE);
            }
            break;
        }

        case AST_ARRAY_LITERAL: {
            ASTNode* element;
            for (element = ((ASTArrayLiteral*)node)->elements;
                 element; element = element->next) {
                const char* element_type = get_expr_type(ctx, element);
                if (semantic_type_contains_safe_reference(
                        ctx, element_type, 0u)) {
                    report_issue(ctx, element, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Array literal element contains a safe reference or an aggregate with safe-reference storage; container-held reference provenance is unsupported.",
                        "Keep safe references in local bindings rather than storing them in array elements.",
                        "Keep safe references in local bindings rather than storing them in array elements.",
                        0, 0);
                }
            }
            semantic_check(ctx,((ASTArrayLiteral*)node)->elements);
            break;
        }
        case AST_NAMED_ARG: {
            ASTNamedArg* named=(ASTNamedArg*)node;
            if (!named->name || !named->name[0] || !named->value) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Named argument requires a non-empty name and value expression.");
                break;
            }
            semantic_check(ctx,named->value);
            (void)get_expr_type(ctx,node);
            break;
        }
        case AST_INDEX_ACCESS: {
            ASTIndexAccess* access = (ASTIndexAccess*)node;
            const char* target_type;
            const char* index_type;
            int64_t constant_index=0;
            int index_error_baseline = ctx->error_count;
            if (!access->target || !access->index) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array indexing requires both target and index.");
                break;
            }
            ++ctx->borrow_operand_depth;
            semantic_check(ctx, access->target);
            --ctx->borrow_operand_depth;
            semantic_check(ctx, access->index);
            {
                Slot* owner = semantic_lvalue_root_slot(ctx, node);
                char* path = semantic_lvalue_path(ctx, node);
                if (owner && owner->borrow_suspended_by_identity != 0u) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Cannot access a member or indexed element through a suspended mutable parent reference.");
                } else if (owner && ctx->borrow_operand_depth == 0u &&
                    ctx->assignment_target_depth == 0u &&
                    (!path ||
                     semantic_borrow_conflicts(ctx, owner, path, 0, NULL))) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot read this indexed element while an overlapping exclusive mutable borrow is active.");
                }
                free(path);
            }
            target_type = get_expr_type(ctx, access->target);
            if (target_type && strcmp(target_type,"tuple") == 0 &&
                semantic_eval_integer_constant(access->index,&constant_index)) {
                const ASTTuple* tuple_expr=NULL;
                const ASTNode* item;
                if(access->target->type==AST_TUPLE) {
                    tuple_expr=(const ASTTuple*)access->target;
                } else if(access->target->type==AST_IDENTIFIER) {
                    Slot* tuple_slot=find_slot(ctx,
                        ((ASTIdentifier*)access->target)->name);
                    if(tuple_slot && tuple_slot->declaration_node &&
                       tuple_slot->declaration_node->type==AST_VAR_DECL) {
                        ASTVarDecl* tuple_decl=(ASTVarDecl*)tuple_slot->declaration_node;
                        if(tuple_decl->initializer &&
                           tuple_decl->initializer->type==AST_TUPLE)
                            tuple_expr=(const ASTTuple*)tuple_decl->initializer;
                    }
                }
                item=tuple_expr?tuple_expr->elements:NULL;
                if(constant_index<0) {
                    report_error(ctx,access->index,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Tuple index cannot be negative.");
                } else {
                    while(item && constant_index>0) {
                        item=item->next;
                        --constant_index;
                    }
                    if(!item) report_error(ctx,access->index,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "Tuple index is outside the tuple element range.");
                }
            }
            size_t vector_dimension = 0u;
            int target_is_vector =
                semantic_vector_dimension(target_type, &vector_dimension);
            if (target_type && strcmp(target_type,"tuple") != 0 &&
                !semantic_is_array_type_name(target_type) &&
                !semantic_representation_element_type(target_type) &&
                !semantic_is_map_type_name(target_type) &&
                !semantic_is_string_type_name(target_type) &&
                !target_is_vector) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Index target must be an array, map, tuple, string, bit vector, or byte block.");
            }
            index_type = get_expr_type(ctx, access->index);
            if (semantic_is_map_type_name(target_type) &&
                index_type && !semantic_is_map_key_type(ctx, index_type)) {
                report_issue(ctx, access->index, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Map key type is not hashable under the Nexus Flow Map contract.",
                    "Use a numeric scalar, string, char, bool, enum, or a NewType whose underlying type is one of those.",
                    "Use a numeric scalar, string, char, bool, enum, or a NewType whose underlying type is one of those.",
                    0, 0);
            } else if (semantic_is_string_type_name(target_type) &&
                semantic_eval_integer_constant(access->index, &constant_index)) {
                uint64_t byte_length = 0u;
                int known_length = semantic_string_known_byte_length(
                    ctx, access->target, &byte_length);
                if (constant_index < 0 ||
                    (known_length && (uint64_t)constant_index >= byte_length)) {
                    report_error(ctx, access->index, ERR_SEMANTIC_TYPE_MISMATCH,
                        "String byte index is negative or outside the known UTF-8 byte length.");
                }
            } else if (semantic_is_string_type_name(target_type) &&
                !semantic_is_unsigned_integer_value_type(ctx, index_type)) {
                report_error(ctx, access->index, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A runtime string byte index must have an unsigned integer type (u8, u16, u32, u64, or u128); signed and any indexes are not allowed.");
            } else if (!semantic_is_map_type_name(target_type) &&
                index_type && strcmp(index_type, "any") != 0 &&
                !is_integer_primitive_type(index_type)) {
                report_error(ctx, access->index, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Index expression must have an integer type.");
            } else if (target_is_vector &&
                semantic_eval_integer_constant(access->index, &constant_index) &&
                (constant_index < 0 ||
                 (uint64_t)constant_index >= (uint64_t)vector_dimension)) {
                report_error(ctx, access->index, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Vector component index is outside the Vec2/Vec3/Vec4 dimension.");
            } else {
                uint64_t index_limit = 0u;
                int64_t constant_index = 0;
                if (semantic_representation_index_limit(
                        target_type, &index_limit) &&
                    semantic_eval_integer_constant(
                        access->index, &constant_index) &&
                    (constant_index < 0 ||
                     (uint64_t)constant_index >= index_limit)) {
                    report_error(ctx, access->index,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "Bit-vector or byte-block index is out of bounds.");
                } else if (target_type && semantic_is_array_type_name(target_type) &&
                    semantic_eval_integer_constant(access->index, &constant_index)) {
                    uint64_t array_length = 0u;
                    if (semantic_array_known_length(
                            ctx, access->target, &array_length) &&
                        (constant_index < 0 ||
                         (uint64_t)constant_index >= array_length)) {
                        char message[256];
                        if (constant_index < 0) {
                            (void)snprintf(message, sizeof(message),
                                "Array index %lld cannot be negative.",
                                (long long)constant_index);
                        } else if (array_length == 0u) {
                            (void)snprintf(message, sizeof(message),
                                "Array index %llu is invalid because the target array is empty.",
                                (unsigned long long)constant_index);
                        } else {
                            (void)snprintf(message, sizeof(message),
                                "Array index %llu is out of bounds for an array of length %llu; valid range is 0..%llu.",
                                (unsigned long long)constant_index,
                                (unsigned long long)array_length,
                                (unsigned long long)(array_length - 1u));
                        }
                        report_error(ctx, access->index,
                            ERR_SEMANTIC_TYPE_MISMATCH, message);
                    }
                }
            }
            if (ctx->error_count == index_error_baseline &&
                semantic_is_string_type_name(target_type) &&
                !semantic_eval_integer_constant(access->index, &constant_index) &&
                semantic_is_unsigned_integer_value_type(ctx, index_type)) {
                semantic_record_runtime_check(
                    ctx, node, 1u, index_type, target_type,
                    SEMANTIC_RESULT_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS);
            }
            semantic_record_annotation(ctx, node, NULL,
                get_expr_type(ctx, node), SEMANTIC_RESULT_VALUE_LVALUE);
            break;
        }
        case AST_TYPE_EXPR:
            semantic_validate_type_expr(ctx, node);
            break;

        case AST_ARRAY_TYPE:
            semantic_check(ctx,((ASTArrayType*)node)->dimensions);
            break;

        case AST_ARRAY_DIMENSION: {
            ASTArrayDimension* dimension=(ASTArrayDimension*)node;
            if (dimension->length) {
                uint64_t dimension_value = 0u;
                semantic_check(ctx,dimension->length);
                if (!semantic_array_dimension_value(
                    dimension->length, &dimension_value)) {
                    report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Fixed array dimensions must be positive integer literals; use [] for dynamic dimensions.");
                }
            }
            break;
        }

        case AST_IDENTIFIER: {
            ASTIdentifier* id = (ASTIdentifier*)node;
            Slot* resolved = find_slot(ctx, id->name);
            if (resolved && resolved->allocation_identity != 0u &&
                !semantic_find_active_allocation(ctx, resolved->allocation_identity) &&
                ctx->allocation_write_target_depth == 0u) {
                char allocation_message[320];
                (void)snprintf(allocation_message, sizeof(allocation_message),
                    "Allocation handle '%s' is no longer valid; its allocation was released or its lifetime was terminated.",
                    id->name ? id->name : "<unnamed>");
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    allocation_message,
                    "Create a new allocation and use its new handle; an old alias cannot be revived by reusing the same address.",
                    "Create a new allocation and use its new handle; an old alias cannot be revived by reusing the same address.",
                    0, 0);
            } else if (resolved && resolved->is_moved) {
                char moved_message[256];
                (void)snprintf(moved_message, sizeof(moved_message),
                    "Use of '%s' after ownership was transferred is invalid.",
                    id->name ? id->name : "<unnamed>");
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, moved_message);
            } else if (resolved &&
                resolved->borrow_suspended_by_identity != 0u &&
                ctx->borrow_operand_depth == 0u) {
                char suspended_message[320];
                (void)snprintf(suspended_message, sizeof(suspended_message),
                    "Mutable reference '%s' is suspended by an active child reborrow.",
                    id->name ? id->name : "<unnamed>");
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    suspended_message,
                    "End the child reference's scope before reading, writing, moving, passing, or reborrowing its parent.",
                    "End the child reference's scope before reading, writing, moving, passing, or reborrowing its parent.",
                    0, 0);
            } else if (resolved && resolved->kind == SLOT_VAR &&
                (semantic_is_reference_type_name(resolved->type_name) ||
                 semantic_is_raw_pointer_type_name(resolved->type_name) ||
                 semantic_is_function_type_name(ctx, resolved->type_name)) &&
                !resolved->is_initialized &&
                ctx->assignment_target_depth == 0u) {
                char message[320];
                (void)snprintf(message, sizeof(message),
                    "Pointer/reference binding '%s' is read before it has been initialized.",
                    id->name ? id->name : "<unnamed>");
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message,
                    "Assign a valid pointer/reference value before reading, dereferencing, passing, or returning this binding.",
                    "Assign a valid pointer/reference value before reading, dereferencing, passing, or returning this binding.",
                    0, 0);
            } else if (resolved && ctx->lambda_depth != 0u &&
                (uint32_t)resolved->depth <= ctx->lambda_capture_base_depth &&
                resolved->kind != SLOT_FUNC &&
                !semantic_lambda_has_capture(ctx->active_lambda,id->name)) {
                char capture_message[320];
                (void)snprintf(capture_message,sizeof(capture_message),
                    "Lambda uses outer variable '%s' without explicitly capturing it.",
                    id->name ? id->name : "<unnamed>");
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,capture_message);
            } else if (resolved &&
                ctx->borrow_operand_depth == 0u &&
                ctx->assignment_target_depth == 0u &&
                ctx->assignment_borrow_guard_owner != resolved &&
                semantic_borrow_conflicts(ctx, resolved, "", 0, NULL)) {
                report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                    "Cannot read this owner while an overlapping exclusive mutable borrow is active.");
            } else if (!resolved) {
                int score = 0;
                Slot* best = find_best_suggestion(ctx, id->name, &score);
                char buf[256], suggest_buf[256];
                snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_UNDEFINED), id->name);
                if (best) {
                    snprintf(suggest_buf, sizeof(suggest_buf), "Belki '%s' yazmak istediniz?", best->name);
                    report_issue(ctx, node, ERR_SEMANTIC_UNDEFINED, buf, suggest_buf, NULL, score, 0);
                } else {
                    report_issue(ctx, node, ERR_SEMANTIC_UNDEFINED, buf, NULL, "Değişken tanımlanmamış. 'v:' ile tanımlamayı deneyin.", 0, 0);
                }
            } else if (!semantic_register_thread_capture(
                    ctx, resolved, node)) {
                break;
            } else if (resolved->kind == SLOT_GROUP &&
                !ctx->suppress_group_default_dispatch) {
                const ASTGroupDecl* group =
                    resolved->declaration_node &&
                    resolved->declaration_node->type == AST_GROUP_DECL
                        ? (const ASTGroupDecl*)resolved->declaration_node : NULL;
                if (!semantic_group_default_handler(group)) {
                    char message[256];
                    snprintf(message, sizeof(message),
                        "Group '%s' has no default handler.",
                        group && group->name ? group->name : resolved->name);
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else {
                    /*
                     * The Group symbol plus GROUP_DEFAULT_HANDLER relation
                     * identifies this bare Group expression as default dispatch.
                     */
                    semantic_record_annotation(
                        ctx, node, resolved, NULL,
                        SEMANTIC_RESULT_VALUE_RVALUE);
                }
            } else {
                if (ctx->assignment_target_depth == 0u &&
                    ctx->relocation_source_depth == 0u &&
                    resolved->relocation_origin)
                    resolved->relocation_used = 1u;
                semantic_record_annotation(
                    ctx, node, resolved, resolved->type_name,
                    resolved->kind == SLOT_FUNC
                        ? SEMANTIC_RESULT_VALUE_FUNCTION_DESIGNATOR
                        : SEMANTIC_RESULT_VALUE_LVALUE);
            }
            break;
        }

        case AST_BINARY_EXPR: {
            ASTBinaryExpr* bin = (ASTBinaryExpr*)node;
            if (!bin->left || !bin->right) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Binary expression requires both left and right operands.");
                break;
            }

            semantic_check(ctx, bin->left);
            semantic_check(ctx, bin->right);

            if (is_arithmetic_binary_operator(bin->op)) {
                const char* left_type = get_expr_type(ctx, bin->left);
                const char* right_type = get_expr_type(ctx, bin->right);

                if (left_type && right_type) {
                    const char* operator_name =
                        semantic_binary_operator_name(bin->op);
                    char message[320];
                    const char* promoted_type =
                        semantic_numeric_promotion_type(left_type, right_type);
                    if (!are_types_compatible(ctx, left_type, right_type) &&
                        !promoted_type) {
                        (void)snprintf(message, sizeof(message),
                            "Operator '%s' requires compatible numeric operands; got '%s' and '%s'.",
                            operator_name, left_type, right_type);
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    } else if (semantic_vector_dimension(left_type,
                                   &(size_t){0}) &&
                               semantic_vector_dimension(right_type,
                                   &(size_t){0})) {
                        /*
                         * Vec2/Vec3/Vec4 use component-wise arithmetic.
                         * are_types_compatible() above enforces equal
                         * dimensions; every arithmetic binary operator is
                         * admitted here, including power and modulo.
                         */
                    } else if (!is_numeric_primitive_type(left_type) ||
                               !is_numeric_primitive_type(right_type)) {
                        (void)snprintf(message, sizeof(message),
                            "Operator '%s' requires matching numeric operands or compatible vector operands; got '%s' and '%s'.",
                            operator_name, left_type, right_type);
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    } else if (bin->op == TOKEN_PERCENT &&
                               (!is_integer_primitive_type(left_type) ||
                                !is_integer_primitive_type(right_type))) {
                        (void)snprintf(message, sizeof(message),
                            "Operator '%%' requires integer operands; got '%s' and '%s'.",
                            left_type, right_type);
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    } else if (promoted_type) {
                        semantic_record_operator_promotion(
                            ctx, node, left_type, promoted_type, 0u);
                        semantic_record_operator_promotion(
                            ctx, node, right_type, promoted_type, 1u);
                    }
                }
            }

            if (bin->op == TOKEN_RELOCATE) {
                Slot* source_slot = NULL;
                Slot* target_slot = NULL;
                if (bin->left->type == AST_IDENTIFIER)
                    source_slot = find_slot(ctx, ((ASTIdentifier*)bin->left)->name);
                if (bin->right->type == AST_IDENTIFIER)
                    target_slot = find_slot(ctx, ((ASTIdentifier*)bin->right)->name);
                if (!source_slot || !target_slot) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation requires declared source and destination identifiers.");
                } else if (source_slot == target_slot) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation source and destination must be different variables.");
                } else if (source_slot->is_moved) {
                    report_error(ctx, bin->left, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation source has already been moved.");
                } else if (source_slot->type_name && target_slot->type_name &&
                    !are_types_compatible(ctx, source_slot->type_name,
                        target_slot->type_name)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation source and destination types are incompatible.");
                } else {
                    source_slot->is_moved = 1;
                    semantic_record_annotation(ctx, node, target_slot,
                        target_slot->type_name, SEMANTIC_RESULT_VALUE_RVALUE);
                }
            }

            if (bin->op == TOKEN_RANGE) {
                const char* begin_type = get_expr_type(ctx, bin->left);
                const char* end_type = get_expr_type(ctx, bin->right);
                if (begin_type && end_type &&
                    (!are_types_compatible(ctx, begin_type, end_type) ||
                     !is_numeric_primitive_type(begin_type) ||
                     !is_numeric_primitive_type(end_type))) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Range operator '..' requires compatible numeric endpoints; got '%s' and '%s'.",
                        begin_type, end_type);
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                }
            }

            if (bin->op == TOKEN_BIT_SHL || bin->op == TOKEN_BIT_SHR) {
                const char* left_type = get_expr_type(ctx, bin->left);
                const char* right_type = get_expr_type(ctx, bin->right);
                uint64_t shift_amount = 0u;
                uint64_t value_width = 0u;
                int shift_status = semantic_eval_shift_count(
                    bin->right, &shift_amount);
                int operands_valid =
                    (!left_type || semantic_is_shift_value_type(left_type)) &&
                    (!right_type || is_integer_primitive_type(right_type));
                if (!operands_valid) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Operator '%s' requires a bitwise-capable left operand and an integer shift count; got '%s' and '%s'.",
                        semantic_binary_operator_name(bin->op),
                        left_type ? left_type : "<unknown>",
                        right_type ? right_type : "<unknown>");
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if (shift_status == -1) {
                    int64_t signed_shift = 0;
                    char message[192];
                    if (semantic_eval_integer_constant(bin->right, &signed_shift)) {
                        (void)snprintf(message, sizeof(message),
                            "Bit shift amount (%lld) cannot be negative.",
                            (long long)signed_shift);
                    } else {
                        (void)snprintf(message, sizeof(message),
                            "Bit shift amount expression cannot be negative.");
                    }
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if (shift_status == -2) {
                    char message[320];
                    const ASTLiteral* literal =
                        bin->right && bin->right->type == AST_LITERAL
                            ? (const ASTLiteral*)bin->right : NULL;
                    (void)snprintf(message, sizeof(message),
                        "Bit shift amount '%s' exceeds the supported 64-bit unsigned count range.",
                        literal && literal->string_value
                            ? literal->string_value : "<constant>");
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if (left_type &&
                           semantic_shift_value_width(left_type, &value_width)) {
                    /* The left operand determines the result representation.
                       Preserve its Semantic promotion; the integer shift count
                       remains independently typed. */
                    semantic_record_operator_promotion(
                        ctx,node,left_type,left_type,0u);
                    (void)shift_status;
                    (void)shift_amount;
                }
                /* Dynamic shift counts follow the same width rule at runtime. */
            }

            if (bin->op == TOKEN_BIT_AND || bin->op == TOKEN_BIT_OR ||
                bin->op == TOKEN_BIT_XOR) {
                const char* left_type=get_expr_type(ctx,bin->left);
                const char* right_type=get_expr_type(ctx,bin->right);
                const char* promoted_type =
                    semantic_bitwise_promotion_type(left_type, right_type);
                if (left_type && right_type && !promoted_type) {
                    const char* operator_name = bin->op == TOKEN_BIT_AND ? "&" :
                        (bin->op == TOKEN_BIT_OR ? "|" : "^");
                    char message[320];
                    if (!is_bitwise_primitive_type(left_type) ||
                        !is_bitwise_primitive_type(right_type)) {
                        (void)snprintf(message, sizeof(message),
                            "Operator '%s' does not support operand types '%s' and '%s'; use matching integer or bit-representation types.",
                            operator_name, left_type, right_type);
                    } else {
                        (void)snprintf(message, sizeof(message),
                            "Operator '%s' requires matching operand types; got '%s' and '%s'.",
                            operator_name, left_type, right_type);
                    }
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if (left_type && right_type && promoted_type) {
                    semantic_record_operator_promotion(
                        ctx, node, left_type, promoted_type, 0u);
                    semantic_record_operator_promotion(
                        ctx, node, right_type, promoted_type, 1u);
                }
            }

            if (bin->op == TOKEN_EQ || bin->op == TOKEN_NEQ ||
                bin->op == TOKEN_GT || bin->op == TOKEN_LT ||
                bin->op == TOKEN_GTE || bin->op == TOKEN_LTE) {
                const char* left_type = get_expr_type(ctx, bin->left);
                const char* right_type = get_expr_type(ctx, bin->right);
                if (left_type && right_type &&
                    !are_types_compatible(ctx, left_type, right_type)) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Operator '%s' requires compatible operand types; got '%s' and '%s'.",
                        semantic_binary_operator_name(bin->op), left_type, right_type);
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if ((bin->op == TOKEN_GT || bin->op == TOKEN_LT ||
                            bin->op == TOKEN_GTE || bin->op == TOKEN_LTE) &&
                           left_type && !is_numeric_primitive_type(left_type)) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Operator '%s' requires numeric operands; got '%s'.",
                        semantic_binary_operator_name(bin->op), left_type);
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                } else if (left_type && right_type &&
                    is_numeric_primitive_type(left_type) &&
                    is_numeric_primitive_type(right_type)) {
                    const char* promoted_type =
                        semantic_numeric_promotion_type(left_type,right_type);
                    if(promoted_type) {
                        semantic_record_operator_promotion(
                            ctx,node,left_type,promoted_type,0u);
                        semantic_record_operator_promotion(
                            ctx,node,right_type,promoted_type,1u);
                    }
                }
            } else if (bin->op == TOKEN_AND || bin->op == TOKEN_OR) {
                if (!semantic_is_boolean_condition(ctx, bin->left) ||
                    !semantic_is_boolean_condition(ctx, bin->right)) {
                    const char* left_type = get_expr_type(ctx, bin->left);
                    const char* right_type = get_expr_type(ctx, bin->right);
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Operator '%s' requires bool operands; got '%s' and '%s'.",
                        semantic_binary_operator_name(bin->op),
                        left_type ? left_type : "<unknown>",
                        right_type ? right_type : "<unknown>");
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                }
            }

            /* Literal-zero check is intentionally guarded against malformed ASTs. */
            if ((bin->op == TOKEN_SLASH || bin->op == TOKEN_PERCENT) &&
                bin->right && bin->right->type == AST_LITERAL) {
                ASTLiteral* lit = (ASTLiteral*)bin->right;
                if (lit->type == TOKEN_NUMBER && lit->string_value &&
                    strcmp(lit->string_value, "0") == 0) {
                    report_error(ctx, node, ERR_SEMANTIC_DIV_ZERO,
                        msg_get(ERR_SEMANTIC_DIV_ZERO));
                }
            }
            break;
        }

        case AST_ASSIGNMENT: {
            ASTBinaryExpr* assign = (ASTBinaryExpr*)node;
            if (!assign->left || !assign->right) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Assignment requires both a target expression and a value expression.");
                break;
            }

            int assignment_error_baseline = ctx->error_count;
            if (assign->left->type == AST_INDEX_ACCESS) {
                const ASTIndexAccess* indexed =
                    (const ASTIndexAccess*)assign->left;
                if (semantic_is_string_index_target(ctx, indexed->target)) {
                    report_error(ctx, assign->left,
                        ERR_SEMANTIC_CONST_ASSIGN,
                        "String byte indexing is read-only; replace the complete string value to preserve UTF-8 validity.");
                }
            }
            if (assign->op == TOKEN_ASSIGN || assign->op == TOKEN_FORCE_ASSIGN) {
                if (semantic_expression_contains_borrowed_closure(
                        ctx, assign->right, 0u)) {
                    report_error(ctx, assign->right,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "A closure with reference captures cannot be copied, rebound, or stored through an indirect/aggregate target.");
                }
                if (assign->left->type == AST_IDENTIFIER) {
                    Slot* target_closure = find_slot(ctx,
                        ((ASTIdentifier*)assign->left)->name);
                    if (target_closure &&
                        target_closure->has_borrowed_closure_capture) {
                        report_error(ctx, assign->left,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "A stored reference-capturing closure cannot be rebound while its capture borrows are active.");
                    }
                }
            }
            if (assign->op != TOKEN_ASSIGN && assign->op != TOKEN_FORCE_ASSIGN &&
                semantic_lvalue_is_const(ctx, assign->left)) {
                report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                    "Cannot modify a constant or immutable value with compound assignment.");
            }
            {
                Slot* owner_slot = semantic_lvalue_root_slot(ctx, assign->left);
                char* target_path = semantic_lvalue_path(ctx, assign->left);
                if (owner_slot && (!target_path ||
                    semantic_borrow_conflicts(
                        ctx, owner_slot, target_path, 1, NULL))) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot modify this storage path while an overlapping shared or exclusive borrow is active.");
                }
                free(target_path);
            }
            if (assign->op == TOKEN_ASSIGN || assign->op == TOKEN_FORCE_ASSIGN) {
            if (assign->left->type == AST_IDENTIFIER) {
                ASTIdentifier* id = (ASTIdentifier*)assign->left;
                Slot* slot = find_slot(ctx, id->name);
                if (slot && slot->is_const) {
                    char buf[256];
                    snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_CONST_ASSIGN), id->name);
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN, buf);
                }
                if (slot && slot->type_name) {
                    const char* right_type = get_expr_type(ctx, assign->right);
                    int named_function_assignment = 0;
                    if (semantic_type_is_any(ctx, slot->type_name) &&
                        semantic_expression_contains_safe_reference(
                            ctx, assign->right, 0u)) {
                        report_issue(ctx, assign->right,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "A safe reference cannot be assigned to any because its owner and lifetime provenance would be erased.",
                            "Keep the destination typed as &T/&mut T, or store a value/raw pointer instead.",
                            "Keep the destination typed as &T/&mut T, or store a value/raw pointer instead.",
                            0, 0);
                    }
                    if (semantic_is_function_type_name(ctx, slot->type_name) &&
                        assign->right->type == AST_IDENTIFIER) {
                        Slot* function_slot = find_slot(ctx,
                            ((ASTIdentifier*)assign->right)->name);
                        if (function_slot && function_slot->kind == SLOT_FUNC) {
                            named_function_assignment = 1;
                            if (!semantic_function_matches_callback_type(
                                    ctx, slot, function_slot)) {
                                report_issue(ctx, assign->right,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Named function does not match the callback parameter names, parameter types, optionality, variadic contract, or return type.",
                                    "Assign a function whose complete signature matches the callback type.",
                                    "Assign a function whose complete signature matches the callback type.",
                                    0, 0);
                            }
                        }
                    }
                    {
                        const ASTVarDecl* destination_declaration =
                            slot->declaration_node &&
                            slot->declaration_node->type == AST_VAR_DECL
                                ? (const ASTVarDecl*)slot->declaration_node : NULL;
                    if (!named_function_assignment && right_type &&
                        !are_types_compatible(ctx, slot->type_name, right_type)) {
                        int coercion_status =
                            semantic_hard_representation_coercion_status(
                                assign->right,
                                destination_declaration
                                    ? destination_declaration->is_hard_typed : 0,
                                slot->type_name, right_type);
                        if (coercion_status == -1 || coercion_status == -2) {
                            semantic_report_hard_representation_error(
                                ctx, node, right_type, slot->type_name,
                                coercion_status, "assignment");
                        } else if (coercion_status == 1) {
                            semantic_record_representation_conversion(
                                ctx, node, slot, right_type, slot->type_name);
                        } else {
                            char message[320];
                            (void)snprintf(message, sizeof(message),
                                "Operator '%s' cannot assign value of type '%s' to '%s' of type '%s'.",
                                semantic_binary_operator_name(assign->op), right_type,
                                id->name, slot->type_name);
                            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                        }
                    } else if (!named_function_assignment && right_type &&
                        destination_declaration && destination_declaration->is_hard_typed &&
                        semantic_type_id(ctx,right_type,0)!=slot->type_id) {
                        semantic_record_representation_conversion(
                            ctx,node,slot,right_type,slot->type_name);
                    }
                    }
                }
            } else if (assign->left->type == AST_INDEX_ACCESS) {
                const char* element_type = get_expr_type(ctx, assign->left);
                const char* right_type = get_expr_type(ctx, assign->right);
                if (semantic_lvalue_is_const(ctx, assign->left)) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot assign through an index of a constant container.");
                }
                if (element_type && right_type &&
                    strcmp(element_type, "any") != 0 &&
                    !are_types_compatible(ctx, element_type, right_type)) {
                    const char* container_type = get_expr_type(
                        ctx, ((ASTIndexAccess*)assign->left)->target);
                    int is_hard_representation_index =
                        semantic_representation_element_type(container_type) != NULL;
                    int coercion_status = is_hard_representation_index
                        ? semantic_hard_representation_coercion_status(
                            assign->right, 1, element_type, right_type)
                        : 0;
                    if (coercion_status == -1 || coercion_status == -2) {
                        semantic_report_hard_representation_error(
                            ctx, node, right_type, element_type,
                            coercion_status, "indexed element write");
                    } else if (coercion_status == 1) {
                        semantic_record_representation_conversion(
                            ctx, node, NULL, right_type, element_type);
                    } else {
                        char message[320];
                        (void)snprintf(message, sizeof(message),
                            "Operator '%s' cannot assign value of type '%s' to an indexed element of type '%s'.",
                            semantic_binary_operator_name(assign->op), right_type,
                            element_type);
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    }
                }
            } else if (assign->left->type == AST_UNARY_EXPR &&
                       ((ASTUnaryExpr*)assign->left)->op == TOKEN_STAR) {
                const char* target_type = get_expr_type(ctx, assign->left);
                const char* right_type = get_expr_type(ctx, assign->right);
                int is_shared_reference = 0;
                (void)semantic_dereference_target_type(
                    get_expr_type(ctx,
                        ((ASTUnaryExpr*)assign->left)->operand),
                    &is_shared_reference);
                if (is_shared_reference) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot assign through an immutable shared reference.");
                }
                if (target_type && right_type &&
                    !are_types_compatible(ctx, target_type, right_type)) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "Cannot assign value of type '%s' through pointer to '%s'.",
                        right_type, target_type);
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                }
            } else if (assign->left->type == AST_MEMBER_ACCESS) {
                FieldInfo* field = semantic_resolve_member(ctx, assign->left, 0);
                if (field) {
                    if (semantic_lvalue_is_const(ctx, assign->left)) {
                        report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                            "Cannot assign to a constant aggregate member.");
                    }
                    if (field->type_name) {
                        const char* right_type = get_expr_type(ctx, assign->right);
                        if (right_type &&
                            !are_types_compatible(ctx, field->type_name, right_type)) {
                            int coercion_status =
                                semantic_hard_representation_coercion_status(
                                    assign->right, field->is_hard_typed,
                                    field->type_name, right_type);
                            if (coercion_status == -1 || coercion_status == -2) {
                                semantic_report_hard_representation_error(
                                    ctx, node, right_type, field->type_name,
                                    coercion_status, "field assignment");
                            } else if (coercion_status == 1) {
                                semantic_record_representation_conversion(
                                    ctx, node, NULL, right_type, field->type_name);
                            } else {
                                char message[320];
                                const char* object_type =
                                    get_expr_type(ctx, ((ASTMemberAccess*)assign->left)->object);
                                (void)snprintf(message, sizeof(message),
                                    "Operator '%s' cannot assign value of type '%s' to field '%s.%s' of type '%s'.",
                                    semantic_binary_operator_name(assign->op), right_type,
                                    object_type ? object_type : "<aggregate>",
                                    ((ASTMemberAccess*)assign->left)->member_name
                                        ? ((ASTMemberAccess*)assign->left)->member_name : "<unknown>",
                                    field->type_name);
                                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                            }
                        }
                    }
                }
            }
            }

            if ((assign->op == TOKEN_ASSIGN ||
                 assign->op == TOKEN_FORCE_ASSIGN) &&
                (assign->left->type == AST_MEMBER_ACCESS ||
                 assign->left->type == AST_INDEX_ACCESS ||
                 (assign->left->type == AST_UNARY_EXPR &&
                  ((ASTUnaryExpr*)assign->left)->op == TOKEN_STAR)) &&
                semantic_expression_contains_allocation_handle(
                    ctx, assign->right)) {
                report_issue(ctx, assign->right, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Allocation-derived handles/addresses cannot be stored through member, index, or pointer-dereference targets because per-field/per-element allocation identity tracking is unavailable.",
                    "Keep allocation-derived handles in direct bindings until aggregate and indirect-storage provenance is explicitly supported.",
                    "Keep allocation-derived handles in direct bindings until aggregate and indirect-storage provenance is explicitly supported.",
                    0, 0);
            }
            if ((assign->op == TOKEN_ASSIGN ||
                 assign->op == TOKEN_FORCE_ASSIGN) &&
                (assign->left->type == AST_MEMBER_ACCESS ||
                 assign->left->type == AST_INDEX_ACCESS ||
                 (assign->left->type == AST_UNARY_EXPR &&
                  ((ASTUnaryExpr*)assign->left)->op == TOKEN_STAR))) {
                const char* stored_type = get_expr_type(ctx, assign->right);
                const char* target_type = get_expr_type(ctx, assign->left);
                if (semantic_expression_contains_safe_reference(
                        ctx, assign->right, 0u) &&
                    !semantic_type_contains_safe_reference(ctx, target_type, 0u)) {
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Safe references cannot be stored through this member/index/pointer target because its storage does not track reference owner and lifetime provenance.",
                        "Keep the reference in a local binding. Do not store it in Map/Vec/any fields or through a raw pointer.",
                        "Keep the reference in a local binding. Do not store it in Map/Vec/any fields or through a raw pointer.",
                        0, 0);
                }
            }
            if (assign->left &&
                assign->left->type != AST_IDENTIFIER &&
                assign->left->type != AST_MEMBER_ACCESS &&
                assign->left->type != AST_INDEX_ACCESS &&
                !(assign->left->type == AST_UNARY_EXPR &&
                  ((ASTUnaryExpr*)assign->left)->op == TOKEN_STAR)) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Assignment target must be a mutable identifier, member, index, or pointer dereference.");
            }
            if (assign->op != TOKEN_ASSIGN && assign->op != TOKEN_FORCE_ASSIGN) {
                /*
                 * Compound assignment writes through its target just like
                 * ordinary assignment. Preserve immutable shared-reference
                 * semantics for every compound operator, not only '='.
                 */
                if (assign->left->type == AST_UNARY_EXPR &&
                    ((ASTUnaryExpr*)assign->left)->op == TOKEN_STAR) {
                    int is_shared_reference = 0;
                    (void)semantic_dereference_target_type(
                        get_expr_type(ctx,
                            ((ASTUnaryExpr*)assign->left)->operand),
                        &is_shared_reference);
                    if (is_shared_reference) {
                        report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                            "Cannot modify a value through an immutable shared reference.");
                    }
                }
                const char* left_type=get_expr_type(ctx,assign->left);
                const char* right_type=get_expr_type(ctx,assign->right);
                int numeric_compound=assign->op==TOKEN_PLUS_EQ||
                    assign->op==TOKEN_MINUS_EQ||assign->op==TOKEN_STAR_EQ||
                    assign->op==TOKEN_SLASH_EQ;
                int bitwise_compound=assign->op==TOKEN_BIT_AND_EQ||
                    assign->op==TOKEN_BIT_OR_EQ||assign->op==TOKEN_BIT_XOR_EQ;
                if (assign->op == TOKEN_STRING_APPEND) {
                    if ((left_type && strcmp(left_type, "str") != 0) ||
                        (right_type && strcmp(right_type, "str") != 0)) {
                        char message[320];
                        (void)snprintf(message, sizeof(message),
                            "Operator '.=' requires str operands; got '%s' and '%s'.",
                            left_type ? left_type : "<unknown>",
                            right_type ? right_type : "<unknown>");
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    }
                } else if (numeric_compound || bitwise_compound) {
                    int left_is_vector = left_type &&
                        semantic_vector_dimension(left_type, &(size_t){0});
                    int right_is_vector = right_type &&
                        semantic_vector_dimension(right_type, &(size_t){0});
                    int invalid_types = left_type && right_type &&
                        (!are_types_compatible(ctx, left_type, right_type) ||
                         (bitwise_compound
                            ? (!is_bitwise_primitive_type(left_type) ||
                               !is_bitwise_primitive_type(right_type))
                            : (!(is_numeric_primitive_type(left_type) ||
                                 left_is_vector) ||
                               !(is_numeric_primitive_type(right_type) ||
                                 right_is_vector) ||
                               (left_is_vector != right_is_vector))));
                    if (invalid_types) {
                        char message[320];
                        if (bitwise_compound) {
                            (void)snprintf(message, sizeof(message),
                                "Operator '%s' requires matching bitwise-capable types; got '%s' and '%s'.",
                                semantic_binary_operator_name(assign->op),
                                left_type, right_type);
                        } else {
                            (void)snprintf(message, sizeof(message),
                                "Operator '%s' requires matching numeric types or same-dimension vector operands; got '%s' and '%s'.",
                                semantic_binary_operator_name(assign->op),
                                left_type, right_type);
                        }
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                    }
                }
            }
            {
                Slot* previous_guard_owner = ctx->assignment_borrow_guard_owner;
                Slot* target_owner = semantic_lvalue_root_slot(ctx, assign->left);
                ++ctx->assignment_target_depth;
                if (assign->left->type == AST_IDENTIFIER)
                    ++ctx->allocation_write_target_depth;
                semantic_check(ctx, assign->left);
                if (assign->left->type == AST_IDENTIFIER)
                    --ctx->allocation_write_target_depth;
                --ctx->assignment_target_depth;
                {
                    char* target_path = semantic_lvalue_path(ctx, assign->left);
                    if (target_owner && (!target_path ||
                        semantic_borrow_conflicts(
                            ctx, target_owner, target_path, 1, NULL))) {
                        ctx->assignment_borrow_guard_owner = target_owner;
                    }
                    free(target_path);
                }
                {
                    int right_error_baseline = ctx->error_count;
                    semantic_check(ctx, assign->right);
                    if ((assign->op == TOKEN_ASSIGN ||
                         assign->op == TOKEN_FORCE_ASSIGN) &&
                        semantic_expression_contains_allocation_handle(
                            ctx, assign->right)) {
                        if (assign->left->type == AST_IDENTIFIER) {
                            Slot* destination = find_slot(
                                ctx, ((ASTIdentifier*)assign->left)->name);
                            if (destination &&
                                semantic_type_is_container_storage(
                                    ctx, destination->type_name)) {
                                report_issue(ctx, assign->right,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Allocation handles cannot be assigned into aggregate/container bindings because per-element/per-field allocation identity tracking is unavailable.",
                                    "Keep area/zone handles in direct bindings; do not place them inside any, arrays, tuples, Maps, Vecs, or aggregate values.",
                                    "Keep area/zone handles in direct bindings; do not place them inside any, arrays, tuples, Maps, Vecs, or aggregate values.",
                                    0, 0);
                            }
                        }
                    }
                    if (ctx->error_count == right_error_baseline &&
                        assign->left->type == AST_IDENTIFIER) {
                        Slot* assigned_slot = find_slot(
                            ctx, ((ASTIdentifier*)assign->left)->name);
                        if (assigned_slot) {
                            uint64_t assigned_identity =
                                semantic_expression_allocation_identity(
                                    ctx, assign->right);
                            ActiveAllocation* assigned_allocation =
                                semantic_find_active_allocation(
                                    ctx, assigned_identity);
                            if (assigned_allocation &&
                                assigned_slot->depth >= 0 &&
                                (uint32_t)assigned_slot->depth <
                                    assigned_allocation->scope_depth) {
                                report_issue(ctx, assign->right,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "A shorter-lived allocation cannot be stored in a binding that outlives its allocation scope.",
                                    "Keep the handle within the allocation's lexical scope, or allocate in a scope that outlives the destination binding.",
                                    "Keep the handle within the allocation's lexical scope, or allocate in a scope that outlives the destination binding.",
                                    0, 0);
                            } else {
                                assigned_slot->allocation_identity = assigned_identity;
                                assigned_slot->allocation_is_base =
                                    (uint8_t)semantic_expression_allocation_is_base(
                                        ctx, assign->right);
                            }
                        }
                    }
                }
                ctx->assignment_borrow_guard_owner = previous_guard_owner;
            }
            if (assign->left->type == AST_IDENTIFIER) {
                ASTIdentifier* target_id = (ASTIdentifier*)assign->left;
                Slot* target_slot = find_slot(ctx, target_id->name);
                if (target_slot &&
                    semantic_is_reference_type_name(target_slot->type_name)) {
                    const char* source_type = get_expr_type(ctx, assign->right);
                    if (source_type && target_slot->type_name &&
                        are_types_compatible(ctx, target_slot->type_name, source_type)) {
                        if (assign->right->type == AST_UNARY_EXPR &&
                            (((ASTUnaryExpr*)assign->right)->op == TOKEN_BIT_AND ||
                             ((ASTUnaryExpr*)assign->right)->op == TOKEN_BORROW_MUT)) {
                            if (ctx->error_count == assignment_error_baseline) {
                                semantic_register_borrow_binding(
                                    ctx, target_slot, assign->right);
                            }
                        } else if (assign->right->type == AST_IDENTIFIER) {
                            ASTIdentifier* source_id = (ASTIdentifier*)assign->right;
                            Slot* source_slot = find_slot(ctx, source_id->name);
                            if (source_slot &&
                                semantic_is_reference_type_name(source_slot->type_name) &&
                                !semantic_is_mut_reference_type_name(source_slot->type_name) &&
                                !semantic_is_mut_reference_type_name(target_slot->type_name)) {
                                semantic_copy_shared_reference_binding(
                                    ctx, target_slot, source_slot, node);
                            } else {
                                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Only shared references may be copied; exclusive mutable references cannot be duplicated.");
                            }
                        } else {
                            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                                "Safe reference reassignment requires a borrow expression or a copyable shared-reference binding.");
                        }
                        if (ctx->error_count == assignment_error_baseline)
                            target_slot->is_initialized = 1u;
                    }
                } else if (target_slot &&
                    semantic_is_raw_pointer_type_name(target_slot->type_name)) {
                    const char* source_type = get_expr_type(ctx, assign->right);
                    if (source_type &&
                        are_types_compatible(ctx, target_slot->type_name, source_type) &&
                        ctx->error_count == assignment_error_baseline)
                        target_slot->is_initialized = 1u;
                    if (ctx->error_count == assignment_error_baseline)
                        target_slot->is_nullable =
                            (uint8_t)semantic_expression_may_be_null(
                                ctx, assign->right);
                } else if (target_slot &&
                    semantic_is_function_type_name(ctx, target_slot->type_name)) {
                    const char* source_type = get_expr_type(ctx, assign->right);
                    int compatible_function_value = 0;
                    if (assign->right->type == AST_IDENTIFIER) {
                        Slot* source_slot = find_slot(ctx,
                            ((ASTIdentifier*)assign->right)->name);
                        if (source_slot && source_slot->kind == SLOT_FUNC) {
                            compatible_function_value =
                                semantic_function_matches_callback_type(
                                    ctx, target_slot, source_slot);
                        } else if (source_slot &&
                            semantic_is_function_type_name(ctx, source_slot->type_name)) {
                            compatible_function_value =
                                are_types_compatible(ctx, target_slot->type_name,
                                    source_slot->type_name);
                        }
                    }
                    if ((compatible_function_value ||
                         (source_type && are_types_compatible(
                            ctx, target_slot->type_name, source_type))) &&
                        ctx->error_count == assignment_error_baseline) {
                        target_slot->is_initialized = 1u;
                        target_slot->is_nullable =
                            (uint8_t)semantic_expression_may_be_null(
                                ctx, assign->right);
                        target_slot->callable_declaration = NULL;
                        if (assign->right->type == AST_IDENTIFIER) {
                            Slot* source_callback = find_slot(ctx,
                                ((ASTIdentifier*)assign->right)->name);
                            if (source_callback && source_callback->kind == SLOT_FUNC &&
                                semantic_function_matches_callback_type(
                                    ctx, target_slot, source_callback) &&
                                source_callback->depth <= target_slot->depth) {
                                target_slot->callable_declaration =
                                    source_callback->declaration_node;
                            } else if (source_callback &&
                                source_callback->kind == SLOT_VAR &&
                                semantic_is_function_type_name(
                                    ctx, source_callback->type_name)) {
                                target_slot->callable_declaration =
                                    source_callback->callable_declaration;
                            }
                        }
                    }
                }
            } else {
                const char* target_type = get_expr_type(ctx, assign->left);
                if (semantic_is_reference_type_name(target_type)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Reassigning a stored reference through a member, index, or pointer dereference is not supported; use a local reference binding.");
                }
            }
            break;
        }

        case AST_NEXUS_CAPTURE: {
            ASTNexusCapture* capture = (ASTNexusCapture*)node;
            Slot* handler_slot;
            const char* captured_type;

            /* Evaluate source before introducing destination name.
               This prevents self-reference to an uninitialized Handler. */
            if (!capture->handler_name || !capture->handler_name[0] ||
                !capture->expr) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus capture requires a non-empty handler name and source expression.");
                break;
            }
            semantic_check(ctx, capture->expr);
            if (semantic_expression_contains_borrowed_closure(
                    ctx, capture->expr, 0u)) {
                report_error(ctx, capture->expr,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "A Handler cannot retain a closure with reference captures.");
                break;
            }
            captured_type = get_expr_type(ctx, capture->expr);

            if (find_slot(ctx, capture->handler_name)) {
                char buf[256];
                snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_REDEFINED),
                    capture->handler_name);
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, buf);
                break;
            }
            if ((semantic_expression_contains_allocation_handle(
                     ctx, capture->expr) &&
                 semantic_expression_allocation_identity(
                     ctx, capture->expr) == 0u) ||
                (semantic_expression_contains_safe_reference(
                     ctx, capture->expr, 0u) &&
                 !semantic_is_reference_type_name(captured_type))) {
                report_error(ctx, capture->expr, ERR_SEMANTIC_TYPE_MISMATCH,
                    "A Handler cannot capture an aggregate containing allocation-derived handles or safe references because the contained identities and lifetimes cannot be tracked independently.");
                break;
            }

            handler_slot = add_slot(
                ctx, capture->handler_name, SLOT_VAR, 0, captured_type,
                node, 1, 0, 0, 0u);
            if (handler_slot) {
                /* The captured expression has already been evaluated; the
                   newly created Handler binding is initialized immediately. */
                handler_slot->is_initialized = 1u;
                /* A Handler capture stores the evaluated value. If that value
                   is an allocation-backed handle/address, keep the same
                   identity and base status so free(), stale-use and scope
                   lifetime checks remain attached to the captured binding. */
                handler_slot->allocation_identity =
                    semantic_expression_allocation_identity(ctx, capture->expr);
                handler_slot->allocation_is_base =
                    (uint8_t)semantic_expression_allocation_is_base(
                        ctx, capture->expr);
                /* Safe-reference captures need the same borrow-origin graph
                   and owner accounting as ordinary reference initializers. */
                semantic_register_borrow_binding(
                    ctx, handler_slot, capture->expr);
                semantic_record_annotation(
                    ctx, node, handler_slot, handler_slot->type_name,
                    SEMANTIC_RESULT_VALUE_LVALUE);
            }
            break;
        }

        case AST_NEXUS_PIPE: {
            ASTNexusFlow* pipe = (ASTNexusFlow*)node;
            if (!pipe->left || !pipe->right) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus pipe requires both left and right operands.");
                break;
            }
            {
                int errors_before_flow = ctx->error_count;
                const ASTNode* previous_transfer_source =
                    ctx->ownership_transfer_source;
                const ASTNode* previous_transfer_call =
                    ctx->ownership_transfer_call;
                semantic_check(ctx, pipe->left);
                if (pipe->op == TOKEN_PIPE &&
                    pipe->left->type == AST_IDENTIFIER) {
                    ctx->ownership_transfer_source = pipe->left;
                    ctx->ownership_transfer_call = pipe->right;
                }
                semantic_check(ctx, pipe->right);
                ctx->ownership_transfer_source = previous_transfer_source;
                ctx->ownership_transfer_call = previous_transfer_call;
                if (pipe->catch_block)
                    semantic_check(ctx, pipe->catch_block);

                /* TOKEN_PIPE is the success-flow spelling '->'. Validate the
                   complete source set and the target before mutating any
                   ownership state. Tuple sources are committed in a second
                   pass, so a malformed/duplicate member cannot partially move
                   earlier members. */
                if (pipe->op == TOKEN_PIPE &&
                    ctx->error_count == errors_before_flow) {
                    int sources_valid = 1;
                    if (pipe->left->type == AST_IDENTIFIER) {
                        Slot* source_slot = find_slot(
                            ctx, ((ASTIdentifier*)pipe->left)->name);
                        if (!source_slot || source_slot->kind != SLOT_VAR ||
                            source_slot->is_moved) {
                            report_error(ctx, pipe->left,
                                ERR_SEMANTIC_TYPE_MISMATCH,
                                "Nexus success-flow source is not an available owned variable.");
                            sources_valid = 0;
                        } else {
                            if (source_slot->allocation_identity != 0u) {
                                if (!semantic_pipe_source_is_argument(
                                        pipe->left, pipe->right) ||
                                    !semantic_transfer_allocation(
                                        ctx, source_slot->allocation_identity)) {
                                    report_error(ctx, pipe->left,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "Allocation ownership can be transferred only when the same handle is passed to an owning area/zone parameter on every feasible path.");
                                    sources_valid = 0;
                                } else {
                                    source_slot->allocation_identity = 0u;
                                    source_slot->allocation_is_base = 0u;
                                }
                            }
                            if (sources_valid) source_slot->is_moved = 1;
                        }
                    } else if (pipe->left->type == AST_TUPLE) {
                        ASTNode* current;
                        if (!((ASTTuple*)pipe->left)->elements) {
                            report_error(ctx, pipe->left,
                                ERR_SEMANTIC_TYPE_MISMATCH,
                                "Multi-source success-flow requires at least one source identifier.");
                            sources_valid = 0;
                        }
                        for (current = ((ASTTuple*)pipe->left)->elements;
                             current; current = current->next) {
                            ASTNode* previous;
                            Slot* source_slot;
                            if (current->type != AST_IDENTIFIER) {
                                report_error(ctx, current,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Every multi-source success-flow item must be an identifier.");
                                sources_valid = 0;
                                break;
                            }
                            source_slot = find_slot(
                                ctx, ((ASTIdentifier*)current)->name);
                            if (!source_slot || source_slot->kind != SLOT_VAR ||
                                source_slot->is_moved) {
                                report_error(ctx, current,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Every multi-source success-flow item must be an available owned variable.");
                                sources_valid = 0;
                                break;
                            }
                            if (source_slot->allocation_identity != 0u) {
                                report_error(ctx, current,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Allocation-backed handles cannot be moved through tuple success-flow until allocation-provenance tuple handoff is supported.");
                                sources_valid = 0;
                                break;
                            }
                            for (previous = ((ASTTuple*)pipe->left)->elements;
                                 previous != current; previous = previous->next) {
                                if (previous->type == AST_IDENTIFIER &&
                                    strcmp(((ASTIdentifier*)previous)->name,
                                           ((ASTIdentifier*)current)->name) == 0) {
                                    report_error(ctx, current,
                                        ERR_SEMANTIC_REDEFINED,
                                        "A success-flow source cannot appear more than once in the same transfer.");
                                    sources_valid = 0;
                                    break;
                                }
                            }
                            if (!sources_valid) break;
                        }
                        if (sources_valid) {
                            for (current = ((ASTTuple*)pipe->left)->elements;
                                 current; current = current->next) {
                                Slot* source_slot = find_slot(
                                    ctx, ((ASTIdentifier*)current)->name);
                                source_slot->is_moved = 1;
                            }
                        }
                    } else {
                        report_error(ctx, pipe->left,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Nexus success-flow requires an identifier or a tuple of identifiers as its source.");
                    }
                } else if ((pipe->op == TOKEN_LSHIFT ||
                            pipe->op == TOKEN_RSHIFT) &&
                           ctx->error_count == errors_before_flow) {
                    const char* destination_type =
                        get_expr_type(ctx, pipe->right);
                    if (destination_type && destination_type[0] == '!')
                        ++destination_type;
                    if (!destination_type ||
                        (strcmp(destination_type, "area") != 0 &&
                         strcmp(destination_type, "zone") != 0)) {
                        report_error(ctx, pipe->right,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Zone/Area flow requires an area or zone handle on the right-hand side.");
                    } else if (pipe->op == TOKEN_LSHIFT &&
                        pipe->left->type != AST_IDENTIFIER &&
                        pipe->left->type != AST_MEMBER_ACCESS &&
                        pipe->left->type != AST_INDEX_ACCESS) {
                        report_error(ctx, pipe->left,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Zone/Area read requires a writable source target on the left-hand side.");
                    } else if (pipe->op == TOKEN_LSHIFT &&
                        semantic_lvalue_is_const(ctx, pipe->left)) {
                        report_error(ctx, pipe->left,
                            ERR_SEMANTIC_CONST_ASSIGN,
                            "Cannot read Zone/Area data into a constant or immutable target.");
                    } else if (pipe->op == TOKEN_LSHIFT) {
                        Slot* owner_slot =
                            semantic_lvalue_root_slot(ctx, pipe->left);
                        char* target_path =
                            semantic_lvalue_path(ctx, pipe->left);
                        int borrow_conflict = owner_slot &&
                            (!target_path || semantic_borrow_conflicts(
                                ctx, owner_slot, target_path, 1, NULL));
                        free(target_path);
                        if (borrow_conflict) {
                            report_error(ctx, pipe->left,
                                ERR_SEMANTIC_CONST_ASSIGN,
                                "Cannot read Zone/Area data into storage while an overlapping borrow is active.");
                        }
                    }
                    /* << reads from the handle into the left lvalue; >>
                       writes the left value into the handle. Neither operation
                       transfers or releases the handle's ownership. All
                       validation precedes any state change; this Semantic
                       phase does not claim runtime transaction atomicity. */
                }
            }
            break;
        }

        case AST_NEXUS_FLOW: {
            ASTNexusFlow* flow = (ASTNexusFlow*)node;
            if (!flow->left || !flow->right) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus Flow operation requires both left and right operands.");
                break;
            }
            semantic_check(ctx, flow->left);
            if (flow->op == TOKEN_ELSE_FLOW && flow->catch_block &&
                flow->right->type == AST_IDENTIFIER &&
                ((ASTIdentifier*)flow->right)->name &&
                strcmp(((ASTIdentifier*)flow->right)->name, "e") == 0) {
                Slot* error_binding;
                /*
                 * The syntax-level (e) marker is not a value expression.
                 * It introduces an implicit, catch-local error handle. Keep
                 * its scope outside the catch AST_BLOCK so the binding is
                 * visible throughout that block and disappears immediately
                 * after it. "any" is intentional until the language defines
                 * a concrete error payload type.
                 */
                enter_scope(ctx, node);
                error_binding = add_slot(
                    ctx, "e", SLOT_VAR, 0, "any",
                    flow->right, 1, 0, 0, 0u);
                if (error_binding) {
                    semantic_record_annotation(
                        ctx, flow->right, error_binding,
                        error_binding->type_name,
                        SEMANTIC_RESULT_VALUE_LVALUE);
                }
                semantic_check(ctx, flow->catch_block);
                exit_scope(ctx);
            } else {
                semantic_check(ctx, flow->right);
                if (flow->catch_block) semantic_check(ctx, flow->catch_block);
            }
            break;
        }
        case AST_SELECT: {
            ASTSelect* select=(ASTSelect*)node;
            SemanticReferenceInitSnapshot before_arms = {0};
            SemanticReferenceInitSnapshot merged_arms = {0};
            SemanticReferenceInitSnapshot arm_state = {0};
            int before_captured = 0;
            int merged_captured = 0;
            int all_arms_captured = 1;
            int all_arms_terminate = 1;
            const uint8_t prior_control_terminated = ctx->control_flow_terminated;
            const uint32_t prior_halted_function_depth = ctx->halted_function_depth;
            ASTNode* arm_node;
            const char* subject_type;
            int seen_default=0;
            if(!select->selector) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "select statement is missing its selector expression.");
                break;
            }
            semantic_check(ctx,select->selector);
            subject_type=get_expr_type(ctx,select->selector);
            before_captured = semantic_reference_init_snapshot_capture(
                ctx, &before_arms);
            for(arm_node=select->arms;arm_node;arm_node=arm_node->next) {
                ASTSelectArm* arm;
                ctx->control_flow_terminated = prior_control_terminated;
                ctx->halted_function_depth = prior_halted_function_depth;
                if (before_captured)
                    semantic_reference_init_snapshot_restore(ctx, &before_arms);
                if(arm_node->type!=AST_SELECT_ARM) {
                    report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "select contains an invalid arm node.");
                    all_arms_captured = 0;
                    continue;
                }
                arm=(ASTSelectArm*)arm_node;
                if(!arm->body) {
                    report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "select arm is missing its body.");
                    all_arms_captured = 0;
                    continue;
                }
                if(arm->is_default) {
                    if(arm->pattern) {
                        report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                            "select default arm must not contain a match pattern.");
                        all_arms_captured = 0;
                    }
                    if(seen_default) {
                        report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                            "select may contain only one default arm.");
                        all_arms_captured = 0;
                    }
                    seen_default=1;
                    if(arm_node->next) {
                        report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                            "select default arm must be the final arm.");
                        all_arms_captured = 0;
                    }
                } else if(!arm->pattern) {
                    report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "select match arm is missing its pattern.");
                    all_arms_captured = 0;
                    continue;
                }
                enter_scope(ctx,arm_node);
                semantic_check_pattern_bindings(ctx,arm->pattern,subject_type,select->selector);
                semantic_check(ctx,arm->body);
                exit_scope(ctx);
                {
                    int arm_terminates = ctx->control_flow_terminated ||
                        ctx->halted_function_depth == (uint32_t)ctx->function_depth ||
                        semantic_branch_terminates_flow(arm->body);
                    if (!arm_terminates) all_arms_terminate = 0;
                    if (before_captured && !arm_terminates) {
                    memset(&arm_state, 0, sizeof(arm_state));
                    if (semantic_reference_init_snapshot_capture(ctx, &arm_state)) {
                        if (!merged_captured) {
                            merged_arms = arm_state;
                            memset(&arm_state, 0, sizeof(arm_state));
                            merged_captured = 1;
                        } else {
                            if (!semantic_reference_init_snapshot_merge(
                                    ctx, &merged_arms, &arm_state))
                                all_arms_captured = 0;
                        }
                    } else {
                        all_arms_captured = 0;
                    }
                    semantic_reference_init_snapshot_destroy(&arm_state);
                    }
                }
            }
            if (before_captured) {
                if (merged_captured && all_arms_captured) {
                    /* Without a default, no arm may match; include the
                       unchanged incoming state as an additional control path. */
                    if (!seen_default &&
                        !semantic_reference_init_snapshot_merge(
                            ctx, &merged_arms, &before_arms))
                        all_arms_captured = 0;
                    if (all_arms_captured)
                        semantic_reference_init_snapshot_restore(ctx, &merged_arms);
                    else
                        semantic_reference_init_snapshot_restore(ctx, &before_arms);
                } else {
                    semantic_reference_init_snapshot_restore(ctx, &before_arms);
                }
            }
            semantic_reference_init_snapshot_destroy(&before_arms);
            semantic_reference_init_snapshot_destroy(&merged_arms);
            semantic_reference_init_snapshot_destroy(&arm_state);
            ctx->control_flow_terminated = (uint8_t)(prior_control_terminated ||
                (seen_default && all_arms_captured && all_arms_terminate));
            ctx->halted_function_depth = prior_halted_function_depth;
            break;
        }

        case AST_SCAN: {
            ASTScan* scan=(ASTScan*)node;
            SemanticReferenceInitSnapshot pending_arms = {0};
            SemanticReferenceInitSnapshot merged_arms = {0};
            SemanticReferenceInitSnapshot arm_state = {0};
            SemanticReferenceInitSnapshot false_guard_state = {0};
            int pending_captured = 0;
            int merged_captured = 0;
            int all_arms_captured = 1;
            int all_arms_terminate = 1;
            const uint8_t prior_control_terminated = ctx->control_flow_terminated;
            const uint32_t prior_halted_function_depth = ctx->halted_function_depth;
            ASTNode* arm_node;
            const char* subject_type;
            int seen_else=0;
            int enum_exhaustive=0;
            if(!scan->subject) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "scan statement is missing its subject expression.");
                break;
            }
            semantic_check(ctx,scan->subject);
            subject_type=get_expr_type(ctx,scan->subject);
            pending_captured = semantic_reference_init_snapshot_capture(
                ctx, &pending_arms);
            if (!pending_captured) all_arms_captured = 0;
            for(arm_node=scan->arms;arm_node;arm_node=arm_node->next) {
                ASTScanArm* arm;
                ASTNode* effective_body;
                int arm_terminates;
                int is_else;
                ctx->control_flow_terminated = prior_control_terminated;
                ctx->halted_function_depth = prior_halted_function_depth;
                if (pending_captured)
                    semantic_reference_init_snapshot_restore(ctx, &pending_arms);
                if(arm_node->type!=AST_SCAN_ARM) {
                    report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "scan contains an invalid arm node.");
                    all_arms_captured = 0;
                    continue;
                }
                arm=(ASTScanArm*)arm_node;
                if(!arm->body) {
                    report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "scan arm is missing its body.");
                    all_arms_captured = 0;
                    continue;
                }
                is_else = arm->pattern == NULL;
                if(is_else) {
                    if(seen_else) {
                        report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                            "scan may contain only one else arm.");
                        all_arms_captured = 0;
                    }
                    seen_else=1;
                    if(arm_node->next) {
                        report_error(ctx,arm_node,ERR_SEMANTIC_TYPE_MISMATCH,
                            "scan else arm must be the final arm.");
                        all_arms_captured = 0;
                    }
                }
                enter_scope(ctx,arm_node);
                semantic_check_pattern_bindings(ctx,arm->pattern,subject_type,scan->subject);
                memset(&false_guard_state, 0, sizeof(false_guard_state));
                {
                    int false_guard_captured = 0;
                    if (arm->has_guard && arm->body->type == AST_IF) {
                    ASTIf* guarded_body = (ASTIf*)arm->body;
                    /* Pattern mismatch keeps the incoming pending path.
                       A false guard adds a second pending path after its
                       condition side effects have been applied. */
                    if (!guarded_body->condition ||
                        !guarded_body->then_branch) {
                        report_error(ctx, arm->body,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "scan guard is missing its condition or body.");
                        all_arms_captured = 0;
                    } else {
                        semantic_check(ctx, guarded_body->condition);
                        semantic_check_boolean_condition(
                            ctx, guarded_body->condition, "scan when");
                        semantic_refine_nullable_binding_from_condition(
                            ctx, guarded_body->condition, 0);
                        if (pending_captured) {
                            false_guard_captured =
                                semantic_reference_init_snapshot_capture_before_depth(
                                    ctx, &false_guard_state,
                                    (uint32_t)ctx->current_depth);
                            if (!false_guard_captured)
                                all_arms_captured = 0;
                        }
                        semantic_refine_nullable_binding_from_condition(
                            ctx, guarded_body->condition, 1);
                        if (guarded_body->then_branch->type == AST_BLOCK) {
                            semantic_check(ctx, guarded_body->then_branch);
                        } else {
                            enter_scope(ctx, guarded_body->then_branch);
                            semantic_check(ctx, guarded_body->then_branch);
                            exit_scope(ctx);
                        }
                    }
                        effective_body = guarded_body->then_branch;
                    } else {
                        semantic_check(ctx, arm->body);
                        effective_body = arm->body;
                    }
                    exit_scope(ctx);
                arm_terminates = ctx->control_flow_terminated ||
                    ctx->halted_function_depth == (uint32_t)ctx->function_depth ||
                    semantic_branch_terminates_flow(effective_body);
                if (!arm_terminates) all_arms_terminate = 0;
                if (pending_captured && !arm_terminates) {
                    memset(&arm_state, 0, sizeof(arm_state));
                    if (semantic_reference_init_snapshot_capture(ctx, &arm_state)) {
                        if (!merged_captured) {
                            merged_arms = arm_state;
                            memset(&arm_state, 0, sizeof(arm_state));
                            merged_captured = 1;
                        } else if (!semantic_reference_init_snapshot_merge(
                                ctx, &merged_arms, &arm_state)) {
                            all_arms_captured = 0;
                        }
                    } else {
                        all_arms_captured = 0;
                    }
                    semantic_reference_init_snapshot_destroy(&arm_state);
                }
                    if (pending_captured && arm->has_guard &&
                        false_guard_captured) {
                        if (!semantic_reference_init_snapshot_merge(
                                ctx, &pending_arms, &false_guard_state))
                            all_arms_captured = 0;
                    }
                    semantic_reference_init_snapshot_destroy(&false_guard_state);
                }
                if (is_else) {
                    semantic_reference_init_snapshot_destroy(&pending_arms);
                    pending_captured = 0;
                }
            }
            enum_exhaustive=semantic_check_enum_scan_coverage(
                ctx,scan,subject_type,scan->subject);

            if (pending_captured && all_arms_captured && !enum_exhaustive) {
                if (merged_captured) {
                    if (!semantic_reference_init_snapshot_merge(
                            ctx, &merged_arms, &pending_arms))
                        all_arms_captured = 0;
                } else {
                    merged_arms = pending_arms;
                    memset(&pending_arms, 0, sizeof(pending_arms));
                    merged_captured = 1;
                }
            }
            if (merged_captured && all_arms_captured)
                semantic_reference_init_snapshot_restore(ctx, &merged_arms);
            else if (!all_arms_captured && pending_captured)
                semantic_reference_init_snapshot_restore(ctx, &pending_arms);
            semantic_reference_init_snapshot_destroy(&pending_arms);
            semantic_reference_init_snapshot_destroy(&merged_arms);
            semantic_reference_init_snapshot_destroy(&arm_state);
            semantic_reference_init_snapshot_destroy(&false_guard_state);
            ctx->control_flow_terminated = (uint8_t)(prior_control_terminated ||
                ((seen_else || enum_exhaustive) && all_arms_captured && all_arms_terminate));
            ctx->halted_function_depth = prior_halted_function_depth;
            break;
        }

        case AST_SELECT_ARM: {
            ASTSelectArm* arm=(ASTSelectArm*)node;
            if(!arm->body) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "select arm is missing its body.");
                break;
            }
            if(arm->is_default && arm->pattern) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "select default arm must not contain a match pattern.");
                break;
            }
            if(!arm->is_default && !arm->pattern) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "select match arm is missing its pattern.");
                break;
            }
            enter_scope(ctx,node);
            semantic_check_pattern_bindings(ctx,arm->pattern,NULL,NULL);
            semantic_check(ctx,arm->body);
            exit_scope(ctx);
            break;
        }

        case AST_SCAN_ARM: {
            ASTScanArm* arm=(ASTScanArm*)node;
            if(!arm->body) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "scan arm is missing its body.");
                break;
            }
            enter_scope(ctx,node);
            semantic_check_pattern_bindings(ctx,arm->pattern,NULL,NULL);
            semantic_check(ctx,arm->body);
            exit_scope(ctx);
            break;
        }

        case AST_RULESET_DECL: {
            ASTRulesetDecl* ruleset=(ASTRulesetDecl*)node;
            ASTNode* current;
            int params_valid=1;
            Slot* existing;
            Slot* slot=NULL;
            if(!ruleset->name || !ruleset->name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Ruleset declaration is missing its name.");
                break;
            }
            for(current=ruleset->params;current;current=current->next) {
                if(current->type!=AST_VAR_DECL) {
                    report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Ruleset parameter list contains an unsupported AST node.");
                    params_valid=0;
                    break;
                }
            }
            for(current=ruleset->rules;current;current=current->next) {
                if(current->type!=AST_RULE_BARRIER &&
                   current->type!=AST_RULE_TRIGGER &&
                   current->type!=AST_RULE_ALWAYS &&
                   current->type!=AST_RULE_DEFAULT) {
                    report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Ruleset contains an unsupported rule AST node.");
                }
            }
            existing=find_slot(ctx,ruleset->name);
            if(existing && existing->depth==ctx->current_depth) {
                report_error(ctx,node,ERR_SEMANTIC_FUNC_REDEFINED,
                    "Ruleset is already declared in this scope.");
            } else {
                slot=add_slot(ctx,ruleset->name,SLOT_FUNC,1,NULL,node,0,0,0,0u);
                if(params_valid)
                    semantic_register_rule_signature(ctx,slot,ruleset->params);
                semantic_register_rule_events(ctx,slot,ruleset->rules);
            }
            enter_scope(ctx,node);
            semantic_check(ctx,ruleset->params);
            semantic_check(ctx,ruleset->rules);
            exit_scope(ctx);
            break;
        }

        case AST_RULE_BARRIER: {
            ASTRuleBarrier* rule=(ASTRuleBarrier*)node;
            if(!rule->condition) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule barrier is missing its condition expression.");
                break;
            }
            if(!rule->message) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule barrier is missing its diagnostic message.");
                break;
            }
            semantic_check(ctx,rule->condition);
            if(!semantic_is_boolean_condition(ctx,rule->condition))
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule barrier condition must have bool type.");
            semantic_check(ctx,rule->message);
            {
                const char* message_type=get_expr_type(ctx,rule->message);
                if(message_type && strcmp(message_type,"str")!=0)
                    report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Rule barrier message must have str type.");
            }
            break;
        }

        case AST_RULE_TRIGGER: {
            ASTRuleTrigger* rule=(ASTRuleTrigger*)node;
            if(!rule->condition) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule trigger is missing its condition expression.");
                break;
            }
            if(!rule->action) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule trigger is missing its action or event name.");
                break;
            }
            semantic_check(ctx,rule->condition);
            if(!semantic_is_boolean_condition(ctx,rule->condition))
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Rule trigger condition must have bool type.");
            /* A bare identifier is an event label, not a variable reference. */
            if(rule->action->type!=AST_IDENTIFIER)
                semantic_check(ctx,rule->action);
            break;
        }

        case AST_RULE_ALWAYS: {
            ASTRuleAlways* rule=(ASTRuleAlways*)node;
            if(!rule->action) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Always rule is missing its action or event name.");
                break;
            }
            semantic_check(ctx,rule->action);
            break;
        }

        case AST_RULE_DEFAULT: {
            ASTRuleDefault* rule=(ASTRuleDefault*)node;
            if(!rule->action) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Default rule is missing its action or event name.");
                break;
            }
            semantic_check(ctx,rule->action);
            break;
        }

        case AST_APPLY_RULES: {
            ASTApplyRules* apply=(ASTApplyRules*)node;
            Slot* slot;
            if(!apply->ruleset_name || !apply->ruleset_name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "apply rules is missing its ruleset name.");
                break;
            }
            slot=find_slot(ctx,apply->ruleset_name);
            semantic_check_rule_arguments(ctx,node,apply->ruleset_name,
                apply->args,slot);
            break;
        }

        case AST_ON_BLOCK: {
            ASTOnBlock* handler=(ASTOnBlock*)node;
            Slot* ruleset;
            if(!handler->ruleset_name || !handler->ruleset_name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "on-block is missing its ruleset name.");
                break;
            }
            if(!handler->event_name || !handler->event_name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "on-block is missing its event name.");
                break;
            }
            if(!handler->body) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "on-block is missing its body.");
                break;
            }
            ruleset=find_slot(ctx,handler->ruleset_name);
            if(!ruleset || ruleset->kind!=SLOT_FUNC) {
                char message[256];
                snprintf(message,sizeof(message),"Unknown ruleset '%s' in on-block.",
                    handler->ruleset_name);
                report_error(ctx,node,ERR_SEMANTIC_UNDEFINED,message);
            } else if(!semantic_rule_has_event(ruleset,handler->event_name)) {
                char message[256];
                snprintf(message,sizeof(message),"Unknown event '%s' for ruleset '%s'.",
                    handler->event_name,handler->ruleset_name);
                report_error(ctx,node,ERR_SEMANTIC_UNDEFINED,message);
            }
            enter_scope(ctx,node);
            semantic_check(ctx,handler->body);
            exit_scope(ctx);
            break;
        }

        case AST_LAMBDA: {
            ASTLambda* lambda=(ASTLambda*)node;
            const ASTLambda* enclosing_lambda=ctx->active_lambda;
            const char* enclosing_return_type=ctx->current_func_return_type;
            uint32_t enclosing_lambda_depth=ctx->lambda_depth;
            uint32_t enclosing_capture_base_depth=
                ctx->lambda_capture_base_depth;
            uint8_t enclosing_control_flow_terminated =
                ctx->control_flow_terminated;
            SemanticFunctionExitFrame* enclosing_function_exit =
                ctx->active_function_exit;
            ctx->current_func_return_type=NULL;
            ctx->lambda_capture_base_depth=(uint32_t)ctx->current_depth;
            ctx->lambda_depth=enclosing_lambda_depth+1u;
            ctx->active_lambda=lambda;
            ctx->control_flow_terminated=0u;
            ctx->active_function_exit=NULL;
            ++ctx->function_depth;
            enter_scope(ctx,node);
            semantic_prepare_lambda_captures(ctx,lambda);
            {
                ASTNode* parameter = lambda->params;
                int saw_default_parameter = 0;
                for (; parameter; parameter = parameter->next) {
                    if (parameter->type != AST_VAR_DECL) {
                        report_error(ctx, parameter,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Lambda parameter list contains an unsupported parameter node.");
                        continue;
                    }
                    if (((ASTVarDecl*)parameter)->initializer) {
                        saw_default_parameter = 1;
                    } else if (saw_default_parameter) {
                        report_error(ctx, parameter,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Required lambda parameters cannot follow parameters with default values.");
                    }
                }
            }
            semantic_check(ctx,lambda->params);
            semantic_check(ctx,lambda->body);
            exit_scope(ctx);
            semantic_release_function_allocations(
                ctx, (uint32_t)ctx->function_depth);
            if (ctx->halted_function_depth == (uint32_t)ctx->function_depth)
                ctx->halted_function_depth = UINT32_MAX;
            --ctx->function_depth;
            ctx->active_lambda=enclosing_lambda;
            ctx->lambda_depth=enclosing_lambda_depth;
            ctx->lambda_capture_base_depth=enclosing_capture_base_depth;
            ctx->current_func_return_type=enclosing_return_type;
            ctx->active_function_exit=enclosing_function_exit;
            ctx->control_flow_terminated=enclosing_control_flow_terminated;
            semantic_record_annotation(ctx,node,NULL,"any",
                SEMANTIC_RESULT_VALUE_RVALUE);
            break;
        }

        case AST_RELOCATE: {
            ASTRelocate* relocate=(ASTRelocate*)node;
            Slot* source_slot=NULL;
            Slot* target_slot=NULL;
            const char* source_type;
            const char* target_type;
            ++ctx->relocation_source_depth;
            semantic_check(ctx,relocate->source);
            --ctx->relocation_source_depth;
            source_type=get_expr_type(ctx,relocate->source);
            if(relocate->source && relocate->source->type==AST_IDENTIFIER)
                source_slot=find_slot(ctx,((ASTIdentifier*)relocate->source)->name);
            if(relocate->target && relocate->target->type==AST_IDENTIFIER &&
               !find_slot(ctx,((ASTIdentifier*)relocate->target)->name) &&
               source_type) {
                /* A parenthesized relocation destination is a Handler
                   declaration at this exact source position. It receives
                   the existing address identity; no data is copied. */
                target_slot=add_slot(
                    ctx,((ASTIdentifier*)relocate->target)->name,
                    SLOT_VAR,0,source_type,relocate->target,1,0,0,0u);
            }
            if(relocate->target && relocate->target->type==AST_IDENTIFIER) {
                /* The destination is a write/declaration target, not a read.
                   A new reference Handler is initialized by relocation below. */
                target_slot=find_slot(
                    ctx,((ASTIdentifier*)relocate->target)->name);
            } else {
                ++ctx->assignment_target_depth;
                ++ctx->allocation_write_target_depth;
                semantic_check(ctx,relocate->target);
                --ctx->allocation_write_target_depth;
                --ctx->assignment_target_depth;
            }
            target_type=get_expr_type(ctx,relocate->target);
            if(!relocate->source || relocate->source->type!=AST_IDENTIFIER ||
               !relocate->target || relocate->target->type!=AST_IDENTIFIER) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Relocation requires identifier source and destination operands.");
            } else if(!source_slot || !target_slot) {
                /* Identifier resolution already reports the undefined name. */
            } else if(source_slot==target_slot) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Relocation source and destination must be different variables.");
            } else if(source_type && target_type &&
                      !are_types_compatible(ctx, source_type,target_type)) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Relocate source and destination types must match.");
            } else {
                uint64_t source_allocation_identity =
                    source_slot->allocation_identity;
                uint8_t source_allocation_is_base =
                    source_slot->allocation_is_base;
                ActiveAllocation* source_allocation =
                    semantic_find_active_allocation(
                        ctx, source_allocation_identity);
                ActiveAllocation* target_allocation =
                    semantic_find_active_allocation(
                        ctx, target_slot->allocation_identity);
                int alias_outlives_target = 0;
                Slot* alias_slot;
                if (source_allocation) {
                    for (alias_slot = ctx->head; alias_slot;
                         alias_slot = alias_slot->next) {
                        if (alias_slot != source_slot &&
                            alias_slot != target_slot &&
                            alias_slot->allocation_identity ==
                                source_allocation_identity &&
                            (alias_slot->function_depth <
                                 target_slot->function_depth ||
                             (alias_slot->function_depth ==
                                  target_slot->function_depth &&
                              alias_slot->depth < target_slot->depth))) {
                            alias_outlives_target = 1;
                            break;
                        }
                    }
                }
                if (source_allocation_identity != 0u &&
                    !source_allocation) {
                    /* The source identifier traversal already reported the
                       stale allocation identity; avoid a duplicate diagnostic. */
                } else if (source_slot->type_name &&
                           (strcmp(source_slot->type_name, "area") == 0 ||
                            strcmp(source_slot->type_name, "zone") == 0) &&
                           source_allocation_identity == 0u) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation source has no active allocation identity.");
                } else if (source_allocation &&
                           !source_allocation_is_base) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation requires the allocation's base handle; an interior or offset pointer cannot transfer ownership.");
                } else if (alias_outlives_target) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation would shorten allocation lifetime below another live alias; invalidate or relocate the longer-lived alias first.");
                } else if (source_slot->borrow_suspended_by_identity != 0u) {
                    /* The source identifier traversal already emitted the
                       primary suspended-parent diagnostic; do not duplicate it. */
                } else if (!semantic_relocation_borrow_lifetime_valid(
                               ctx, source_slot, target_slot)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation would violate an active borrow's owner lifetime; keep the destination within the owner's and borrowers' compatible scopes.");
                } else if (target_slot->borrow_suspended_by_identity != 0u ||
                           target_slot->shared_borrow_count != 0u ||
                           target_slot->mutable_borrow_active) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation destination has active borrow relationships and cannot be overwritten.");
                } else if (source_allocation &&
                           target_slot->function_depth !=
                               source_allocation->function_depth) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation across execution-frame boundaries requires a verified interprocedural ownership contract.");
                } else if (target_allocation &&
                           target_slot->allocation_identity !=
                               source_allocation_identity) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Relocation destination already owns a different active allocation; release or relocate it first.");
                } else {
                    /* Replacing an existing borrowed destination releases its
                       old outgoing borrow only after the new transfer validates. */
                    semantic_release_borrow_binding(ctx, target_slot);
                    semantic_transfer_slot_borrow_state(
                        ctx, source_slot, target_slot);
                    target_slot->is_moved = 0u;
                    if (target_slot->relocation_origin &&
                        !target_slot->relocation_used) {
                        report_issue(ctx, target_slot->relocation_origin,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Relocated value is replaced before its new owner uses it.",
                            "Use the relocated value before replacing it, or remove the unnecessary relocation.",
                            "Use the relocated value before replacing it, or remove the unnecessary relocation.",
                            0, 1);
                    }
                    target_slot->relocation_origin = source_slot->relocation_origin
                        ? source_slot->relocation_origin : node;
                    target_slot->relocation_used = source_slot->relocation_used;
                    source_slot->relocation_origin = NULL;
                    source_slot->relocation_used = 0u;
                    source_slot->is_moved=1;
                    source_slot->allocation_identity = 0u;
                    source_slot->allocation_is_base = 0u;
                    target_slot->allocation_identity =
                        source_allocation_identity;
                    target_slot->allocation_is_base =
                        source_allocation_is_base;
                    if (source_allocation) {
                        source_allocation->scope_depth =
                            (uint32_t)(target_slot->depth < 0 ? 0 :
                                       target_slot->depth);
                        source_allocation->function_depth =
                            target_slot->function_depth;
                    }
                    semantic_record_annotation(ctx,node,target_slot,
                        target_type?target_type:"any",SEMANTIC_RESULT_VALUE_RVALUE);
                }
            }
            break;
        }

        case AST_UNROLL: {
            ASTUnroll* unroll = (ASTUnroll*)node;
            if (unroll->count) semantic_check(ctx, unroll->count);
            if (!unroll->count || unroll->count->type != AST_LITERAL ||
                ((ASTLiteral*)unroll->count)->type != TOKEN_NUMBER ||
                ((ASTLiteral*)unroll->count)->int_value < 0 ||
                !((ASTLiteral*)unroll->count)->string_value ||
                strchr(((ASTLiteral*)unroll->count)->string_value, '.') != NULL) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Unroll count must be a non-negative integer literal.");
            }
            /* The parser enforces this shape, but Semantic must also reject
               malformed or externally constructed AST input. */
            if (!unroll->loop || unroll->loop->type != AST_LOOP) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Unroll target must be a loop.");
                break;
            }
            semantic_check(ctx, unroll->loop);
            break;
        }

        case AST_FUNC_DECL:
        case AST_EXTERN_DECL: {
            ASTFuncDecl* func = (ASTFuncDecl*)node;
            Slot* function_slot = NULL;
            Slot* previous_function_slot = ctx->current_function_slot;
            const char* function_name = func->name;
            int return_type_valid = 1;
            int errors_before_return_type = ctx->error_count;
            const ASTNode* previous_validating_function_parameters =
                ctx->validating_function_parameters;
            uint8_t previous_direct_self_call_seen =
                ctx->direct_self_call_seen;
            SemanticReferenceInitSnapshot function_entry_state = {0};
            int function_entry_state_captured = 0;
            SemanticJumpReference* previous_jump_references =
                ctx->active_jump_references;
            if ((!function_name || !*function_name) &&
                ctx->current_method_context)
                function_name = ctx->current_method_public_name;
            if (!function_name || !*function_name) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Function declaration requires a non-empty name.");
                break;
            }
            if (node->type == AST_FUNC_DECL && !func->body) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Function declaration is missing its body.");
                break;
            }
            if (func->return_type_expr) {
                semantic_check(ctx, func->return_type_expr);
                if (ctx->error_count != errors_before_return_type)
                    return_type_valid = 0;
            } else if (func->return_type &&
                       !is_type_defined(ctx, func->return_type)) {
                char message[320];
                (void)snprintf(message, sizeof(message),
                    "Function '%s' declares undefined return type '%s'.",
                    function_name ? function_name : "<anonymous>",
                    func->return_type);
                report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, message);
                return_type_valid = 0;
            }
            if (func->return_type &&
                semantic_type_pattern_contains_variable(func->return_type)) {
                ASTNode* generic_parameter;
                int return_variable_is_bound = 0;
                for (generic_parameter = func->params; generic_parameter;
                     generic_parameter = generic_parameter->next) {
                    if (generic_parameter->type == AST_VAR_DECL &&
                        semantic_type_pattern_contains_variable(
                            ((ASTVarDecl*)generic_parameter)->type_name)) {
                        return_variable_is_bound = 1;
                        break;
                    }
                }
                if (!return_variable_is_bound) {
                    report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE,
                        "Function return type contains unbound type variable 't'; no parameter supplies an inference source.");
                    return_type_valid = 0;
                }
            }
            if (func->return_type &&
                !semantic_is_reference_type_name(func->return_type) &&
                semantic_type_contains_safe_reference(
                    ctx, func->return_type, 0u)) {
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Function return type hides safe-reference storage inside a NewType, aggregate, or array; the return-origin contract cannot represent it.",
                    "Return a direct safe-reference type with a verifiable parameter/global origin, or return a value type.",
                    "Return a direct safe-reference type with a verifiable parameter/global origin, or return a value type.",
                    0, 0);
                return_type_valid = 0;
            }
            if (node->type == AST_EXTERN_DECL && func->return_type &&
                semantic_type_or_callback_contract_contains_safe_reference(
                    ctx, func->return_type, 0u)) {
                report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "An extern function cannot return a safe reference or callback type that contains one; the external implementation has no verifiable borrow-origin contract.",
                    "Return a value or raw pointer from the extern declaration. Convert it to a safe reference only inside a Nexus Flow wrapper with a verified owner.",
                    "Return a value or raw pointer from the extern declaration. Convert it to a safe reference only inside a Nexus Flow wrapper with a verified owner.",
                    0, 0);
                return_type_valid = 0;
            }
            if (func->return_array_type && func->return_type &&
                semantic_type_contains_safe_reference(
                    ctx, func->return_type, 0u)) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Array return elements cannot contain safe references because element-level owner/lifetime metadata is unavailable.");
                return_type_valid = 0;
            }
            if (function_name && *function_name) {
                Slot* existing = find_slot(ctx, function_name);
                if (existing && existing->declaration_node == node &&
                    existing->kind == SLOT_FUNC) {
                    function_slot = existing;
                } else if (existing &&
                    (existing->depth == ctx->current_depth ||
                     (existing->kind == SLOT_FUNC &&
                      existing->group_owner == ctx->current_group_owner &&
                      existing->scope_id == ctx->current_scope_id))) {
                    char buf[256];
                    snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_FUNC_REDEFINED), function_name);
                    report_error(ctx, node, ERR_SEMANTIC_FUNC_REDEFINED, buf);
                } else {
                    function_slot = add_slot(
                        ctx, function_name, SLOT_FUNC, 1, func->return_type,
                        node, 0, 0, 0,
                        (func->is_public ? SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC : 0u) |
                        (func->is_exported ? SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED : 0u));
                }
                if (function_slot)
                    (void)semantic_populate_function_signature(
                        ctx, function_slot, func);
            }
            semantic_record_annotation(
                ctx, node, function_slot, func->return_type,
                SEMANTIC_RESULT_VALUE_FUNCTION_DESIGNATOR);

            const char* prev_return_type = ctx->current_func_return_type;
            unsigned int prev_loop_depth = ctx->loop_depth;
            uint8_t prev_control_flow_terminated = ctx->control_flow_terminated;
            ctx->loop_depth = 0u;
            ctx->control_flow_terminated = 0u;
            /* Suppress dependent return-value mismatches when the declared
             * return type already failed validation. */
            ctx->current_func_return_type =
                return_type_valid ? func->return_type : NULL;
            enter_scope(ctx, node);
            if (func->params) {
                ASTNode* parameter_node;
                uint32_t parameter_index = 0u;
                ctx->validating_function_parameters = func->params;
                semantic_check(ctx, func->params);
                ctx->validating_function_parameters =
                    previous_validating_function_parameters;
                if (node->type == AST_EXTERN_DECL) {
                    ASTNode* extern_parameter;
                    for (extern_parameter = func->params; extern_parameter;
                         extern_parameter = extern_parameter->next) {
                        if (extern_parameter->type == AST_VAR_DECL) {
                            ASTVarDecl* parameter = (ASTVarDecl*)extern_parameter;
                            if (semantic_type_or_callback_contract_contains_safe_reference(
                                    ctx, parameter->type_name, 0u)) {
                                report_issue(ctx, extern_parameter,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "An extern parameter cannot expose a safe reference or a callback signature containing safe references.",
                                    "Use a value/raw-pointer parameter, or keep the safe-reference operation inside a typed Nexus Flow wrapper.",
                                    "Use a value/raw-pointer parameter, or keep the safe-reference operation inside a typed Nexus Flow wrapper.",
                                    0, 0);
                            }
                            if (parameter->is_hard_typed &&
                                semantic_is_area_zone_type_name(
                                    parameter->type_name)) {
                                report_error(ctx, extern_parameter,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "An extern parameter cannot declare area/zone ownership without an explicit external allocation-lifetime ABI contract.");
                            }
                        }
                    }
                }
                for (parameter_node = func->params; parameter_node;
                     parameter_node = parameter_node->next) {
                    if (parameter_node->type == AST_VARIADIC_PARAM) continue;
                    if (parameter_node->type == AST_VAR_DECL) {
                        Slot* parameter_slot = semantic_find_slot_by_declaration(
                            ctx, parameter_node);
                        if (function_slot && function_slot->param_types &&
                            parameter_index < (uint32_t)function_slot->param_count &&
                            !function_slot->param_types[parameter_index] &&
                            parameter_slot && parameter_slot->type_name) {
                            function_slot->param_types[parameter_index] =
                                semantic_duplicate(ctx, parameter_slot->type_name);
                            if (!function_slot->param_types[parameter_index])
                                semantic_set_result_error(
                                    ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                        }
                        ++parameter_index;
                        if (parameter_slot) {
                            parameter_slot->is_parameter = 1u;
                            parameter_slot->is_initialized = 1u;
                            parameter_slot->is_nullable =
                                (uint8_t)semantic_is_raw_pointer_type_name(
                                    parameter_slot->type_name);
                            if (semantic_is_reference_type_name(
                                    parameter_slot->type_name))
                                parameter_slot->borrow_origin = parameter_slot;
                        }
                    }
                }
            }

            if (ctx->current_method_context) {
                ASTNode* parameter_node = func->params;
                ASTVarDecl* first_parameter =
                    parameter_node && parameter_node->type == AST_VAR_DECL
                        ? (ASTVarDecl*)parameter_node : NULL;
                ASTVarDecl* self_parameter = NULL;
                uint32_t parameter_index = 0u;

                for (; parameter_node; parameter_node = parameter_node->next,
                     ++parameter_index) {
                    if (parameter_node->type == AST_VAR_DECL &&
                        ((ASTVarDecl*)parameter_node)->name &&
                        strcmp(((ASTVarDecl*)parameter_node)->name, "self") == 0) {
                        self_parameter = (ASTVarDecl*)parameter_node;
                        if (parameter_index != 0u) {
                            report_error(ctx, parameter_node,
                                ERR_SEMANTIC_TYPE_MISMATCH,
                                "The self receiver must be the first method parameter.");
                        }
                        break;
                    }
                }

                if (self_parameter && first_parameter == self_parameter) {
                    if (!ctx->current_method_is_object ||
                        !ctx->current_method_receiver_type ||
                        (ctx->result_enabled &&
                         ctx->current_method_receiver_type_id == 0u)) {
                        report_error(ctx, (ASTNode*)self_parameter,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "self is only valid on an instance method of a Struct-bound Object Group.");
                    } else {
                        const char* explicit_type = self_parameter->type_name;
                        const char* normalized_type = explicit_type;
                        Slot* self_slot = semantic_find_slot_by_declaration(
                            ctx, (ASTNode*)self_parameter);
                        if (normalized_type && normalized_type[0] == '!')
                            ++normalized_type;

                        if (normalized_type && *normalized_type &&
                            strcmp(normalized_type,
                                ctx->current_method_receiver_type) != 0) {
                            report_error(ctx, (ASTNode*)self_parameter,
                                ERR_SEMANTIC_TYPE_MISMATCH,
                                "Explicit self type must exactly match the Group's bound Struct type.");
                        } else if (self_slot) {
                            if (!normalized_type || !*normalized_type) {
                                char* inferred_name = semantic_duplicate(
                                    ctx, ctx->current_method_receiver_type);
                                if (!inferred_name) {
                                    semantic_set_result_error(
                                        ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                } else {
                                    free(self_slot->type_name);
                                    self_slot->type_name = inferred_name;
                                    self_slot->type_id =
                                        ctx->current_method_receiver_type_id;
                                    if (self_slot->symbol_id != 0u) {
                                        SemanticResultStatus self_status =
                                            semantic_result_set_symbol_type(
                                                &ctx->result, self_slot->symbol_id,
                                                self_slot->type_id);
                                        semantic_set_result_error(ctx, self_status);
                                    }
                                    semantic_record_annotation(
                                        ctx, (ASTNode*)self_parameter, self_slot,
                                        self_slot->type_name,
                                        SEMANTIC_RESULT_VALUE_LVALUE);
                                }
                            } else if (self_slot->type_id == 0u) {
                                self_slot->type_id = semantic_type_id(
                                    ctx, self_parameter->type_name,
                                    self_parameter->is_hard_typed);
                                if (self_slot->symbol_id != 0u) {
                                    SemanticResultStatus self_status =
                                        semantic_result_set_symbol_type(
                                            &ctx->result, self_slot->symbol_id,
                                            self_slot->type_id);
                                    semantic_set_result_error(ctx, self_status);
                                }
                                semantic_record_annotation(
                                    ctx, (ASTNode*)self_parameter, self_slot,
                                    self_slot->type_name,
                                    SEMANTIC_RESULT_VALUE_LVALUE);
                            }

                            if (function_slot && function_slot->param_types &&
                                function_slot->param_count > 0 &&
                                !function_slot->param_types[0]) {
                                function_slot->param_types[0] =
                                    semantic_duplicate(ctx,
                                        ctx->current_method_receiver_type);
                                if (!function_slot->param_types[0]) {
                                    semantic_set_result_error(
                                        ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                }
                            }
                        }
                    }
                }
            }

            if (ctx->result_enabled && function_slot &&
                function_slot->symbol_id != 0u) {
                ASTNode* parameter_node = func->params;
                uint32_t ordinal = 0u;
                while (parameter_node) {
                    const char* parameter_name = "...";
                    Slot* parameter_slot = NULL;
                    uint32_t parameter_node_id =
                        semantic_node_id(ctx, parameter_node);
                    uint32_t parameter_type_id = 0u;
                    if (parameter_node->type == AST_VAR_DECL) {
                        ASTVarDecl* parameter=(ASTVarDecl*)parameter_node;
                        parameter_name=parameter->name;
                        parameter_slot=find_slot(ctx,parameter->name);
                        parameter_type_id=parameter_slot ? parameter_slot->type_id :
                            semantic_declared_type_id(ctx,parameter);
                    } else if (parameter_node->type != AST_VARIADIC_PARAM) {
                        semantic_set_result_error(ctx,SEMANTIC_RESULT_INVALID_DATA);
                        break;
                    }
                    {
                        SemanticResultStatus status = semantic_result_add_relation(
                            &ctx->result,
                            function_slot->symbol_id,
                            SEMANTIC_RESULT_RELATION_FUNCTION_PARAMETER,
                            ordinal++,
                            parameter_slot ? parameter_slot->symbol_id : 0u,
                            parameter_node_id,
                            parameter_name,
                            parameter_type_id);
                        semantic_set_result_error(ctx,status);
                    }
                    parameter_node = parameter_node->next;
                }
            }

            /*
             * The method receiver context applies to this implementation's
             * signature only. Nested/local function declarations in the body
             * must not accidentally inherit the outer method's implicit self.
             */
            {
                uint8_t method_context_for_function = ctx->current_method_context;
                ctx->current_method_context = 0u;
                if (func->body) {
                    /* A declaration is analyzed, not executed. Preserve the
                       caller/global allocation state across its body analysis. */
                    SemanticFunctionExitFrame function_exit_frame = {0};
                    SemanticFunctionExitFrame* previous_function_exit =
                        ctx->active_function_exit;
                    function_entry_state_captured =
                        semantic_reference_init_snapshot_capture(
                            ctx, &function_entry_state);
                    ++ctx->function_depth;
                    /* Owning parameters enter the callee allocation state
                       only after the caller-state snapshot, so function
                       analysis cannot leak symbolic parameter identities back
                       into the surrounding declaration/call context. */
                    {
                        ASTNode* owning_parameter;
                        for (owning_parameter = func->params; owning_parameter;
                             owning_parameter = owning_parameter->next) {
                            if (owning_parameter->type == AST_VAR_DECL) {
                                ASTVarDecl* parameter =
                                    (ASTVarDecl*)owning_parameter;
                                Slot* parameter_slot =
                                    semantic_find_slot_by_declaration(
                                        ctx, owning_parameter);
                                if (parameter_slot &&
                                    parameter->is_hard_typed &&
                                    semantic_is_area_zone_type_name(
                                        parameter_slot->type_name) &&
                                    !semantic_register_owned_parameter_allocation(
                                        ctx, parameter_slot, owning_parameter)) {
                                    report_error(ctx, owning_parameter,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "Unable to establish the owning allocation identity for this area/zone parameter.");
                                }
                            }
                        }
                    }
                    function_exit_frame.parent = previous_function_exit;
                    ctx->active_function_exit = &function_exit_frame;
                    ctx->active_jump_references = NULL;
                    (void)semantic_collect_function_labels(
                        ctx, func->body, 0u);
                    ctx->current_function_slot = function_slot;
                    ctx->direct_self_call_seen = 0u;
                    if (node->type == AST_FUNC_DECL &&
                        function_entry_state_captured &&
                        return_type_valid &&
                        ctx->result_status == SEMANTIC_RESULT_OK &&
                        ctx->error_count == errors_before_return_type) {
                        /* Do not spend speculative work on a declaration whose
                           signature/parameter validation has already failed. */
                        (void)semantic_solve_direct_recursive_allocation_effects(
                            ctx, function_slot, node, func->body,
                            function_entry_state.allocation_paths);
                    }
                    /* The durable body pass is still the sole producer of
                       SemanticResult annotations and user diagnostics. */
                    ctx->direct_self_call_seen = 0u;
                    semantic_check(ctx, func->body);
                    semantic_validate_and_clear_jump_references(ctx);
                    ctx->active_jump_references = previous_jump_references;
                    ctx->direct_self_call_seen = previous_direct_self_call_seen;
                    if (!ctx->control_flow_terminated)
                        semantic_check_function_allocations_closed(
                            ctx, (uint32_t)ctx->function_depth);
                    /* A normal fallthrough is an exit alongside every
                       explicit ret path captured while analyzing the body. */
                    if (function_entry_state_captured) {
                        AllocationPathState* function_exit_paths =
                            function_exit_frame.exit_paths;
                        int owns_function_exit_paths = 1;
                        function_exit_frame.exit_paths = NULL;
                        if (!ctx->control_flow_terminated) {
                            if (function_exit_paths) {
                                AllocationPathState* merged_exit_paths = NULL;
                                if (semantic_allocation_paths_merge(
                                        ctx, function_exit_paths,
                                        ctx->allocation_paths,
                                        &merged_exit_paths)) {
                                    semantic_allocation_paths_destroy(
                                        function_exit_paths);
                                    function_exit_paths = merged_exit_paths;
                                } else {
                                    semantic_set_result_error(
                                        ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                }
                            } else {
                                /* No explicit return path was recorded:
                                   the current state alone is the fallthrough. */
                                function_exit_paths = ctx->allocation_paths;
                                owns_function_exit_paths = 0;
                            }
                        }
                        if ((function_exit_paths ||
                             !ctx->control_flow_terminated) &&
                            !semantic_capture_function_allocation_alternatives(
                                ctx, function_slot,
                                function_entry_state.allocation_paths,
                                function_exit_paths)) {
                            semantic_set_result_error(
                                ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                        }
                        if (owns_function_exit_paths)
                            semantic_allocation_paths_destroy(
                                function_exit_paths);
                    }
                    semantic_allocation_paths_destroy(
                        function_exit_frame.exit_paths);
                    ctx->active_function_exit = previous_function_exit;
                    /* Function-local allocations cannot outlive the call frame,
                       even when the body reaches its closing brace normally. */
                    semantic_release_function_allocations(
                        ctx, (uint32_t)ctx->function_depth);
                    if (ctx->halted_function_depth == (uint32_t)ctx->function_depth)
                        ctx->halted_function_depth = UINT32_MAX;
                    --ctx->function_depth;
                    ctx->current_function_slot = previous_function_slot;
                    if (function_entry_state_captured)
                        semantic_reference_init_snapshot_restore(
                            ctx, &function_entry_state);
                    semantic_reference_init_snapshot_destroy(
                        &function_entry_state);
                    if (return_type_valid && func->return_type) {
                        const char* normalized_return = func->return_type;
                        while (normalized_return &&
                               (*normalized_return == '!' ||
                                *normalized_return == '>'))
                            ++normalized_return;
                        if (normalized_return && *normalized_return &&
                            strcmp(normalized_return, "void") != 0 &&
                            !ctx->control_flow_terminated &&
                            !semantic_function_statement_terminates(func->body)) {
                            char message[320];
                            (void)snprintf(message, sizeof(message),
                                "Function '%s' can reach its end without returning a value of type '%s'.",
                                function_name, func->return_type);
                            report_issue(ctx, node,
                                ERR_SEMANTIC_RETURN_MISMATCH, message,
                                "Return a value on every control-flow path, add a complete else/default arm, or make the function return type void.",
                                "Return a value on every control-flow path, add a complete else/default arm, or make the function return type void.",
                                0, 0);
                        }
                    }
                }
                ctx->current_method_context = method_context_for_function;
            }
            exit_scope(ctx);
            ctx->current_func_return_type = prev_return_type;
            ctx->loop_depth = prev_loop_depth;
            ctx->control_flow_terminated = prev_control_flow_terminated;
            break;
        }

        case AST_IF: {
            ASTIf* conditional = (ASTIf*)node;
            SemanticReferenceInitSnapshot before_state = {0};
            SemanticReferenceInitSnapshot then_state = {0};
            SemanticReferenceInitSnapshot else_state = {0};
            int before_captured = 0;
            int then_captured = 0;
            int else_captured = 0;
            int then_terminates = 0;
            int else_terminates = 0;
            uint8_t prior_control_terminated = ctx->control_flow_terminated;
            uint32_t prior_halted_function_depth = ctx->halted_function_depth;
            if (!conditional->condition) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "if statement is missing its condition expression.");
                break;
            }
            if (!conditional->then_branch) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "if statement is missing its primary branch.");
                break;
            }
            semantic_check(ctx, conditional->condition);
            semantic_check_boolean_condition(
                ctx, conditional->condition, "if/elsif");
            before_captured = semantic_reference_init_snapshot_capture(
                ctx, &before_state);
            semantic_refine_nullable_binding_from_condition(
                ctx, conditional->condition, 1);
            ctx->control_flow_terminated = 0u;
            if (conditional->then_branch) {
                if (conditional->then_branch->type == AST_BLOCK) {
                    semantic_check(ctx, conditional->then_branch);
                } else {
                    enter_scope(ctx, conditional->then_branch);
                    semantic_check(ctx, conditional->then_branch);
                    exit_scope(ctx);
                }
            }
            if (before_captured)
                then_captured = semantic_reference_init_snapshot_capture(
                    ctx, &then_state);
            then_terminates = ctx->control_flow_terminated ||
                ctx->halted_function_depth == (uint32_t)ctx->function_depth ||
                semantic_branch_terminates_flow(conditional->then_branch);
            ctx->control_flow_terminated = 0u;
            ctx->halted_function_depth = prior_halted_function_depth;
            if (before_captured)
                semantic_reference_init_snapshot_restore(ctx, &before_state);
            semantic_refine_nullable_binding_from_condition(
                ctx, conditional->condition, 0);
            if (conditional->else_branch) {
                if (conditional->else_branch->type == AST_BLOCK) {
                    semantic_check(ctx, conditional->else_branch);
                } else {
                    enter_scope(ctx, conditional->else_branch);
                    semantic_check(ctx, conditional->else_branch);
                    exit_scope(ctx);
                }
                if (before_captured)
                    else_captured = semantic_reference_init_snapshot_capture(
                        ctx, &else_state);
                else_terminates = ctx->control_flow_terminated ||
                    ctx->halted_function_depth == (uint32_t)ctx->function_depth ||
                    semantic_branch_terminates_flow(conditional->else_branch);
                if (before_captured && then_captured && else_captured) {
                    if (then_terminates && !else_terminates)
                        semantic_reference_init_snapshot_restore(ctx, &else_state);
                    else if (!then_terminates && else_terminates)
                        semantic_reference_init_snapshot_restore(ctx, &then_state);
                    else if (!then_terminates && !else_terminates) {
                        if (semantic_reference_init_snapshot_merge(
                                ctx, &then_state, &else_state))
                            semantic_reference_init_snapshot_restore(ctx, &then_state);
                        else
                            semantic_reference_init_snapshot_restore(ctx, &before_state);
                    } else
                        /* Both branches terminate: retain a terminal branch
                           state rather than resurrecting allocations from
                           before the if into the unreachable continuation. */
                        semantic_reference_init_snapshot_restore(ctx, &then_state);
                } else if (before_captured) {
                    semantic_reference_init_snapshot_restore(ctx, &before_state);
                }
            } else if (before_captured) {
                /* The implicit false arm starts from the pre-branch state,
                   never from the state produced by the true arm. */
                SemanticReferenceInitSnapshot false_state = {0};
                semantic_reference_init_snapshot_restore(ctx, &before_state);
                semantic_refine_nullable_binding_from_condition(
                    ctx, conditional->condition, 0);
                if (semantic_reference_init_snapshot_capture(
                        ctx, &false_state)) {
                    if (then_captured && !then_terminates) {
                        if (semantic_reference_init_snapshot_merge(
                                ctx, &then_state, &false_state))
                            semantic_reference_init_snapshot_restore(ctx, &then_state);
                        else
                            semantic_reference_init_snapshot_restore(ctx, &before_state);
                    } else {
                        semantic_reference_init_snapshot_restore(ctx, &false_state);
                    }
                } else {
                    semantic_reference_init_snapshot_restore(ctx, &before_state);
                }
                semantic_reference_init_snapshot_destroy(&false_state);
            }
            semantic_reference_init_snapshot_destroy(&before_state);
            semantic_reference_init_snapshot_destroy(&then_state);
            semantic_reference_init_snapshot_destroy(&else_state);
            ctx->control_flow_terminated = (uint8_t)(prior_control_terminated ||
                (conditional->else_branch && then_terminates && else_terminates));
            ctx->halted_function_depth = prior_halted_function_depth;
            break;
        }

        case AST_BREAK:
        case AST_CONTINUE:
            if (ctx->loop_depth == 0u) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    node->type == AST_BREAK
                        ? "break may only be used inside a loop."
                        : "continue may only be used inside a loop.");
            } else if (ctx->active_loop) {
                const int is_break = node->type == AST_BREAK;
                if (!semantic_loop_record_control_path(
                        ctx, ctx->active_loop, is_break))
                    semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                ctx->control_flow_terminated = 1u;
            }
            break;

        case AST_BLOCK: {
            ASTBlock* block = (ASTBlock*)node;
            ASTNode* last_statement = block->statements;
            ASTNode* statement;
            int explicitly_halted = 0;
            while (last_statement && last_statement->next)
                last_statement = last_statement->next;
            /* The parser appends }?; as the final child statement of this
               AST_BLOCK, not as a sibling of the block node itself. */
            explicitly_halted = last_statement &&
                last_statement->type == AST_BLOCK_HALT;
            enter_scope(ctx, node);
            for (statement = block->statements; statement &&
                 !ctx->control_flow_terminated; statement = statement->next)
                semantic_check_node(ctx, statement, 0);
            exit_scope_internal(ctx, explicitly_halted);
            if (ctx->halted_function_depth == (uint32_t)ctx->function_depth &&
                ctx->active_function_exit &&
                !semantic_function_exit_record(ctx, ctx->active_function_exit))
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            break;
        }

        case AST_BLOCK_HALT:
            /* A block-end Halt terminates the current execution context, not
               merely the lexical block containing the marker. */
            semantic_release_execution_allocations(ctx);
            semantic_record_annotation(
                ctx, node, NULL, "void", SEMANTIC_RESULT_VALUE_RVALUE);
            ctx->halted_function_depth = (uint32_t)ctx->function_depth;
            ctx->control_flow_terminated = 1u;
            break;

        case AST_RETURN: {
            ASTUnaryExpr* ret = (ASTUnaryExpr*)node;
            if (ctx->function_depth == 0u) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "ret may only be used inside a function body.");
                break;
            }
            if (ret->operand) semantic_check(ctx, ret->operand);

            if (ret->operand &&
                semantic_expression_contains_borrowed_closure(
                    ctx, ret->operand, 0u)) {
                report_error(ctx, ret->operand,
                    ERR_SEMANTIC_RETURN_MISMATCH,
                    "A closure holding references to local bindings cannot escape its owning lexical scope by return or aggregate return.");
            }
            if (ret->operand) {
                uint64_t returned_allocation_identity =
                    semantic_expression_allocation_identity(ctx, ret->operand);
                ActiveAllocation* returned_allocation =
                    semantic_find_active_allocation(
                        ctx, returned_allocation_identity);
                if (returned_allocation &&
                    returned_allocation->function_depth ==
                        (uint32_t)ctx->function_depth) {
                    report_issue(ctx, ret->operand,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "A function cannot return an allocation handle or pointer derived from an allocation owned by its own execution frame.",
                        "Allocate in a longer-lived owner and pass a verified reference, or transfer ownership through an explicit supported ownership contract.",
                        "Allocate in a longer-lived owner and pass a verified reference, or transfer ownership through an explicit supported ownership contract.",
                        0, 0);
                } else if (returned_allocation) {
                    report_error(ctx, ret->operand,
                        ERR_SEMANTIC_RETURN_MISMATCH,
                        "Returning an allocation-derived handle/address is unsupported until the call result can preserve its allocation identity and lifetime contract.");
                }
                else if (semantic_expression_contains_allocation_handle(
                             ctx, ret->operand)) {
                    /* Aggregate expressions can contain multiple allocation
                       handles and therefore have no single identity. They
                       must not bypass the direct return escape boundary. */
                    report_error(ctx, ret->operand,
                        ERR_SEMANTIC_RETURN_MISMATCH,
                        "Returning an aggregate containing an allocation-derived handle/address is unsupported because its allocation identities and lifetimes cannot be preserved by the call result.");
                }
                const char* returned_type = get_expr_type(ctx, ret->operand);
                if (semantic_type_is_any(ctx, ctx->current_func_return_type) &&
                    semantic_expression_contains_safe_reference(
                        ctx, ret->operand, 0u)) {
                    report_issue(ctx, node, ERR_SEMANTIC_RETURN_MISMATCH,
                        "A safe reference cannot be returned through any because its borrow origin would be erased.",
                        "Return the direct safe-reference type and preserve its parameter/global origin, or return a value/raw pointer.",
                        "Return the direct safe-reference type and preserve its parameter/global origin, or return a value/raw pointer.",
                        0, 0);
                }
                if (!semantic_type_is_any(ctx, ctx->current_func_return_type) &&
                    semantic_is_reference_type_name(returned_type) &&
                    !semantic_reference_return_has_stable_origin(
                        ctx, ret->operand)) {
                    report_error(ctx, node, ERR_SEMANTIC_RETURN_MISMATCH,
                        "Returning a safe reference to local storage is not supported; return a reference parameter or static/global storage.");
                }
            }

            if (ctx->current_func_return_type) {
                const char* actual_type = ret->operand ? get_expr_type(ctx, ret->operand) : "void";
                if (semantic_is_function_type_name(
                        ctx, ctx->current_func_return_type) &&
                    semantic_expression_may_be_null(ctx, ret->operand)) {
                    report_issue(ctx, node, ERR_SEMANTIC_RETURN_MISMATCH,
                        "A function returning a callback value must return a non-null function value.",
                        "Return a valid callback binding or change the return contract to an explicitly nullable callback type.",
                        "Return a valid callback binding or change the return contract to an explicitly nullable callback type.",
                        0, 0);
                }
                if (!are_types_compatible(ctx, ctx->current_func_return_type, actual_type)) {
                    char buf[256];
                    snprintf(buf, sizeof(buf), msg_get(ERR_SEMANTIC_RETURN_MISMATCH), ctx->current_func_return_type, actual_type);
                    report_error(ctx, node, ERR_SEMANTIC_RETURN_MISMATCH, buf);
                } else if (ret->operand) {
                    semantic_record_return_conversion(ctx,node,ret->operand,
                        ctx->current_func_return_type);
                }
            }
            /* ret is an exit edge: later statements cannot close allocations
               that are still owned by this function on this path. Check after
               return-value provenance validation, then discard this path's
               function-local allocation state for branch-flow restoration. */
            if (ctx->active_function_exit &&
                !semantic_function_exit_record(
                    ctx, ctx->active_function_exit))
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            semantic_check_function_allocations_closed(
                ctx, (uint32_t)ctx->function_depth);
            semantic_release_function_allocations(
                ctx, (uint32_t)ctx->function_depth);
            ctx->control_flow_terminated = 1u;
            break;
        }

        case AST_UNARY_EXPR: {
            ASTUnaryExpr* unary = (ASTUnaryExpr*)node;
            const char* operand_type;
            if (unary->op == TOKEN_BIT_AND ||
                unary->op == TOKEN_BORROW_MUT) {
                ++ctx->borrow_operand_depth;
                semantic_check(ctx, unary->operand);
                --ctx->borrow_operand_depth;
            } else {
                semantic_check(ctx, unary->operand);
            }
            if (unary->op == TOKEN_STAR && ctx->assignment_target_depth > 0u &&
                unary->operand && unary->operand->type == AST_IDENTIFIER) {
                Slot* pointer_slot = find_slot(
                    ctx, ((ASTIdentifier*)unary->operand)->name);
                if (pointer_slot && pointer_slot->kind == SLOT_VAR &&
                    (semantic_is_reference_type_name(pointer_slot->type_name) ||
                     semantic_is_raw_pointer_type_name(pointer_slot->type_name)) &&
                    !pointer_slot->is_initialized) {
                    report_issue(ctx, unary->operand,
                        ERR_SEMANTIC_TYPE_MISMATCH,
                        "Dereference assignment reads a pointer/reference binding before it has been initialized.",
                        "Initialize the pointer/reference before writing through the dereference.",
                        "Initialize the pointer/reference before writing through the dereference.",
                        0, 0);
                }
            }
            if (unary->op == TOKEN_STAR && unary->operand &&
                unary->operand->type == AST_IDENTIFIER) {
                Slot* pointer_slot = find_slot(
                    ctx, ((ASTIdentifier*)unary->operand)->name);
                if (pointer_slot && pointer_slot->allocation_identity == 0u) {
                    uint64_t dereferenced_identity =
                        semantic_expression_allocation_identity(ctx, node);
                    if (dereferenced_identity != 0u &&
                        !semantic_find_active_allocation(
                            ctx, dereferenced_identity)) {
                        report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Dereference reads an allocation handle whose backing allocation has already been released.",
                            "Create a new allocation and obtain a new handle; do not read the stale handle through a reference.",
                            "Create a new allocation and obtain a new handle; do not read the stale handle through a reference.",
                            0, 0);
                    }
                }
            }
            operand_type = get_expr_type(ctx, unary->operand);
            if (operand_type && unary->op == TOKEN_NOT &&
                !semantic_is_boolean_condition(ctx, unary->operand)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Logical negation '!' requires a bool operand; got '%s'.",
                    operand_type);
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
            } else if (unary->op == TOKEN_STAR) {
                if (!semantic_dereference_target_type(
                        operand_type, NULL)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Dereference requires a pointer or reference operand.");
                }
            } else if (unary->op == TOKEN_BIT_AND ||
                       unary->op == TOKEN_BORROW_MUT) {
                if (!unary->operand ||
                    (!semantic_is_lvalue(ctx, unary->operand) &&
                     !((unary->op == TOKEN_BIT_AND ||
                        unary->op == TOKEN_BORROW_MUT) &&
                       semantic_is_shared_dereference_reborrow(ctx, unary->operand)))) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Borrow operator requires an addressable lvalue.");
                } else if (unary->op == TOKEN_BORROW_MUT &&
                           semantic_lvalue_is_const(ctx, unary->operand)) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot create an exclusive mutable borrow from an immutable value.");
                }
            } else if (operand_type && unary->op == TOKEN_MINUS &&
                       !is_numeric_primitive_type(operand_type) &&
                       !semantic_vector_dimension(operand_type, &(size_t){0})) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Unary minus requires a numeric or Vec2/Vec3/Vec4 operand; got '%s'.",
                    operand_type);
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
            } else if (operand_type && unary->op == TOKEN_BIT_NOT &&
                       !is_bitwise_primitive_type(operand_type)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Bitwise complement '~' does not support operand type '%s'; use an integer or bit-representation type.",
                    operand_type);
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
            }
            break;
        }

        case AST_POSTFIX_EXPR: {
            ASTUnaryExpr* postfix = (ASTUnaryExpr*)node;
            const char* operand_type = NULL;
            if (postfix->operand) {
                semantic_check(ctx, postfix->operand);
                operand_type = get_expr_type(ctx, postfix->operand);
            }
            if (!postfix->operand) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Postfix increment/decrement requires an operand.");
            } else if (!semantic_is_lvalue(ctx, postfix->operand)) {
                if (operand_type) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Postfix increment/decrement requires a mutable variable, field, or indexed element.");
                }
            } else if (semantic_lvalue_is_const(ctx, postfix->operand)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Postfix increment/decrement cannot modify immutable lvalue '%s'.",
                    semantic_lvalue_description(postfix->operand));
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
            } else if (!operand_type || !is_numeric_primitive_type(operand_type)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Postfix increment/decrement requires a numeric lvalue; got '%s'.",
                    operand_type ? operand_type : "<unknown>");
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
            }
            if (operand_type) semantic_record_annotation(
                ctx, node, NULL, operand_type, SEMANTIC_RESULT_VALUE_RVALUE);
            break;
        }

        case AST_STRUCT_LITERAL: {
            ASTStructLiteral* literal = (ASTStructLiteral*)node;
            Slot* struct_slot = literal->type_name
                ? find_slot(ctx, literal->type_name) : NULL;
            ASTNode* initializer;
            FieldInfo* field;

            /* Always visit initializer expressions so independent diagnostics
             * are retained even when the nominal type is invalid. */
            for (initializer = literal->fields; initializer;
                 initializer = initializer->next) {
                ASTStructFieldInit* init = (ASTStructFieldInit*)initializer;
                if (init->value) semantic_check(ctx, init->value);
            }

            if (!struct_slot) {
                char message[256];
                snprintf(message, sizeof(message),
                    "Struct literal type '%s' is unknown or not visible here.",
                    literal->type_name ? literal->type_name : "");
                report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, message);
                break;
            }
            if (struct_slot->kind != SLOT_STRUCT) {
                char message[256];
                snprintf(message, sizeof(message),
                    "Type '%s' is not a Struct and cannot use Struct literal syntax.",
                    literal->type_name ? literal->type_name : "");
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH, message);
                break;
            }

            /* Resolve each named initializer against the declared field set. */
            for (initializer = literal->fields; initializer;
                 initializer = initializer->next) {
                ASTStructFieldInit* init = (ASTStructFieldInit*)initializer;
                ASTNode* previous;
                const char* actual_type = init->value
                    ? get_expr_type(ctx, init->value) : NULL;
                int duplicate = 0;

                for (previous = literal->fields; previous != initializer;
                     previous = previous->next) {
                    const ASTStructFieldInit* prior =
                        (const ASTStructFieldInit*)previous;
                    if (prior->name && init->name &&
                        strcmp(prior->name, init->name) == 0) {
                        duplicate = 1;
                        break;
                    }
                }
                if (duplicate) {
                    char message[256];
                    snprintf(message, sizeof(message),
                        "Struct literal initializes field '%s' more than once.",
                        init->name ? init->name : "");
                    report_error(ctx, (ASTNode*)init,
                        ERR_SEMANTIC_REDEFINED, message);
                    continue;
                }

                for (field = struct_slot->fields; field; field = field->next) {
                    if (init->name && strcmp(field->name, init->name) == 0)
                        break;
                }
                if (!field) {
                    char message[256];
                    snprintf(message, sizeof(message),
                        "Struct '%s' has no field named '%s'.",
                        struct_slot->name, init->name ? init->name : "");
                    report_error(ctx, (ASTNode*)init,
                        ERR_SEMANTIC_TYPE_MISMATCH, message);
                    continue;
                }

                if (actual_type && field->type_name &&
                    !are_types_compatible(ctx, field->type_name, actual_type)) {
                    int coercion_status =
                        semantic_hard_representation_coercion_status(
                            init->value, field->is_hard_typed,
                            field->type_name, actual_type);
                    if (coercion_status == -1 || coercion_status == -2) {
                        semantic_report_hard_representation_error(
                            ctx, (ASTNode*)init, actual_type, field->type_name,
                            coercion_status, "field initializer");
                    } else if (coercion_status == 1) {
                        semantic_record_representation_conversion(
                            ctx, (ASTNode*)init, NULL, actual_type, field->type_name);
                    } else {
                        char message[256];
                        snprintf(message, sizeof(message),
                            "Initializer for field '%s' has type '%s'; expected '%s'.",
                            field->name, actual_type, field->type_name);
                        report_error(ctx, (ASTNode*)init,
                            ERR_SEMANTIC_TYPE_MISMATCH, message);
                    }
                }

                semantic_record_annotation(
                    ctx, (ASTNode*)init, NULL, actual_type,
                    SEMANTIC_RESULT_VALUE_RVALUE);
            }

            /* Completeness is a Semantic rule, not an AST graph rule. */
            for (field = struct_slot->fields; field; field = field->next) {
                int initialized = 0;
                for (initializer = literal->fields; initializer;
                     initializer = initializer->next) {
                    const ASTStructFieldInit* init =
                        (const ASTStructFieldInit*)initializer;
                    if (init->name && strcmp(field->name, init->name) == 0) {
                        initialized = 1;
                        break;
                    }
                }
                if (!initialized) {
                    char message[256];
                    snprintf(message, sizeof(message),
                        "Struct literal is missing required field '%s'.",
                        field->name);
                    report_error(ctx, node,
                        ERR_SEMANTIC_TYPE_MISMATCH, message);
                }
            }

            semantic_record_annotation(
                ctx, node, struct_slot, struct_slot->name,
                SEMANTIC_RESULT_VALUE_RVALUE);
            break;
        }

        case AST_MEMBER_ACCESS: {
            FieldInfo* field;
            const char* type_name;
            ASTMemberAccess* access = (ASTMemberAccess*)node;
            if (access->object) {
                uint8_t previous_suppression =
                    ctx->suppress_group_default_dispatch;
                ++ctx->borrow_operand_depth;
                ctx->suppress_group_default_dispatch = 1u;
                semantic_check_node(ctx, access->object, 0);
                ctx->suppress_group_default_dispatch = previous_suppression;
                --ctx->borrow_operand_depth;
            }
            {
                Slot* owner = semantic_lvalue_root_slot(ctx, node);
                char* path = semantic_lvalue_path(ctx, node);
                if (owner && owner->borrow_suspended_by_identity != 0u) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "Cannot access a member or indexed element through a suspended mutable parent reference.");
                } else if (owner && ctx->borrow_operand_depth == 0u &&
                    ctx->assignment_target_depth == 0u &&
                    (!path ||
                     semantic_borrow_conflicts(ctx, owner, path, 0, NULL))) {
                    report_error(ctx, node, ERR_SEMANTIC_CONST_ASSIGN,
                        "Cannot read this member while an overlapping exclusive mutable borrow is active.");
                }
                free(path);
            }
            field = semantic_resolve_member(ctx, node, 1);
            type_name = field
                ? (field->array_type_name ? field->array_type_name : field->type_name)
                : NULL;
            if (field) semantic_record_annotation(
                ctx, node, NULL, type_name, SEMANTIC_RESULT_VALUE_LVALUE);
            break;
        }

        case AST_TUPLE:
            semantic_check(ctx, ((ASTTuple*)node)->elements);
            (void)get_expr_type(ctx,node);
            break;

        case AST_ASM_BLOCK:
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Inline assembly blocks are not enabled in the semantic pipeline.");
            break;

        case AST_FASTEXEC_BLOCK: {
            ASTFastExecBlock* fast = (ASTFastExecBlock*)node;
            const ASTNode* previous_fast_exec_owner =
                ctx->current_fast_exec_owner;
            enter_scope(ctx, node);
            ctx->current_fast_exec_owner = node;
            semantic_register_fast_exec_labels(ctx, fast->statements);
            semantic_check(ctx, fast->statements);
            ctx->current_fast_exec_owner = previous_fast_exec_owner;
            exit_scope(ctx);
            break;
        }

        case AST_ASM_LABEL:
            if (!ctx->current_fast_exec_owner) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "ASM labels may only be declared inside a FASTEXEC block.");
            }
            break;

        case AST_FUNC_CALL: {
            ASTCall* call = (ASTCall*)node;
            int is_thread_copy_call = ctx->active_thread_block &&
                call->callee && call->callee->type == AST_IDENTIFIER &&
                ((ASTIdentifier*)call->callee)->name &&
                strcmp(((ASTIdentifier*)call->callee)->name, "copy") == 0;
            if (semantic_check_asm_intrinsic(ctx, node, call)) {
                if (call->args) semantic_check(ctx, call->args);
                break;
            }
            if (semantic_check_enum_constructor_call(ctx,node,call)) {
                if (call->args) semantic_check(ctx,call->args);
                break;
            }
            int imported_call_handled = 0;
            if (call->callee && call->callee->type == AST_MEMBER_ACCESS) {
                (void)semantic_resolve_imported_call(
                    ctx, node, 1, &imported_call_handled);
                if (!imported_call_handled) {
                ASTMemberAccess* access = (ASTMemberAccess*)call->callee;
                Slot* method_slot;
                int is_instance_call = 0;
                int method_has_self = 0;
                uint32_t parameter_offset = 0u;

                if (access->object) {
                    uint8_t previous_suppression =
                        ctx->suppress_group_default_dispatch;
                    ctx->suppress_group_default_dispatch = 1u;
                    semantic_check_node(ctx, access->object, 0);
                    ctx->suppress_group_default_dispatch = previous_suppression;
                }
                method_slot = semantic_resolve_group_callable(
                    ctx, access, &is_instance_call, 1);
                if (method_slot && method_slot->declaration_node &&
                    (method_slot->declaration_node->type == AST_FUNC_DECL ||
                     method_slot->declaration_node->type == AST_EXTERN_DECL)) {
                    ASTFuncDecl* implementation =
                        (ASTFuncDecl*)method_slot->declaration_node;
                    method_has_self =
                        semantic_group_method_has_implicit_receiver(method_slot);

                    if (is_instance_call && !method_has_self) {
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "A static Group method must be called through its Group/type name, not an instance.");
                    } else if (!is_instance_call && method_has_self) {
                        report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "An instance Group method requires an instance receiver.");
                    } else {
                        parameter_offset = method_has_self ? 1u : 0u;
                        semantic_validate_call_arguments(
                            ctx, node, method_slot, call->args, parameter_offset);
                        semantic_record_annotation(
                            ctx, call->callee, method_slot, method_slot->type_name,
                            SEMANTIC_RESULT_VALUE_FUNCTION_DESIGNATOR);
                        semantic_record_annotation(
                            ctx, node, method_slot, method_slot->type_name,
                            SEMANTIC_RESULT_VALUE_RVALUE);
                    }
                }
                }
            } else if (call->callee) {
                const char* callee_name = call->callee->type == AST_IDENTIFIER
                    ? ((ASTIdentifier*)call->callee)->name : NULL;
                int is_spawn_api = callee_name && strcmp(callee_name, "spawn") == 0;
                int is_thread_module_api = callee_name &&
                    (strcmp(callee_name, "listen") == 0 ||
                     strcmp(callee_name, "send") == 0 ||
                     strcmp(callee_name, "receive") == 0 ||
                     strcmp(callee_name, "done") == 0);
                if (!is_spawn_api && !is_thread_copy_call &&
                    !is_thread_module_api) {
                    if (call->callee->type == AST_LAMBDA) {
                        const ASTLambda* previous_direct_lambda =
                            ctx->direct_lambda_call_target;
                        ctx->direct_lambda_call_target =
                            (const ASTLambda*)call->callee;
                        semantic_check(ctx, call->callee);
                        ctx->direct_lambda_call_target=previous_direct_lambda;
                    } else {
                        semantic_check(ctx, call->callee);
                    }
                    if (call->callee->type == AST_IDENTIFIER) {
                        ASTIdentifier* id = (ASTIdentifier*)call->callee;
                        Slot* function_slot = find_slot(ctx, id->name);
                        if (function_slot && function_slot->kind == SLOT_FUNC) {
                            semantic_validate_call_arguments(
                                ctx, node, function_slot, call->args, 0u);
                        } else if (function_slot && function_slot->kind == SLOT_VAR) {
                            Slot callback_view;
                            ASTFuncDecl callback_declaration;
                            char** callback_parameter_types = NULL;
                            uint32_t callback_parameter_count = 0u;
                            if (semantic_prepare_callback_signature(
                                    ctx, function_slot, &callback_view,
                                    &callback_declaration,
                                    &callback_parameter_types)) {
                                callback_parameter_count =
                                    (uint32_t)callback_view.param_count;
                                if (function_slot->is_nullable) {
                                    report_issue(ctx, node,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "Callback value may be null and cannot be invoked without a non-null check.",
                                        "Guard the callback with a comparison against null, or initialize it from a non-null callback value before calling it.",
                                        "Guard the callback with a comparison against null, or initialize it from a non-null callback value before calling it.",
                                        0, 0);
                                }
                                semantic_validate_call_arguments(
                                    ctx, node, &callback_view, call->args, 0u);
                                if (semantic_is_reference_type_name(
                                        semantic_callback_return_type(ctx, function_slot)) &&
                                    (!function_slot->callable_declaration ||
                                     function_slot->callable_declaration->type != AST_FUNC_DECL ||
                                     semantic_returned_reference_parameter(
                                        ctx, (ASTFuncDecl*)function_slot->callable_declaration) < 0)) {
                                    report_issue(ctx, node,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "Function-value callback returns a safe reference but its target has no verifiable, consistent reference-parameter return origin.",
                                        "Assign a named function with a consistent reference-parameter return origin, or change the callback result to a value type.",
                                        "Assign a named function with a consistent reference-parameter return origin, or change the callback result to a value type.",
                                        0, 0);
                                }
                                semantic_destroy_callback_parameter_types(
                                    callback_parameter_types,
                                    callback_parameter_count);
                            } else {
                                char message[256];
                                (void)snprintf(message, sizeof(message),
                                    "Value '%s' is not callable; expected a function type or a function declaration.",
                                    id->name ? id->name : "<unnamed>");
                                report_error(ctx, node,
                                    ERR_SEMANTIC_TYPE_MISMATCH, message);
                            }
                        } else if (function_slot) {
                            /* Preserve existing Group/default-dispatch call handling. */
                            semantic_validate_call_arguments(
                                ctx, node, function_slot, call->args, 0u);
                        }
                    }
                }
            }
            if (call->callee && call->callee->type == AST_LAMBDA) {
                semantic_validate_lambda_call_arguments(
                    ctx,node,(ASTLambda*)call->callee,call->args);
            }
            semantic_validate_spawn_call(ctx, node, call);
            if (is_thread_copy_call) {
                if (!call->args || call->args->next) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "copy() inside a thread_block requires exactly one source expression.");
                } else {
                    ++ctx->thread_capture_copy_depth;
                    semantic_check(ctx, call->args);
                    --ctx->thread_capture_copy_depth;
                }
            } else if (call->args) {
                int is_spawn_api = call->callee &&
                    call->callee->type == AST_IDENTIFIER &&
                    ((ASTIdentifier*)call->callee)->name &&
                    strcmp(((ASTIdentifier*)call->callee)->name, "spawn") == 0;
                /* The payload registry validator owns spawn argument shape;
                   don't also resolve the payload key as a normal variable. */
                if (!is_spawn_api) semantic_check(ctx, call->args);
            }
            if (call->args &&
                semantic_expression_contains_borrowed_closure(
                    ctx, call->args, 0u)) {
                report_error(ctx, call->args,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    "A reference-capturing closure cannot be passed to a call, thread-copy operation, or spawn payload without an explicit non-retention contract.");
            }
            break;
        }

        case AST_STRUCT_DECL:
        case AST_UNION_DECL: {
            ASTStructDecl* sdecl = (ASTStructDecl*)node;
            if (sdecl->name) {
                Slot* existing_type = find_slot(ctx, sdecl->name);
                int is_group_binding_name =
                    existing_type && existing_type->kind == SLOT_GROUP &&
                    ctx->current_group_owner &&
                    existing_type->declaration_node == ctx->current_group_owner &&
                    strcmp(((const ASTGroupDecl*)ctx->current_group_owner)->name,
                        sdecl->name) == 0;
                if (existing_type && !is_group_binding_name) {
                    char buf[256];
                    snprintf(buf, sizeof(buf), "Type '%s' already defined.", sdecl->name);
                    report_error(ctx, node, ERR_SEMANTIC_REDEFINED, buf);
                } else {
                    Slot* s = add_slot(
                        ctx, sdecl->name,
                        sdecl->is_union ? SLOT_UNION : SLOT_STRUCT,
                        1, NULL, node, 0, sdecl->is_packed, 0,
                        (sdecl->is_public ? SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC : 0u) |
                        (sdecl->is_exported ? SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED : 0u));
                    if (!s) break;
                    semantic_define_named_type(ctx, s, sdecl->name, NULL);
                    semantic_record_annotation(
                        ctx, node, s, sdecl->name,
                        SEMANTIC_RESULT_VALUE_UNSPECIFIED);

                    semantic_validate_aggregate_field_names(
                        ctx, sdecl->name, sdecl->fields);
                    // Alanları kaydet
                    ASTNode* field_node = sdecl->fields;
                    FieldInfo* last_field = NULL;
                    uint32_t field_ordinal = 0u;
                    while (field_node) {
                        ASTVarDecl* v;
                        int is_inline_field;
                        int valid_type = 0;
                        if (field_node->type != AST_VAR_DECL) {
                            /* The aggregate-name validator already reported this node. */
                            field_node = field_node->next;
                            continue;
                        }
                        v = (ASTVarDecl*)field_node;
                        if (!v->name || !v->name[0]) {
                            field_node = field_node->next;
                            continue;
                        }

                        is_inline_field = v->inline_type != NULL;
                        if (v->type_name && v->type_name[0]) {
                            if (is_type_defined(ctx, v->type_name)) valid_type = 1;
                            else if (is_inline_field) {
                                const char* t = v->type_name[0] == '!'
                                    ? v->type_name + 1 : v->type_name;
                                if (strcmp(t, "struct") == 0 ||
                                    strcmp(t, "union") == 0) valid_type = 1;
                            }
                        }

                        if ((!v->type_name || !v->type_name[0]) && !v->type_expr) {
                            char message[256];
                            (void)snprintf(message, sizeof(message),
                                "Aggregate field '%s' requires an explicit type.",
                                v->name);
                            report_error(ctx, field_node,
                                ERR_SEMANTIC_TYPE_MISMATCH, message);
                        } else if (v->type_name && !valid_type && !v->type_expr) {
                            char buf[256];
                            (void)snprintf(buf, sizeof(buf),
                                "Field '%s' uses unknown type '%s'.",
                                v->name, v->type_name);
                            report_error(ctx, field_node,
                                ERR_SEMANTIC_UNKNOWN_TYPE, buf);
                        }

                        if (v->type_name &&
                            (!v->inline_type ||
                             semantic_array_field_has_fixed_storage(v->inline_type)) &&
                            semantic_type_reaches_aggregate_by_value(
                                ctx, v->type_name, sdecl->name, 0u)) {
                            char message[384];
                            (void)snprintf(message, sizeof(message),
                                "Aggregate '%s' field '%s' recursively contains '%s' by value; use a raw pointer to break the layout cycle.",
                                sdecl->name ? sdecl->name : "<anonymous>",
                                v->name, sdecl->name ? sdecl->name : "<anonymous>");
                            report_error(ctx, field_node,
                                ERR_SEMANTIC_TYPE_MISMATCH, message);
                        }

                        if (v->type_name &&
                            semantic_type_contains_allocation_handle(
                                ctx, v->type_name, 0u)) {
                            char message[384];
                            (void)snprintf(message, sizeof(message),
                                "Aggregate '%s' field '%s' contains allocation handle type '%s'; per-field allocation identity tracking is not implemented.",
                                sdecl->name ? sdecl->name : "<anonymous>",
                                v->name, v->type_name);
                            report_issue(ctx, field_node,
                                ERR_SEMANTIC_TYPE_MISMATCH, message,
                                "Keep area/zone handles in direct local bindings until aggregate field-level allocation provenance is supported.",
                                "Keep area/zone handles in direct local bindings until aggregate field-level allocation provenance is supported.",
                                0, 0);
                        }

                        if (v->type_name &&
                            semantic_type_contains_safe_reference(
                                ctx, v->type_name, 0u)) {
                            char message[384];
                            (void)snprintf(message, sizeof(message),
                                "Aggregate '%s' field '%s' contains safe reference type '%s'; aggregate-contained reference ownership and lifetime tracking are not implemented.",
                                sdecl->name ? sdecl->name : "<anonymous>",
                                v->name, v->type_name);
                            report_issue(ctx, field_node,
                                ERR_SEMANTIC_TYPE_MISMATCH, message,
                                "Keep the safe reference in a local reference binding until aggregate field ownership and lifetime tracking are implemented. Raw pointers are a separate unsafe storage contract.",
                                "Keep the safe reference in a local reference binding until aggregate field ownership and lifetime tracking are implemented. Raw pointers are a separate unsafe storage contract.",
                                0, 0);
                        }

                        if (v->inline_type && !v->type_expr)
                            semantic_check(ctx, v->inline_type);
                        if (v->type_expr) semantic_check(ctx, v->type_expr);

                        if (ctx->result_enabled && s && s->symbol_id != 0u) {
                            SemanticResultStatus relation_status =
                                semantic_result_add_relation(
                                    &ctx->result,
                                    s->symbol_id,
                                    SEMANTIC_RESULT_RELATION_AGGREGATE_FIELD,
                                    field_ordinal++,
                                    0u,
                                    semantic_node_id(ctx, field_node),
                                    v->name,
                                    semantic_type_id(ctx, v->type_name, v->is_hard_typed));
                            semantic_set_result_error(ctx, relation_status);
                        }

                        FieldInfo* f = (FieldInfo*)semantic_callocate(ctx, 1u, sizeof(FieldInfo));
                        if (!f) {
                            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                            break;
                        }
                        f->name = semantic_duplicate(ctx, v->name ? v->name : "");
                        f->type_name = v->type_name ? semantic_duplicate(ctx, v->type_name) : NULL;
                        if (v->inline_type && v->inline_type->type == AST_ARRAY_TYPE) {
                            char array_signature[256];
                            if (!semantic_format_array_signature(
                                    v, array_signature, sizeof(array_signature))) {
                                semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
                            } else {
                                f->array_type_name = semantic_duplicate(ctx, array_signature);
                            }
                        }
                        f->is_const = v->is_const;
                        f->is_hard_typed = v->is_hard_typed;
                        if (!f->name || (v->type_name && !f->type_name) ||
                            (v->inline_type && v->inline_type->type == AST_ARRAY_TYPE &&
                             !f->array_type_name)) {
                            free(f->name);
                            free(f->type_name);
                            free(f);
                            semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                            break;
                        }
                        
                        if (last_field) last_field->next = f;
                        else s->fields = f;
                        last_field = f;
                        
                        field_node = field_node->next;
                    }
                }
            } else {
                // Anonymous struct (inline) - Just check fields
                semantic_validate_aggregate_field_names(
                    ctx, NULL, sdecl->fields);
                ASTNode* field_node = sdecl->fields;
                while (field_node) {
                    ASTVarDecl* v;
                    int is_inline_field;
                    int valid_type = 0;
                    if (field_node->type != AST_VAR_DECL) {
                        /* The aggregate-name validator already reported this node. */
                        field_node = field_node->next;
                        continue;
                    }
                    v = (ASTVarDecl*)field_node;
                    if (!v->name || !v->name[0]) {
                        field_node = field_node->next;
                        continue;
                    }
                    is_inline_field = v->inline_type != NULL;
                    if (v->type_name && v->type_name[0]) {
                        if (is_type_defined(ctx, v->type_name)) valid_type = 1;
                        else if (is_inline_field) {
                            const char* t = v->type_name[0] == '!'
                                ? v->type_name + 1 : v->type_name;
                            if (strcmp(t, "struct") == 0 ||
                                strcmp(t, "union") == 0) valid_type = 1;
                        }
                    }

                    if ((!v->type_name || !v->type_name[0]) && !v->type_expr) {
                        char message[256];
                        (void)snprintf(message, sizeof(message),
                            "Aggregate field '%s' requires an explicit type.",
                            v->name);
                        report_error(ctx, field_node,
                            ERR_SEMANTIC_TYPE_MISMATCH, message);
                    } else if (v->type_name && !valid_type && !v->type_expr) {
                        char buf[256];
                        (void)snprintf(buf, sizeof(buf),
                            "Field '%s' uses unknown type '%s'.",
                            v->name, v->type_name);
                        report_error(ctx, field_node, ERR_SEMANTIC_UNKNOWN_TYPE, buf);
                    }

                    if (v->inline_type && !v->type_expr)
                        semantic_check(ctx, v->inline_type);
                    if (v->type_expr) semantic_check(ctx, v->type_expr);

                    field_node = field_node->next;
                }
            }
            break;
        }

        case AST_ENUM_DECL: {
            ASTEnumDecl* edecl = (ASTEnumDecl*)node;
            Slot* existing_type;
            int is_group_binding_name;
            if (!edecl->name || !edecl->name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Enum declaration requires a non-empty type name.");
                break;
            }
            existing_type = find_slot(ctx, edecl->name);
            is_group_binding_name =
                existing_type && existing_type->kind == SLOT_GROUP &&
                ctx->current_group_owner &&
                existing_type->declaration_node == ctx->current_group_owner &&
                strcmp(((const ASTGroupDecl*)ctx->current_group_owner)->name,
                    edecl->name) == 0;
            if (existing_type && !is_group_binding_name) {
                char buf[256];
                snprintf(buf, sizeof(buf), "Type '%s' already defined.", edecl->name);
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, buf);
            } else {
                Slot* s = add_slot(ctx, edecl->name, SLOT_ENUM, 1, NULL,
                    node, 0, 0, 0, 0u);
                ASTNode* var_node = edecl->variants;
                FieldInfo* last_var = NULL;
                uint32_t variant_ordinal = 0u;
                uint32_t payload_field_ordinal = 0u;
                int64_t next_discriminant = 0;
                int next_discriminant_valid = 1;
                if (!s) break;
                semantic_define_named_type(ctx, s, edecl->name, NULL);
                semantic_record_annotation(
                    ctx, node, s, edecl->name, SEMANTIC_RESULT_VALUE_UNSPECIFIED);

                while (var_node) {
                    ASTEnumVariant* variant;
                    ASTNode* previous_variant;
                    int variant_name_valid = 1;

                    if (var_node->type != AST_ENUM_VARIANT) {
                        report_error(ctx, var_node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Enum variant list contains a non-variant AST node.");
                        var_node = var_node->next;
                        continue;
                    }
                    variant = (ASTEnumVariant*)var_node;
                    if (!variant->name || !variant->name[0]) {
                        report_error(ctx, var_node, ERR_SEMANTIC_TYPE_MISMATCH,
                            "Enum variant requires a non-empty name.");
                        variant_name_valid = 0;
                    } else {
                        for (previous_variant = edecl->variants;
                             previous_variant && previous_variant != var_node;
                             previous_variant = previous_variant->next) {
                            if (previous_variant->type == AST_ENUM_VARIANT) {
                                const ASTEnumVariant* earlier =
                                    (const ASTEnumVariant*)previous_variant;
                                if (earlier->name &&
                                    strcmp(earlier->name, variant->name) == 0) {
                                    char message[256];
                                    (void)snprintf(message, sizeof(message),
                                        "Enum '%s' declares variant '%s' more than once.",
                                        edecl->name, variant->name);
                                    report_error(ctx, var_node,
                                        ERR_SEMANTIC_REDEFINED, message);
                                    variant_name_valid = 0;
                                    break;
                                }
                            }
                        }
                    }

                    /*
                     * Resolve each enum tag before payload processing. Explicit
                     * values must be integer constant expressions in the signed
                     * 64-bit semantic domain. Implicit values start at zero and
                     * continue from the previously resolved tag.
                     */
                    {
                        int64_t resolved_value = 0;
                        int value_valid = 1;
                        int variant_snapshot_ok =
                            semantic_record_ast_enum_variant_snapshot(
                                ctx, variant);
                        if (variant->discriminant_expr) {
                            if (!semantic_eval_integer_constant(
                                    variant->discriminant_expr, &resolved_value)) {
                                report_error(ctx, variant->discriminant_expr,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Enum discriminant must be a compile-time integer constant expression representable as signed 64-bit.");
                                value_valid = 0;
                            }
                        } else if (next_discriminant_valid) {
                            resolved_value = next_discriminant;
                        } else {
                            report_error(ctx, var_node,
                                ERR_SEMANTIC_TYPE_MISMATCH,
                                "Implicit enum discriminant overflows signed 64-bit; provide an explicit smaller value.");
                            value_valid = 0;
                        }

                        if (value_valid) {
                            for (previous_variant = edecl->variants;
                                 previous_variant && previous_variant != var_node;
                                 previous_variant = previous_variant->next) {
                                if (previous_variant->type == AST_ENUM_VARIANT) {
                                    const ASTEnumVariant* earlier =
                                        (const ASTEnumVariant*)previous_variant;
                                    if (earlier->has_resolved_discriminant &&
                                        earlier->discriminant_value == resolved_value) {
                                        char message[320];
                                        (void)snprintf(message, sizeof(message),
                                            "Enum '%s' assigns discriminant value %lld more than once (variant '%s').",
                                            edecl->name, (long long)resolved_value,
                                            variant->name ? variant->name : "<unnamed>");
                                        report_error(ctx, var_node,
                                            ERR_SEMANTIC_REDEFINED, message);
                                        break;
                                    }
                                }
                            }
                            if (variant_snapshot_ok) {
                                variant->discriminant_value = resolved_value;
                                variant->has_resolved_discriminant = 1u;
                            }
                            if (resolved_value == INT64_MAX) {
                                next_discriminant_valid = 0;
                            } else {
                                next_discriminant = resolved_value + 1;
                                next_discriminant_valid = 1;
                            }
                        } else if (variant_snapshot_ok) {
                            variant->has_resolved_discriminant = 0u;
                        }
                    }

                    if (variant->data) {
                        ASTNode* field_node = variant->data;
                        while (field_node) {
                            ASTVarDecl* field;
                            ASTNode* previous_field;
                            int field_name_valid = 1;
                            int field_type_valid = 0;
                            int inline_field;

                            if (field_node->type != AST_VAR_DECL) {
                                report_error(ctx, field_node,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Enum variant payload contains a non-field AST node.");
                                field_node = field_node->next;
                                continue;
                            }
                            field = (ASTVarDecl*)field_node;
                            if (!field->name || !field->name[0]) {
                                report_error(ctx, field_node,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Enum variant payload fields require non-empty names.");
                                field_name_valid = 0;
                            } else {
                                for (previous_field = variant->data;
                                     previous_field && previous_field != field_node;
                                     previous_field = previous_field->next) {
                                    if (previous_field->type == AST_VAR_DECL) {
                                        const ASTVarDecl* earlier =
                                            (const ASTVarDecl*)previous_field;
                                        if (earlier->name &&
                                            strcmp(earlier->name, field->name) == 0) {
                                            char message[320];
                                            (void)snprintf(message, sizeof(message),
                                                "Enum variant '%s' declares payload field '%s' more than once.",
                                                variant->name ? variant->name : "<unnamed>",
                                                field->name);
                                            report_error(ctx, field_node,
                                                ERR_SEMANTIC_REDEFINED, message);
                                            field_name_valid = 0;
                                            break;
                                        }
                                    }
                                }
                            }

                            inline_field = field->inline_type != NULL;
                            if (field->type_name && field->type_name[0]) {
                                if (is_type_defined(ctx, field->type_name))
                                    field_type_valid = 1;
                                else if (inline_field) {
                                    const char* normalized = field->type_name[0] == '!'
                                        ? field->type_name + 1 : field->type_name;
                                    if (strcmp(normalized, "struct") == 0 ||
                                        strcmp(normalized, "union") == 0)
                                        field_type_valid = 1;
                                }
                            }
                            if ((!field->type_name || !field->type_name[0]) &&
                                !field->type_expr) {
                                report_error(ctx, field_node,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "Enum variant payload field requires an explicit type.");
                            } else if (field->type_name && !field_type_valid &&
                                       !field->type_expr) {
                                char message[256];
                                (void)snprintf(message, sizeof(message),
                                    "Enum payload field '%s' uses unknown type '%s'.",
                                    field->name ? field->name : "<unnamed>",
                                    field->type_name);
                                report_error(ctx, field_node,
                                    ERR_SEMANTIC_UNKNOWN_TYPE, message);
                            }

                            if (field->inline_type && !field->type_expr)
                                semantic_check(ctx, field->inline_type);
                            if (field->type_expr)
                                semantic_check(ctx, field->type_expr);

                            if (ctx->result_enabled && s->symbol_id != 0u &&
                                field_name_valid) {
                                SemanticResultStatus relation_status =
                                    semantic_result_add_relation(
                                        &ctx->result,
                                        s->symbol_id,
                                        SEMANTIC_RESULT_RELATION_ENUM_PAYLOAD_FIELD,
                                        payload_field_ordinal++,
                                        0u,
                                        semantic_node_id(ctx, field_node),
                                        field->name,
                                        semantic_type_id(ctx, field->type_name,
                                            field->is_hard_typed));
                                semantic_set_result_error(ctx, relation_status);
                            }
                            field_node = field_node->next;
                        }
                    }

                    if (variant_name_valid) {
                        if (ctx->result_enabled && s->symbol_id != 0u) {
                            SemanticResultStatus relation_status =
                                semantic_result_add_relation(
                                    &ctx->result,
                                    s->symbol_id,
                                    SEMANTIC_RESULT_RELATION_ENUM_VARIANT,
                                    variant_ordinal++,
                                    0u,
                                    semantic_node_id(ctx, var_node),
                                    variant->name,
                                    s->type_id);
                            semantic_set_result_error(ctx, relation_status);
                        }

                        {
                            FieldInfo* entry = (FieldInfo*)semantic_callocate(
                                ctx, 1u, sizeof(FieldInfo));
                            if (!entry) {
                                semantic_set_result_error(
                                    ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                break;
                            }
                            entry->name = semantic_duplicate(ctx, variant->name);
                            if (!entry->name) {
                                free(entry);
                                semantic_set_result_error(
                                    ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                break;
                            }
                            if (last_var) last_var->next = entry;
                            else s->fields = entry;
                            last_var = entry;
                        }
                    }
                    var_node = var_node->next;
                }
            }
            break;
        }

        case AST_NEWTYPE_DECL: {
            ASTNewTypeDecl* nt = (ASTNewTypeDecl*)node;
            int target_valid = nt->target_type && nt->target_type[0] != '\0';
            int errors_before_target = ctx->error_count;
            if (!nt->name || nt->name[0] == '\0') {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "NewType declaration requires a non-empty type name.");
                break;
            }
            if (nt->target_type_expr) {
                semantic_check(ctx, nt->target_type_expr);
                if (ctx->error_count != errors_before_target) target_valid = 0;
            } else if (!target_valid || !is_type_defined(ctx, nt->target_type)) {
                char message[320];
                (void)snprintf(message, sizeof(message),
                    nt->target_type && nt->target_type[0]
                        ? "NewType '%s' references undefined target type '%s'."
                        : "NewType '%s' requires a target type (got '%s').",
                    nt->name, nt->target_type ? nt->target_type : "<missing>");
                report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, message);
                target_valid = 0;
            }
            if (find_slot(ctx, nt->name)) {
                char message[256];
                (void)snprintf(message, sizeof(message),
                    "Type '%s' is already defined in the visible scope.", nt->name);
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, message);
            } else if (target_valid) {
                Slot* newtype_slot = add_slot(
                    ctx, nt->name, SLOT_NEWTYPE, 1, nt->target_type,
                    node, 0, 0, 0, 0u);
                if (newtype_slot) {
                    semantic_define_named_type(
                        ctx, newtype_slot, nt->name, nt->target_type);
                    semantic_record_annotation(
                        ctx, node, newtype_slot, nt->name,
                        SEMANTIC_RESULT_VALUE_UNSPECIFIED);
                }
            }
            break;
        }
        
        case AST_LOOP: {
            ASTLoop* loop = (ASTLoop*)node;
            if (loop->loop_type < 0 || loop->loop_type > 3) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Loop contains an unsupported loop kind.");
                break;
            }
            if (!loop->body) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Loop is missing its body.");
                break;
            }
            if (loop->loop_type == 3 && (!loop->variable || !loop->collection)) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Foreach loop requires both an iterator and a collection.");
                break;
            }
            if (loop->loop_type == 1 && !loop->condition) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Conditional loop is missing its condition expression.");
                break;
            }
            enter_scope(ctx, node);
            ++ctx->loop_depth;

            // 1. Init / Variable Handling
            if (loop->loop_type == 3) { // Foreach: loop(var in collection)
                int implicit_iterator = 0;
                Slot* iterator_slot = NULL;
                const char* iterator_name = NULL;
                if (loop->variable) {
                    if (loop->variable->type == AST_VAR_DECL) {
                        ASTVarDecl* declaration = (ASTVarDecl*)loop->variable;
                        iterator_name = declaration->name;
                        semantic_check(ctx, loop->variable);
                    } else if (loop->variable->type == AST_IDENTIFIER) {
                        ASTIdentifier* id = (ASTIdentifier*)loop->variable;
                        iterator_name = id->name;
                        if (!find_slot(ctx, id->name)) {
                            iterator_slot = add_slot(
                                ctx, id->name, SLOT_VAR, 0, "any",
                                (ASTNode*)id, 1, 0, 0, 0u);
                            implicit_iterator = iterator_slot != NULL;
                        }
                        semantic_check(ctx, loop->variable);
                    } else {
                        report_error(ctx, loop->variable,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Foreach iterator must be a variable declaration or identifier.");
                    }
                }
                if (loop->collection) {
                    const char* collection_type;
                    char element_type_buffer[256];
                    const char* element_type;
                    int is_range =
                        loop->collection->type == AST_BINARY_EXPR &&
                        ((ASTBinaryExpr*)loop->collection)->op == TOKEN_RANGE;
                    semantic_check(ctx, loop->collection);
                    collection_type = get_expr_type(ctx, loop->collection);
                    if (!is_range &&
                        !semantic_is_array_type_name(collection_type) &&
                        !semantic_is_map_type_name(collection_type) &&
                        !semantic_is_string_type_name(collection_type)) {
                        report_error(ctx, loop->collection,
                            ERR_SEMANTIC_TYPE_MISMATCH,
                            "Foreach collection must be an array, map, or range expression.");
                    } else {
                        element_type = semantic_foreach_element_type(
                            ctx, loop->collection, element_type_buffer,
                            sizeof(element_type_buffer));
                        if (element_type && *element_type && iterator_name) {
                            iterator_slot = find_slot(ctx, iterator_name);
                            if (iterator_slot) {
                                if (implicit_iterator) {
                                    char* inferred_type =
                                        semantic_duplicate(ctx, element_type);
                                    if (!inferred_type) {
                                        semantic_set_result_error(
                                            ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
                                    } else {
                                        free(iterator_slot->type_name);
                                        iterator_slot->type_name = inferred_type;
                                        iterator_slot->type_id =
                                            semantic_type_id(ctx, element_type, 0);
                                        if (ctx->result_enabled &&
                                            ctx->result_status == SEMANTIC_RESULT_OK &&
                                            iterator_slot->symbol_id != 0u &&
                                            iterator_slot->type_id != 0u) {
                                            SemanticResultStatus type_status =
                                                semantic_result_set_symbol_type(
                                                    &ctx->result,
                                                    iterator_slot->symbol_id,
                                                    iterator_slot->type_id);
                                            semantic_set_result_error(
                                                ctx, type_status);
                                        }
                                    }
                                } else if (iterator_slot->type_name &&
                                    !are_types_compatible(
                                        ctx, iterator_slot->type_name,
                                        element_type)) {
                                    char message[320];
                                    (void)snprintf(message, sizeof(message),
                                        "Foreach iterator type '%s' is incompatible with collection element type '%s'.",
                                        iterator_slot->type_name, element_type);
                                    report_error(ctx, loop->variable,
                                        ERR_SEMANTIC_TYPE_MISMATCH, message);
                                }
                            }
                        }
                    }
                }
            } else {
                // For/While/Infinite
                if (loop->init) {
                    if (loop->init->type == AST_VAR_DECL) {
                        semantic_check(ctx, loop->init);
                    } else if (loop->init->type == AST_IDENTIFIER) {
                        // Implicit: loop(i, ...) -> v:i = 0
                        ASTIdentifier* id = (ASTIdentifier*)loop->init;
                        if (!find_slot(ctx, id->name)) {
                            add_slot(ctx, id->name, SLOT_VAR, 0, "i32", (ASTNode*)id, 1, 0, 0, 0u);
                        }
                        semantic_check(ctx, loop->init);
                    } else if (loop->init->type == AST_ASSIGNMENT) {
                        // Implicit: loop(i=0, ...) -> v:i=0
                        ASTBinaryExpr* assign = (ASTBinaryExpr*)loop->init;
                        if (assign->left->type == AST_IDENTIFIER) {
                            ASTIdentifier* id = (ASTIdentifier*)assign->left;
                            if (!find_slot(ctx, id->name)) {
                                const char* type = get_expr_type(ctx, assign->right);
                                add_slot(ctx, id->name, SLOT_VAR, 0, type ? type : "i32", (ASTNode*)id, 1, 0, 0, 0u);
                            }
                        }
                        semantic_check(ctx, loop->init);
                    } else {
                        semantic_check(ctx, loop->init);
                    }
                }
                
                if (loop->condition) {
                    semantic_check(ctx, loop->condition);
                    if (loop->condition->type == AST_BINARY_EXPR &&
                        ((ASTBinaryExpr*)loop->condition)->op == TOKEN_RANGE) {
                        ASTBinaryExpr* range = (ASTBinaryExpr*)loop->condition;
                        const char* begin_type = get_expr_type(ctx, range->left);
                        if (!find_slot(ctx, "it")) {
                            add_slot(ctx, "it", SLOT_VAR, 0,
                                begin_type ? begin_type : "any",
                                node, 1, 0, 0, 0u);
                        }
                    } else {
                        semantic_check_boolean_condition(
                            ctx, loop->condition, "Loop");
                    }
                }
            }

            {
                SemanticReferenceInitSnapshot before_body = {0};
                SemanticReferenceInitSnapshot after_body = {0};
                SemanticLoopControlFrame loop_frame = {0};
                SemanticLoopControlFrame* previous_loop = ctx->active_loop;
                uint8_t previous_termination = ctx->control_flow_terminated;
                int captured = semantic_reference_init_snapshot_capture(
                    ctx, &before_body);
                int after_captured = 0;
                int body_terminates = semantic_branch_terminates_flow(loop->body);
                int infinite_body_exits =
                    semantic_branch_exits_loop_or_function(loop->body);
                int terminal_body_releases_outer = 0;
                uint32_t loop_scope_depth = (uint32_t)(
                    ctx->current_depth < 0 ? 0 : ctx->current_depth);
                loop_frame.parent = previous_loop;
                ctx->active_loop = &loop_frame;
                ctx->control_flow_terminated = 0u;
                if (loop->body) semantic_check(ctx, loop->body);
                if (captured)
                    after_captured = semantic_reference_init_snapshot_capture(
                        ctx, &after_body);
                ctx->active_loop = previous_loop;
                ctx->control_flow_terminated = previous_termination;
                if (captured && after_captured && loop_frame.has_continue) {
                    if (!semantic_reference_init_snapshot_merge(
                            ctx, &after_body, &loop_frame.continue_state))
                        after_captured = 0;
                }
                /* When every body branch terminates, the post-body snapshot
                   may represent a return/halt branch selected by a generic
                   branch merge. Such exits are not loop back-edges. Rebuild
                   the back-edge state from continue paths only. */
                if (captured && after_captured && body_terminates &&
                    loop_frame.has_continue) {
                    semantic_reference_init_snapshot_destroy(&after_body);
                    semantic_reference_init_snapshot_restore(
                        ctx, &loop_frame.continue_state);
                    after_captured = semantic_reference_init_snapshot_capture(
                        ctx, &after_body);
                }
                /* A for-loop increment runs only on a reachable back-edge:
                   ordinary body fallthrough or continue. It must never
                   initialize state visible to the first body execution, and
                   a break path must not execute it. */
                if (captured && after_captured && loop->increment &&
                    (loop_frame.has_continue || !body_terminates)) {
                    semantic_reference_init_snapshot_restore(ctx, &after_body);
                    semantic_check(ctx, loop->increment);
                    semantic_reference_init_snapshot_destroy(&after_body);
                    after_captured = semantic_reference_init_snapshot_capture(
                        ctx, &after_body);
                }
                /* Diagnose a persistent allocation generation released
                   on a back-edge when a later iteration can execute that release
                   again. Loop-local generations are excluded by scope depth. */
                if (captured && after_captured &&
                    (loop_frame.has_continue || !body_terminates))
                    semantic_check_repeated_loop_releases(
                        ctx, after_body.allocation_paths, loop_scope_depth);
                /* A later iteration can take a break after an earlier
                   iteration continued. Preserve those sequential allocation
                   effects as additional exit alternatives. This is deliberately
                   an allocation-path transfer only; ordinary semantic checking
                   and diagnostics are not replayed over the AST. */
                if (captured && after_captured && loop_frame.has_break &&
                    (loop_frame.has_continue || !body_terminates)) {
                    AllocationPathState* composed_exits = NULL;
                    /* after_body contains only paths that can reach the
                       iteration boundary; terminating break/return branches
                       are excluded by the branch snapshot merge. The explicit
                       continue snapshot is merged above, so this set covers
                       both continue and ordinary fallthrough back-edges. */
                    if (!semantic_allocation_paths_compose_backedge_then_exit(
                            ctx, loop_frame.break_state.allocation_paths,
                            after_body.allocation_paths,
                            loop_frame.break_state.allocation_paths,
                            &composed_exits)) {
                        after_captured = 0;
                    } else {
                        semantic_allocation_paths_destroy(
                            loop_frame.break_state.allocation_paths);
                        loop_frame.break_state.allocation_paths = composed_exits;
                    }
                }
                if (captured && after_captured && body_terminates &&
                    loop->loop_type != 0)
                    terminal_body_releases_outer =
                        semantic_snapshot_has_outer_allocation_release(
                            ctx, &before_body, &after_body);
                if (captured && after_captured) {
                    if (loop->loop_type == 0) {
                        if (loop_frame.has_break) {
                            semantic_reference_init_snapshot_restore(
                                ctx, &loop_frame.break_state);
                        } else if (infinite_body_exits) {
                            semantic_reference_init_snapshot_restore(
                                ctx, &after_body);
                        } else {
                            ctx->control_flow_terminated = 1u;
                        }
                    } else if (loop_frame.has_break) {
                        if (body_terminates && !loop_frame.has_continue) {
                            /* With no reachable back-edge, only explicit
                               break exits and the loop's zero-iteration path
                               can continue after a conditional loop. Return
                               and halt snapshots must stay on function exits. */
                            if (semantic_reference_init_snapshot_merge(
                                    ctx, &loop_frame.break_state, &before_body))
                                semantic_reference_init_snapshot_restore(
                                    ctx, &loop_frame.break_state);
                            else
                                semantic_reference_init_snapshot_restore(
                                    ctx, &before_body);
                        } else if (semantic_reference_init_snapshot_merge(
                                ctx, &after_body, &loop_frame.break_state) &&
                            semantic_reference_init_snapshot_merge(
                                ctx, &after_body, &before_body)) {
                            semantic_reference_init_snapshot_restore(ctx, &after_body);
                        } else {
                            semantic_reference_init_snapshot_restore(ctx, &before_body);
                        }
                    } else if (body_terminates && !terminal_body_releases_outer) {
                        semantic_reference_init_snapshot_restore(ctx, &before_body);
                    } else if (semantic_reference_init_snapshot_merge(
                            ctx, &after_body, &before_body)) {
                        semantic_reference_init_snapshot_restore(ctx, &after_body);
                    } else {
                        semantic_reference_init_snapshot_restore(ctx, &before_body);
                    }
                } else if (captured) {
                    semantic_reference_init_snapshot_restore(ctx, &before_body);
                }
                semantic_reference_init_snapshot_destroy(&before_body);
                semantic_reference_init_snapshot_destroy(&after_body);
                semantic_reference_init_snapshot_destroy(&loop_frame.break_state);
                semantic_reference_init_snapshot_destroy(&loop_frame.continue_state);
            }
            if (ctx->loop_depth > 0u) --ctx->loop_depth;
            exit_scope(ctx);
            break;
        }

        case AST_NEXUS_LABEL: {
            ASTNexusLabel* lbl = (ASTNexusLabel*)node;
            if (!lbl->label_name || !lbl->label_name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus label declaration requires a non-empty label name.");
                break;
            }
            if (find_slot(ctx, lbl->label_name)) {
                char buf[256];
                snprintf(buf, sizeof(buf), "Label '%s' already defined.", lbl->label_name);
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, buf);
            } else {
                Slot* label_slot = add_slot(
                    ctx, lbl->label_name, SLOT_LABEL, 1, NULL, node, 0, 0, 0, 0u);
                semantic_record_annotation(
                    ctx, node, label_slot, NULL, SEMANTIC_RESULT_VALUE_UNSPECIFIED);
            }
            if (lbl->statement) semantic_check(ctx, lbl->statement);
            break;
        }

        case AST_NEXUS_JUMP: {
            ASTNexusJump* jmp = (ASTNexusJump*)node;
            if (!jmp->label_name || !jmp->label_name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus jump requires a non-empty target label name.");
                break;
            }
            if (ctx->function_depth == 0u) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nexus jump must appear inside a function.");
                break;
            }
            (void)semantic_record_jump_reference(
                ctx, node, jmp->label_name, 0);
            break;
        }

        case AST_NEXUS_HALT: {
            ASTHalt* halt = (ASTHalt*)node;
            if (halt->expr) semantic_check(ctx, halt->expr);
            /* ?; terminates the current execution context and releases
               every allocation owned by this function frame, including
               resources captured by enclosing lexical scopes. */
            semantic_release_execution_allocations(ctx);
            if (ctx->active_function_exit &&
                !semantic_function_exit_record(ctx, ctx->active_function_exit))
                semantic_set_result_error(ctx, SEMANTIC_RESULT_OUT_OF_MEMORY);
            ctx->halted_function_depth = (uint32_t)ctx->function_depth;
            ctx->control_flow_terminated = 1u;
            break;
        }

        case AST_NEXUS_INTENT: {
            ASTIntent* in = (ASTIntent*)node;
            if (in->target) semantic_check(ctx, in->target);
            break;
        }

        case AST_AI_LOGIC: {
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "AST_AI_LOGIC is reserved and is not supported by the Semantic pipeline.");
            break;
        }

        case AST_UNPACK: {
            ASTUnpack* u = (ASTUnpack*)node;
            if (!u->expr) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Reserved unpack AST node is missing its source expression.");
                break;
            }
            semantic_check(ctx, u->expr);
            break;
        }

        case AST_CAST: {
            ASTCast* cast = (ASTCast*)node;
            int cast_error_baseline = ctx->error_count;
            if (!cast->value) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "cast() is missing its source value expression.");
                break;
            }
            if (!cast->target_type) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "cast() is missing its target type.");
                break;
            }
            semantic_check(ctx, cast->value);
            /* The target is a type designator, not a runtime value expression. */
            if (cast->target_type && cast->target_type->type == AST_IDENTIFIER) {
                const char* target_name = ((ASTIdentifier*)cast->target_type)->name;
                const char* source_type = get_expr_type(ctx, cast->value);
                int cast_rejected_for_provenance = 0;
                if (target_name && !is_type_defined(ctx, target_name)) {
                    char message[256];
                    (void)snprintf(message, sizeof(message),
                        "cast() target type '%s' is not declared.", target_name);
                    report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE, message);
                    break;
                }
                if (semantic_type_contains_safe_reference(ctx, target_name, 0u) &&
                    (semantic_type_is_any(ctx, source_type) ||
                     semantic_type_is_raw_pointer(ctx, source_type, 0u))) {
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "cast() cannot create a safe reference from any or a raw pointer because no owner/lifetime provenance is available.",
                        "Create a safe reference with &owner/&mut owner, or use a raw pointer and keep its unsafe contract explicit.",
                        "Create a safe reference with &owner/&mut owner, or use a raw pointer and keep its unsafe contract explicit.",
                        0, 0);
                    cast_rejected_for_provenance = 1;
                } else if (semantic_type_is_any(ctx, target_name) &&
                    semantic_type_contains_safe_reference(ctx, source_type, 0u)) {
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        "cast() cannot erase a safe reference into any because its owner/lifetime provenance would be lost.",
                        "Keep the safe reference type, or explicitly convert it to a raw pointer before crossing the any boundary.",
                        "Keep the safe reference type, or explicitly convert it to a raw pointer before crossing the any boundary.",
                        0, 0);
                    cast_rejected_for_provenance = 1;
                }
                if (!cast_rejected_for_provenance && source_type &&
                    !are_types_compatible(ctx, target_name, source_type) &&
                    !(is_numeric_primitive_type(target_name) &&
                      is_numeric_primitive_type(source_type)) &&
                    !(semantic_is_integer_scalar_cast_type(target_name) &&
                      semantic_is_integer_scalar_cast_type(source_type)) &&
                    !(semantic_type_is_raw_pointer(ctx, target_name, 0u) &&
                      (semantic_type_is_raw_pointer(ctx, source_type, 0u) ||
                       semantic_type_contains_safe_reference(ctx, source_type, 0u) ||
                       semantic_is_integer_or_address_type(ctx, source_type)))) {
                    char message[320];
                    (void)snprintf(message, sizeof(message),
                        "cast() cannot convert source type '%s' to target type '%s'; only compatible values, explicit numeric/scalar-integer conversions and raw-pointer escapes are supported.",
                        source_type, target_name);
                    report_issue(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        message,
                        "Use an explicit integer/scalar conversion; char is limited to 0..255 and rune to valid Unicode scalar values. Safe references cannot be reconstructed from erased or raw-pointer values.",
                        "Use an explicit integer/scalar conversion; char is limited to 0..255 and rune to valid Unicode scalar values. Safe references cannot be reconstructed from erased or raw-pointer values.",
                        0, 0);
                } else if (!cast_rejected_for_provenance &&
                    source_type &&
                    semantic_is_char_or_rune_type(target_name) &&
                    semantic_is_integer_scalar_cast_type(source_type) &&
                    !semantic_scalar_cast_constant_in_range(
                        cast->value, target_name)) {
                    report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                        strcmp(target_name, "char") == 0
                            ? "cast() constant is outside char range 0..255."
                            : "cast() constant is not a valid Unicode scalar value for rune.");
                }
                if (!cast_rejected_for_provenance &&
                    ctx->error_count == cast_error_baseline) {
                    semantic_record_explicit_cast_conversion(
                        ctx, node, source_type, target_name);
                    if (semantic_is_char_or_rune_type(target_name) &&
                        semantic_is_integer_scalar_cast_type(source_type)) {
                        const char* source_scalar = source_type[0] == '!'
                            ? source_type + 1 : source_type;
                        const char* target_scalar = target_name[0] == '!'
                            ? target_name + 1 : target_name;
                        int safe_scalar_conversion =
                            (strcmp(source_scalar, "char") == 0) ||
                            (strcmp(source_scalar, "rune") == 0 &&
                             strcmp(target_scalar, "rune") == 0);
                        int64_t known_scalar_value = 0;
                        if (!safe_scalar_conversion &&
                            !semantic_eval_char_rune_constant(
                                cast->value, &known_scalar_value)) {
                            semantic_record_runtime_check(
                                ctx, node, 0u, source_type, target_name,
                                SEMANTIC_RESULT_RUNTIME_CHECK_SCALAR_TARGET_RANGE);
                        }
                    }
                }
            } else {
                report_error(ctx, node, ERR_SEMANTIC_UNKNOWN_TYPE,
                    "cast() requires a type name as its second argument.");
            }
            break;
        }

        case AST_PANIC: {
            break;
        }

        case AST_LISTEN: {
            report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                "Legacy AST_LISTEN is not emitted by the core Parser; use the Thread module listen(...) API.");
            break;
        }

        case AST_ECHO: {
            ASTCall* call = (ASTCall*)node;
            if (call->args) semantic_check(ctx, call->args);
            break;
        }

        case AST_AREA:
        case AST_ZONE:
        case AST_FREE:
        case AST_ADDR:
        case AST_LEN:
        case AST_PEEK:
        case AST_POKE:
        case AST_INB:
        case AST_OUTB:
        case AST_IRQ:
        case AST_REG: {
            ASTCall* call = (ASTCall*)node;
            /* Dedicated intrinsic callee is identity metadata, not a variable use. */
            if (node->type == AST_REG) {
                ASTNode* write_value = call->args && call->args->next &&
                    call->args->next->next
                    ? semantic_intrinsic_argument_value(call->args->next->next)
                    : NULL;
                if (write_value) semantic_check(ctx, write_value);
            } else if (call->args) {
                semantic_check(ctx, call->args);
            }
            semantic_validate_intrinsic_callee(ctx, node, call);
            if (node->type == AST_ADDR || node->type == AST_LEN ||
                node->type == AST_PEEK || node->type == AST_POKE)
                semantic_validate_memory_intrinsic(ctx, node);
            else if (node->type == AST_INB || node->type == AST_OUTB)
                semantic_validate_port_intrinsic(ctx, node);
            else if (node->type == AST_AREA || node->type == AST_ZONE ||
                     node->type == AST_FREE) {
                int allocation_error_baseline = ctx->error_count;
                semantic_validate_allocation_intrinsic(ctx, node);
                if (node->type == AST_AREA || node->type == AST_ZONE) {
                    if (ctx->error_count == allocation_error_baseline)
                        (void)semantic_register_allocation(
                            ctx, node,
                            semantic_memory_domain_from_allocation_node(node));
                } else {
                    ASTNode* value = semantic_intrinsic_argument_value(call->args);
                    uint64_t identity = semantic_expression_allocation_identity(ctx, value);
                    if (identity != 0u) {
                        ActiveAllocation* active =
                            semantic_find_active_allocation(ctx, identity);
                        if (!active) {
                            ASTNode* handle_expression = value;
                            Slot* direct_handle;
                            /* addr(handle) also walks the handle identifier and
                               reports stale use before this release check. */
                            if (handle_expression &&
                                handle_expression->type == AST_ADDR) {
                                handle_expression = semantic_intrinsic_argument_value(
                                    ((ASTCall*)handle_expression)->args);
                            }
                            direct_handle =
                                handle_expression &&
                                handle_expression->type == AST_IDENTIFIER
                                    ? find_slot(ctx,
                                        ((ASTIdentifier*)handle_expression)->name)
                                    : NULL;
                            /* The identifier walk already reports stale tracked
                               handles; avoid a second, less-specific free error. */
                            if (!direct_handle ||
                                direct_handle->allocation_identity != identity) {
                                report_error(ctx, value,
                                    ERR_SEMANTIC_TYPE_MISMATCH,
                                    "free() requires an allocation identity that is definitely active on every control-flow path.");
                            }
                        } else if (active &&
                            semantic_allocation_has_active_borrows(ctx, identity) &&
                            !semantic_free_uses_sole_handle_reference_borrow(
                                ctx, identity, value)) {
                            report_error(ctx, value, ERR_SEMANTIC_TYPE_MISMATCH,
                                "free() cannot release an allocation while any live shared, mutable, or reborrow relationship still refers to it.");
                        } else if (active &&
                                   !semantic_expression_allocation_is_base(ctx, value)) {
                            report_error(ctx, value, ERR_SEMANTIC_TYPE_MISMATCH,
                                "free() requires the allocation's base handle/address; an interior or offset pointer cannot release the allocation.");
                        } else {
                            int release_allowed = 1;
                            if (active &&
                                active->function_depth < ctx->function_depth) {
                                Slot* freed_binding = NULL;
                                ASTNode* freed_binding_expression = value;
                                /* release(addr(name)) is the preferred spelling
                                   of a direct base-allocation release. It is
                                   equivalent here to free(name), but computed
                                   projections remain unsupported. */
                                if (freed_binding_expression &&
                                    freed_binding_expression->type == AST_ADDR) {
                                    freed_binding_expression =
                                        semantic_intrinsic_argument_value(
                                            ((ASTCall*)freed_binding_expression)->args);
                                }
                                if (freed_binding_expression &&
                                    freed_binding_expression->type == AST_IDENTIFIER) {
                                    freed_binding = find_slot(
                                        ctx, ((ASTIdentifier*)freed_binding_expression)->name);
                                }
                                if (!ctx->current_function_slot) {
                                    report_error(ctx, value,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "A function allocation summary requires an active function context for outer-allocation release.");
                                    release_allowed = 0;
                                } else if (!freed_binding) {
                                    report_error(ctx, value,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "A function may release an outer allocation only through its direct owning identifier or release(addr(identifier)).");
                                    release_allowed = 0;
                                } else if (freed_binding->function_depth >=
                                           ctx->function_depth) {
                                    report_error(ctx, value,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "A function may summarize release only for an allocation owned outside the current function.");
                                    release_allowed = 0;
                                } else if (freed_binding->allocation_identity != identity) {
                                    report_error(ctx, value,
                                        ERR_SEMANTIC_TYPE_MISMATCH,
                                        "release(addr(identifier)) does not refer to the direct base allocation identity.");
                                    release_allowed = 0;
                                }
                            }
                            /* A rejected ownership contract must not mutate any
                               feasible allocation path or leak into a function
                               summary as though the release had succeeded. */
                            if (release_allowed)
                                (void)semantic_release_allocation(ctx, identity, node);
                        }
                    } else if (value) {
                        const char* value_type = get_expr_type(ctx, value);
                        Slot* handle = value->type == AST_IDENTIFIER
                            ? find_slot(ctx, ((ASTIdentifier*)value)->name) : NULL;
                        if (!(handle && handle->is_moved) &&
                            value_type &&
                            (strcmp(value_type, "any") == 0 ||
                             strcmp(value_type, "area") == 0 ||
                             strcmp(value_type, "zone") == 0 ||
                             semantic_is_raw_pointer_type_name(value_type) ||
                             semantic_is_integer_or_address_type(ctx, value_type))) {
                            report_error(ctx, value, ERR_SEMANTIC_TYPE_MISMATCH,
                                "free() requires an active allocation identity; untracked raw addresses and unknown-provenance pointers cannot be released.");
                        }
                    }
                }
            }
            else if (node->type == AST_IRQ)
                semantic_validate_irq_intrinsic(ctx, node);
            else if (node->type == AST_REG)
                semantic_validate_reg_intrinsic(ctx, node);
            break;
        }

        case AST_GROUP_DECL: {
            ASTGroupDecl* g = (ASTGroupDecl*)node;
            const ASTNode* previous_group_owner = ctx->current_group_owner;
            Slot* group_slot = NULL;
            Slot* existing_group;
            if (!g->name || !g->name[0]) {
                report_error(ctx,node,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Group declaration requires a non-empty name.");
                break;
            }
            existing_group = find_slot(ctx, g->name);
            uint32_t member_ordinal = 0u;
            uint32_t method_ordinal = 0u;
            const ASTNode* member;

            semantic_validate_group_member_names(ctx, g);
            if (existing_group && existing_group->depth == ctx->current_depth) {
                char message[256];
                snprintf(message, sizeof(message),
                    "Group '%s' is already declared in this scope.", g->name);
                report_error(ctx, node, ERR_SEMANTIC_REDEFINED, message);
            } else {
                group_slot = add_slot(ctx, g->name, SLOT_GROUP, 0, NULL,
                    node, 0, 0, 0,
                    (g->is_public ? SEMANTIC_RESULT_SYMBOL_FLAG_PUBLIC : 0u) |
                    (g->is_exported ? SEMANTIC_RESULT_SYMBOL_FLAG_EXPORTED : 0u));
                semantic_record_annotation(ctx, node, group_slot, NULL,
                    SEMANTIC_RESULT_VALUE_UNSPECIFIED);
            }

            enter_scope(ctx, node);
            ctx->current_group_owner = node;
            {
                ASTNode* binding = NULL;
                ASTNode* current;
                for (current = g->members; current; current = current->next) {
                    const char* member_name = semantic_group_member_name(current);
                    if (member_name && strcmp(member_name, g->name) == 0 &&
                        (current->type == AST_STRUCT_DECL ||
                         current->type == AST_ENUM_DECL ||
                         current->type == AST_UNION_DECL)) {
                        binding = current;
                        break;
                    }
                }
                if (binding) semantic_check_node(ctx, binding, 0);
                {
                    Slot* receiver_slot = binding
                        ? semantic_find_slot_by_declaration(ctx, binding) : NULL;
                    semantic_predeclare_group_callables(ctx, g, receiver_slot);
                }
                for (current = g->members; current; current = current->next) {
                    if (current != binding) semantic_check_node(ctx, current, 0);
                }
            }

            if (ctx->result_enabled && ctx->result_status == SEMANTIC_RESULT_OK &&
                group_slot && group_slot->symbol_id != 0u) {
                for (member = g->members; member; member = member->next) {
                    const char* member_name = semantic_group_member_name(member);
                    Slot* member_slot = semantic_find_slot_by_declaration(
                        ctx, member);
                    uint32_t member_node_id = semantic_node_id(ctx, member);
                    SemanticResultStatus relation_status;
                    if (!member_name || !*member_name || member_node_id == 0u) {
                        semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
                        break;
                    }
                    relation_status = semantic_result_add_relation(
                        &ctx->result, group_slot->symbol_id,
                        SEMANTIC_RESULT_RELATION_GROUP_MEMBER,
                        member_ordinal++,
                        member_slot ? member_slot->symbol_id : 0u,
                        member_node_id, member_name,
                        member_slot ? member_slot->type_id : 0u);
                    semantic_set_result_error(ctx, relation_status);
                    if (ctx->result_status != SEMANTIC_RESULT_OK) break;

                    if (member->type == AST_STRUCT_DECL ||
                        member->type == AST_UNION_DECL ||
                        member->type == AST_ENUM_DECL) {
                        const char* nominal_name = semantic_group_member_name(member);
                        if (nominal_name && strcmp(nominal_name, g->name) == 0) {
                            if (!member_slot || member_slot->symbol_id == 0u) {
                                semantic_set_result_error(
                                    ctx, SEMANTIC_RESULT_INVALID_DATA);
                            } else {
                                relation_status = semantic_result_add_relation(
                                    &ctx->result, group_slot->symbol_id,
                                    SEMANTIC_RESULT_RELATION_GROUP_TYPE_BINDING,
                                    0u, member_slot->symbol_id, member_node_id,
                                    nominal_name, member_slot->type_id);
                                semantic_set_result_error(ctx, relation_status);
                            }
                        }
                    } else if (member->type == AST_METHOD) {
                        const ASTMethod* method = (const ASTMethod*)member;
                        if (method->public_name &&
                            strcmp(method->public_name, "default") == 0) {
                            relation_status = semantic_result_add_relation(
                                &ctx->result, group_slot->symbol_id,
                                SEMANTIC_RESULT_RELATION_GROUP_DEFAULT_HANDLER,
                                0u, 0u, member_node_id, "default", 0u);
                            semantic_set_result_error(ctx, relation_status);
                        } else if (method->implementation &&
                            (method->implementation->type == AST_FUNC_DECL ||
                             method->implementation->type == AST_EXTERN_DECL)) {
                            Slot* implementation_slot =
                                semantic_find_slot_by_declaration(
                                    ctx, method->implementation);
                            uint32_t implementation_node_id = semantic_node_id(
                                ctx, method->implementation);
                            if (!implementation_slot ||
                                implementation_slot->symbol_id == 0u ||
                                implementation_node_id == 0u) {
                                semantic_set_result_error(
                                    ctx, SEMANTIC_RESULT_INVALID_DATA);
                            } else {
                                relation_status = semantic_result_add_relation(
                                    &ctx->result, group_slot->symbol_id,
                                    SEMANTIC_RESULT_RELATION_GROUP_METHOD_IMPLEMENTATION,
                                    method_ordinal++,
                                    implementation_slot->symbol_id,
                                    implementation_node_id,
                                    method->public_name,
                                    implementation_slot->type_id);
                                semantic_set_result_error(ctx, relation_status);
                            }
                        } else {
                            semantic_set_result_error(ctx, SEMANTIC_RESULT_INVALID_DATA);
                        }
                    }
                    if (ctx->result_status != SEMANTIC_RESULT_OK) break;
                }
            }

            exit_scope(ctx);
            ctx->current_group_owner = previous_group_owner;
            break;
        }

        case AST_METHOD: {
            ASTMethod* m = (ASTMethod*)node;
            int is_default_handler = m->public_name &&
                strcmp(m->public_name, "default") == 0;
            if (!m->public_name || !m->public_name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Group method requires a non-empty public name.");
            }
            if (!m->implementation) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Group method is missing its implementation.");
                break;
            }
            if (m->implementation->type != AST_FUNC_DECL &&
                m->implementation->type != AST_EXTERN_DECL &&
                !(is_default_handler && m->implementation->type == AST_BLOCK)) {
                report_error(ctx, m->implementation,
                    ERR_SEMANTIC_TYPE_MISMATCH,
                    is_default_handler
                        ? "The default handler implementation must be a function, extern declaration, or block."
                        : "Group method implementation must be a function or extern declaration.");
                break;
            }
            const char* previous_receiver_type = ctx->current_method_receiver_type;
            const char* previous_method_public_name = ctx->current_method_public_name;
            uint32_t previous_receiver_type_id = ctx->current_method_receiver_type_id;
            uint8_t previous_method_context = ctx->current_method_context;
            uint8_t previous_method_is_object = ctx->current_method_is_object;
            uint8_t previous_control_flow_terminated = ctx->control_flow_terminated;
            SemanticFunctionExitFrame* previous_function_exit =
                ctx->active_function_exit;
            SemanticReferenceInitSnapshot method_entry_state = {0};
            int method_entry_state_captured = 0;
            Slot* receiver_slot = NULL;

            ctx->current_method_context = 1u;
            ctx->control_flow_terminated = 0u;
            /* Method analysis is an independent declaration frame; a block
               handler's ret must not become an exit of the enclosing body. */
            ctx->active_function_exit = NULL;
            ctx->current_method_public_name = m->public_name;
            ctx->current_method_is_object = 0u;
            ctx->current_method_receiver_type = NULL;
            ctx->current_method_receiver_type_id = 0u;

            if (ctx->current_group_owner) {
                const ASTGroupDecl* owner =
                    (const ASTGroupDecl*)ctx->current_group_owner;
                const ASTNode* member;
                for (member = owner->members; member; member = member->next) {
                    const char* member_name = semantic_group_member_name(member);
                    if (member->type == AST_STRUCT_DECL && member_name &&
                        strcmp(member_name, owner->name) == 0) {
                        receiver_slot = semantic_find_slot_by_declaration(
                            ctx, member);
                        break;
                    }
                }
            }
            if (receiver_slot && receiver_slot->kind == SLOT_STRUCT) {
                ctx->current_method_is_object = 1u;
                ctx->current_method_receiver_type = receiver_slot->name;
                ctx->current_method_receiver_type_id = receiver_slot->type_id;
            }

            if (m->implementation) {
                /* Method declaration analysis must not execute its global
                   allocation/free/assignment effects in the enclosing scope. */
                method_entry_state_captured =
                    semantic_reference_init_snapshot_capture(
                        ctx, &method_entry_state);
                /* A Group method is its own execution context, including the
                   block-form default handler which has no AST_FUNC_DECL. */
                ++ctx->function_depth;
                semantic_check_node(ctx, m->implementation, 0);
                /* Block-form handlers have no AST_FUNC_DECL to unwind them. */
                semantic_release_function_allocations(
                    ctx, (uint32_t)ctx->function_depth);
                if (ctx->halted_function_depth == (uint32_t)ctx->function_depth)
                    ctx->halted_function_depth = UINT32_MAX;
                --ctx->function_depth;
                if (method_entry_state_captured)
                    semantic_reference_init_snapshot_restore(
                        ctx, &method_entry_state);
                semantic_reference_init_snapshot_destroy(&method_entry_state);
            }

            ctx->current_method_receiver_type = previous_receiver_type;
            ctx->current_method_receiver_type_id = previous_receiver_type_id;
            ctx->current_method_context = previous_method_context;
            ctx->current_method_public_name = previous_method_public_name;
            ctx->current_method_is_object = previous_method_is_object;
            ctx->control_flow_terminated = previous_control_flow_terminated;
            ctx->active_function_exit = previous_function_exit;
            break;
        }

        /* Legacy serialized Thread call tags: recurse only; new Parser emits AST_FUNC_CALL. */
        case AST_SPAWN:
        case AST_SEND:
        case AST_RECEIVE:
        case AST_DONE:
        case AST_PRNT:
        case AST_PRMT:
        case AST_WRITE:
        case AST_FWRITE:
        case AST_TYPEOF:
        case AST_SIZEOF:
        case AST_IS_OK:
        case AST_IS_ERR:
        case AST_IS_SOME:
        case AST_IS_NONE:
        case AST_IS_NULL:
        case AST_EXIT:
        case AST_SWAP:
        case AST_INTR:
        case AST_DATE:
        case AST_DATENOW:
        case AST_TIME:
        case AST_CLOCK:
        case AST_ZONE_SYNC:
        case AST_ZONE_VIEW:
        case AST_ZONE_LOCK: {
            ASTCall* call = (ASTCall*)node;
            if (call->callee) semantic_check(ctx, call->callee);
            if (call->args) semantic_check(ctx, call->args);
            semantic_validate_intrinsic_callee(ctx, node, call);
            if (node->type == AST_INTR) semantic_validate_intr_intrinsic(ctx, node);
            break;
        }

        case AST_USE: {
            // Modül yükleme mantığı
            break;
        }

        case AST_DEFER: {
            ASTDefer* defer = (ASTDefer*)node;
            if (!defer->body) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "defer requires a statement or block body.");
                break;
            }
            semantic_check(ctx, defer->body);
            break;
        }

        case AST_THREAD_BLOCK: {
            ASTThreadBlock* tb = (ASTThreadBlock*)node;
            if (ctx->thread_block_depth != 0u) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "Nested thread_block declarations are not allowed; each thread_block must be a complete, independent thread payload.");
                break;
            }
            if (!tb->name || !tb->name[0]) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "thread_block requires a non-empty block name.");
                break;
            }
            if (!tb->body) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "thread_block is missing its body.");
                break;
            }
            if (tb->body->type != AST_BLOCK) {
                report_error(ctx, node, ERR_SEMANTIC_TYPE_MISMATCH,
                    "thread_block body must be an AST_BLOCK node.");
                break;
            }
            /* Register before checking the payload so later spawn() calls
               can resolve this complete named payload. */
            if (!semantic_register_thread_block(ctx, tb)) break;
            /* The named block is one complete thread payload. Nested
               payloads are rejected; the child AST_BLOCK owns its scope. */
            {
                ThreadBlockEntry* active_block =
                    semantic_find_thread_block(ctx, tb->name);
                ThreadBlockEntry* previous_block = ctx->active_thread_block;
                const uint8_t previous_terminated = ctx->control_flow_terminated;
                const uint32_t previous_halted_depth = ctx->halted_function_depth;
                SemanticFunctionExitFrame* previous_exit = ctx->active_function_exit;
                Slot* previous_function_slot = ctx->current_function_slot;
                const char* previous_return_type = ctx->current_func_return_type;
                SemanticLoopControlFrame* previous_loop = ctx->active_loop;
                const unsigned int previous_loop_depth = ctx->loop_depth;
                if (active_block) {
                    active_block->capture_base_depth =
                        (uint32_t)ctx->current_depth;
                    ctx->active_thread_block = active_block;
                }
                /* The named payload is analyzed as its own execution context.
                   Its Halt/loop state must not terminate the declaring function
                   or mutate that function's exit summary. */
                ctx->control_flow_terminated = 0u;
                ctx->halted_function_depth = UINT32_MAX;
                ctx->active_function_exit = NULL;
                ctx->current_function_slot = NULL;
                ctx->current_func_return_type = NULL;
                ctx->active_loop = NULL;
                ctx->loop_depth = 0u;
                ++ctx->thread_block_depth;
                semantic_check(ctx, tb->body);
                --ctx->thread_block_depth;
                ctx->control_flow_terminated = previous_terminated;
                ctx->halted_function_depth = previous_halted_depth;
                ctx->active_function_exit = previous_exit;
                ctx->current_function_slot = previous_function_slot;
                ctx->current_func_return_type = previous_return_type;
                ctx->active_loop = previous_loop;
                ctx->loop_depth = previous_loop_depth;
                ctx->active_thread_block = previous_block;
            }
            break;
        }

        default:
            break;
    }

    if (ctx->result_enabled) {
        switch (node->type) {
            case AST_LITERAL:
            case AST_BINARY_EXPR:
            case AST_ASSIGNMENT:
            case AST_UNARY_EXPR:
            case AST_FUNC_CALL:
                (void)get_expr_type(ctx, node);
                break;
            default:
                break;
        }
    }

    if (follow_siblings && node->next) semantic_check(ctx, node->next);
}

static int semantic_lambda_has_capture(
    const ASTLambda* lambda, const char* name
) {
    const ASTNode* current;
    if (!lambda || !name) return 0;
    for (current = lambda->captures; current; current = current->next) {
        const ASTLambdaCapture* capture;
        if (current->type != AST_LAMBDA_CAPTURE) continue;
        capture = (const ASTLambdaCapture*)current;
        if (capture->name && strcmp(capture->name, name) == 0) return 1;
    }
    return 0;
}

static int semantic_lambda_parameter_shadows_capture(
    const ASTLambda* lambda, const char* name
) {
    const ASTNode* current;
    if (!lambda || !name) return 0;
    for (current = lambda->params; current; current = current->next) {
        const ASTVarDecl* parameter;
        if (current->type != AST_VAR_DECL) continue;
        parameter = (const ASTVarDecl*)current;
        if (parameter->name && name && strcmp(parameter->name, name) == 0)
            return 1;
    }
    return 0;
}

static void semantic_prepare_lambda_captures(
    SemanticContext* ctx, ASTLambda* lambda
) {
    ASTNode* current;
    if (!ctx || !lambda) return;
    for (current = lambda->captures; current; current = current->next) {
        ASTLambdaCapture* capture;
        ASTNode* previous;
        Slot* source;
        Slot* binding;
        if (current->type != AST_LAMBDA_CAPTURE) {
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "Lambda capture list contains an unsupported AST node.");
            continue;
        }
        capture=(ASTLambdaCapture*)current;
        {
            int duplicate=0;
            for (previous=lambda->captures; previous!=current; previous=previous->next) {
                const ASTLambdaCapture* prior;
                if (!previous || previous->type!=AST_LAMBDA_CAPTURE) continue;
                prior=(const ASTLambdaCapture*)previous;
                if (prior->name && capture->name &&
                    strcmp(prior->name,capture->name)==0) {
                    report_error(ctx,current,ERR_SEMANTIC_REDEFINED,
                        "Lambda capture list contains the same binding more than once.");
                    duplicate=1;
                    break;
                }
            }
            if (duplicate) continue;
        }
        if (semantic_lambda_parameter_shadows_capture(lambda,capture->name)) {
            report_error(ctx,current,ERR_SEMANTIC_REDEFINED,
                "A lambda parameter shadows this outer binding; remove it from the capture list.");
            continue;
        }
        source=find_slot(ctx,capture->name);
        if (!source || source->kind!=SLOT_VAR) {
            report_error(ctx,current,ERR_SEMANTIC_UNDEFINED,
                "Lambda capture must name a variable in an enclosing lexical scope.");
            continue;
        }
        if (source->is_moved) {
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "A moved binding cannot be captured by a lambda.");
            continue;
        }
        if (source->has_borrowed_closure_capture) {
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "A closure that already carries reference-capture borrows cannot be nested or copied into another closure.");
            continue;
        }
        if (capture->by_reference &&
            ctx->direct_lambda_call_target!=lambda) {
            Slot* closure_storage=ctx->initializing_slot;
            const ASTVarDecl* storage_declaration =
                closure_storage && closure_storage->declaration_node &&
                closure_storage->declaration_node->type == AST_VAR_DECL
                    ? (const ASTVarDecl*)closure_storage->declaration_node : NULL;
            int owner_outlives_closure = closure_storage &&
                closure_storage->kind==SLOT_VAR && storage_declaration &&
                storage_declaration->initializer == (ASTNode*)lambda &&
                (source->function_depth < closure_storage->function_depth ||
                 (source->function_depth == closure_storage->function_depth &&
                  source->depth <= closure_storage->depth));
            if (!owner_outlives_closure) {
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                    "A reference-capturing closure may only be stored in a local initializer whose destination does not outlive the captured binding.");
                continue;
            }
        }
        if (source->allocation_identity!=0u ||
            semantic_type_contains_allocation_handle(ctx,source->type_name,0u) ||
            semantic_type_contains_safe_reference(ctx,source->type_name,0u)) {
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "Allocation handles and safe-reference values cannot use ordinary lambda capture; ownership capture is not supported yet.");
            continue;
        }
        binding=add_slot(ctx,capture->name,SLOT_VAR,
            capture->by_reference ? 1 : source->is_const,
            source->type_name,current,1,0,0,0u);
        if (!binding) {
            semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
            report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to allocate lambda capture binding.");
            continue;
        }
        binding->is_initialized=source->is_initialized;
        binding->is_nullable=source->is_nullable;
        binding->callable_declaration=source->callable_declaration;
        if (capture->by_reference) {
            char* borrow_path=semantic_duplicate(ctx,"");
            if (!borrow_path || !semantic_install_borrow_origin(
                    ctx,binding,source,1u,borrow_path)) {
                if (!borrow_path)
                    semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                free(borrow_path);
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Unable to establish the lambda reference-capture borrow.");
                continue;
            }
            if (ctx->direct_lambda_call_target!=lambda) {
                Slot* closure_storage=ctx->initializing_slot;
                char* stored_path=semantic_duplicate(ctx,"");
                if (!stored_path || !semantic_append_borrow_origin(
                        ctx,closure_storage,source,stored_path)) {
                    if (!stored_path)
                        semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                    free(stored_path);
                    report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Unable to preserve the stored closure's capture-origin metadata.");
                    continue;
                }
                closure_storage->has_borrowed_closure_capture=1u;
            }
        }
        binding->param_count=source->param_count;
        binding->required_param_count=source->required_param_count;
        binding->is_variadic=source->is_variadic;
        if (source->param_count > 0 && source->param_types) {
            size_t parameter_count=(size_t)source->param_count;
            size_t parameter_index;
            if (parameter_count > SIZE_MAX / sizeof(*binding->param_types)) {
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Captured callback signature is too large to copy safely.");
                continue;
            }
            binding->param_types=(char**)semantic_allocate(
                ctx,parameter_count*sizeof(*binding->param_types));
            if (!binding->param_types) {
                binding->param_count=0;
                semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                    "Unable to copy captured callback signature metadata.");
                continue;
            }
            memset(binding->param_types,0,
                parameter_count*sizeof(*binding->param_types));
            for (parameter_index=0u;parameter_index<parameter_count;
                 ++parameter_index) {
                binding->param_types[parameter_index]=semantic_duplicate(
                    ctx,source->param_types[parameter_index]);
                if (!binding->param_types[parameter_index]) {
                    semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
                    report_error(ctx,current,ERR_SEMANTIC_TYPE_MISMATCH,
                        "Unable to copy a captured callback parameter type.");
                    break;
                }
            }
        }
    }
}

static void semantic_validate_lambda_call_arguments(
    SemanticContext* ctx, ASTNode* call_node, ASTLambda* lambda,
    ASTNode* arguments
) {
    ASTNode* parameter;
    ASTFuncDecl declaration;
    Slot function_slot;
    char** parameter_types=NULL;
    uint32_t parameter_count=0u;
    uint32_t required_count=0u;
    uint32_t parameter_index=0u;
    int saw_default=0;
    int is_variadic=0;
    if(!ctx || !call_node || !lambda) return;
    for(parameter=lambda->params;parameter;parameter=parameter->next) {
        if(parameter->type==AST_VARIADIC_PARAM) {
            is_variadic=1;
            break;
        }
        if(parameter->type!=AST_VAR_DECL) continue;
        ++parameter_count;
        if(((ASTVarDecl*)parameter)->initializer) saw_default=1;
        else if(!saw_default) ++required_count;
    }
    if(parameter_count>(uint32_t)INT_MAX ||
       (size_t)parameter_count>SIZE_MAX/sizeof(*parameter_types)) {
        report_error(ctx,call_node,ERR_SEMANTIC_ARG_COUNT,
            "Inline lambda parameter count exceeds the supported call limit.");
        return;
    }
    if(parameter_count) {
        parameter_types=(char**)semantic_callocate(
            ctx,(size_t)parameter_count,sizeof(*parameter_types));
        if(!parameter_types) {
            semantic_set_result_error(ctx,SEMANTIC_RESULT_OUT_OF_MEMORY);
            report_error(ctx,call_node,ERR_SEMANTIC_TYPE_MISMATCH,
                "Unable to allocate inline lambda call signature.");
            return;
        }
        for(parameter=lambda->params;parameter;parameter=parameter->next) {
            if(parameter->type==AST_VARIADIC_PARAM) break;
            if(parameter->type!=AST_VAR_DECL) continue;
            parameter_types[parameter_index++]=
                ((ASTVarDecl*)parameter)->type_name;
        }
    }
    memset(&declaration,0,sizeof(declaration));
    declaration.base.type=AST_FUNC_DECL;
    declaration.name=(char*)"<lambda>";
    declaration.params=lambda->params;
    memset(&function_slot,0,sizeof(function_slot));
    function_slot.name=(char*)"<lambda>";
    function_slot.kind=SLOT_FUNC;
    function_slot.declaration_node=(ASTNode*)&declaration;
    function_slot.param_count=(int)parameter_count;
    function_slot.required_param_count=(int)required_count;
    function_slot.is_variadic=is_variadic;
    function_slot.param_types=parameter_types;
    semantic_validate_call_arguments(
        ctx,call_node,&function_slot,arguments,0u);
    free(parameter_types);
}

void semantic_check(SemanticContext* ctx, ASTNode* node) {
    semantic_check_node(ctx, node, 1);
}

void semantic_print_errors(SemanticContext* ctx) {
    if (ctx->error_count == 0) return;

    printf("\n%s (%d) ---\n", msg_get(MSG_SEMANTIC_HEADER), ctx->error_count);
    Error* current = ctx->error_head;
    while (current) {
        const char* type_label = current->is_warning ? "Uyarı" : "Hata";
        char type_char = current->is_warning ? 'W' : 'E';
        
        printf("[%c%03d] %s: %s\n", type_char, current->code, type_label, current->message);
        printf("       Dosya: %s Satır: %d:%d\n", current->filename, current->line, current->col);
        
        if (current->suggestion) {
            if (current->similarity > 0) printf("       Öneri: %s (Benzerlik: %%%d)\n", current->suggestion, current->similarity);
            else printf("       Öneri: %s\n", current->suggestion);
        }
        if (current->hint) printf("       İpucu: %s\n", current->hint);
        printf("\n");
        current = current->next;
    }
    printf("%s\n", msg_get(MSG_SEMANTIC_SEPARATOR));
}


/* Speculative fork helpers. AST and import objects remain borrowed; every
   mutable SemanticContext-owned graph is private to the fork. */
static char* semantic_fork_strdup(
    SemanticContext* fork, const char* value
) {
    size_t length;
    char* copy;
    if (!value) return NULL;
    length = strlen(value) + 1u;
    copy = (char*)semantic_callocate(fork, length, sizeof(char));
    if (copy) memcpy(copy, value, length);
    return copy;
}

static Slot* semantic_fork_map_slot(
    const Slot* source_head, Slot* fork_head, const Slot* target
) {
    const Slot* source;
    Slot* copy;
    if (!target) return NULL;
    for (source = source_head, copy = fork_head;
         source && copy; source = source->next, copy = copy->next) {
        if (source == target) return copy;
    }
    return NULL;
}

static void semantic_fork_slot_owned_data_destroy(Slot* slot) {
    BorrowOrigin* origin;
    if (!slot) return;
    {
        int had_origins = slot->borrow_origins != NULL;
        origin = slot->borrow_origins;
        while (origin) {
            BorrowOrigin* next = origin->next;
            free(origin->path);
            free(origin);
            origin = next;
        }
        slot->borrow_origins = NULL;
        /* With origins, borrow_path aliases the first origin path. */
        if (!had_origins) free(slot->borrow_path);
    }
    slot->borrow_path = NULL;
    slot->borrowed_from = NULL;
    slot->borrow_origin = NULL;
}

static void semantic_fork_slots_destroy(Slot* slots) {
    while (slots) {
        Slot* next = slots->next;
        /* Never release an original Slot if a mixed list is supplied by mistake. */
        if (slots->fork_owned) {
            semantic_fork_slot_owned_data_destroy(slots);
            destroy_slot(slots);
        }
        slots = next;
    }
}

static int semantic_fork_clone_function_effects(
    SemanticContext* fork,
    const SemanticFunctionAllocationAlternative* source,
    SemanticFunctionAllocationAlternative** output
) {
    SemanticFunctionAllocationAlternative* head = NULL;
    SemanticFunctionAllocationAlternative* tail = NULL;
    *output = NULL;
    if (fork && fork->is_speculative_fork &&
        semantic_function_allocation_alternative_count(source) >
            SEMANTIC_RECURSIVE_EFFECT_MAX_ALTERNATIVES) {
        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
        return 0;
    }
    for (; source; source = source->next) {
        SemanticFunctionAllocationAlternative* alternative =
            (SemanticFunctionAllocationAlternative*)semantic_callocate(
                fork, 1u, sizeof(*alternative));
        const SemanticFunctionAllocationEffect* source_effect;
        SemanticFunctionAllocationEffect** effect_tail;
        if (!alternative) goto fail;
        if (tail) tail->next = alternative;
        else head = alternative;
        tail = alternative;
        effect_tail = &alternative->effects;
        for (source_effect = source->effects; source_effect;
             source_effect = source_effect->next) {
            SemanticFunctionAllocationEffect* effect =
                (SemanticFunctionAllocationEffect*)semantic_callocate(
                    fork, 1u, sizeof(*effect));
            if (!effect) goto fail;
            effect->target_slot_identity = source_effect->target_slot_identity;
            effect->free_origin = source_effect->free_origin;
            *effect_tail = effect;
            effect_tail = &effect->next;
        }
    }
    *output = head;
    return 1;
fail:
    while (head) {
        SemanticFunctionAllocationAlternative* next = head->next;
        SemanticFunctionAllocationEffect* effect = head->effects;
        while (effect) {
            SemanticFunctionAllocationEffect* effect_next = effect->next;
            free(effect);
            effect = effect_next;
        }
        free(head);
        head = next;
    }
    return 0;
}

static int semantic_fork_clone_slots(
    SemanticContext* fork, const Slot* source_head, Slot** output
) {
    const Slot* source;
    Slot* head = NULL;
    Slot* tail = NULL;
    *output = NULL;
    for (source = source_head; source; source = source->next) {
        Slot* copy = (Slot*)semantic_callocate(fork, 1u, sizeof(*copy));
        FieldInfo** field_tail;
        BorrowOrigin** origin_tail;
        int i;
        if (!copy) goto fail;
        /* Copy scalar state and borrowed AST references, then replace every
           owned or relational pointer before publishing the node. */
        *copy = *source;
        copy->next = NULL;
        copy->fork_owned = 1u;
        copy->name = NULL;
        copy->type_name = NULL;
        copy->param_types = NULL;
        copy->fields = NULL;
        copy->allocation_alternatives = NULL;
        copy->borrow_origins = NULL;
        copy->borrowed_from = NULL;
        copy->borrow_origin = NULL;
        copy->borrow_path = NULL;

        copy->name = semantic_fork_strdup(fork, source->name);
        if (source->name && !copy->name) goto node_fail;
        copy->type_name = semantic_fork_strdup(fork, source->type_name);
        if (source->type_name && !copy->type_name) goto node_fail;

        if (source->param_count < 0) {
            semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
            goto node_fail;
        }
        if (source->param_types && source->param_count > 0) {
            copy->param_types = (char**)semantic_callocate(
                fork, (size_t)source->param_count, sizeof(char*));
            if (!copy->param_types) goto node_fail;
            for (i = 0; i < source->param_count; ++i) {
                copy->param_types[i] =
                    semantic_fork_strdup(fork, source->param_types[i]);
                if (source->param_types[i] && !copy->param_types[i])
                    goto node_fail;
            }
        }

        field_tail = &copy->fields;
        {
            const FieldInfo* field;
            for (field = source->fields; field; field = field->next) {
                FieldInfo* field_copy = (FieldInfo*)semantic_callocate(
                    fork, 1u, sizeof(*field_copy));
                if (!field_copy) goto node_fail;
                field_copy->is_const = field->is_const;
                field_copy->is_hard_typed = field->is_hard_typed;
                field_copy->name = semantic_fork_strdup(fork, field->name);
                field_copy->type_name =
                    semantic_fork_strdup(fork, field->type_name);
                field_copy->array_type_name =
                    semantic_fork_strdup(fork, field->array_type_name);
                if ((field->name && !field_copy->name) ||
                    (field->type_name && !field_copy->type_name) ||
                    (field->array_type_name && !field_copy->array_type_name)) {
                    free(field_copy->name);
                    free(field_copy->type_name);
                    free(field_copy->array_type_name);
                    free(field_copy);
                    goto node_fail;
                }
                *field_tail = field_copy;
                field_tail = &field_copy->next;
            }
        }

        if (!semantic_fork_clone_function_effects(
                fork, source->allocation_alternatives,
                &copy->allocation_alternatives)) goto node_fail;

        origin_tail = &copy->borrow_origins;
        {
            const BorrowOrigin* origin;
            for (origin = source->borrow_origins; origin;
                 origin = origin->next) {
                BorrowOrigin* origin_copy = (BorrowOrigin*)semantic_callocate(
                    fork, 1u, sizeof(*origin_copy));
                if (!origin_copy) goto node_fail;
                origin_copy->borrower_identity = origin->borrower_identity;
                origin_copy->parent_identity = origin->parent_identity;
                origin_copy->kind = origin->kind;
                origin_copy->path = semantic_fork_strdup(fork, origin->path);
                if (origin->path && !origin_copy->path) {
                    free(origin_copy);
                    goto node_fail;
                }
                *origin_tail = origin_copy;
                origin_tail = &origin_copy->next;
            }
        }
        if (!source->borrow_origins && source->borrow_path) {
            copy->borrow_path = semantic_fork_strdup(fork, source->borrow_path);
            if (!copy->borrow_path) goto node_fail;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
        continue;

node_fail:
        copy->next = NULL;
        semantic_fork_slots_destroy(copy);
        goto fail;
    }

    /* Second pass: all cross-Slot links must resolve inside the fork. */
    {
        const Slot* original;
        Slot* copy;
        for (original = source_head, copy = head;
             original && copy; original = original->next, copy = copy->next) {
            const BorrowOrigin* original_origin;
            BorrowOrigin* copied_origin;
            if (original->borrowed_from) {
                copy->borrowed_from = semantic_fork_map_slot(
                    source_head, head, original->borrowed_from);
                if (!copy->borrowed_from) {
                    semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
                    goto fail;
                }
            }
            if (original->borrow_origin) {
                copy->borrow_origin = semantic_fork_map_slot(
                    source_head, head, original->borrow_origin);
                if (!copy->borrow_origin) {
                    semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
                    goto fail;
                }
            }
            for (original_origin = original->borrow_origins,
                 copied_origin = copy->borrow_origins;
                 original_origin && copied_origin;
                 original_origin = original_origin->next,
                 copied_origin = copied_origin->next) {
                if (original_origin->owner) {
                    copied_origin->owner = semantic_fork_map_slot(
                        source_head, head, original_origin->owner);
                    if (!copied_origin->owner) {
                        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
                        goto fail;
                    }
                }
            }
            if (copy->borrow_origins)
                copy->borrow_path = copy->borrow_origins->path;
        }
    }
    *output = head;
    return 1;
fail:
    semantic_fork_slots_destroy(head);
    return 0;
}

static void semantic_fork_thread_blocks_destroy(ThreadBlockEntry* entries) {
    while (entries) {
        ThreadBlockEntry* next = entries->next;
        ThreadBlockCapture* capture = entries->captures;
        while (capture) {
            ThreadBlockCapture* capture_next = capture->next;
            free(capture->name);
            free(capture->type_name);
            free(capture);
            capture = capture_next;
        }
        free(entries->name);
        free(entries);
        entries = next;
    }
}

static int semantic_fork_clone_thread_blocks(
    SemanticContext* fork, const ThreadBlockEntry* source,
    ThreadBlockEntry** output, ThreadBlockEntry** tail_output
) {
    ThreadBlockEntry* head = NULL;
    ThreadBlockEntry* tail = NULL;
    *output = NULL;
    *tail_output = NULL;
    for (; source; source = source->next) {
        ThreadBlockEntry* copy = (ThreadBlockEntry*)semantic_callocate(
            fork, 1u, sizeof(*copy));
        const ThreadBlockCapture* source_capture;
        ThreadBlockCapture** capture_tail;
        if (!copy) goto fail;
        copy->name = semantic_fork_strdup(fork, source->name);
        if (source->name && !copy->name) { free(copy); goto fail; }
        copy->declaration = source->declaration;
        copy->capture_base_depth = source->capture_base_depth;
        copy->capture_count = source->capture_count;
        capture_tail = &copy->captures;
        for (source_capture = source->captures; source_capture;
             source_capture = source_capture->next) {
            ThreadBlockCapture* capture = (ThreadBlockCapture*)semantic_callocate(
                fork, 1u, sizeof(*capture));
            if (!capture) {
                semantic_fork_thread_blocks_destroy(copy);
                goto fail;
            }
            capture->name = semantic_fork_strdup(fork, source_capture->name);
            capture->type_name =
                semantic_fork_strdup(fork, source_capture->type_name);
            if ((source_capture->name && !capture->name) ||
                (source_capture->type_name && !capture->type_name)) {
                free(capture->name);
                free(capture->type_name);
                free(capture);
                semantic_fork_thread_blocks_destroy(copy);
                goto fail;
            }
            capture->symbol_id = source_capture->symbol_id;
            capture->source_scope_id = source_capture->source_scope_id;
            capture->source_depth = source_capture->source_depth;
            capture->first_use = source_capture->first_use;
            capture->source_declaration = source_capture->source_declaration;
            *capture_tail = capture;
            capture_tail = &capture->next;
            copy->capture_tail = capture;
        }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
    }
    *output = head;
    *tail_output = tail;
    return 1;
fail:
    semantic_fork_thread_blocks_destroy(head);
    return 0;
}

static void semantic_fork_expression_types_destroy(SemanticTypeName* names) {
    while (names) {
        SemanticTypeName* next = names->next;
        free(names->name);
        free(names);
        names = next;
    }
}

static int semantic_fork_clone_expression_types(
    SemanticContext* fork, const SemanticTypeName* source,
    SemanticTypeName** output
) {
    SemanticTypeName* head = NULL;
    SemanticTypeName* tail = NULL;
    *output = NULL;
    for (; source; source = source->next) {
        SemanticTypeName* copy = (SemanticTypeName*)semantic_callocate(
            fork, 1u, sizeof(*copy));
        if (!copy) goto fail;
        copy->name = semantic_fork_strdup(fork, source->name);
        if (source->name && !copy->name) { free(copy); goto fail; }
        if (tail) tail->next = copy;
        else head = copy;
        tail = copy;
    }
    *output = head;
    return 1;
fail:
    semantic_fork_expression_types_destroy(head);
    return 0;
}

int semantic_context_fork(SemanticContext* source, SemanticContext* fork) {
    const ThreadBlockEntry* original_block;
    ThreadBlockEntry* copied_block;
    if (!source || !fork || source == fork) return 0;
    semantic_init(fork, source->filename, NULL);

    /* Immutable configuration and lexical state are copied; transient stack
       frames and externally-owned collectors/results are deliberately detached. */
    fork->current_depth = source->current_depth;
    fork->halted_function_depth = source->halted_function_depth;
    fork->loop_depth = source->loop_depth;
    fork->function_depth = source->function_depth;
    fork->current_func_return_type = source->current_func_return_type;
    fork->lang = source->lang;
    fork->diagnostic_stage_id = source->diagnostic_stage_id;
    fork->current_scope_id = source->current_scope_id;
    fork->current_group_owner = source->current_group_owner;
    fork->current_fast_exec_owner = source->current_fast_exec_owner;
    fork->current_method_receiver_type = source->current_method_receiver_type;
    fork->current_method_public_name = source->current_method_public_name;
    fork->current_method_receiver_type_id = source->current_method_receiver_type_id;
    fork->current_method_context = source->current_method_context;
    fork->current_method_is_object = source->current_method_is_object;
    fork->suppress_group_default_dispatch = source->suppress_group_default_dispatch;
    fork->thread_block_depth = source->thread_block_depth;
    fork->borrow_operand_depth = source->borrow_operand_depth;
    fork->assignment_target_depth = source->assignment_target_depth;
    fork->relocation_source_depth = source->relocation_source_depth;
    fork->allocation_write_target_depth = source->allocation_write_target_depth;
    fork->thread_capture_copy_depth = source->thread_capture_copy_depth;
    fork->next_borrow_identity = source->next_borrow_identity;
    fork->next_slot_identity = source->next_slot_identity;
    fork->next_allocation_identity = source->next_allocation_identity;
    fork->lambda_depth = source->lambda_depth;
    fork->lambda_capture_base_depth = source->lambda_capture_base_depth;
    fork->control_flow_terminated = source->control_flow_terminated;
    fork->active_lambda = source->active_lambda;
    fork->direct_lambda_call_target = source->direct_lambda_call_target;
    fork->ownership_transfer_source = source->ownership_transfer_source;
    fork->ownership_transfer_call = source->ownership_transfer_call;
    fork->validating_function_parameters = source->validating_function_parameters;
    fork->direct_self_call_seen = source->direct_self_call_seen;
    fork->is_speculative_fork = 1u;
    fork->import_environment = source->import_environment;
    fork->test_allocation_fail_at = source->test_allocation_fail_at;

    if (!semantic_fork_clone_slots(fork, source->head, &fork->head) ||
        !semantic_allocation_paths_clone(
            fork, source->allocation_paths, &fork->allocation_paths) ||
        !semantic_fork_clone_expression_types(
            fork, source->expression_type_names, &fork->expression_type_names) ||
        !semantic_fork_clone_thread_blocks(
            fork, source->thread_blocks, &fork->thread_blocks,
            &fork->thread_block_tail)) goto fail;

    /* The active method receiver type aliases its declaring Slot name. */
    {
        const Slot* original_slot;
        Slot* copied_slot;
        for (original_slot = source->head, copied_slot = fork->head;
             original_slot && copied_slot;
             original_slot = original_slot->next,
             copied_slot = copied_slot->next) {
            if (source->current_method_receiver_type == original_slot->name) {
                fork->current_method_receiver_type = copied_slot->name;
                break;
            }
        }
    }

    /* Rebind context strings that may point into the cloned intern pool. */
    {
        const SemanticTypeName* original_type;
        SemanticTypeName* copied_type;
        for (original_type = source->expression_type_names,
             copied_type = fork->expression_type_names;
             original_type && copied_type;
             original_type = original_type->next,
             copied_type = copied_type->next) {
            if (source->current_func_return_type == original_type->name)
                fork->current_func_return_type = copied_type->name;
            if (source->current_method_receiver_type == original_type->name)
                fork->current_method_receiver_type = copied_type->name;
        }
    }

    fork->current_function_slot = semantic_fork_map_slot(
        source->head, fork->head, source->current_function_slot);
    if (source->current_function_slot && !fork->current_function_slot) {
        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
        goto fail;
    }
    fork->assignment_borrow_guard_owner = semantic_fork_map_slot(
        source->head, fork->head, source->assignment_borrow_guard_owner);
    if (source->assignment_borrow_guard_owner &&
        !fork->assignment_borrow_guard_owner) {
        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
        goto fail;
    }
    fork->initializing_slot = semantic_fork_map_slot(
        source->head, fork->head, source->initializing_slot);
    if (source->initializing_slot && !fork->initializing_slot) {
        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
        goto fail;
    }

    for (original_block = source->thread_blocks,
         copied_block = fork->thread_blocks;
         original_block && copied_block;
         original_block = original_block->next,
         copied_block = copied_block->next) {
        if (original_block == source->active_thread_block)
            fork->active_thread_block = copied_block;
    }
    if (source->active_thread_block && !fork->active_thread_block) {
        semantic_set_result_error(fork, SEMANTIC_RESULT_INVALID_DATA);
        goto fail;
    }

    /* Durable SemanticResult annotations and diagnostics are never speculative. */
    fork->diagnostics = NULL;
    fork->node_id_resolver = NULL;
    fork->node_id_context = NULL;
    fork->result_enabled = 0u;
    fork->error_count = 0;
    fork->error_head = NULL;
    fork->error_tail = NULL;
    return 1;

fail:
    semantic_set_result_error(fork, SEMANTIC_RESULT_OUT_OF_MEMORY);
    semantic_context_fork_destroy(fork);
    return 0;
}

void semantic_context_fork_destroy(SemanticContext* fork) {
    if (!fork) return;
    /*
     * A fork owns its entire Slot chain, including Slots created while the
     * speculative body is being analyzed. Use the normal context destructor
     * so those late-created Slots and their borrow bindings are released too.
     * The source context is never linked into this private chain.
     */
    semantic_destroy(fork);
}

void semantic_destroy(SemanticContext* ctx) {
    if (!ctx) return;

    semantic_restore_ast_enum_variant_snapshots(ctx);
    semantic_clear_jump_references(ctx);
    Slot* current;
    semantic_release_all_allocations(ctx);
    /* Release all cross-Slot links before destroying any Slot. */
    for (current = ctx->head; current; current = current->next)
        semantic_release_borrow_binding(ctx, current);
    current = ctx->head;
    while (current) {
        Slot* next = current->next;
        destroy_slot(current);
        current = next;
    }
    ctx->head = NULL;

    SemanticTypeName* expression_type = ctx->expression_type_names;
    while (expression_type) {
        SemanticTypeName* next = expression_type->next;
        free(expression_type->name);
        free(expression_type);
        expression_type = next;
    }
    ctx->expression_type_names = NULL;

    ThreadBlockEntry* thread_block = ctx->thread_blocks;
    while (thread_block) {
        ThreadBlockEntry* next = thread_block->next;
        ThreadBlockCapture* capture = thread_block->captures;
        while (capture) {
            ThreadBlockCapture* capture_next = capture->next;
            free(capture->name);
            free(capture->type_name);
            free(capture);
            capture = capture_next;
        }
        free(thread_block->name);
        free(thread_block);
        thread_block = next;
    }
    ctx->thread_blocks = NULL;
    ctx->thread_block_tail = NULL;

    Error* err = ctx->error_head;
    while (err) {
        Error* next = err->next;
        free(err->filename);
        free(err->message);
        if (err->suggestion) free(err->suggestion);
        if (err->hint) free(err->hint);
        free(err);
        err = next;
    }
    ctx->error_head = NULL;
    ctx->error_tail = NULL;
    semantic_result_destroy(&ctx->result);
    ctx->result_enabled = 0u;
    ctx->import_environment = NULL;
    ctx->current_scope_id = 0u;
}