#ifndef OMNICORE_OIR_LOWERING_H
#define OMNICORE_OIR_LOWERING_H

#include "oir_semantic_ast_artifact.h"
#include "oir_module.h"
#include "oir_conversion_map.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Deliberately narrow source-level lowering slice:
 * one non-extern, parameterless function; scalar primitive locals and
 * assignments; multi-block if/elsif/else trees with terminating branches and
 * fallthrough joins for pre-existing locals. Differing incoming SSA values
 * use typed block parameters and edge arguments; unchanged locals retain
 * their existing SSA identity. Loop CFG, break/continue, calls and aggregate
 * lowering remain unsupported and fail closed.
 *
 * All arrays and output storage are caller-owned. AST, TYPES and ANNOTATIONS
 * views must be validated and remain alive; production callers should obtain
 * the complete view through oir_semantic_ast_artifact_open().
 */
typedef struct OirLoweringLocal {
    uint32_t symbol_id;
    uint32_t value_id;
} OirLoweringLocal;

typedef struct OirLoweringWorkspace {
    OirModuleType* types;
    uint32_t type_capacity;
    OirModuleFunction* functions;
    uint32_t function_capacity;
    OirModuleBlock* blocks;
    uint32_t block_capacity;
    OirModuleValue* values;
    uint32_t value_capacity;
    OirModuleInstruction* instructions;
    uint32_t instruction_capacity;
    /* Optional per-instruction AST origin IDs, indexed by instruction_id - 1. */
    uint32_t* instruction_ast_node_ids;
    uint32_t instruction_origin_capacity;
    /* Semantic type ID (1-based) -> OIR module type ID; zero means unsupported. */
    uint32_t* semantic_type_to_module_type_ids;
    uint32_t semantic_type_map_capacity;
    OirConversionMapRecord* conversion_map_records;
    uint32_t conversion_map_capacity;
    uint32_t conversion_map_count;
    OirModuleOperand* operands;
    uint32_t operand_capacity;
    uint8_t* strings;
    uint32_t string_capacity;
    OirLoweringLocal* locals;
    uint32_t local_capacity;
    /* Appended to preserve offsets of the pre-existing workspace members. */
    OirModuleRuntimeCheckObligation* runtime_check_obligations;
    uint32_t runtime_check_obligation_capacity;
    uint32_t runtime_check_obligation_count;
    /* OIR SSA join storage. Parameter type IDs share the block-parameter
       table order; edge arguments are emitted in terminator/slot/index order. */
    OirModuleBlockParameter* block_parameters;
    uint32_t block_parameter_capacity;
    uint32_t block_parameter_count;
    uint32_t* parameter_type_ids;
    uint32_t parameter_type_capacity;
    OirModuleEdgeArgument* edge_arguments;
    uint32_t edge_argument_capacity;
    uint32_t edge_argument_count;
} OirLoweringWorkspace;

/*
 * Scalar lowering supports integer/float/bool literals, recursively nested
 * scalar expressions, initialized local variables and reassignment as new
 * SSA versions. Structured if/elsif/else control flow emits multiple blocks;
 * branch-local environments are isolated. Fallthrough paths merge changed
 * pre-existing locals through OIR block parameters; locals unchanged on all
 * incoming paths keep their prior SSA values. No memory loads/stores are
 * emitted. Loop AST nodes, break/continue, calls and unsupported operators or
 * type combinations fail closed.
 */
OirStatus oir_lower_semantic_ast_return(
    const OirSemanticAstArtifactView* artifact,
    OirLoweringWorkspace* workspace,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written
);

OirStatus oir_lower_semantic_ast_literal_return(
    const OirSemanticAstArtifactView* artifact,
    OirLoweringWorkspace* workspace,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written
);

#ifdef __cplusplus
}
#endif

#endif
