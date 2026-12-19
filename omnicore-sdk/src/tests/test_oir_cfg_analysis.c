#include "oir_cfg_analysis.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void set_pred(uint64_t* matrix, size_t words,
    uint32_t target, uint32_t predecessor) {
    matrix[(size_t)target * words + (predecessor >> 6)] |=
        UINT64_C(1) << (predecessor & 63u);
}

int main(void) {
    const size_t words = 1u;
    uint32_t owners[6] = { 0u, 1u, 1u, 1u, 1u, 1u };
    uint32_t entries[3] = { 0u, 1u, 3u };
    uint64_t predecessors[6] = { 0u };
    OirCfgAnalysisInput input;
    OirCfgAnalysis* analysis = NULL;
    uint32_t answer = 99u;

    /* Diamond CFG plus one unreachable block. */
    set_pred(predecessors, words, 2u, 1u);
    set_pred(predecessors, words, 3u, 1u);
    set_pred(predecessors, words, 4u, 2u);
    set_pred(predecessors, words, 4u, 3u);
    memset(&input, 0, sizeof(input));
    input.block_count = 5u;
    input.function_count = 1u;
    input.predecessor_words = words;
    input.block_function = owners;
    input.entry_block = entries;
    input.predecessors = predecessors;

    assert(oir_cfg_analysis_create(&input, &analysis) == OIR_STATUS_OK);
    assert(analysis != NULL);

    assert(oir_cfg_analysis_is_reachable(analysis, 1u, &answer) == OIR_STATUS_OK);
    assert(answer == 1u);
    assert(oir_cfg_analysis_is_reachable(analysis, 5u, &answer) == OIR_STATUS_OK);
    assert(answer == 0u);

    assert(oir_cfg_analysis_block_dominates(analysis, 1u, 4u,
        &answer) == OIR_STATUS_OK);
    assert(answer == 1u);
    assert(oir_cfg_analysis_block_dominates(analysis, 2u, 4u,
        &answer) == OIR_STATUS_OK);
    assert(answer == 0u);
    assert(oir_cfg_analysis_block_dominates(analysis, 5u, 5u,
        &answer) == OIR_STATUS_OK);
    assert(answer == 1u);
    assert(oir_cfg_analysis_block_dominates(analysis, 5u, 4u,
        &answer) == OIR_STATUS_OK);
    assert(answer == 0u);

    assert(oir_cfg_analysis_is_reachable(analysis, 0u, &answer) ==
        OIR_STATUS_INVALID_ARGUMENT);
    assert(oir_cfg_analysis_block_dominates(analysis, 6u, 1u, &answer) ==
        OIR_STATUS_INVALID_ARGUMENT);
    oir_cfg_analysis_destroy(analysis);
    oir_cfg_analysis_destroy(NULL);

    /* Cross-function predecessor edges are never accepted. */
    owners[3] = 2u;
    entries[1] = 1u;
    entries[2] = 3u;
    input.block_count = 3u;
    input.function_count = 2u;
    input.predecessor_words = 1u;
    input.block_function = owners;
    input.entry_block = entries;
    memset(predecessors, 0, sizeof(predecessors));
    set_pred(predecessors, words, 2u, 3u);
    assert(oir_cfg_analysis_create(&input, &analysis) ==
        OIR_STATUS_INVALID_ARGUMENT);
    assert(analysis == NULL);

    /* Invalid dimensions fail before allocation or publication. */
    input.predecessor_words = 2u;
    assert(oir_cfg_analysis_create(&input, &analysis) ==
        OIR_STATUS_INVALID_ARGUMENT);
    assert(analysis == NULL);

    puts("OIR CFG reachability/dominator analysis tests passed.");
    return 0;
}
