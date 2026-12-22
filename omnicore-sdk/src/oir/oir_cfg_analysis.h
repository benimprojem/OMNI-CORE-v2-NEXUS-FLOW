#ifndef OMNICORE_OIR_CFG_ANALYSIS_H
#define OMNICORE_OIR_CFG_ANALYSIS_H

#include "oir_module.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_CFG_ANALYSIS_MAX_BLOCKS 8192u

typedef struct OirCfgAnalysisInput {
    uint32_t block_count;
    uint32_t function_count;
    size_t predecessor_words;
    const uint32_t* block_function; /* Indexed by block ID; element zero unused. */
    const uint32_t* entry_block;    /* Indexed by function ID; element zero unused. */
    const uint64_t* predecessors;  /* Row-major [block_count + 1][predecessor_words]. */
} OirCfgAnalysisInput;

typedef struct OirCfgAnalysis OirCfgAnalysis;

/* Builds immutable reachability/dominator facts from already structurally
   validated ownership and predecessor tables. The input remains caller-owned.
   On failure, *out_analysis is NULL and no partial object is published. */
OirStatus oir_cfg_analysis_create(const OirCfgAnalysisInput* input,
    OirCfgAnalysis** out_analysis);

/* Builds the same facts directly from an OIR_MODULE view. This performs
   bounded CFG/terminator extraction, not full OIR verification; callers must
   first obtain independent Verifier acceptance for optimization use. */
OirStatus oir_cfg_analysis_create_from_module(const OirModuleView* module,
    OirCfgAnalysis** out_analysis);

/* Releases all analysis-owned storage. NULL is accepted. */
void oir_cfg_analysis_destroy(OirCfgAnalysis* analysis);

/* Queries return OIR_STATUS_OK and write 0/1 on success. IDs are one-based. */
OirStatus oir_cfg_analysis_is_reachable(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_reachable);
OirStatus oir_cfg_analysis_block_dominates(const OirCfgAnalysis* analysis,
    uint32_t dominator_block_id, uint32_t block_id, uint32_t* out_dominates);
OirStatus oir_cfg_analysis_get_block_count(const OirCfgAnalysis* analysis,
    uint32_t* out_block_count);
OirStatus oir_cfg_analysis_get_block_function(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_function_id);
OirStatus oir_cfg_analysis_get_predecessor_count(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_count);
OirStatus oir_cfg_analysis_get_predecessor(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t predecessor_index, uint32_t* out_predecessor);
OirStatus oir_cfg_analysis_copy_predecessor_row(
    const OirCfgAnalysis* analysis, uint32_t block_id,
    uint64_t* out_words, size_t out_word_count);

#ifdef __cplusplus
}
#endif
#endif
