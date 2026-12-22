#include "oir_loop_induction.h"
#include "oir_optimizer_strength_reduction.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_induction_module(uint8_t* output, size_t capacity,
    size_t* out_length, uint32_t signed_type,
    uint64_t initial, uint64_t step, uint64_t bound) {
    static const uint8_t name[] = { 'f' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleFunctionSignature signatures[] = {
        { 3u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u },
        { 2u, 1u, 4u, 3u },
        { 3u, 1u, 7u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u },
        { 4u, 1u, 0u, 0u },
        { 5u, 1u, 5u, 0u },
        { 6u, 2u, 6u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_BRANCH, 0u, 0u, 3u, 1u },
        { 5u, 2u, OIR_OP_ADD, 0u, 5u, 4u, 2u },
        { 6u, 2u, OIR_OP_CMP_LT, 0u, 6u, 6u, 2u },
        { 7u, 2u, OIR_OP_COND_BRANCH, 0u, 0u, 8u, 3u },
        { 8u, 3u, OIR_OP_RETURN, 0u, 0u, 11u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, initial },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, step },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, bound },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 8u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 2u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument edge_arguments[] = {
        { 4u, 0u, 0u, 1u },
        { 7u, 0u, 0u, 5u }
    };
    OirModuleInput input;
    if (signed_type)
        types[0].flags = OIR_MODULE_TYPE_FLAG_SIGNED;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 6u;
    input.instructions = instructions; input.instruction_count = 8u;
    input.operands = operands; input.operand_count = 12u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = signatures;
    input.function_signature_count = 1u;
    input.block_parameters = parameters;
    input.block_parameter_count = 1u;
    input.edge_arguments = edge_arguments;
    input.edge_argument_count = 2u;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int run_case(uint32_t signed_type, uint64_t initial, uint64_t step,
    uint64_t bound, uint32_t expected_eligible, uint64_t expected_trip_count) {
    uint8_t payload[2048];
    size_t payload_length = 0u;
    OirModuleView module;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirLoopInductionInfo info;
    uint32_t loop_count = 0u, eligible = 0u;
    int ok = 0;
    if (!build_induction_module(payload, sizeof(payload), &payload_length,
            signed_type, initial, step, bound) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_cfg_analysis_create_from_module(&module, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_analysis_get_loop_count(loops, &loop_count) != OIR_STATUS_OK ||
        loop_count != 1u ||
        oir_loop_induction_analyze(&module, cfg, loops, 0u, &info,
            &eligible) != OIR_STATUS_OK ||
        eligible != expected_eligible)
        goto done;
    if (expected_eligible &&
        (info.header_block_id != 2u || info.preheader_block_id != 1u ||
         info.latch_block_id != 2u || info.induction_value_id != 4u ||
         info.initial_value_id != 1u || info.update_value_id != 5u ||
         info.update_instruction_id != 5u || info.step_value_id != 2u ||
         info.initial_immediate != initial || info.step_immediate != step ||
         info.bound_value_id != 3u || info.condition_instruction_id != 6u ||
         info.bound_immediate != bound || info.trip_count != expected_trip_count ||
         info.integer_bit_width != 32u))
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}


static int build_multiply_module(uint8_t* output, size_t capacity,
    size_t* out_length, uint64_t initial, uint64_t step,
    uint64_t bound, uint64_t stride, uint32_t export_candidate) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleFunctionSignature signatures[] = {
        { 3u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u },
        { 2u, 1u, 5u, 5u },
        { 3u, 1u, 10u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }, { 4u, 1u, 0u, 0u },
        { 5u, 1u, 8u, 0u }, { 6u, 2u, 9u, 0u },
        { 7u, 1u, 4u, 0u }, { 8u, 1u, 6u, 0u },
        { 9u, 1u, 7u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_CONST_INT, 0u, 7u, 3u, 1u },
        { 5u, 1u, OIR_OP_BRANCH, 0u, 0u, 4u, 1u },
        { 6u, 2u, OIR_OP_MUL, 0u, 8u, 5u, 2u },
        { 7u, 2u, OIR_OP_ADD, 0u, 9u, 15u, 2u },
        { 8u, 2u, OIR_OP_ADD, 0u, 5u, 7u, 2u },
        { 9u, 2u, OIR_OP_CMP_LT, 0u, 6u, 9u, 2u },
        { 10u, 2u, OIR_OP_COND_BRANCH, 0u, 0u, 11u, 3u },
        { 11u, 3u, OIR_OP_RETURN, 0u, 0u, 17u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, initial },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, step },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, bound },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, stride },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 7u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 8u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 2u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument edge_arguments[] = {
        { 5u, 0u, 0u, 1u },
        { 10u, 0u, 0u, 5u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 9u;
    input.instructions = instructions; input.instruction_count = 11u;
    input.operands = operands; input.operand_count = 17u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = signatures;
    input.function_signature_count = 1u;
    input.block_parameters = parameters; input.block_parameter_count = 1u;
    input.edge_arguments = edge_arguments; input.edge_argument_count = 2u;
    (void)export_candidate;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int run_multiply_case(uint64_t initial, uint64_t step,
    uint64_t bound, uint64_t stride, uint32_t export_candidate,
    uint32_t expected_eligible,
    uint64_t expected_initial_product, uint64_t expected_delta,
    uint64_t expected_final_product) {
    uint8_t payload[2048];
    size_t payload_length = 0u;
    OirModuleView module;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirLoopInductionInfo info;
    uint32_t eligible = 0u;
    int ok = 0;
    if (!build_multiply_module(payload, sizeof(payload), &payload_length,
            initial, step, bound, stride, export_candidate) ||
        oir_module_open(payload, payload_length, &module) != OIR_STATUS_OK ||
        oir_cfg_analysis_create_from_module(&module, &cfg) != OIR_STATUS_OK ||
        oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
        oir_loop_induction_analyze(&module, cfg, loops, 0u, &info,
            &eligible) != OIR_STATUS_OK || eligible != expected_eligible)
        goto done;
    if (expected_eligible &&
        (info.multiply_instruction_id != 6u ||
         info.multiply_result_value_id != 8u ||
         info.stride_value_id != 7u ||
         info.stride_immediate != stride ||
         info.initial_product != expected_initial_product ||
         info.recurrence_delta != expected_delta ||
         info.final_product != expected_final_product))
        goto done;
    ok = 1;
done:
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return ok;
}


static int run_strength_reduction_case(void) {
    uint8_t input[2048];
    size_t input_length = 0u, output_length = 0u;
    uint8_t* output = NULL;
    uint32_t* id_map = NULL;
    uint32_t id_map_count = 0u, generated[3] = {0u, 0u, 0u};
    uint32_t replaced = 0u, i, found_consumer = 0u;
    OirModuleView module;
    int ok = 0;
    if (!build_multiply_module(input, sizeof(input), &input_length,
            0u, 1u, 10u, 3u, 0u))
        goto done;
    if (oir_optimizer_loop_strength_reduction(input, input_length,
            &output, &output_length, &id_map, &id_map_count,
            generated, &replaced) != OIR_OPTIMIZER_PASS_CHANGED ||
        !output || !id_map || id_map_count != 11u || replaced != 6u ||
        generated[0] != 5u || generated[1] != 6u || generated[2] != 12u ||
        id_map[5] != 8u ||
        oir_module_open(output, output_length, &module) != OIR_STATUS_OK ||
        module.instruction_count != 14u || module.value_count != 13u ||
        module.operand_count != 21u || module.block_parameter_count != 2u ||
        module.edge_argument_count != 4u)
        goto done;
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction inst;
        if (oir_module_get_instruction(&module, i, &inst) != OIR_STATUS_OK)
            goto done;
        if (inst.result_value_id == 9u) {
            OirModuleOperand lhs, rhs;
            if (inst.opcode_id != OIR_OP_ADD || inst.operand_count != 2u ||
                oir_module_get_operand(&module, inst.first_operand, &lhs) !=
                    OIR_STATUS_OK ||
                oir_module_get_operand(&module, inst.first_operand + 1u, &rhs) !=
                    OIR_STATUS_OK ||
                lhs.kind != OIR_OPERAND_VALUE || lhs.reference_id != 12u ||
                rhs.kind != OIR_OPERAND_VALUE || rhs.reference_id != 4u)
                goto done;
            found_consumer = 1u;
        }
    }
    if (!found_consumer) goto done;
    ok = 1;
done:
    free(output);
    free(id_map);
    return ok;
}

int main(void) {
    if (!run_case(0u, 0u, 1u, 10u, 1u, 10u) ||
        !run_case(1u, 0u, 1u, 10u, 0u, 0u) ||
        !run_case(0u, UINT32_MAX - 1u, 1u, UINT32_MAX, 1u, 1u) ||
        !run_case(0u, UINT32_MAX, 1u, 0u, 0u, 0u) ||
        !run_case(0u, 0u, 0u, 10u, 0u, 0u) ||
        !run_multiply_case(0u, 1u, 10u, 3u, 0u, 1u, 0u, 3u, 30u) ||
        !run_multiply_case(2u, 1u, 10u, UINT32_MAX, 0u, 0u, 0u, 0u, 0u) ||
        !run_multiply_case(0u, 1u, 10u, 3u, 1u, 0u, 0u, 0u, 0u) ||
        !run_strength_reduction_case()) {
        fprintf(stderr, "loop induction analysis test failed\n");
        return 1;
    }
    return 0;
}
