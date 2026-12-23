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
    OirModuleType types[4];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[5];
    OirModuleInstruction instructions[6];
    OirModuleOperand operands[8];
    OirModuleFunctionSignature signatures[1];
    OirModuleInput input;
    uint32_t i;

    memset(types, 0, sizeof(types));
    types[0].id = 1u;
    types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 64u;
    types[1].id = 2u;
    types[1].kind = OIR_MODULE_TYPE_FLOAT;
    types[1].bit_width = 64u;
    types[1].flags = OIR_MODULE_TYPE_FLAG_FLOAT_BINARY;
    types[2].id = 3u;
    types[2].kind = OIR_MODULE_TYPE_BOOLEAN;
    types[2].bit_width = 1u;
    types[3].id = 4u;
    types[3].kind = OIR_MODULE_TYPE_FUNCTION;

    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u;
    functions[0].name_offset = 0u;
    functions[0].name_length = 1u;
    functions[0].function_type_id = 4u;
    functions[0].entry_block_id = 1u;

    memset(blocks, 0, sizeof(blocks));
    blocks[0].id = 1u;
    blocks[0].function_id = 1u;
    blocks[0].first_instruction = 0u;
    blocks[0].instruction_count = 6u;

    memset(values, 0, sizeof(values));
    for (i = 0u; i < 5u; ++i) {
        values[i].id = i + 1u;
        values[i].type_id = i == 1u ? 2u : (i == 2u ? 3u : 1u);
        values[i].defining_instruction_id = i + 1u;
    }

    memset(instructions, 0, sizeof(instructions));
    instructions[0] = (OirModuleInstruction){1u,1u,OIR_OP_CONST_INT,0u,1u,0u,1u};
    instructions[1] = (OirModuleInstruction){2u,1u,OIR_OP_CONST_FLOAT,0u,2u,1u,1u};
    instructions[2] = (OirModuleInstruction){3u,1u,OIR_OP_ADD,0u,3u,2u,2u};
    instructions[3] = (OirModuleInstruction){4u,1u,OIR_OP_CONST_BOOL,0u,4u,4u,1u};
    instructions[4] = (OirModuleInstruction){5u,1u,OIR_OP_ADD,0u,5u,5u,2u};
    instructions[5] = (OirModuleInstruction){6u,1u,OIR_OP_RETURN,0u,0u,7u,1u};

    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[0].immediate = 1u;
    operands[1].kind = OIR_OPERAND_FLOAT_IMMEDIATE;
    operands[1].immediate = UINT64_C(0x3ff0000000000000);
    operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = 1u;
    operands[3].kind = OIR_OPERAND_VALUE; operands[3].reference_id = 1u;
    operands[4].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[4].immediate = 1u;
    operands[5].kind = OIR_OPERAND_VALUE; operands[5].reference_id = 1u;
    operands[6].kind = OIR_OPERAND_VALUE; operands[6].reference_id = 1u;
    operands[7].kind = OIR_OPERAND_VALUE; operands[7].reference_id = 3u;

    memset(signatures, 0, sizeof(signatures));
    signatures[0].function_type_id = 4u;
    signatures[0].return_type_id = 1u;
    signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 4u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 5u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 8u;
    input.strings = (const uint8_t*)"f"; input.strings_length = 1u;
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    return oir_module_write(output, capacity, &input, out_length) == OIR_STATUS_OK;
}

static void make_cpu(OccTargetDevice* cpu) {
    static const uint16_t required_opcodes[] = {
        OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT, OIR_OP_CONST_BOOL,
        OIR_OP_ADD, OIR_OP_SUB, OIR_OP_MUL, OIR_OP_NEG,
        OIR_OP_BIT_AND, OIR_OP_BIT_OR, OIR_OP_BIT_XOR, OIR_OP_BIT_NOT,
        OIR_OP_CMP_EQ, OIR_OP_CMP_NE, OIR_OP_CMP_LT,
        OIR_OP_CMP_LE, OIR_OP_CMP_GT, OIR_OP_CMP_GE
    };
    uint32_t i;
    memset(cpu, 0, sizeof(*cpu));
    cpu->issue_width = 3u;
    cpu->scheduling_complete = 1u;
    cpu->functional_unit_count = 2u;
    strcpy(cpu->functional_units[0].id, "const");
    cpu->functional_units[0].capacity_per_cycle = 3u;
    strcpy(cpu->functional_units[1].id, "alu");
    cpu->functional_units[1].capacity_per_cycle = 2u;
    cpu->opcode_cost_count = (uint32_t)(sizeof(required_opcodes) /
        sizeof(required_opcodes[0]));
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        cost->opcode_id = required_opcodes[i];
        strcpy(cost->functional_unit_id, i < 3u ? "const" : "alu");
        cost->latency_cycles =
            (required_opcodes[i] == OIR_OP_ADD ||
             required_opcodes[i] == OIR_OP_SUB ||
             required_opcodes[i] == OIR_OP_MUL) ? 3u : 1u;
        cost->initiation_interval_cycles = 1u;
    }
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
    uint32_t expected[] = {
        OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT, OIR_OP_CONST_BOOL,
        OIR_OP_ADD, OIR_OP_ADD, OIR_OP_RETURN
    };
    uint32_t i;

    assert(make_module(input, sizeof(input), &input_length));
    make_cpu(&cpu);
    assert(oir_optimizer_schedule_basic_blocks(input, input_length,
        &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && output_length == input_length);
    assert(map_count == 6u && reordered_blocks == 1u && moved > 0u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    for (i = 0u; i < 6u; ++i) {
        assert(oir_module_get_instruction(&view, i, &instruction) == OIR_STATUS_OK);
        assert(instruction.opcode_id == expected[i]);
    }
    /* Both ADD operations are ready together, but II=1 permits only one
     * start in a cycle; their deterministic scheduled positions differ. */
    assert(id_map[3] != id_map[4]);
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &repeated, &repeated_length, &repeated_map, &repeated_map_count,
        &repeated_blocks, &repeated_moved) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(repeated_length == output_length &&
        memcmp(repeated, output, output_length) == 0);
    assert(repeated_map_count == map_count &&
        memcmp(repeated_map, id_map, map_count * sizeof(uint32_t)) == 0);

    free(output); free(id_map); free(repeated); free(repeated_map);
    output = NULL; id_map = NULL;
    cpu.opcode_cost_count = 3u; /* Incomplete Pass 13 coverage is rejected. */
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);
    cpu.opcode_cost_count = 17u;
    cpu.scheduling_complete = 0u;
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);

    puts("O4 target-aware basic-block scheduler fixtures authored.");
    return 0;
}
