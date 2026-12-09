#ifndef OCC_SEMANTIC_H
#define OCC_SEMANTIC_H

#include "ast.h"
#include "semantic_result.h"

typedef enum {
    SLOT_VAR,
    SLOT_FUNC,
    SLOT_STRUCT,
    SLOT_UNION,
    SLOT_ENUM,
    SLOT_NEWTYPE,
    SLOT_LABEL,
    SLOT_GROUP
} SlotKind;

typedef struct FieldInfo {
    char* name;
    char* type_name;
    char* array_type_name; /* Encoded inline-array shape, independent of nominal element type. */
    int is_const;
    int is_hard_typed;
    struct FieldInfo* next;
} FieldInfo;

// Masa (Slot) - Sembol Tablosu Kaydı
typedef struct Slot Slot;

typedef enum SemanticMemoryDomain {
    SEMANTIC_MEMORY_DOMAIN_NONE = 0,
    SEMANTIC_MEMORY_DOMAIN_AREA = 1,
    SEMANTIC_MEMORY_DOMAIN_ZONE = 2
} SemanticMemoryDomain;

typedef struct ActiveAllocation {
    uint64_t identity;
    const ASTNode* origin; /* Allocation expression identity; never a numeric address. */
    uint32_t function_depth;
    uint32_t scope_depth;
    struct ActiveAllocation* next;
    uint8_t memory_domain; /* Appended for layout compatibility; logical request, not physical placement. */
} ActiveAllocation;

typedef struct ReleasedAllocation {
    uint64_t identity;
    const ASTNode* origin; /* Source span of the free() that released this generation. */
    uint32_t function_depth;
    uint32_t allocation_scope_depth;
    struct ReleasedAllocation* next;
} ReleasedAllocation;

/* Each node represents one concrete feasible control-flow path. */
typedef struct AllocationPathState {
    ActiveAllocation* allocations;
    ReleasedAllocation* releases; /* Path-local release history for loop back-edge validation. */
    struct AllocationPathState* next;
} AllocationPathState;

typedef struct BorrowOrigin {
    Slot* owner;             /* Non-owning storage-owner reference. */
    uint64_t borrower_identity; /* Stable identity of the binding that owns this origin. */
    uint64_t parent_identity;   /* Immediate parent borrow identity; zero for direct borrows. */
    char* path;              /* Owned projection path relative to storage owner. */
    uint8_t kind;            /* 1 shared, 2 exclusive mutable. */
    struct BorrowOrigin* next;
} BorrowOrigin;

typedef struct SemanticFunctionAllocationEffect {
    uint64_t target_slot_identity; /* Stable SemanticContext-local identity of the outer binding. */
    const ASTNode* free_origin; /* Borrowed source location of the free operation. */
    struct SemanticFunctionAllocationEffect* next;
} SemanticFunctionAllocationEffect;

/* One correlated set of releases observed on a single feasible function exit. */
typedef struct SemanticFunctionAllocationAlternative {
    SemanticFunctionAllocationEffect* effects;
    struct SemanticFunctionAllocationAlternative* next;
} SemanticFunctionAllocationAlternative;

struct Slot {
    char* name;
    SlotKind kind;
    int is_const;
    int is_moved;          /* Ownership transferred by TOKEN_RELOCATE. */
    ASTNode* relocation_origin; /* Original transfer site for an unused-destination warning. */
    uint8_t relocation_used; /* Set only by a successful value read, never by a write target. */
    uint32_t shared_borrow_count;
    uint8_t mutable_borrow_active;
    uint8_t borrow_kind;    /* 0 none, 1 shared, 2 exclusive. */
    uint8_t is_parameter;   /* Function parameter storage; may carry a returned reference. */
    uint8_t is_initialized; /* Definite initialization state for pointer/reference/callback bindings. */
    uint8_t is_nullable;    /* Binding may currently contain null (pointer/callback values). */
    uint64_t borrow_identity; /* Stable for this Slot across rebinding and branch snapshots. */
    uint64_t allocation_identity; /* Allocation provenance; zero means no tracked allocation. */
    uint8_t allocation_is_base; /* True only for the allocation's releasable base handle/address. */
    uint64_t borrow_suspended_by_identity; /* Active exclusive child; zero when accessible. */
    BorrowOrigin* borrow_origins; /* Conservative set of possible active borrow origins. */
    struct Slot* borrowed_from; /* Compatibility view of the first origin during migration. */
    struct Slot* borrow_origin; /* Non-owning parameter/global anchor for untracked reference provenance. */
    char* borrow_path;       /* Projection path relative to borrowed_from. */
    int depth; // Scope derinliği
    uint32_t function_depth; /* Owning execution frame; relocation may transfer it. */
    char* type_name;      // Değişken tipi, Fonksiyon dönüş tipi veya NewType hedefi
    ASTNode* declaration_node; // Non-owning AST declaration for signature validation
    ASTNode* callable_declaration; // Known callback target; non-owning AST reference
    int param_count;      // Fixed function parameter count
    int required_param_count; // Parameters before the trailing default-value suffix
    int is_variadic;       // Final AST_VARIADIC_PARAM permits additional arguments
    char** param_types;   // Fonksiyon parametre tipleri
    FieldInfo* fields;    // Struct alanları veya Enum varyantları
    int is_packed;        // Struct packed durumu
    uint32_t symbol_id;
    uint64_t semantic_identity; /* Stable Slot identity even when durable result symbols are disabled. */
    uint32_t scope_id;
    const ASTNode* group_owner; /* Non-owning Group declaration that owns private nominal types. */
    const ASTNode* fast_exec_owner; /* Non-owning FASTEXEC block that owns ASM labels. */
    uint32_t type_id;
    SemanticFunctionAllocationAlternative* allocation_alternatives; /* Correlated interprocedural free-effect paths. */
    uint8_t has_borrowed_closure_capture; /* This closure keeps one or more outer shared borrows alive. */
    struct Slot* next;
    /* Appended to preserve existing Slot field offsets. */
    uint8_t fork_owned; /* Internal marker: this Slot belongs to a speculative SemanticContext fork. */
};

struct OccSemanticImportEnvironment; /* Borrowed, immutable import catalog. */

typedef uint32_t (*SemanticNodeIdResolver)(
    void* user_context, const ASTNode* node
);

typedef struct SemanticTypeName {
    char* name;
    struct SemanticTypeName* next;
} SemanticTypeName;

typedef struct ThreadBlockCapture {
    char* name;
    char* type_name;
    uint32_t symbol_id;
    uint32_t source_scope_id;
    uint32_t source_depth;
    ASTNode* first_use; /* Borrowed from the AST. */
    ASTNode* source_declaration; /* Borrowed from the AST. */
    struct ThreadBlockCapture* next;
} ThreadBlockCapture;

typedef struct ThreadBlockEntry {
    char* name;
    ASTNode* declaration; /* Borrowed from the AST; owned by the Parser/AST. */
    uint32_t capture_base_depth;
    ThreadBlockCapture* captures;
    ThreadBlockCapture* capture_tail;
    size_t capture_count;
    struct ThreadBlockEntry* next;
} ThreadBlockEntry;

/* Speculative passes restore semantic writes to borrowed AST enum nodes. */
typedef struct SemanticAstEnumVariantSnapshot {
    ASTEnumVariant* variant;
    int64_t discriminant_value;
    uint8_t has_resolved_discriminant;
    struct SemanticAstEnumVariantSnapshot* next;
} SemanticAstEnumVariantSnapshot;

typedef struct SemanticLoopControlFrame SemanticLoopControlFrame;
typedef struct SemanticFunctionExitFrame SemanticFunctionExitFrame;
typedef struct SemanticJumpReference {
    const char* label_name; /* Borrowed from the current function AST. */
    ASTNode* node;          /* AST_NEXUS_LABEL or AST_NEXUS_JUMP. */
    uint8_t is_label;
    struct SemanticJumpReference* next;
} SemanticJumpReference;

typedef struct {
    Slot* head;
    const char* filename;
    int error_count;
    Error* error_head;
    Error* error_tail;
    int current_depth;
    /* Scope depth at which Halt terminates statement traversal; UINT32_MAX means active. */
    uint32_t halted_function_depth;
    unsigned int loop_depth;
    unsigned int function_depth;
    Slot* current_function_slot; /* Function whose body is being analyzed for interprocedural effects. */
    const char* current_func_return_type;
    Language lang;
    /* Optional job-owned collector shared with the parser stage. */
    OccDiagnosticCollector* diagnostics;
    uint32_t diagnostic_stage_id;

    /* Durable result is populated only when a stable AST node resolver is attached. */
    SemanticResult result;
    SemanticResultStatus result_status;
    uint32_t current_scope_id;
    const ASTNode* current_group_owner; /* Active lexical Group; NULL outside a Group. */
    const ASTNode* current_fast_exec_owner; /* Active FASTEXEC lexical scope. */
    const char* current_method_receiver_type;
    const char* current_method_public_name;
    uint32_t current_method_receiver_type_id;
    uint8_t current_method_context;
    uint8_t current_method_is_object;
    uint8_t suppress_group_default_dispatch;
    SemanticNodeIdResolver node_id_resolver;
    void* node_id_context;
    /* Borrowed from the stage/job; valid only until semantic_check completes. */
    const struct OccSemanticImportEnvironment* import_environment;
    uint8_t result_enabled;
    /* Non-zero while validating a thread payload; nested payloads are invalid. */
    uint8_t thread_block_depth;
    /* Borrow-expression operands are not ordinary owner reads. */
    uint32_t borrow_operand_depth;
    /* Assignment targets are writes; do not diagnose their identifier walk as a read. */
    uint32_t assignment_target_depth;
    uint32_t relocation_source_depth; /* A move source is not a value consumption. */
    uint32_t allocation_write_target_depth; /* Suppresses stale read only for direct rebinding targets. */
    /* Avoid a duplicate read diagnostic when the same borrowed owner is also the assignment target. */
    Slot* assignment_borrow_guard_owner;
    /* The declaration currently being initialized is not visible in its own initializer. */
    Slot* initializing_slot;
    /* Registry of complete named payloads available to spawn() calls. */
    /* Expression-derived reference type spellings live until semantic_destroy. */
    SemanticTypeName* expression_type_names;
    ThreadBlockEntry* thread_blocks;
    ThreadBlockEntry* thread_block_tail;
    ThreadBlockEntry* active_thread_block;
    uint32_t thread_capture_copy_depth;
    uint64_t next_borrow_identity; /* Monotonic SemanticContext-local borrow identity source. */
    uint64_t next_slot_identity; /* Monotonic identity source for live Semantic Slots. */
    AllocationPathState* allocation_paths; /* Independent feasible allocation states. */
    uint64_t next_allocation_identity; /* Monotonic; overflow must fail closed. */

    /* Deterministic allocation-failure injection for semantic tests; zero disables. */
    uint32_t test_allocation_fail_at;
    uint32_t test_allocation_attempts;

    /* Appended to preserve offsets of the existing SemanticContext ABI fields. */
    uint32_t lambda_depth;
    uint32_t lambda_capture_base_depth;
    SemanticLoopControlFrame* active_loop;
    uint8_t control_flow_terminated;
    SemanticFunctionExitFrame* active_function_exit;
    const ASTLambda* active_lambda; /* Appended: current closure for explicit outer-binding checks. */
    const ASTLambda* direct_lambda_call_target; /* Only this non-escaping lambda may borrow captures. */
    const ASTNode* ownership_transfer_source; /* Single explicit -> source authorized for an owning area/zone parameter. */
    const ASTNode* ownership_transfer_call; /* Exact direct call node authorized by the current -> flow. */
    const ASTNode* validating_function_parameters; /* Exact parameter list allowed to carry area/zone annotations. */
    /* Appended speculative-analysis controls; preserve prior SemanticContext offsets. */
    uint8_t direct_self_call_seen;
    uint8_t is_speculative_fork;
    SemanticAstEnumVariantSnapshot* ast_enum_variant_snapshots;
    /* Function-local label/jump inventory; nested functions temporarily replace it. */
    SemanticJumpReference* active_jump_references;
} SemanticContext;

OCC_API void semantic_init(SemanticContext* ctx, const char* filename, const char* lang_file_path);
OCC_API void semantic_attach_diagnostics(
    SemanticContext* ctx, OccDiagnosticCollector* collector, uint32_t stage_id
);
OCC_API void semantic_attach_import_environment(
    SemanticContext* ctx,
    const struct OccSemanticImportEnvironment* environment
);
OCC_API void semantic_attach_node_id_resolver(
    SemanticContext* ctx, SemanticNodeIdResolver resolver, void* user_context
);
OCC_API SemanticResultStatus semantic_finalize_result(
    SemanticContext* ctx, uint32_t ast_node_count
);
OCC_API void semantic_check(SemanticContext* ctx, ASTNode* node);
OCC_API void semantic_print_errors(SemanticContext* ctx);
OCC_API void semantic_destroy(SemanticContext* ctx);
/* Creates an isolated speculative context in an uninitialized/destroyed destination; AST/import data remains borrowed. */
OCC_API int semantic_context_fork(SemanticContext* source, SemanticContext* fork);
OCC_API void semantic_context_fork_destroy(SemanticContext* fork);
OCC_API void semantic_test_fail_allocation_at(
    SemanticContext* ctx, uint32_t allocation_index
);
OCC_API uint32_t semantic_test_get_allocation_attempts(
    const SemanticContext* ctx
);


#endif // OCC_SEMANTIC_H