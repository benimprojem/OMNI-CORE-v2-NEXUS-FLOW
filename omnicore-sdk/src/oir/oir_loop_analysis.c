#include "oir_loop_analysis.h"

#include <stdlib.h>
#include <string.h>

typedef struct OirNaturalLoop {
    uint32_t function_id;
    uint32_t header_block_id;
    uint32_t latch_count;
    uint8_t has_external_entry;
    uint32_t* latches;
    uint64_t* members;
} OirNaturalLoop;

struct OirLoopAnalysis {
    uint32_t block_count;
    uint32_t loop_count;
    size_t words;
    const OirCfgAnalysis* cfg;
    OirNaturalLoop* loops;
};

static int loop_bit_get(const uint64_t* words, uint32_t block_id) {
    return (int)((words[block_id >> 6] >> (block_id & 63u)) & UINT64_C(1));
}

static void loop_bit_set(uint64_t* words, uint32_t block_id) {
    words[block_id >> 6] |= UINT64_C(1) << (block_id & 63u);
}

static void loop_slot_clear(OirNaturalLoop* loop) {
    if (!loop) return;
    free(loop->latches);
    free(loop->members);
    memset(loop, 0, sizeof(*loop));
}

void oir_loop_analysis_destroy(OirLoopAnalysis* analysis) {
    uint32_t i;
    if (!analysis) return;
    for (i = 0u; i < analysis->loop_count; ++i)
        loop_slot_clear(&analysis->loops[i]);
    free(analysis->loops);
    free(analysis);
}

OirStatus oir_loop_analysis_create(const OirCfgAnalysis* cfg,
    OirLoopAnalysis** out_analysis) {
    OirLoopAnalysis* result = NULL;
    uint64_t* predecessor_row = NULL;
    uint32_t* worklist = NULL;
    uint32_t block_count = 0u;
    uint32_t header;
    OirStatus status;

    if (out_analysis) *out_analysis = NULL;
    if (!cfg || !out_analysis) return OIR_STATUS_INVALID_ARGUMENT;
    status = oir_cfg_analysis_get_block_count(cfg, &block_count);
    if (status != OIR_STATUS_OK || block_count == 0u ||
        block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS)
        return OIR_STATUS_INVALID_ARGUMENT;

    result = (OirLoopAnalysis*)calloc(1u, sizeof(*result));
    if (!result) return OIR_STATUS_OUT_OF_MEMORY;
    result->block_count = block_count;
    result->words = ((size_t)block_count + 1u + 63u) / 64u;
    result->cfg = cfg;
    if (result->words > SIZE_MAX / sizeof(uint64_t) ||
        (size_t)block_count > SIZE_MAX / sizeof(uint32_t) ||
        (size_t)block_count > SIZE_MAX / sizeof(OirNaturalLoop)) {
        oir_loop_analysis_destroy(result);
        return OIR_STATUS_OVERFLOW;
    }
    result->loops = (OirNaturalLoop*)calloc(block_count,
        sizeof(OirNaturalLoop));
    predecessor_row = (uint64_t*)malloc(result->words * sizeof(uint64_t));
    worklist = (uint32_t*)malloc((size_t)block_count * sizeof(uint32_t));
    if (!result->loops || !predecessor_row || !worklist) {
        free(predecessor_row);
        free(worklist);
        oir_loop_analysis_destroy(result);
        return OIR_STATUS_OUT_OF_MEMORY;
    }

    for (header = 1u; header <= block_count; ++header) {
        OirNaturalLoop candidate;
        uint32_t header_reachable = 0u;
        uint32_t function_id = 0u;
        uint32_t word_index;
        uint32_t work_head = 0u, work_tail = 0u;
        memset(&candidate, 0, sizeof(candidate));

        status = oir_cfg_analysis_is_reachable(cfg, header,
            &header_reachable);
        if (status != OIR_STATUS_OK) goto fail;
        if (!header_reachable) continue;
        status = oir_cfg_analysis_get_block_function(cfg, header,
            &function_id);
        if (status != OIR_STATUS_OK) goto fail;
        if (function_id == 0u) {
            status = OIR_STATUS_INVALID_ARGUMENT;
            goto fail;
        }
        status = oir_cfg_analysis_copy_predecessor_row(cfg, header,
            predecessor_row, result->words);
        if (status != OIR_STATUS_OK) goto fail;

        candidate.latches = (uint32_t*)malloc(
            (size_t)block_count * sizeof(uint32_t));
        if (!candidate.latches) {
            status = OIR_STATUS_OUT_OF_MEMORY;
            goto fail;
        }
        candidate.function_id = function_id;
        candidate.header_block_id = header;

        /* Every reachable predecessor dominated by the header is a latch. */
        for (word_index = 0u; word_index < result->words; ++word_index) {
            uint64_t bits = predecessor_row[word_index];
            uint32_t bit;
            for (bit = 0u; bit < 64u; ++bit) {
                uint32_t latch = word_index * 64u + bit;
                uint32_t reachable = 0u, dominates = 0u;
                if ((bits & (UINT64_C(1) << bit)) == 0u ||
                    latch == 0u || latch > block_count)
                    continue;
                status = oir_cfg_analysis_is_reachable(cfg, latch,
                    &reachable);
                if (status != OIR_STATUS_OK) {
                    loop_slot_clear(&candidate);
                    goto fail;
                }
                if (!reachable) continue;
                status = oir_cfg_analysis_block_dominates(cfg, header,
                    latch, &dominates);
                if (status != OIR_STATUS_OK) {
                    loop_slot_clear(&candidate);
                    goto fail;
                }
                if (dominates)
                    candidate.latches[candidate.latch_count++] = latch;
            }
        }
        if (candidate.latch_count == 0u) {
            loop_slot_clear(&candidate);
            continue;
        }

        candidate.members = (uint64_t*)calloc(result->words,
            sizeof(uint64_t));
        if (!candidate.members) {
            loop_slot_clear(&candidate);
            status = OIR_STATUS_OUT_OF_MEMORY;
            goto fail;
        }
        loop_bit_set(candidate.members, header);

        /* Seed all latches, then walk predecessors in stable block-ID order. */
        {
            uint32_t i;
            for (i = 0u; i < candidate.latch_count; ++i) {
                uint32_t latch = candidate.latches[i];
                if (!loop_bit_get(candidate.members, latch)) {
                    loop_bit_set(candidate.members, latch);
                    if (latch != header)
                        worklist[work_tail++] = latch;
                }
            }
        }

        while (work_head < work_tail) {
            uint32_t current = worklist[work_head++];
            status = oir_cfg_analysis_copy_predecessor_row(cfg, current,
                predecessor_row, result->words);
            if (status != OIR_STATUS_OK) {
                loop_slot_clear(&candidate);
                goto fail;
            }
            for (word_index = 0u; word_index < result->words; ++word_index) {
                uint64_t bits = predecessor_row[word_index];
                uint32_t bit;
                for (bit = 0u; bit < 64u; ++bit) {
                    uint32_t predecessor = word_index * 64u + bit;
                    uint32_t pred_function = 0u;
                    uint32_t reachable = 0u, dominates = 0u;
                    if ((bits & (UINT64_C(1) << bit)) == 0u ||
                        predecessor == 0u || predecessor > block_count ||
                        loop_bit_get(candidate.members, predecessor))
                        continue;
                    status = oir_cfg_analysis_get_block_function(cfg,
                        predecessor, &pred_function);
                    if (status != OIR_STATUS_OK) {
                        loop_slot_clear(&candidate);
                        goto fail;
                    }
                    if (pred_function != function_id) continue;
                    status = oir_cfg_analysis_is_reachable(cfg, predecessor,
                        &reachable);
                    if (status != OIR_STATUS_OK) {
                        loop_slot_clear(&candidate);
                        goto fail;
                    }
                    if (!reachable) continue;
                    status = oir_cfg_analysis_block_dominates(cfg, header,
                        predecessor, &dominates);
                    if (status != OIR_STATUS_OK) {
                        loop_slot_clear(&candidate);
                        goto fail;
                    }
                    if (!dominates) {
                        if (current != header)
                            candidate.has_external_entry = 1u;
                        continue;
                    }
                    loop_bit_set(candidate.members, predecessor);
                    if (predecessor != header)
                        worklist[work_tail++] = predecessor;
                }
            }
        }

        result->loops[result->loop_count++] = candidate;
    }

    free(predecessor_row);
    free(worklist);
    *out_analysis = result;
    return OIR_STATUS_OK;

fail:
    free(predecessor_row);
    free(worklist);
    oir_loop_analysis_destroy(result);
    return status;
}

OirStatus oir_loop_analysis_get_loop_count(const OirLoopAnalysis* analysis,
    uint32_t* out_count) {
    if (!analysis || !out_count) return OIR_STATUS_INVALID_ARGUMENT;
    *out_count = analysis->loop_count;
    return OIR_STATUS_OK;
}

OirStatus oir_loop_analysis_get_loop(const OirLoopAnalysis* analysis,
    uint32_t loop_index, OirLoopInfo* out_info) {
    const OirNaturalLoop* loop;
    if (!analysis || !out_info || loop_index >= analysis->loop_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    loop = &analysis->loops[loop_index];
    out_info->function_id = loop->function_id;
    out_info->header_block_id = loop->header_block_id;
    out_info->latch_count = loop->latch_count;
    return OIR_STATUS_OK;
}

OirStatus oir_loop_analysis_get_latch(const OirLoopAnalysis* analysis,
    uint32_t loop_index, uint32_t latch_index, uint32_t* out_latch_block_id) {
    if (!analysis || !out_latch_block_id ||
        loop_index >= analysis->loop_count ||
        latch_index >= analysis->loops[loop_index].latch_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_latch_block_id = analysis->loops[loop_index].latches[latch_index];
    return OIR_STATUS_OK;
}

OirStatus oir_loop_analysis_contains(const OirLoopAnalysis* analysis,
    uint32_t loop_index, uint32_t block_id, uint32_t* out_contains) {
    if (!analysis || !out_contains || loop_index >= analysis->loop_count ||
        block_id == 0u || block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_contains = loop_bit_get(analysis->loops[loop_index].members,
        block_id) ? 1u : 0u;
    return OIR_STATUS_OK;
}

OirStatus oir_loop_analysis_get_preheader(const OirLoopAnalysis* analysis,
    const OirCfgAnalysis* cfg, uint32_t loop_index,
    uint32_t* out_preheader_block_id) {
    const OirNaturalLoop* loop;
    uint64_t* row = NULL;
    uint32_t block_count, predecessor, outside_count = 0u;
    uint32_t preheader = 0u, function_id = 0u;
    uint32_t dominates = 0u, reachable = 0u;
    OirStatus status;

    if (out_preheader_block_id) *out_preheader_block_id = 0u;
    if (!analysis || !cfg || !out_preheader_block_id ||
        loop_index >= analysis->loop_count || cfg != analysis->cfg)
        return OIR_STATUS_INVALID_ARGUMENT;
    loop = &analysis->loops[loop_index];
    if (loop->has_external_entry) return OIR_STATUS_OK;
    if (oir_cfg_analysis_get_block_count(cfg, &block_count) != OIR_STATUS_OK ||
        block_count != analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;

    row = (uint64_t*)malloc(analysis->words * sizeof(uint64_t));
    if (!row) return OIR_STATUS_OUT_OF_MEMORY;
    status = oir_cfg_analysis_copy_predecessor_row(cfg,
        loop->header_block_id, row, analysis->words);
    if (status != OIR_STATUS_OK) {
        free(row);
        return status;
    }
    for (predecessor = 1u; predecessor <= block_count; ++predecessor) {
        uint32_t member = 0u;
        if (!loop_bit_get(row, predecessor)) continue;
        status = oir_loop_analysis_contains(analysis, loop_index,
            predecessor, &member);
        if (status != OIR_STATUS_OK) {
            free(row);
            return status;
        }
        if (!member) {
            ++outside_count;
            preheader = predecessor;
        }
    }
    if (outside_count != 1u) {
        free(row);
        return OIR_STATUS_OK;
    }

    if (oir_cfg_analysis_get_block_function(cfg, preheader, &function_id) !=
            OIR_STATUS_OK || function_id != loop->function_id ||
        oir_cfg_analysis_is_reachable(cfg, preheader, &reachable) !=
            OIR_STATUS_OK || !reachable ||
        oir_cfg_analysis_block_dominates(cfg, preheader,
            loop->header_block_id, &dominates) != OIR_STATUS_OK || !dominates) {
        free(row);
        return OIR_STATUS_OK;
    }

    /* Reverse adjacency lets us count the preheader's distinct successors
       without repeated O(B)-cost predecessor enumeration. */
    {
        uint32_t successor, successor_count = 0u;
        for (successor = 1u; successor <= block_count; ++successor) {
            status = oir_cfg_analysis_copy_predecessor_row(cfg, successor,
                row, analysis->words);
            if (status != OIR_STATUS_OK) {
                free(row);
                return status;
            }
            if (loop_bit_get(row, preheader)) {
                ++successor_count;
                if (successor != loop->header_block_id) {
                    free(row);
                    return OIR_STATUS_OK;
                }
            }
        }
        if (successor_count != 1u) {
            free(row);
            return OIR_STATUS_OK;
        }
    }
    free(row);
    *out_preheader_block_id = preheader;
    return OIR_STATUS_OK;
}

OirStatus oir_loop_analysis_has_external_entry(
    const OirLoopAnalysis* analysis, uint32_t loop_index,
    uint32_t* out_has_external_entry) {
    if (!analysis || !out_has_external_entry ||
        loop_index >= analysis->loop_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_has_external_entry =
        analysis->loops[loop_index].has_external_entry ? 1u : 0u;
    return OIR_STATUS_OK;
}
