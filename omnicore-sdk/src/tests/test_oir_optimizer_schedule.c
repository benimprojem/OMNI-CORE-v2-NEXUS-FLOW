#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_optimizer_schedule.h"
#include "oir_module.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int make_module(uint8_t* output, size_t capacity, size_t* out_length,
                       int independent_mul, int float_add, uint32_t integer_width) {
    OirModuleType types[4];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[7];
    OirModuleInstruction instructions[8];
    OirModuleOperand operands[11];
    OirModuleFunctionSignature signatures[1];
    OirModuleFunctionEffect effects[1];

    memset(types, 0, sizeof(types));
    types[0].id = 1u;
    types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = integer_width;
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
    blocks[0].instruction_count = 8u;

    memset(values, 0, sizeof(values));
    values[0] = (OirModuleValue){1u, 1u, 1u, 0u};
    values[1] = (OirModuleValue){2u, 1u, 2u, 0u};
    values[2] = (OirModuleValue){3u, 2u, 3u, 0u};
    values[3] = (OirModuleValue){4u, float_add ? 2u : 1u, 4u, 0u};
    values[4] = (OirModuleValue){5u, 3u, 5u, 0u};
    values[5] = (OirModuleValue){6u, 1u, 6u, 0u};
    values[6] = (OirModuleValue){7u, 1u, 7u, 0u};

    memset(instructions, 0, sizeof(instructions));
    instructions[0] = (OirModuleInstruction){1u,1u,OIR_OP_CONST_INT,0u,1u,0u,1u};
    instructions[1] = (OirModuleInstruction){2u,1u,OIR_OP_CONST_INT,0u,2u,1u,1u};
    instructions[2] = (OirModuleInstruction){3u,1u,OIR_OP_CONST_FLOAT,0u,3u,2u,1u};
    instructions[3] = (OirModuleInstruction){4u,1u,OIR_OP_ADD,0u,4u,3u,2u};
    instructions[4] = (OirModuleInstruction){5u,1u,OIR_OP_CONST_BOOL,0u,5u,5u,1u};
    instructions[5] = (OirModuleInstruction){6u,1u,OIR_OP_SUB,0u,6u,6u,2u};
    instructions[6] = (OirModuleInstruction){7u,1u,OIR_OP_MUL,0u,7u,8u,2u};
    instructions[7] = (OirModuleInstruction){8u,1u,OIR_OP_RETURN,0u,0u,10u,1u};

    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[0].immediate = 1u;
    operands[1].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[1].immediate = 2u;
    operands[2].kind = OIR_OPERAND_FLOAT_IMMEDIATE;
    operands[2].immediate = UINT64_C(0x3ff0000000000000);
    operands[3].kind = OIR_OPERAND_VALUE; operands[3].reference_id = float_add ? 3u : 1u;
    operands[4].kind = OIR_OPERAND_VALUE; operands[4].reference_id = float_add ? 3u : 1u;
    operands[5].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[5].immediate = 1u;
    operands[6].kind = OIR_OPERAND_VALUE; operands[6].reference_id = 1u;
    operands[7].kind = OIR_OPERAND_VALUE; operands[7].reference_id = 2u;
    operands[8].kind = OIR_OPERAND_VALUE; operands[8].reference_id = 1u;
    operands[9].kind = OIR_OPERAND_VALUE;
    operands[9].reference_id = (independent_mul || float_add) ? 2u : 4u;
    operands[10].kind = OIR_OPERAND_VALUE; operands[10].reference_id = 7u;

    memset(signatures, 0, sizeof(signatures));
    signatures[0].function_type_id = 4u;
    signatures[0].return_type_id = 1u;
    signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    memset(effects, 0, sizeof(effects));
    effects[0].function_id = 1u;

    {
        OirModuleInput input;
        memset(&input, 0, sizeof(input));
        input.types = types; input.type_count = 4u;
        input.functions = functions; input.function_count = 1u;
        input.blocks = blocks; input.block_count = 1u;
        input.values = values; input.value_count = 7u;
        input.instructions = instructions; input.instruction_count = 8u;
        input.operands = operands; input.operand_count = 11u;
        input.strings = (const uint8_t*)"f"; input.strings_length = 1u;
        input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
        input.check_registry_major = 1u;
        input.fault_registry_major = 1u;
        input.function_signatures = signatures; input.function_signature_count = 1u;
        input.function_effects = effects; input.function_effect_count = 1u;
        return oir_module_write(output, capacity, &input, out_length) == OIR_STATUS_OK;
    }
}

static int make_comparison_module(uint8_t* output, size_t capacity,
                                    size_t* out_length) {
    OirModuleType types[3];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[3];
    OirModuleInstruction instructions[4];
    OirModuleOperand operands[5];
    OirModuleFunctionSignature signatures[1];
    OirModuleFunctionEffect effects[1];

    memset(types,0,sizeof(types));
    types[0].id=1u; types[0].kind=OIR_MODULE_TYPE_INTEGER; types[0].bit_width=64u;
    types[1].id=2u; types[1].kind=OIR_MODULE_TYPE_BOOLEAN; types[1].bit_width=1u;
    types[2].id=3u; types[2].kind=OIR_MODULE_TYPE_FUNCTION;
    memset(functions,0,sizeof(functions));
    functions[0].id=1u; functions[0].name_offset=0u; functions[0].name_length=1u;
    functions[0].function_type_id=3u; functions[0].entry_block_id=1u;
    memset(blocks,0,sizeof(blocks));
    blocks[0].id=1u; blocks[0].function_id=1u; blocks[0].first_instruction=0u;
    blocks[0].instruction_count=4u;
    memset(values,0,sizeof(values));
    values[0]=(OirModuleValue){1u,1u,1u,0u};
    values[1]=(OirModuleValue){2u,1u,2u,0u};
    values[2]=(OirModuleValue){3u,2u,3u,0u};
    memset(instructions,0,sizeof(instructions));
    instructions[0]=(OirModuleInstruction){1u,1u,OIR_OP_CONST_INT,0u,1u,0u,1u};
    instructions[1]=(OirModuleInstruction){2u,1u,OIR_OP_CONST_INT,0u,2u,1u,1u};
    instructions[2]=(OirModuleInstruction){3u,1u,OIR_OP_CMP_EQ,0u,3u,2u,2u};
    instructions[3]=(OirModuleInstruction){4u,1u,OIR_OP_RETURN,0u,0u,4u,1u};
    memset(operands,0,sizeof(operands));
    operands[0].kind=OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate=7u;
    operands[1].kind=OIR_OPERAND_INTEGER_IMMEDIATE; operands[1].immediate=9u;
    operands[2].kind=OIR_OPERAND_VALUE; operands[2].reference_id=1u;
    operands[3].kind=OIR_OPERAND_VALUE; operands[3].reference_id=2u;
    operands[4].kind=OIR_OPERAND_VALUE; operands[4].reference_id=3u;
    memset(signatures,0,sizeof(signatures));
    signatures[0].function_type_id=3u; signatures[0].return_type_id=2u;
    signatures[0].calling_convention=OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    memset(effects,0,sizeof(effects)); effects[0].function_id=1u;
    {
        OirModuleInput input;
        memset(&input,0,sizeof(input));
        input.types=types; input.type_count=3u;
        input.functions=functions; input.function_count=1u;
        input.blocks=blocks; input.block_count=1u;
        input.values=values; input.value_count=3u;
        input.instructions=instructions; input.instruction_count=4u;
        input.operands=operands; input.operand_count=5u;
        input.strings=(const uint8_t*)"f"; input.strings_length=1u;
        input.schema_minor=OIR_MODULE_SCHEMA_MINOR;
        input.check_registry_major=1u; input.fault_registry_major=1u;
        input.function_signatures=signatures; input.function_signature_count=1u;
        input.function_effects=effects; input.function_effect_count=1u;
        return oir_module_write(output,capacity,&input,out_length)==OIR_STATUS_OK;
    }
}

static int make_zero_idiom_module(uint8_t* output, size_t capacity,
                                    size_t* out_length, uint16_t opcode_id) {
    OirModuleType types[2];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[2];
    OirModuleInstruction instructions[3];
    OirModuleOperand operands[4];
    OirModuleFunctionSignature signatures[1];
    OirModuleFunctionEffect effects[1];

    memset(types, 0, sizeof(types));
    types[0].id = 1u; types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 64u;
    types[1].id = 2u; types[1].kind = OIR_MODULE_TYPE_FUNCTION;
    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u; functions[0].name_offset = 0u;
    functions[0].name_length = 1u; functions[0].function_type_id = 2u;
    functions[0].entry_block_id = 1u;
    memset(blocks, 0, sizeof(blocks));
    blocks[0].id = 1u; blocks[0].function_id = 1u;
    blocks[0].first_instruction = 0u; blocks[0].instruction_count = 3u;
    memset(values, 0, sizeof(values));
    values[0] = (OirModuleValue){1u, 1u, 1u, 0u};
    values[1] = (OirModuleValue){2u, 1u, 2u, 0u};
    memset(instructions, 0, sizeof(instructions));
    instructions[0] = (OirModuleInstruction){1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u};
    instructions[1] = (OirModuleInstruction){2u, 1u, opcode_id, 0u, 2u, 1u, 2u};
    instructions[2] = (OirModuleInstruction){3u, 1u, OIR_OP_RETURN, 0u, 0u, 3u, 1u};
    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    operands[0].immediate = 7u;
    operands[1].kind = OIR_OPERAND_VALUE; operands[1].reference_id = 1u;
    operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = 1u;
    operands[3].kind = OIR_OPERAND_VALUE; operands[3].reference_id = 2u;
    memset(signatures, 0, sizeof(signatures));
    signatures[0].function_type_id = 2u;
    signatures[0].return_type_id = 1u;
    signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    memset(effects, 0, sizeof(effects));
    effects[0].function_id = 1u;
    {
        OirModuleInput input;
        memset(&input, 0, sizeof(input));
        input.types = types; input.type_count = 2u;
        input.functions = functions; input.function_count = 1u;
        input.blocks = blocks; input.block_count = 1u;
        input.values = values; input.value_count = 2u;
        input.instructions = instructions; input.instruction_count = 3u;
        input.operands = operands; input.operand_count = 4u;
        input.strings = (const uint8_t*)"f"; input.strings_length = 1u;
        input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
        input.check_registry_major = 1u; input.fault_registry_major = 1u;
        input.function_signatures = signatures; input.function_signature_count = 1u;
        input.function_effects = effects; input.function_effect_count = 1u;
        return oir_module_write(output, capacity, &input, out_length) == OIR_STATUS_OK;
    }
}

static void make_cpu(OccTargetDevice* cpu) {
    static const uint16_t required_opcodes[] = {
        OIR_OP_ADD, OIR_OP_SUB, OIR_OP_MUL, OIR_OP_NEG,
        OIR_OP_BIT_AND, OIR_OP_BIT_OR, OIR_OP_BIT_XOR, OIR_OP_BIT_NOT
    };
    uint32_t i;
    memset(cpu, 0, sizeof(*cpu));
    cpu->issue_width = 3u;
    cpu->scheduling_complete = 1u;
    cpu->execution_resource_count = 3u;
    strcpy(cpu->execution_resources[0].id, "alu");
    cpu->execution_resources[0].capacity_per_cycle = 1u;
    strcpy(cpu->execution_resources[1].id, "mul");
    cpu->execution_resources[1].capacity_per_cycle = 1u;
    strcpy(cpu->execution_resources[2].id, "vec");
    cpu->execution_resources[2].capacity_per_cycle = 1u;
    cpu->opcode_cost_count = (uint32_t)(sizeof(required_opcodes) /
        sizeof(required_opcodes[0]));
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        cost->opcode_id = required_opcodes[i];
        cost->alternatives[0].resource_count = 1u;
        cost->alternatives[0].resource_indices[0] =
            required_opcodes[i] == OIR_OP_MUL ? 1u : 0u;
        cost->alternative_count = 1u;
        cost->latency_cycles = 1u;
        cost->initiation_interval_cycles =
            required_opcodes[i] == OIR_OP_ADD ? 2u : 1u;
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
        OIR_OP_CONST_INT, OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT,
        OIR_OP_CONST_BOOL, OIR_OP_ADD, OIR_OP_MUL, OIR_OP_SUB, OIR_OP_RETURN
    };
    uint32_t i;
    uint8_t group_input[4096];
    uint8_t float_input[4096], narrow_input[4096], comparison_input[4096];
    uint8_t zero_idiom_input[4096];
    size_t zero_idiom_length = 0u;
    size_t float_input_length = 0u, narrow_input_length = 0u, comparison_input_length = 0u;
    uint8_t* group_output = NULL;
    size_t group_input_length = 0u, group_output_length = 0u;
    uint32_t* group_map = NULL;
    uint32_t group_map_count = 0u, group_blocks = 0u, group_moved = 0u;
    OccTargetDevice group_cpu;
    OirModuleView group_view;

    assert(make_module(input, sizeof(input), &input_length, 0, 0, 64u));
    make_cpu(&cpu);
    assert(oir_optimizer_schedule_basic_blocks(input, input_length,
        &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && output_length == input_length);
    assert(map_count == 8u && reordered_blocks == 1u && moved > 0u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    for (i = 0u; i < 8u; ++i) {
        assert(oir_module_get_instruction(&view, i, &instruction) == OIR_STATUS_OK);
        assert(instruction.opcode_id == expected[i]);
    }
    /* ADD and SUB share one ALU lane. ADD has II=2; the dependent MUL becomes
     * ready after ADD on its own unit, so it must issue before independent SUB.
     * A per-opcode lane tracker would
     * incorrectly allow SUB into the ALU lane in the immediately following cycle. */
    assert(id_map[5] > id_map[6]);
    assert(id_map[3] != id_map[5]);
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &repeated, &repeated_length, &repeated_map, &repeated_map_count,
        &repeated_blocks, &repeated_moved) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(repeated_length == output_length &&
        memcmp(repeated, output, output_length) == 0);
    assert(repeated_map_count == map_count &&
        memcmp(repeated_map, id_map, map_count * sizeof(uint32_t)) == 0);

    free(output); free(id_map); free(repeated); free(repeated_map);
    output = NULL; id_map = NULL;

    /* Floating-point and narrower integer forms have no schema 2.2
     * scheduling facts yet, so Pass 13 must leave those blocks unchanged. */
    assert(make_module(float_input, sizeof(float_input), &float_input_length,
        0, 1, 64u));
    assert(oir_optimizer_schedule_basic_blocks(float_input, float_input_length,
        &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);
    assert(make_module(narrow_input, sizeof(narrow_input), &narrow_input_length,
        0, 0, 32u));
    assert(oir_optimizer_schedule_basic_blocks(narrow_input, narrow_input_length,
        &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);

    /* SUB x,x and XOR x,x are Intel Core zeroing idioms. They are
     * handled at rename, not by the ordinary ALU-port scheduler. */
    assert(make_zero_idiom_module(zero_idiom_input, sizeof(zero_idiom_input),
        &zero_idiom_length, OIR_OP_SUB));
    assert(oir_optimizer_schedule_basic_blocks(zero_idiom_input,
        zero_idiom_length, &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);
    assert(make_zero_idiom_module(zero_idiom_input, sizeof(zero_idiom_input),
        &zero_idiom_length, OIR_OP_BIT_XOR));
    assert(oir_optimizer_schedule_basic_blocks(zero_idiom_input,
        zero_idiom_length, &cpu, &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);

    /* Comparisons produce booleans through a multi-instruction lowering
     * bundle; schema 2.2 has no bundle model, so the block remains unchanged. */
    assert(make_comparison_module(comparison_input,sizeof(comparison_input),
        &comparison_input_length));
    assert(oir_optimizer_schedule_basic_blocks(comparison_input,comparison_input_length,
        &cpu,&output,&output_length,&id_map,&map_count,
        &reordered_blocks,&moved)==OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output==NULL&&id_map==NULL);

    /* A higher-priority MUL occupies the MUL resource. ADD's first alternative
     * requires ALU+MUL and is therefore infeasible as a whole; the scheduler
     * must select the complete VEC alternative, leaving ALU available to SUB. */
    assert(make_module(group_input, sizeof(group_input), &group_input_length, 1, 0, 64u));
    make_cpu(&group_cpu);
    group_cpu.opcode_costs[0].latency_cycles = 2u; /* ADD */
    group_cpu.opcode_costs[0].alternative_count = 2u;
    group_cpu.opcode_costs[0].alternatives[0].resource_count = 2u;
    group_cpu.opcode_costs[0].alternatives[0].resource_indices[0] = 0u; /* ALU */
    group_cpu.opcode_costs[0].alternatives[0].resource_indices[1] = 1u; /* MUL */
    group_cpu.opcode_costs[0].alternatives[1].resource_count = 1u;
    group_cpu.opcode_costs[0].alternatives[1].resource_indices[0] = 2u; /* VEC */
    group_cpu.opcode_costs[1].latency_cycles = 1u; /* SUB */
    group_cpu.opcode_costs[2].latency_cycles = 3u; /* MUL priority */
    assert(oir_optimizer_schedule_basic_blocks(group_input, group_input_length,
        &group_cpu, &group_output, &group_output_length, &group_map,
        &group_map_count, &group_blocks, &group_moved) ==
        OIR_OPTIMIZER_PASS_CHANGED);
    assert(oir_module_open(group_output, group_output_length, &group_view) ==
        OIR_STATUS_OK);
    {
        const uint16_t group_expected[] = {
            OIR_OP_CONST_INT, OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT,
            OIR_OP_CONST_BOOL, OIR_OP_MUL, OIR_OP_ADD, OIR_OP_SUB, OIR_OP_RETURN
        };
        for (i = 0u; i < 8u; ++i) {
            assert(oir_module_get_instruction(&group_view, i, &instruction) ==
                OIR_STATUS_OK);
            assert(instruction.opcode_id == group_expected[i]);
        }
    }
    free(group_output);
    free(group_map);
    cpu.opcode_cost_count = 7u; /* Incomplete eight-opcode Pass 13 coverage is rejected. */
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && id_map == NULL);
    cpu.opcode_cost_count = 8u;
    cpu.scheduling_complete = 0u;
    assert(oir_optimizer_schedule_basic_blocks(input, input_length, &cpu,
        &output, &output_length, &id_map, &map_count,
        &reordered_blocks, &moved) == OIR_OPTIMIZER_PASS_NO_CHANGE);

    puts("O4 target-aware basic-block scheduler fixtures authored.");
    return 0;
}
