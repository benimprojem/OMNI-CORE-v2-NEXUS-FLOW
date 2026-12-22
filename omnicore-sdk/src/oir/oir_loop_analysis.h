#ifndef OMNICORE_OIR_LOOP_ANALYSIS_H
#define OMNICORE_OIR_LOOP_ANALYSIS_H

#include "oir_cfg_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OirLoopAnalysis OirLoopAnalysis;

typedef struct OirLoopInfo {
    uint32_t function_id;
    uint32_t header_block_id;
    uint32_t latch_count;
} OirLoopInfo;

/* Builds deterministic natural-loop membership from an immutable, validated
 * CFG analysis. One loop is emitted per header; multiple latches for that
 * header are merged. Only reachable backedges whose header dominates the
 * latch are considered. */
OirStatus oir_loop_analysis_create(const OirCfgAnalysis* cfg,
    OirLoopAnalysis** out_analysis);

void oir_loop_analysis_destroy(OirLoopAnalysis* analysis);

OirStatus oir_loop_analysis_get_loop_count(const OirLoopAnalysis* analysis,
    uint32_t* out_count);

/* loop_index is zero-based; loops are ordered by ascending header block ID. */
OirStatus oir_loop_analysis_get_loop(const OirLoopAnalysis* analysis,
    uint32_t loop_index, OirLoopInfo* out_info);

OirStatus oir_loop_analysis_get_latch(const OirLoopAnalysis* analysis,
    uint32_t loop_index, uint32_t latch_index, uint32_t* out_latch_block_id);

OirStatus oir_loop_analysis_contains(const OirLoopAnalysis* analysis,
    uint32_t loop_index, uint32_t block_id, uint32_t* out_contains);

/* Returns OIR_STATUS_OK with preheader_block_id=0 when the loop does not
 * have exactly one reachable outside predecessor that dominates the header
 * and has the header as its sole CFG successor. This is a CFG prerequisite;
 * callers must still validate the actual terminator opcode before moving code. */
OirStatus oir_loop_analysis_get_preheader(const OirLoopAnalysis* analysis,
    const OirCfgAnalysis* cfg, uint32_t loop_index,
    uint32_t* out_preheader_block_id);
OirStatus oir_loop_analysis_has_external_entry(
    const OirLoopAnalysis* analysis, uint32_t loop_index,
    uint32_t* out_has_external_entry);

#ifdef __cplusplus
}
#endif
#endif
