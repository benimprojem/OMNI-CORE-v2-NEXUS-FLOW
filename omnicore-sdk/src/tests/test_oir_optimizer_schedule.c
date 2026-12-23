#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_optimizer_schedule.h"
#include "oir_module.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int make_module(uint8_t* output, size_t capacity, size_t* out_length) {
    OirModuleType types[2];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[7];
    OirModuleInstruction instructions[8];
    OirModuleOperand operands[11];
    OirModuleFunctionSignature signatures[1];
    OirModuleInput input;
    uint32_t i;

    memset(types, 0, sizeof(types));
    types[0].id = 1u;
    types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 64u;
    types[1].id = 2u;
    types[1].kind = OIR_MODULE_TYPE_FUNCTION;

    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u;
    functions[0].name_offset = 0u;
    functions[0].name_length = 1u;
    functions[0].function_type_id = 2u;
    functions[0].entry_block_id = 1u;

    memset(blocks, 0, sizeof(blocks));
    blocks[0].id = 1u;
    blocks[0].function_id = 1u;
    blocks[0].first_instruction = 0u;
    blocks[0].instruction_count = 8u;

    memset(values, 0, sizeof(values));
    for (i = 0u; i < 7u; ++i) {
        values[i].id = i + 1u;
        values[i].type_id = 1u;
        values[i].defining_instruction_id = i + 1u;
    }

    memset(instructions, 0, sizeof(instructions));
    instructions[0] = (OirModuleInstruction){1u,1u,OIR_OP_CONST_INT,0u,1u,0u,1u};
    instructions[1] = (OirModuleInstruction){2u,1u,OIR_OP_CONST_INT,0u,2u,1u,1u};
    instructions[2] = (OirModuleInstruction){3u,1u,OIR_OP_ADD,0u,3u,2u,2u};
    instructions[3] = (OirModuleInstruction){4u,1u,OIR_OP_CONST_INT,0u,4u,4u,1u};
    instructions[4] = (OirModuleInstruction){5u,1u,OIR_OP_ADD,0u,5u,5u,2u};
    instructions[5] = (OirModuleInstruction){6u,1u,OIR_OP_CONST_INT,0u,6u,7u,1u};
    instructions[6] = (OirModuleInstruction){7u,1u,OIR_OP_ADD,0u,7u,8u,2u};
    instructions[7] = (OirModuleInstruction){8u,1u,OIR_OP_RETURN,0u,0u,10u,1u};

    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 1u;
    operands[1].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[1].immediate = 2u;
    operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = 1u;
    operands[3].kind = OIR_OPERAND_VALUE; operands[3].reference_id = 2u;
    operands[4].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[4].immediate = 4u;
    operands[5].kind = OIR_OPERAND_VALUE; operands[5].reference_id = 3u;
    operands[6].kind = OIR_OPERAND_VALUE; operands[6].reference_id = 4u;
    operands[7].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[7].immediate = 6u;
    operands[8].kind = OIR_OPERAND_VALUE; operands[8].reference_id = 4u;
    operands[9].kind = OIR_OPERAND_VALUE; operands[9].reference_id = 6u;
    operands[10].kind = OIR_OPERAND_VALUE; operands[10].reference_id = 5u;

    memset(signatures, 0, sizeof(signatures));
    signatures[0].function_type_id = 2u;
    signatures[0].return_type_id = 1u;
    signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 7u;
    input.instructions = instructions; input.instruction_count = 8u;
    input.operands = operands; input.operand_count = 11u;
    input.strings = (const uint8_t*)"f"; input.strings_length = 1u;
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    return oir_module_write(output, capacity, &input, out_length) == OIR_STATUS_OK;
}

static void make_cpu(OccTargetDevice* cpu) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->issue_width = 2u;
    cpu->scheduling_complete = 1u;
    cpu->functional_unit_count = 2u;
    strcpy(cpu->functional_units[0].id, "const");
    cpu->functional_units[0].capacity_per_cycle = 2u;
    strcpy(cpu->functional_units[1].id, "alu");
    cpu->functional_units[1].capacity_per_cycle = 2u;
    cpu->opcode_cost_count = 2u;
    cpu->opcode_costs[0].opcode_id = OIR_OP_CONST_INT;
    strcpy(cpu->opcode_costs[0].functional_unit_id, "const");
    cpu->opcode_costs[0].latency_cycles = 1u;
    cpu->opcode_costs[0].initiation_interval_cycles = 1u;
    cpu->opcode_costs[1].opcode_id = OIR_OP_ADD;
    strcpy(cpu->opcode_costs[1].functional_unit_id, "alu");
    cpu->opcode_costs[1].latency_cycles = 3u;
    cpu->opcode_costs[1].initiation_interval_cycles = 1u;
}

int main(void) {
    uint8_t input[4096];
    uint8_t* output = NULL;
    uint8_t* repeated = NULL;
    size_t input_length = 0u, output_length = 0u, repeated_length = 0u;
    uint32_t* id_map = NULL;
    uint32_t map_count = 0u, reordered_blocks = 0u, moved = 0u;
    uint32_t* repeated_map = NULL;
    uint32_t repeated_map_count = 0u, repeated_blocks = 0u, repeated_moved = 0u;
    OccTargetDevice cpu;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirOptimizerPassStatus pass_status;
    uint32_t expected[] = {
        OIR_OP_CONST_INT, OIR_OP_CONST_INT, OIR_OP_CONST_INT,
        OIR_OP_CONST_INT, OIR_OP_ADD, OIR_OP_ADD, OIR_OP_ADD, OIR_OP_RETURN
    };
    uint32_t i;

    assert(make_module(input, sizeof(input), &input_length));
    make_cpu(&cpu);
    pass_status = oir_optimizer_schedule_basic_blocks(input, input_length,
        &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved);
    assert(pass_status == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && output_length == input_length);
    assert(map_count == 8u && reordered_blocks == 1u && moved > 0u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    for (i = 0u; i < 8u; ++i) {
        assert(oir_module_get_instruction(&view, i, &instruction) == OIR_STATUS_OK);
        assert(instruction.opcode_id == expected[i]);
    }
    /* The two ADDs whose inputs are available together cannot issue in the
     * same cycle because their opcode initiation interval is one cycle. */
    assert(id_map[2] != 0u && id_map[6] != 0u);
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &repeated, &repeated_length, &repeated_map, &repeated_map_count,
        &repeated_blocks, &repeated_moved) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(repeated_length == output_length &&
        memcmp(repeated, output, output_length) == 0);
    assert(repeated_map_count == map_count &&
        memcmp(repeated_map, id_map, map_count * sizeof(uint32_t)) == 0);

    free(output); free(id_map); free(repeated); free(repeated_map);
    output = NULL; id_map = NULL;
    cpu.opcode_cost_count = 1u; /* Missing ADD cost leaves the block unchanged. */
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);
    cpu.opcode_cost_count = 2u;
    cpu.scheduling_complete = 0u;
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);

    puts("O4 target-aware basic-block scheduler fixtures authored.");
    return 0;
}
