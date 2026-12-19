#include "oir_cfg_analysis.h"

#include <stdlib.h>
#include <string.h>

struct OirCfgAnalysis {
    uint32_t block_count;
    size_t words;
    uint8_t* reachable;
    uint64_t* dominators;
};

static int cfg_bit_get(const uint64_t* row, uint32_t id) {
    return (int)((row[id >> 6] >> (id & 63u)) & UINT64_C(1));
}
static void cfg_bit_set(uint64_t* row, uint32_t id) {
    row[id >> 6] |= UINT64_C(1) << (id & 63u);
}

OirStatus oir_cfg_analysis_create(const OirCfgAnalysisInput* input,
    OirCfgAnalysis** out_analysis) {
    OirCfgAnalysis* result = NULL;
    uint64_t* temp = NULL;
    size_t matrix_rows, matrix_words, bytes;
    uint32_t f, b, j;
    int changed;

    if (out_analysis) *out_analysis = NULL;
    if (!input || !out_analysis || !input->block_function ||
        !input->entry_block || !input->predecessors ||
        input->block_count == 0u ||
        input->block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS ||
        input->function_count == 0u ||
        input->predecessor_words !=
            ((size_t)input->block_count + 1u + 63u) / 64u)
        return OIR_STATUS_INVALID_ARGUMENT;

    matrix_rows = (size_t)input->block_count + 1u;
    if (matrix_rows > SIZE_MAX / input->predecessor_words)
        return OIR_STATUS_INVALID_ARGUMENT;
    matrix_words = matrix_rows * input->predecessor_words;
    if (matrix_words > SIZE_MAX / sizeof(uint64_t) ||
        matrix_rows > SIZE_MAX / sizeof(uint8_t))
        return OIR_STATUS_INVALID_ARGUMENT;
    bytes = matrix_words * sizeof(uint64_t);

    for (f = 1u; f <= input->function_count; ++f) {
        if (input->entry_block[f] == 0u ||
            input->entry_block[f] > input->block_count ||
            input->block_function[input->entry_block[f]] != f)
            return OIR_STATUS_INVALID_ARGUMENT;
    }
    for (b = 1u; b <= input->block_count; ++b) {
        if (input->block_function[b] == 0u ||
            input->block_function[b] > input->function_count)
            return OIR_STATUS_INVALID_ARGUMENT;
        for (j = 1u; j <= input->block_count; ++j) {
            const uint64_t* row = input->predecessors +
                (size_t)b * input->predecessor_words;
            if (cfg_bit_get(row, j) &&
                input->block_function[j] != input->block_function[b])
                return OIR_STATUS_INVALID_ARGUMENT;
        }
    }

    result = (OirCfgAnalysis*)calloc(1u, sizeof(*result));
    if (!result) return OIR_STATUS_OUT_OF_MEMORY;
    result->block_count = input->block_count;
    result->words = input->predecessor_words;
    result->reachable = (uint8_t*)calloc(matrix_rows, sizeof(uint8_t));
    result->dominators = (uint64_t*)calloc(matrix_words, sizeof(uint64_t));
    temp = (uint64_t*)malloc(result->words * sizeof(uint64_t));
    if (!result->reachable || !result->dominators || !temp) {
        free(temp);
        oir_cfg_analysis_destroy(result);
        return OIR_STATUS_OUT_OF_MEMORY;
    }

    for (f = 1u; f <= input->function_count; ++f) {
        uint32_t entry = input->entry_block[f];
        result->reachable[entry] = 1u;
        changed = 1;
        while (changed) {
            changed = 0;
            for (b = 1u; b <= input->block_count; ++b) {
                const uint64_t* pred_row;
                if (input->block_function[b] != f || result->reachable[b])
                    continue;
                pred_row = input->predecessors +
                    (size_t)b * result->words;
                for (j = 1u; j <= input->block_count; ++j) {
                    if (input->block_function[j] == f &&
                        result->reachable[j] && cfg_bit_get(pred_row, j)) {
                        result->reachable[b] = 1u;
                        changed = 1;
                        break;
                    }
                }
            }
        }

        for (b = 1u; b <= input->block_count; ++b) {
            uint64_t* row = result->dominators + (size_t)b * result->words;
            if (input->block_function[b] != f) continue;
            if (result->reachable[b]) {
                for (j = 1u; j <= input->block_count; ++j)
                    if (input->block_function[j] == f &&
                        result->reachable[j]) cfg_bit_set(row, j);
            } else {
                cfg_bit_set(row, b);
            }
            if (b == entry) {
                memset(row, 0, result->words * sizeof(uint64_t));
                cfg_bit_set(row, b);
            }
        }

        changed = 1;
        while (changed) {
            changed = 0;
            for (b = 1u; b <= input->block_count; ++b) {
                uint64_t* row = result->dominators + (size_t)b * result->words;
                const uint64_t* pred_row;
                int have_predecessor = 0;
                if (input->block_function[b] != f || b == entry ||
                    !result->reachable[b]) continue;
                memset(temp, 0xFF, result->words * sizeof(uint64_t));
                pred_row = input->predecessors + (size_t)b * result->words;
                for (j = 1u; j <= input->block_count; ++j) {
                    if (input->block_function[j] == f &&
                        result->reachable[j] && cfg_bit_get(pred_row, j)) {
                        const uint64_t* pred_dom = result->dominators +
                            (size_t)j * result->words;
                        size_t k;
                        for (k = 0u; k < result->words; ++k)
                            temp[k] &= pred_dom[k];
                        have_predecessor = 1;
                    }
                }
                if (!have_predecessor) {
                    free(temp);
                    oir_cfg_analysis_destroy(result);
                    return OIR_STATUS_INVALID_ARGUMENT;
                }
                cfg_bit_set(temp, b);
                if (memcmp(row, temp, result->words * sizeof(uint64_t)) != 0) {
                    memcpy(row, temp, result->words * sizeof(uint64_t));
                    changed = 1;
                }
            }
        }
    }

    free(temp);
    (void)bytes;
    *out_analysis = result;
    return OIR_STATUS_OK;
}

void oir_cfg_analysis_destroy(OirCfgAnalysis* analysis) {
    if (!analysis) return;
    free(analysis->reachable);
    free(analysis->dominators);
    free(analysis);
}

OirStatus oir_cfg_analysis_is_reachable(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_reachable) {
    if (!analysis || !out_reachable || block_id == 0u ||
        block_id > analysis->block_count) return OIR_STATUS_INVALID_ARGUMENT;
    *out_reachable = analysis->reachable[block_id] ? 1u : 0u;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_block_dominates(const OirCfgAnalysis* analysis,
    uint32_t dominator_block_id, uint32_t block_id, uint32_t* out_dominates) {
    const uint64_t* row;
    if (!analysis || !out_dominates || dominator_block_id == 0u ||
        block_id == 0u || dominator_block_id > analysis->block_count ||
        block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    row = analysis->dominators + (size_t)block_id * analysis->words;
    *out_dominates = cfg_bit_get(row, dominator_block_id) ? 1u : 0u;
    return OIR_STATUS_OK;
}
