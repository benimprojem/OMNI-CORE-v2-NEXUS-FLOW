#include "oir_loop_analysis.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void add_edge(uint64_t* predecessors, size_t words,
    uint32_t from, uint32_t to) {
    predecessors[(size_t)to * words + (from >> 6)] |=
        UINT64_C(1) << (from & 63u);
}

static int expect_contains(const OirLoopAnalysis* loops, uint32_t loop_index,
    uint32_t block_id, uint32_t expected) {
    uint32_t actual = 99u;
    if (oir_loop_analysis_contains(loops, loop_index, block_id,
            &actual) != OIR_STATUS_OK || actual != expected) {
        fprintf(stderr, "loop %u contains block %u: expected %u, got %u\n",
            loop_index, block_id, expected, actual);
        return 0;
    }
    return 1;
}

static int test_nested_loops_and_multiple_latches(void) {
    uint32_t block_function[10];
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[10] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirLoopInfo info;
    uint32_t count = 0u, latch = 0u;
    int ok = 0;

    memset(block_function, 0, sizeof(block_function));
    for (uint32_t i = 1u; i <= 9u; ++i) block_function[i] = 1u;

    add_edge(predecessors, 1u, 1u, 2u);
    add_edge(predecessors, 1u, 2u, 3u);
    add_edge(predecessors, 1u, 3u, 4u);
    add_edge(predecessors, 1u, 3u, 7u);
    add_edge(predecessors, 1u, 4u, 5u);
    add_edge(predecessors, 1u, 4u, 6u);
    add_edge(predecessors, 1u, 5u, 4u);
    add_edge(predecessors, 1u, 6u, 4u);
    add_edge(predecessors, 1u, 6u, 3u);
    /* Unreachable cycle must not become a natural loop. */
    add_edge(predecessors, 1u, 8u, 9u);
    add_edge(predecessors, 1u, 9u, 8u);

    memset(&input, 0, sizeof(input));
    input.block_count = 9u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;

    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK)
        goto done;
    /* The analysis owns an immutable graph snapshot after creation. */
    memset(predecessors, 0, sizeof(predecessors));
    memset(block_function, 0, sizeof(block_function));
    if (oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 2u)
        goto done;

    if (oir_loop_analysis_get_loop(loops, 0u, &info) != OIR_STATUS_OK ||
        info.function_id != 1u || info.header_block_id != 3u ||
        info.latch_count != 1u ||
        oir_loop_analysis_get_latch(loops, 0u, 0u, &latch) != OIR_STATUS_OK ||
        latch != 6u ||
        !expect_contains(loops, 0u, 3u, 1u) ||
        !expect_contains(loops, 0u, 4u, 1u) ||
        !expect_contains(loops, 0u, 5u, 1u) ||
        !expect_contains(loops, 0u, 6u, 1u) ||
        !expect_contains(loops, 0u, 2u, 0u) ||
        !expect_contains(loops, 0u, 7u, 0u) ||
        !expect_contains(loops, 0u, 8u, 0u))
        goto done;

    if (oir_loop_analysis_get_loop(loops, 1u, &info) != OIR_STATUS_OK ||
        info.function_id != 1u || info.header_block_id != 4u ||
        info.latch_count != 2u ||
        oir_loop_analysis_get_latch(loops, 1u, 0u, &latch) != OIR_STATUS_OK ||
        latch != 5u ||
        oir_loop_analysis_get_latch(loops, 1u, 1u, &latch) != OIR_STATUS_OK ||
        latch != 6u ||
        !expect_contains(loops, 1u, 4u, 1u) ||
        !expect_contains(loops, 1u, 5u, 1u) ||
        !expect_contains(loops, 1u, 6u, 1u) ||
        !expect_contains(loops, 1u, 3u, 0u))
        goto done;

    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}

static int test_irreducible_cycle_is_not_a_natural_loop(void) {
    uint32_t block_function[5] = {0u, 1u, 1u, 1u, 1u};
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[5] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t count = 99u;
    int ok = 0;

    add_edge(predecessors, 1u, 1u, 2u);
    add_edge(predecessors, 1u, 1u, 3u);
    add_edge(predecessors, 1u, 2u, 4u);
    add_edge(predecessors, 1u, 3u, 4u);
    add_edge(predecessors, 1u, 4u, 2u);

    memset(&input, 0, sizeof(input));
    input.block_count = 4u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;

    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 0u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}


static int test_single_preheader_detection(void) {
    uint32_t block_function[6] = {0u, 1u, 1u, 1u, 1u, 1u};
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[6] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t preheader = 99u, count = 0u;
    int ok = 0;

    add_edge(predecessors, 1u, 1u, 2u); /* entry -> preheader */
    add_edge(predecessors, 1u, 2u, 3u); /* preheader -> header */
    add_edge(predecessors, 1u, 3u, 4u); /* header -> body */
    add_edge(predecessors, 1u, 4u, 3u); /* latch -> header */
    add_edge(predecessors, 1u, 3u, 5u); /* header -> exit */

    memset(&input, 0, sizeof(input));
    input.block_count = 5u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;

    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 2u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}

static int test_preheader_rejected_for_extra_successor_or_entry(void) {
    uint32_t block_function[7] = {0u, 1u, 1u, 1u, 1u, 1u, 1u};
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[7] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t preheader = 99u, count = 0u;
    int ok = 0;

    add_edge(predecessors, 1u, 1u, 2u);
    add_edge(predecessors, 1u, 2u, 3u);
    add_edge(predecessors, 1u, 2u, 6u); /* preheader has another successor */
    add_edge(predecessors, 1u, 3u, 4u);
    add_edge(predecessors, 1u, 4u, 3u);
    add_edge(predecessors, 1u, 5u, 3u); /* second outside predecessor */

    memset(&input, 0, sizeof(input));
    input.block_count = 6u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;

    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 0u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}


static int test_preheader_rejected_for_extra_successor(void) {
    uint32_t block_function[6] = {0u, 1u, 1u, 1u, 1u, 1u};
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[6] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t preheader = 99u, count = 0u;
    int ok = 0;

    add_edge(predecessors, 1u, 1u, 2u);
    add_edge(predecessors, 1u, 2u, 3u);
    add_edge(predecessors, 1u, 2u, 5u); /* second preheader successor */
    add_edge(predecessors, 1u, 3u, 4u);
    add_edge(predecessors, 1u, 4u, 3u);

    memset(&input, 0, sizeof(input));
    input.block_count = 5u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;
    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 0u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}

static int test_preheader_rejected_for_second_outside_predecessor(void) {
    uint32_t block_function[7] = {0u, 1u, 1u, 1u, 1u, 1u, 1u};
    uint32_t entry_block[2] = {0u, 1u};
    uint64_t predecessors[7] = {0u};
    OirCfgAnalysisInput input;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t preheader = 99u, count = 0u;
    int ok = 0;

    add_edge(predecessors, 1u, 1u, 2u);
    add_edge(predecessors, 1u, 2u, 3u);
    add_edge(predecessors, 1u, 3u, 4u);
    add_edge(predecessors, 1u, 4u, 3u);
    add_edge(predecessors, 1u, 1u, 5u);
    add_edge(predecessors, 1u, 5u, 3u); /* second outside predecessor */

    memset(&input, 0, sizeof(input));
    input.block_count = 6u;
    input.function_count = 1u;
    input.predecessor_words = 1u;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;
    if (oir_cfg_analysis_create(&input, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &count) != OIR_STATUS_OK ||
        count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 0u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}
int main(void) {
    if (!test_nested_loops_and_multiple_latches()) return 1;
    if (!test_irreducible_cycle_is_not_a_natural_loop()) return 1;
    if (!test_single_preheader_detection()) return 1;
    if (!test_preheader_rejected_for_extra_successor_or_entry()) return 1;
    if (!test_preheader_rejected_for_extra_successor()) return 1;
    if (!test_preheader_rejected_for_second_outside_predecessor()) return 1;
    puts("OIR natural-loop analysis tests passed.");
    return 0;
}
