#ifndef OCC_OIR_OPTIMIZER_SCCP_H
#define OCC_OIR_OPTIMIZER_SCCP_H

#include <stdint.h>
#include "oir_module.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum OirOptimizerSccpLatticeState {
    OIR_OPTIMIZER_SCCP_UNDEFINED = 0,
    OIR_OPTIMIZER_SCCP_CONSTANT = 1,
    OIR_OPTIMIZER_SCCP_OVERDEFINED = 2
} OirOptimizerSccpLatticeState;

/*
 * Invocation-local abstract value. CONSTANT is meaningful only together
 * with its exact OIR type ID; bits are an uninterpreted canonical payload.
 * Non-CONSTANT states must have zero type_id and bits.
 */
typedef struct OirOptimizerSccpLatticeValue {
    uint32_t type_id;
    uint64_t bits;
    uint8_t state;
    uint8_t reserved[11];
} OirOptimizerSccpLatticeValue;

void oir_optimizer_sccp_lattice_undefined(
    OirOptimizerSccpLatticeValue* out_value
);
void oir_optimizer_sccp_lattice_overdefined(
    OirOptimizerSccpLatticeValue* out_value
);
int oir_optimizer_sccp_lattice_constant(
    uint32_t type_id,
    uint64_t bits,
    OirOptimizerSccpLatticeValue* out_value
);

/*
 * Computes the least upper bound in UNDEFINED < CONSTANT < OVERDEFINED.
 * Different type IDs or different constant payloads merge to OVERDEFINED.
 * Returns zero for malformed input and leaves out_value unchanged.
 */
int oir_optimizer_sccp_lattice_merge(
    const OirOptimizerSccpLatticeValue* left,
    const OirOptimizerSccpLatticeValue* right,
    OirOptimizerSccpLatticeValue* out_value
);

typedef struct OirOptimizerSccpEdge {
    uint32_t terminator_instruction_id;
    uint32_t successor_index;
    uint32_t target_block_id;
    uint8_t executable;
    uint8_t reserved[3];
} OirOptimizerSccpEdge;

/*
 * Extracts CFG edges after validating the module with the shared CFG
 * analysis API. Edge identity is (terminator instruction ID, successor slot),
 * not (predecessor block, destination block); parallel edges stay distinct.
 * The returned array is caller-owned and must be released with destroy().
 */
OirStatus oir_optimizer_sccp_edges_create(
    const OirModuleView* module,
    OirOptimizerSccpEdge** out_edges,
    uint32_t* out_edge_count
);
void oir_optimizer_sccp_edges_destroy(OirOptimizerSccpEdge* edges);

/*
 * Merges one non-entry block parameter from executable incoming edges only.
 * lattice_values is indexed by one-based OIR value ID and must contain
 * module->value_count + 1 entries. Every executable incoming edge must carry
 * a complete, type-correct argument list for the destination block.
 */
OirStatus oir_optimizer_sccp_merge_block_parameter(
    const OirModuleView* module,
    const OirOptimizerSccpEdge* edges,
    uint32_t edge_count,
    uint32_t block_id,
    uint32_t parameter_index,
    const OirOptimizerSccpLatticeValue* lattice_values,
    uint32_t lattice_value_count,
    OirOptimizerSccpLatticeValue* out_value
);



/*
 * Evaluates one result-producing instruction using the initial conservative
 * SCCP allow-list. Unsupported known operations produce OVERDEFINED; malformed
 * or unknown OIR records fail closed and leave out_value unchanged.
 */
OirStatus oir_optimizer_sccp_evaluate_instruction(
    const OirModuleView* module,
    uint32_t instruction_id,
    const OirOptimizerSccpLatticeValue* lattice_values,
    uint32_t lattice_value_count,
    OirOptimizerSccpLatticeValue* out_value
);

/*
 * Deterministic invocation-local FIFO worklists. IDs are one-based. An item
 * may be queued at most once at a time, and may be queued again after pop.
 * Dequeue writes zero when the queue is empty.
 */
typedef struct OirOptimizerSccpWorklist OirOptimizerSccpWorklist;
OirStatus oir_optimizer_sccp_worklist_create(
    uint32_t block_count,
    uint32_t value_count,
    OirOptimizerSccpWorklist** out_worklist
);
void oir_optimizer_sccp_worklist_destroy(
    OirOptimizerSccpWorklist* worklist
);
OirStatus oir_optimizer_sccp_worklist_enqueue_block(
    OirOptimizerSccpWorklist* worklist,
    uint32_t block_id,
    uint32_t* out_newly_queued
);
OirStatus oir_optimizer_sccp_worklist_dequeue_block(
    OirOptimizerSccpWorklist* worklist,
    uint32_t* out_block_id
);
OirStatus oir_optimizer_sccp_worklist_enqueue_value(
    OirOptimizerSccpWorklist* worklist,
    uint32_t value_id,
    uint32_t* out_newly_queued
);
OirStatus oir_optimizer_sccp_worklist_dequeue_value(
    OirOptimizerSccpWorklist* worklist,
    uint32_t* out_value_id
);



typedef struct OirOptimizerSccpResult {
    /* lattice_values[0] is reserved; OIR value IDs are one-based. */
    OirOptimizerSccpLatticeValue* lattice_values;
    uint32_t value_count;
    OirOptimizerSccpEdge* edges;
    uint32_t edge_count;
} OirOptimizerSccpResult;

/*
 * Runs conservative sparse conditional constant propagation on an OIR_MODULE
 * view already accepted by the independent Verifier. The result owns its
 * arrays and must be released with result_destroy(). The input is never
 * modified. Every function entry is treated as externally callable.
 */
OirStatus oir_optimizer_sccp_run(
    const OirModuleView* module,
    OirOptimizerSccpResult* out_result
);

/*
 * Rebuilds an OIR_MODULE payload with only proven eligible scalar result
 * instructions replaced by typed constant producers. IDs, blocks, edge
 * arguments, runtime-check records and all other tables remain unchanged.
 * output must not overlap the input view's backing storage.
 */
OirStatus oir_optimizer_sccp_rewrite(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_rewritten_count
);

/* Pass 9: rewrites SCCP-proven boolean conditional branches to BRANCH.
 * Selected successor edge arguments are retained and renumbered to slot zero;
 * unselected edge arguments are removed. Runtime-check-linked branches are
 * not rewritten. All stable instruction/value/block IDs are preserved.
 */
OirStatus oir_optimizer_sccp_simplify_branches(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_simplified_count
);


/*
 * Pass 9: fold only conditional branches whose condition is a proven
 * constant boolean in the supplied SCCP result. Selected edge arguments are
 * retained and normalized to successor index zero; unselected arguments are
 * removed. All stable IDs and unrelated OIR tables are preserved.
 */
OirStatus oir_optimizer_sccp_simplify_constant_branches(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_rewritten_count
);

void oir_optimizer_sccp_result_destroy(OirOptimizerSccpResult* result);

/* Marks one exact edge executable. out_newly_marked is 1 only on transition. */
OirStatus oir_optimizer_sccp_edge_mark_executable(
    OirOptimizerSccpEdge* edges,
    uint32_t edge_count,
    uint32_t terminator_instruction_id,
    uint32_t successor_index,
    uint32_t* out_newly_marked
);

#ifdef __cplusplus
}
#endif

#endif
