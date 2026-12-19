#include "oir_cfg_analysis.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "CHECK failed: %s (%s:%d)\\n", \
            #expression, __FILE__, __LINE__); \
        return 1; \
    } \
} while (0)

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

    CHECK(oir_cfg_analysis_create(&input, &analysis) == OIR_STATUS_OK);
    CHECK(analysis != NULL);

    CHECK(oir_cfg_analysis_is_reachable(analysis, 1u, &answer) == OIR_STATUS_OK);
    CHECK(answer == 1u);
    CHECK(oir_cfg_analysis_is_reachable(analysis, 5u, &answer) == OIR_STATUS_OK);
    CHECK(answer == 0u);

    CHECK(oir_cfg_analysis_block_dominates(analysis, 1u, 4u,
        &answer) == OIR_STATUS_OK);
    CHECK(answer == 1u);
    CHECK(oir_cfg_analysis_block_dominates(analysis, 2u, 4u,
        &answer) == OIR_STATUS_OK);
    CHECK(answer == 0u);
    CHECK(oir_cfg_analysis_block_dominates(analysis, 5u, 5u,
        &answer) == OIR_STATUS_OK);
    CHECK(answer == 1u);
    CHECK(oir_cfg_analysis_block_dominates(analysis, 5u, 4u,
        &answer) == OIR_STATUS_OK);
    CHECK(answer == 0u);

    CHECK(oir_cfg_analysis_is_reachable(analysis, 0u, &answer) ==
        OIR_STATUS_INVALID_ARGUMENT);
    CHECK(oir_cfg_analysis_block_dominates(analysis, 6u, 1u, &answer) ==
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
    CHECK(oir_cfg_analysis_create(&input, &analysis) ==
        OIR_STATUS_INVALID_ARGUMENT);
    CHECK(analysis == NULL);

    /* Invalid dimensions fail before allocation or publication. */
    input.predecessor_words = 2u;
    CHECK(oir_cfg_analysis_create(&input, &analysis) ==
        OIR_STATUS_INVALID_ARGUMENT);
    CHECK(analysis == NULL);

    /* The public module builder extracts a forward edge without relying
       on block table iteration order. */
    {
        static const uint8_t strings[] = "main";
        OirModuleType types[] = {
            { 1u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
        };
        OirModuleFunction functions[] = {
            { 1u, 0u, 4u, 1u, 1u }
        };
        OirModuleBlock blocks[] = {
            { 1u, 1u, 0u, 1u },
            { 2u, 1u, 1u, 1u }
        };
        OirModuleInstruction instructions[] = {
            { 1u, 1u, OIR_OP_BRANCH, 0u, 0u, 0u, 1u },
            { 2u, 2u, OIR_OP_RETURN, 0u, 0u, 1u, 0u }
        };
        OirModuleOperand operands[] = {
            { OIR_OPERAND_BLOCK, 2u, 0u }
        };
        OirModuleInput module_input;
        OirModuleView module_view;
        uint8_t module_bytes[512];
        size_t module_length = 0u;
        memset(&module_input, 0, sizeof(module_input));
        module_input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
        module_input.types = types;
        module_input.type_count = 1u;
        module_input.functions = functions;
        module_input.function_count = 1u;
        module_input.blocks = blocks;
        module_input.block_count = 2u;
        module_input.instructions = instructions;
        module_input.instruction_count = 2u;
        module_input.operands = operands;
        module_input.operand_count = 1u;
        module_input.strings = strings;
        module_input.strings_length = 4u;
        CHECK(oir_module_write(module_bytes, sizeof(module_bytes),
            &module_input, &module_length) == OIR_STATUS_OK);
        CHECK(oir_module_open(module_bytes, module_length,
            &module_view) == OIR_STATUS_OK);
        CHECK(oir_cfg_analysis_create_from_module(&module_view,
            &analysis) == OIR_STATUS_OK);
        CHECK(oir_cfg_analysis_is_reachable(analysis, 2u,
            &answer) == OIR_STATUS_OK && answer == 1u);
        CHECK(oir_cfg_analysis_block_dominates(analysis, 1u, 2u,
            &answer) == OIR_STATUS_OK && answer == 1u);
        oir_cfg_analysis_destroy(analysis);
        analysis = NULL;
    }

    puts("OIR CFG reachability/dominator analysis tests passed.");
    return 0;
}
