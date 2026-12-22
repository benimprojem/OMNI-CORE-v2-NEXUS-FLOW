#include "oir_licm_operands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_module(uint8_t* payload, size_t capacity,
    size_t* out_length) {
    static const uint8_t name[] = { 'l', 'i', 'c', 'm' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 4u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 1u },
        { 2u, 1u, 1u, 2u },
        { 3u, 1u, 3u, 4u },
        { 4u, 1u, 7u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 2u, 0u },
        { 2u, 1u, 4u, 0u },
        { 3u, 1u, 5u, 0u },
        { 4u, 1u, 6u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_BRANCH, 0u, 0u, 0u, 1u },
        { 2u, 2u, OIR_OP_CONST_INT, 0u, 1u, 1u, 1u },
        { 3u, 2u, OIR_OP_BRANCH, 0u, 0u, 2u, 1u },
        { 4u, 3u, OIR_OP_CONST_INT, 0u, 2u, 3u, 1u },
        { 5u, 3u, OIR_OP_ADD, 0u, 3u, 4u, 2u },
        { 6u, 3u, OIR_OP_ADD, 0u, 4u, 6u, 2u },
        { 7u, 3u, OIR_OP_BRANCH, 0u, 0u, 8u, 1u },
        { 8u, 4u, OIR_OP_BRANCH, 0u, 0u, 9u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 9u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u }
    };
    OirModuleFunctionSignature signature;
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    memset(&signature, 0, sizeof(signature));
    signature.function_type_id = 2u;
    signature.return_type_id = 1u;
    signature.calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 4u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 8u;
    input.operands = operands; input.operand_count = 10u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = &signature;
    input.function_signature_count = 1u;
    return oir_module_write(payload, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

int main(void) {
    uint8_t payload[2048];
    size_t payload_length = 0u;
    OirModuleView module;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t loop_count = 0u, preheader = 0u, eligible = 0u;
    int ok = 0;

    if (!build_module(payload, sizeof(payload), &payload_length) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_cfg_analysis_create_from_module(&module, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &loop_count) != OIR_STATUS_OK ||
        loop_count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 2u)
        goto done;

    if (oir_licm_instruction_operands_dominate_preheader(&module, cfg,
            loops, 0u, 5u, preheader, &eligible) != OIR_STATUS_OK ||
        eligible != 1u)
        goto done;
    if (oir_licm_instruction_operands_dominate_preheader(&module, cfg,
            loops, 0u, 6u, preheader, &eligible) != OIR_STATUS_OK ||
        eligible != 0u)
        goto done;
    /* A candidate outside the loop cannot be hoisted by this query. */
    if (oir_licm_instruction_operands_dominate_preheader(&module, cfg,
            loops, 0u, 2u, preheader, &eligible) != OIR_STATUS_OK ||
        eligible != 0u)
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    if (!ok) fprintf(stderr, "LICM operand dominance test failed\n");
    return ok ? 0 : 1;
}
