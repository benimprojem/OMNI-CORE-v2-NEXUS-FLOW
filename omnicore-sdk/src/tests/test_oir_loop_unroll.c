#include "oir_optimizer_loop_unroll.h"
#include "oir_module.h"
#include "oir_cfg_analysis.h"
#include "oir_loop_analysis.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_loop(uint8_t* output, size_t capacity, size_t* out_length,
    uint64_t initial, uint64_t step, uint64_t bound) {
    static const uint8_t name[] = { 'u' };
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
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 2u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument edges[] = {
        { 4u, 0u, 0u, 1u },
        { 7u, 0u, 0u, 5u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 6u;
    input.instructions = instructions; input.instruction_count = 8u;
    input.operands = operands; input.operand_count = 12u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.block_parameters = parameters; input.block_parameter_count = 1u;
    input.edge_arguments = edges; input.edge_argument_count = 2u;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int run_unroll(uint64_t bound, uint32_t expected_iterations,
    uint32_t expected_clones) {
    uint8_t input[2048], original[2048];
    size_t input_length = 0u, output_length = 0u;
    uint8_t* output = NULL;
    uint32_t* map = NULL;
    uint32_t* clone_ids = NULL;
    uint32_t* clone_origins = NULL;
    uint32_t map_count = 0u, clone_count = 0u, iterations = 0u;
    OirModuleView module;
    uint32_t i, add_count = 0u;
    int ok = 0;
    if (!build_loop(input, sizeof(input), &input_length, 0u, 1u, bound))
        goto done;
    memcpy(original, input, input_length);
    if (oir_optimizer_loop_unroll(input, input_length, &output, &output_length,
            &map, &map_count, &clone_ids, &clone_origins,
            &clone_count, &iterations) != OIR_OPTIMIZER_PASS_CHANGED ||
        !output || !map || map_count != 8u ||
        clone_count != expected_clones || iterations != expected_iterations ||
        memcmp(input, original, input_length) != 0 ||
        oir_module_open(output, output_length, &module) != OIR_STATUS_OK ||
        module.instruction_count != 8u + expected_clones ||
        module.value_count != 6u + expected_clones ||
        module.edge_argument_count != 1u)
        goto done;
    if (expected_iterations == 8u &&
        (map[4] != 12u || map[6] != 14u))
        goto done;
    for (i = 0u; i < clone_count; ++i) {
        OirModuleInstruction clone;
        OirModuleOperand lhs, rhs;
        OirModuleValue clone_value;
        uint32_t expected_induction = i == 0u ? 1u : 6u + i;
        if (clone_ids[i] != 5u + i || clone_origins[i] != 5u ||
            oir_module_get_instruction(&module, clone_ids[i] - 1u,
                &clone) != OIR_STATUS_OK ||
            clone.opcode_id != OIR_OP_ADD ||
            clone.result_value_id != 7u + i ||
            oir_module_get_operand(&module, clone.first_operand, &lhs) !=
                OIR_STATUS_OK ||
            oir_module_get_operand(&module, clone.first_operand + 1u, &rhs) !=
                OIR_STATUS_OK ||
            lhs.kind != OIR_OPERAND_VALUE ||
            lhs.reference_id != expected_induction ||
            rhs.kind != OIR_OPERAND_VALUE || rhs.reference_id != 2u ||
            oir_module_get_value(&module, clone.result_value_id - 1u,
                &clone_value) != OIR_STATUS_OK ||
            clone_value.defining_instruction_id != clone.id)
            goto done;
    }
    if (expected_iterations == 8u) {
        OirModuleInstruction final_update, final_branch;
        OirModuleOperand lhs, branch_target;
        if (oir_module_get_instruction(&module, map[4] - 1u,
                &final_update) != OIR_STATUS_OK ||
            oir_module_get_operand(&module, final_update.first_operand,
                &lhs) != OIR_STATUS_OK ||
            lhs.kind != OIR_OPERAND_VALUE || lhs.reference_id != 13u ||
            oir_module_get_instruction(&module, map[6] - 1u,
                &final_branch) != OIR_STATUS_OK ||
            final_branch.opcode_id != OIR_OP_BRANCH ||
            oir_module_get_operand(&module, final_branch.first_operand,
                &branch_target) != OIR_STATUS_OK ||
            branch_target.kind != OIR_OPERAND_BLOCK ||
            branch_target.reference_id != 3u)
            goto done;
    }
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction instruction;
        if (oir_module_get_instruction(&module, i, &instruction) != OIR_STATUS_OK)
            goto done;
        if (instruction.opcode_id == OIR_OP_ADD) ++add_count;
        if (instruction.opcode_id == OIR_OP_COND_BRANCH) goto done;
    }
    if (add_count != expected_iterations) goto done;
    {
        OirCfgAnalysis* cfg = NULL;
        OirLoopAnalysis* loops = NULL;
        uint32_t loop_count = 99u;
        if (oir_cfg_analysis_create_from_module(&module, &cfg) != OIR_STATUS_OK ||
            oir_loop_analysis_create(cfg, &loops) != OIR_STATUS_OK ||
            oir_loop_analysis_get_loop_count(loops, &loop_count) != OIR_STATUS_OK ||
            loop_count != 0u) {
            oir_loop_analysis_destroy(loops);
            oir_cfg_analysis_destroy(cfg);
            goto done;
        }
        oir_loop_analysis_destroy(loops);
        oir_cfg_analysis_destroy(cfg);
    }
    ok = 1;
done:
    free(output); free(map); free(clone_ids); free(clone_origins);
    return ok;
}

static int run_rejected(uint64_t initial, uint64_t step, uint64_t bound) {
    uint8_t input[2048];
    size_t input_length = 0u, output_length = 0u;
    uint8_t* output = NULL;
    uint32_t* map = NULL;
    uint32_t* clone_ids = NULL;
    uint32_t* clone_origins = NULL;
    uint32_t map_count = 0u, clone_count = 0u, iterations = 0u;
    OirOptimizerPassStatus status;
    if (!build_loop(input, sizeof(input), &input_length, initial, step, bound))
        return 0;
    status = oir_optimizer_loop_unroll(input, input_length, &output,
        &output_length, &map, &map_count, &clone_ids, &clone_origins,
        &clone_count, &iterations);
    free(output); free(map); free(clone_ids); free(clone_origins);
    return status == OIR_OPTIMIZER_PASS_NO_CHANGE &&
        output == NULL && map == NULL && clone_ids == NULL &&
        clone_origins == NULL && output_length == 0u &&
        map_count == 0u && clone_count == 0u && iterations == 0u;
}

int main(void) {
    if (!run_unroll(1u, 1u, 0u) ||
        !run_unroll(2u, 2u, 1u) ||
        !run_unroll(8u, 8u, 7u) ||
        !run_rejected(0u, 1u, 9u) ||
        !run_rejected(0u, 0u, 8u)) {
        fprintf(stderr, "loop unrolling test fixture failed\n");
        return 1;
    }
    return 0;
}
