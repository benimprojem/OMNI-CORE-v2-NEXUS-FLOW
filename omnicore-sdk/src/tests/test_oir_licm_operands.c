#include "oir_licm_operands.h"
#include "oir_licm_types.h"
#include "oir_optimizer_licm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_module(uint8_t* payload, size_t capacity,
    size_t* out_length, uint32_t variant) {
    static const uint8_t name[] = { 'l', 'i', 'c', 'm' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u },
        { 3u, OIR_MODULE_TYPE_FLOAT, 32u, OIR_MODULE_TYPE_FLAG_FLOAT_BINARY },
        { 4u, OIR_MODULE_TYPE_BIT_VECTOR, 32u, 0u }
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
    OirModuleValue values[] = {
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
    OirModuleOperand operands[] = {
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
    OirModuleRuntimeCheckObligation obligation;
    OirModuleInput input;
    if (variant == 1u) values[2].type_id = 4u;
    if (variant == 4u) types[0].flags |= OIR_MODULE_TYPE_FLAG_SIGNED;
    if (variant == 2u) {
        values[1].type_id = 3u;
        operands[5].reference_id = 2u;
    }
    memset(&input, 0, sizeof(input));
    memset(&signature, 0, sizeof(signature));
    memset(&obligation, 0, sizeof(obligation));
    if (variant == 3u) {
        obligation.obligation_id = 1u;
        obligation.check_kind_id = 1u;
        obligation.flags = OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED;
        obligation.source_node_id = 1u;
        obligation.subject_instruction_id = 4u;
        obligation.checked_value_id = 2u;
        obligation.check_instruction_id = 6u;
        obligation.branch_instruction_id = 7u;
        obligation.trap_instruction_id = 8u;
    }
    signature.function_type_id = 2u;
    signature.return_type_id = 1u;
    signature.calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    input.types = types; input.type_count = 4u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 4u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 8u;
    input.operands = operands; input.operand_count = 10u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = &signature;
    input.function_signature_count = 1u;
    if (variant == 3u) {
        input.runtime_check_obligations = &obligation;
        input.runtime_check_obligation_count = 1u;
        input.check_registry_major = 1u;
        input.fault_registry_major = 1u;
    }
    return oir_module_write(payload, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

int main(void) {
    uint8_t payload[2048];
    size_t payload_length = 0u;
    OirModuleView module;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirModuleInstruction instruction;
    OirModuleValue value;
    uint32_t loop_count = 0u, preheader = 0u, eligible = 0u;
    int ok = 0;
    uint8_t* optimized_payload = NULL;
    size_t optimized_payload_length = 0u;
    uint32_t* instruction_id_map = NULL;
    uint32_t instruction_id_map_count = 0u;
    uint32_t moved_instruction_count = 0u;

    if (!build_module(payload, sizeof(payload), &payload_length, 0u) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_cfg_analysis_create_from_module(&module, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &loop_count) != OIR_STATUS_OK ||
        loop_count != 1u ||
        oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader) !=
            OIR_STATUS_OK || preheader != 2u)
        goto done;

    if (oir_licm_instruction_has_runtime_check_reference(
            &module, 5u, &eligible) != OIR_STATUS_OK || eligible != 0u ||
        oir_licm_instruction_has_runtime_check_reference(
            &module, 99u, &eligible) != OIR_STATUS_INVALID_ARGUMENT)
        goto done;

    if (oir_licm_instruction_has_safe_types(&module, 5u, &eligible) !=
            OIR_STATUS_OK || eligible != 1u ||
        oir_licm_instruction_has_safe_types(&module, 2u, &eligible) !=
            OIR_STATUS_OK || eligible != 1u)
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
    {
        uint8_t rewritten_payload[2048];
        const uint32_t new_to_old[] = { 1u, 2u, 5u, 3u, 4u, 6u, 7u, 8u };
        const uint32_t old_to_new[] = { 1u, 2u, 4u, 5u, 3u, 6u, 7u, 8u };
        const uint32_t new_blocks[] = { 1u, 2u, 2u, 2u, 3u, 3u, 3u, 4u };
        OirModuleBlock block;
        OirModuleInstruction instruction;
        OirModuleValue value;
        size_t rewritten_length = 0u;
        if (oir_module_rewrite_instruction_order(rewritten_payload,
                sizeof(rewritten_payload), payload, payload_length,
                new_to_old, old_to_new, new_blocks, 8u,
                &rewritten_length) != OIR_STATUS_OK ||
            oir_module_open(rewritten_payload, rewritten_length, &module) !=
                OIR_STATUS_OK ||
            oir_module_get_instruction(&module, 2u, &instruction) !=
                OIR_STATUS_OK || instruction.id != 3u ||
            instruction.opcode_id != OIR_OP_ADD || instruction.block_id != 2u ||
            oir_module_get_value(&module, 2u, &value) != OIR_STATUS_OK ||
            value.defining_instruction_id != 3u ||
            oir_module_get_block(&module, 1u, &block) != OIR_STATUS_OK ||
            block.first_instruction != 1u || block.instruction_count != 3u)
            goto done;
    }

    {
        uint8_t obligation_payload[2048], rewritten_payload[2048];
        const uint32_t new_to_old[] = { 1u, 2u, 5u, 3u, 4u, 6u, 7u, 8u };
        const uint32_t old_to_new[] = { 1u, 2u, 4u, 5u, 3u, 6u, 7u, 8u };
        const uint32_t new_blocks[] = { 1u, 2u, 2u, 2u, 3u, 3u, 3u, 4u };
        OirModuleRuntimeCheckObligation obligation;
        size_t obligation_length = 0u, rewritten_length = 0u;
        if (!build_module(obligation_payload, sizeof(obligation_payload),
                &obligation_length, 3u) ||
            oir_module_open(obligation_payload, obligation_length, &module) !=
                OIR_STATUS_OK ||
            oir_licm_instruction_has_runtime_check_reference(
                &module, 4u, &eligible) != OIR_STATUS_OK || eligible != 1u ||
            oir_licm_instruction_has_runtime_check_reference(
                &module, 5u, &eligible) != OIR_STATUS_OK || eligible != 0u ||
            oir_module_rewrite_instruction_order(rewritten_payload,
                sizeof(rewritten_payload), obligation_payload, obligation_length,
                new_to_old, old_to_new, new_blocks, 8u,
                &rewritten_length) != OIR_STATUS_OK ||
            oir_module_open(rewritten_payload, rewritten_length, &module) !=
                OIR_STATUS_OK ||
            oir_module_get_runtime_check_obligation(&module, 0u,
                &obligation) != OIR_STATUS_OK ||
            obligation.subject_instruction_id != 5u ||
            obligation.check_instruction_id != 6u ||
            obligation.branch_instruction_id != 7u ||
            obligation.trap_instruction_id != 8u)
            goto done;
    }

    {
        uint8_t original[2048], rewritten_payload[2048];
        const uint32_t duplicate_order[] = { 1u, 2u, 5u, 3u, 4u, 6u, 7u, 7u };
        const uint32_t old_to_new[] = { 1u, 2u, 4u, 5u, 3u, 6u, 7u, 8u };
        const uint32_t new_blocks[] = { 1u, 2u, 2u, 2u, 3u, 3u, 3u, 4u };
        size_t rewritten_length = 0u;
        memcpy(original, payload, payload_length);
        if (oir_module_rewrite_instruction_order(rewritten_payload,
                sizeof(rewritten_payload), payload, payload_length,
                duplicate_order, old_to_new, new_blocks, 8u,
                &rewritten_length) != OIR_STATUS_INVALID_SECTION ||
            memcmp(original, payload, payload_length) != 0)
            goto done;
    }

    if (oir_optimizer_licm(payload, payload_length, &optimized_payload,
            &optimized_payload_length, &instruction_id_map,
            &instruction_id_map_count, &moved_instruction_count) !=
            OIR_OPTIMIZER_PASS_CHANGED ||
        moved_instruction_count != 2u || instruction_id_map_count != 8u ||
        instruction_id_map[4] != 4u ||
        oir_module_open(optimized_payload, optimized_payload_length, &module) !=
            OIR_STATUS_OK ||
        oir_module_get_instruction(&module, 3u, &instruction) != OIR_STATUS_OK ||
        instruction.opcode_id != OIR_OP_ADD || instruction.block_id != 2u ||
        oir_module_get_value(&module, 2u, &value) != OIR_STATUS_OK ||
        value.defining_instruction_id != 4u)
        goto done;
    free(optimized_payload);
    optimized_payload = NULL;
    free(instruction_id_map);
    instruction_id_map = NULL;

    /* Aggregate/vector results and mismatched operand types fail closed. */
    if (!build_module(payload, sizeof(payload), &payload_length, 1u) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_licm_instruction_has_safe_types(&module, 5u, &eligible) !=
            OIR_STATUS_OK || eligible != 0u)
        goto done;
    if (!build_module(payload, sizeof(payload), &payload_length, 2u) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_licm_instruction_has_safe_types(&module, 5u, &eligible) !=
            OIR_STATUS_OK || eligible != 0u)
        goto done;
    if (!build_module(payload, sizeof(payload), &payload_length, 4u) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_licm_instruction_has_safe_types(&module, 5u, &eligible) !=
            OIR_STATUS_OK || eligible != 0u)
        goto done;
    ok = 1;
done:
    free(optimized_payload);
    free(instruction_id_map);
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    if (!ok) fprintf(stderr, "LICM operand/type eligibility test failed\n");
    return ok ? 0 : 1;
}
