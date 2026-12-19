#ifdef NDEBUG
#undef NDEBUG
#endif

#include "oir_optimizer_sccp.h"

#include <assert.h>
#include <string.h>

static void expect_state(
    const OirOptimizerSccpLatticeValue* value,
    OirOptimizerSccpLatticeState state
) {
    assert(value->state == (uint8_t)state);
    if (state != OIR_OPTIMIZER_SCCP_CONSTANT) {
        assert(value->type_id == 0u);
        assert(value->bits == 0u);
    }
}


static void test_successor_indexed_edges(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u },
        { 2u, 1u, 2u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u }
    };
    OirModuleInput input;
    OirModuleView view;
    OirOptimizerSccpEdge* edges = NULL;
    uint32_t edge_count = 0u, newly_marked = 0u;
    uint8_t payload[512];
    size_t payload_length = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    input.types = types;
    input.type_count = 2u;
    input.functions = functions;
    input.function_count = 1u;
    input.blocks = blocks;
    input.block_count = 2u;
    input.values = values;
    input.value_count = 1u;
    input.instructions = instructions;
    input.instruction_count = 3u;
    input.operands = operands;
    input.operand_count = 4u;
    input.strings = name;
    input.strings_length = sizeof(name);

    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);

    assert(oir_optimizer_sccp_edges_create(&view, &edges, &edge_count) ==
        OIR_STATUS_OK);
    assert(edge_count == 2u);
    assert(edges[0].terminator_instruction_id == 2u);
    assert(edges[0].successor_index == 0u);
    assert(edges[1].terminator_instruction_id == 2u);
    assert(edges[1].successor_index == 1u);
    /* Parallel CFG edges to one destination remain distinct by successor slot. */
    assert(edges[0].target_block_id == 2u);
    assert(edges[1].target_block_id == 2u);
    assert(edges[0].executable == 0u && edges[1].executable == 0u);

    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        2u, 0u, &newly_marked) == OIR_STATUS_OK);
    assert(newly_marked == 1u);
    assert(edges[0].executable == 1u && edges[1].executable == 0u);
    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        2u, 0u, &newly_marked) == OIR_STATUS_OK);
    assert(newly_marked == 0u);
    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        2u, 1u, &newly_marked) == OIR_STATUS_OK);
    assert(newly_marked == 1u);
    assert(edges[0].executable == 1u && edges[1].executable == 1u);
    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        2u, 2u, &newly_marked) == OIR_STATUS_INVALID_ARGUMENT);

    oir_optimizer_sccp_edges_destroy(edges);
}


static void test_executable_edge_block_parameter_merge(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u },
        { 2u, 1u, 5u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 2u, 3u, 0u },
        { 4u, 2u, 0u, 0u },
        { 5u, 2u, 4u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_BIT_AND, 0u, 5u, 3u, 2u },
        { 5u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 5u, 3u },
        { 6u, 2u, OIR_OP_RETURN, 0u, 0u, 8u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 99u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 2u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 2u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument arguments[] = {
        { 5u, 0u, 0u, 2u },
        { 5u, 1u, 0u, 3u }
    };
    OirModuleInput input;
    OirModuleView view, incomplete_view;
    OirOptimizerSccpEdge* edges = NULL;
    OirOptimizerSccpLatticeValue lattice[6];
    OirOptimizerSccpLatticeValue merged, unchanged, evaluated;
    OirOptimizerSccpResult sccp_result, repeated_result;
    OirModuleView rewritten_view;
    OirModuleInstruction rewritten_instruction;
    OirModuleOperand rewritten_operand;
    uint32_t edge_count = 0u, newly_marked = 0u, i, rewritten_count = 0u;
    uint8_t payload[1024], rewritten_payload[1024], repeated_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u, repeated_length = 0u;
    uint32_t repeated_rewrites = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types;
    input.type_count = 3u;
    input.functions = functions;
    input.function_count = 1u;
    input.blocks = blocks;
    input.block_count = 2u;
    input.values = values;
    input.value_count = 5u;
    input.instructions = instructions;
    input.instruction_count = 6u;
    input.operands = operands;
    input.operand_count = 9u;
    input.strings = name;
    input.strings_length = sizeof(name);
    input.function_signatures = signature;
    input.function_signature_count = 1u;
    input.block_parameters = parameters;
    input.block_parameter_count = 1u;
    input.edge_arguments = arguments;
    input.edge_argument_count = 2u;

    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    /* The fixed-point driver follows the constant branch and merges only
       the selected successor's block argument. */
    memset(&sccp_result, 0, sizeof(sccp_result));
    assert(oir_optimizer_sccp_run(&view, &sccp_result) == OIR_STATUS_OK);
    assert(sccp_result.value_count == 5u);
    expect_state(&sccp_result.lattice_values[1], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(sccp_result.lattice_values[1].type_id == 1u &&
        sccp_result.lattice_values[1].bits == 1u);
    assert(sccp_result.lattice_values[2].bits == 42u);
    assert(sccp_result.lattice_values[3].bits == 99u);
    assert(sccp_result.lattice_values[4].type_id == 2u &&
        sccp_result.lattice_values[4].bits == 42u);
    assert(sccp_result.lattice_values[5].type_id == 2u &&
        sccp_result.lattice_values[5].bits == 34u);
    assert(sccp_result.edge_count == 2u);
    assert(sccp_result.edges[0].executable == 1u);
    assert(sccp_result.edges[1].executable == 0u);

    /* Only the proven BIT_AND result is rewritten; block parameter IDs,
       edge arguments and the rest of the instruction stream stay stable. */
    assert(oir_optimizer_sccp_rewrite(&view, &sccp_result,
        rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
        &rewritten_count) == OIR_STATUS_OK);
    assert(rewritten_count == 1u);
    assert(oir_module_open(rewritten_payload, rewritten_length,
        &rewritten_view) == OIR_STATUS_OK);
    assert(rewritten_view.instruction_count == view.instruction_count);
    assert(rewritten_view.operand_count == view.operand_count - 1u);
    assert(rewritten_view.block_parameter_count == view.block_parameter_count);
    assert(rewritten_view.edge_argument_count == view.edge_argument_count);
    assert(oir_module_get_instruction(&rewritten_view, 3u,
        &rewritten_instruction) == OIR_STATUS_OK);
    assert(rewritten_instruction.id == 4u &&
        rewritten_instruction.opcode_id == OIR_OP_CONST_INT &&
        rewritten_instruction.result_value_id == 5u &&
        rewritten_instruction.operand_count == 1u);
    assert(oir_module_get_operand(&rewritten_view,
        rewritten_instruction.first_operand, &rewritten_operand) == OIR_STATUS_OK);
    assert(rewritten_operand.kind == OIR_OPERAND_INTEGER_IMMEDIATE &&
        rewritten_operand.immediate == 34u);

    /* Rewriting an already rewritten module is byte-stable and idempotent. */
    memset(&repeated_result, 0, sizeof(repeated_result));
    assert(oir_optimizer_sccp_run(&rewritten_view, &repeated_result) ==
        OIR_STATUS_OK);
    assert(oir_optimizer_sccp_rewrite(&rewritten_view, &repeated_result,
        repeated_payload, sizeof(repeated_payload), &repeated_length,
        &repeated_rewrites) == OIR_STATUS_OK);
    assert(repeated_rewrites == 0u);
    assert(repeated_length == rewritten_length);
    assert(memcmp(repeated_payload, rewritten_payload, rewritten_length) == 0);
    oir_optimizer_sccp_result_destroy(&repeated_result);
    oir_optimizer_sccp_result_destroy(&sccp_result);
    assert(oir_optimizer_sccp_edges_create(&view, &edges, &edge_count) ==
        OIR_STATUS_OK);
    assert(edge_count == 2u);

    /* Literal producers enter the lattice with exact OIR type identity. */
    assert(oir_optimizer_sccp_evaluate_instruction(&view, 1u, lattice, 6u,
        &evaluated) == OIR_STATUS_OK);
    expect_state(&evaluated, OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(evaluated.type_id == 1u && evaluated.bits == 1u);
    assert(oir_optimizer_sccp_evaluate_instruction(&view, 2u, lattice, 6u,
        &evaluated) == OIR_STATUS_OK);
    expect_state(&evaluated, OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(evaluated.type_id == 2u && evaluated.bits == 42u);
    assert(oir_optimizer_sccp_lattice_constant(2u, 7u, &unchanged));
    evaluated = unchanged;
    assert(oir_optimizer_sccp_evaluate_instruction(&view, 5u, lattice, 6u,
        &evaluated) == OIR_STATUS_INVALID_SECTION);
    assert(memcmp(&evaluated, &unchanged, sizeof(evaluated)) == 0);

    for (i = 0u; i < 6u; ++i)
        oir_optimizer_sccp_lattice_undefined(&lattice[i]);
    assert(oir_optimizer_sccp_lattice_constant(1u, 1u, &lattice[1]));
    assert(oir_optimizer_sccp_lattice_constant(2u, 42u, &lattice[2]));
    assert(oir_optimizer_sccp_lattice_constant(2u, 99u, &lattice[3]));
    assert(oir_optimizer_sccp_evaluate_instruction(&view, 4u, lattice, 6u,
        &evaluated) == OIR_STATUS_OK);
    expect_state(&evaluated, OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(evaluated.type_id == 2u && evaluated.bits == 34u);

    /* No executable incoming edges leaves a non-entry parameter UNDEFINED. */
    assert(oir_optimizer_sccp_merge_block_parameter(&view, edges, edge_count,
        2u, 0u, lattice, 6u, &merged) == OIR_STATUS_OK);
    expect_state(&merged, OIR_OPTIMIZER_SCCP_UNDEFINED);

    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        5u, 0u, &newly_marked) == OIR_STATUS_OK);
    assert(newly_marked == 1u);
    assert(oir_optimizer_sccp_merge_block_parameter(&view, edges, edge_count,
        2u, 0u, lattice, 6u, &merged) == OIR_STATUS_OK);
    expect_state(&merged, OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(merged.type_id == 2u && merged.bits == 42u);

    assert(oir_optimizer_sccp_edge_mark_executable(edges, edge_count,
        5u, 1u, &newly_marked) == OIR_STATUS_OK);
    assert(newly_marked == 1u);
    assert(oir_optimizer_sccp_merge_block_parameter(&view, edges, edge_count,
        2u, 0u, lattice, 6u, &merged) == OIR_STATUS_OK);
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);

    /* A missing argument on an executable incoming edge is rejected. */
    incomplete_view = view;
    incomplete_view.edge_argument_count = 1u;
    assert(oir_optimizer_sccp_lattice_constant(2u, 7u, &unchanged));
    merged = unchanged;
    assert(oir_optimizer_sccp_merge_block_parameter(&incomplete_view, edges,
        edge_count, 2u, 0u, lattice, 6u, &merged) ==
        OIR_STATUS_INVALID_SECTION);
    assert(memcmp(&merged, &unchanged, sizeof(merged)) == 0);

    /* A constant false condition selects successor slot 1, even when both
       slots target the same block; the selected edge supplies value 99. */
    {
        OirModuleInput false_input = input;
        OirModuleOperand false_operands[9];
        OirOptimizerSccpResult false_result;
        memcpy(false_operands, operands, sizeof(false_operands));
        false_operands[0].immediate = 0u;
        false_input.operands = false_operands;
        payload_length = 0u;
        assert(oir_module_write(payload, sizeof(payload), &false_input,
            &payload_length) == OIR_STATUS_OK);
        assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
        memset(&false_result, 0, sizeof(false_result));
        assert(oir_optimizer_sccp_run(&view, &false_result) == OIR_STATUS_OK);
        assert(false_result.edges[0].executable == 0u);
        assert(false_result.edges[1].executable == 1u);
        expect_state(&false_result.lattice_values[4],
            OIR_OPTIMIZER_SCCP_CONSTANT);
        assert(false_result.lattice_values[4].bits == 99u);
        oir_optimizer_sccp_result_destroy(&false_result);
    }

    oir_optimizer_sccp_edges_destroy(edges);
}



static void test_sccp_diamond_and_loop_fixed_points(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType diamond_types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction diamond_functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock diamond_blocks[] = {
        { 1u, 1u, 0u, 1u }, { 2u, 1u, 1u, 2u },
        { 3u, 1u, 3u, 2u }, { 4u, 1u, 5u, 1u }
    };
    const OirModuleValue diamond_values[] = {
        { 1u, 1u, 0u, 0u }, { 2u, 2u, 2u, 0u },
        { 3u, 2u, 4u, 0u }, { 4u, 2u, 0u, 0u }
    };
    const OirModuleInstruction diamond_instructions[] = {
        { 1u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 0u, 3u },
        { 2u, 2u, OIR_OP_CONST_INT, 0u, 2u, 3u, 1u },
        { 3u, 2u, OIR_OP_BRANCH, 0u, 0u, 4u, 1u },
        { 4u, 3u, OIR_OP_CONST_INT, 0u, 3u, 5u, 1u },
        { 5u, 3u, OIR_OP_BRANCH, 0u, 0u, 6u, 1u },
        { 6u, 4u, OIR_OP_RETURN, 0u, 0u, 7u, 1u }
    };
    const OirModuleOperand diamond_operands[] = {
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 99u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleOperand diamond_equal_operands[] = {
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleFunctionSignature diamond_signature[] = {
        { 3u, 2u, 0u, 1u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const uint32_t diamond_parameter_types[] = { 1u };
    const OirModuleBlockParameter diamond_parameters[] = {
        { 1u, 0u, 1u, 0u }, { 4u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument diamond_arguments[] = {
        { 3u, 0u, 0u, 2u }, { 5u, 0u, 0u, 3u }
    };
    const OirModuleType loop_types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction loop_functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock loop_blocks[] = {
        { 1u, 1u, 0u, 2u }, { 2u, 1u, 2u, 1u },
        { 3u, 1u, 3u, 2u }, { 4u, 1u, 5u, 1u }
    };
    const OirModuleValue loop_values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 0u, 0u },
        { 3u, 1u, 4u, 0u }
    };
    const OirModuleInstruction loop_instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_BRANCH, 0u, 0u, 1u, 1u },
        { 3u, 2u, OIR_OP_COND_BRANCH, 0u, 0u, 2u, 3u },
        { 4u, 3u, OIR_OP_CONST_BOOL, 0u, 3u, 5u, 1u },
        { 5u, 3u, OIR_OP_BRANCH, 0u, 0u, 6u, 1u },
        { 6u, 4u, OIR_OP_RETURN, 0u, 0u, 7u, 1u }
    };
    const OirModuleOperand loop_operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    const OirModuleFunctionSignature loop_signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlockParameter loop_parameters[] = {
        { 2u, 0u, 2u, 0u }
    };
    const OirModuleEdgeArgument loop_arguments[] = {
        { 2u, 0u, 0u, 1u }, { 5u, 0u, 0u, 3u }
    };
    OirModuleInput input;
    OirModuleView view;
    OirOptimizerSccpResult result, repeated_result;
    uint8_t payload[2048], original_payload[2048];
    size_t payload_length = 0u;

    /* A two-arm diamond merges distinct constants to OVERDEFINED. */
    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = diamond_types; input.type_count = 3u;
    input.functions = diamond_functions; input.function_count = 1u;
    input.blocks = diamond_blocks; input.block_count = 4u;
    input.values = diamond_values; input.value_count = 4u;
    input.instructions = diamond_instructions; input.instruction_count = 6u;
    input.operands = diamond_operands; input.operand_count = 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = diamond_signature;
    input.function_signature_count = 1u;
    input.parameter_type_ids = diamond_parameter_types;
    input.parameter_type_count = 1u;
    input.block_parameters = diamond_parameters;
    input.block_parameter_count = 2u;
    input.edge_arguments = diamond_arguments;
    input.edge_argument_count = 2u;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    memcpy(original_payload, payload, payload_length);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    memset(&repeated_result, 0, sizeof(repeated_result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    assert(oir_optimizer_sccp_run(&view, &repeated_result) == OIR_STATUS_OK);
    assert(memcmp(result.lattice_values, repeated_result.lattice_values,
        ((size_t)result.value_count + 1u) * sizeof(*result.lattice_values)) == 0);
    assert(result.edge_count == repeated_result.edge_count);
    assert(memcmp(result.edges, repeated_result.edges,
        (size_t)result.edge_count * sizeof(*result.edges)) == 0);
    expect_state(&result.lattice_values[1], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(result.lattice_values[2].state == OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.lattice_values[3].state == OIR_OPTIMIZER_SCCP_CONSTANT);
    expect_state(&result.lattice_values[4], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(result.edge_count == 4u);
    for (uint32_t i = 0u; i < result.edge_count; ++i)
        assert(result.edges[i].executable == 1u);
    assert(memcmp(payload, original_payload, payload_length) == 0);
    {
        uint8_t unchanged_output[2048];
        size_t unchanged_length = 0u;
        uint32_t unchanged_count = 99u;
        assert(oir_optimizer_sccp_simplify_branches(&view, &result,
            unchanged_output, sizeof(unchanged_output), &unchanged_length,
            &unchanged_count) == OIR_STATUS_OK);
        assert(unchanged_count == 0u);
        /* An explicitly UNDEFINED condition is also never guessed. */
        oir_optimizer_sccp_lattice_undefined(&result.lattice_values[1]);
        unchanged_length = 0u;
        unchanged_count = 99u;
        assert(oir_optimizer_sccp_simplify_branches(&view, &result,
            unchanged_output, sizeof(unchanged_output), &unchanged_length,
            &unchanged_count) == OIR_STATUS_OK);
        assert(unchanged_count == 0u);
    }
    oir_optimizer_sccp_result_destroy(&repeated_result);
    oir_optimizer_sccp_result_destroy(&result);

    /* Equal constants from both diamond arms remain CONSTANT. */
    input.operands = diamond_equal_operands;
    payload_length = 0u;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[4], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.lattice_values[4].type_id == 2u &&
        result.lattice_values[4].bits == 42u);
    oir_optimizer_sccp_result_destroy(&result);

    /* A backedge changes a loop-header parameter and reopens the other arm. */
    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = loop_types; input.type_count = 2u;
    input.functions = loop_functions; input.function_count = 1u;
    input.blocks = loop_blocks; input.block_count = 4u;
    input.values = loop_values; input.value_count = 3u;
    input.instructions = loop_instructions; input.instruction_count = 6u;
    input.operands = loop_operands; input.operand_count = 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = loop_signature;
    input.function_signature_count = 1u;
    input.block_parameters = loop_parameters;
    input.block_parameter_count = 1u;
    input.edge_arguments = loop_arguments;
    input.edge_argument_count = 2u;
    payload_length = 0u;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[1], OIR_OPTIMIZER_SCCP_CONSTANT);
    expect_state(&result.lattice_values[2], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.edge_count == 4u);
    for (uint32_t i = 0u; i < result.edge_count; ++i)
        assert(result.edges[i].executable == 1u);
    oir_optimizer_sccp_result_destroy(&result);
}



static void test_rewrite_preserves_runtime_check_obligations(void) {
    static const uint8_t name[] = { 'f' };
    static const uint8_t runtime_payload[] = { 0x11u, 0x22u, 0x33u };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_BIT_AND, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleRuntimeCheckObligation obligation = {
        1u, 1u, OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED, 7u,
        3u, 0u, 3u, 1u, 1u, 2u, 2u, 0u, 3u
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result;
    OirModuleInstruction preserved_instruction;
    uint8_t payload[1024], rewritten_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u;
    uint32_t rewritten_count = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 4u;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 5u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.runtime_check_obligations = &obligation;
    input.runtime_check_obligation_count = 1u;
    input.runtime_check_payload = runtime_payload;
    input.runtime_check_payload_length = sizeof(runtime_payload);
    input.check_registry_major = 1u;
    input.fault_registry_major = 1u;

    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.lattice_values[3].bits == 3u);

    /* A runtime-check-associated instruction is not rewritten. The complete
       obligation table and payload survive the OIR_MODULE round trip. */
    assert(oir_optimizer_sccp_rewrite(&view, &result, rewritten_payload,
        sizeof(rewritten_payload), &rewritten_length,
        &rewritten_count) == OIR_STATUS_OK);
    assert(rewritten_count == 0u);
    assert(oir_module_open(rewritten_payload, rewritten_length,
        &rewritten_view) == OIR_STATUS_OK);
    assert(rewritten_view.runtime_check_obligation_count == 1u);
    assert(rewritten_view.runtime_check_payload_length ==
        sizeof(runtime_payload));
    assert(memcmp(rewritten_view.runtime_check_payload, runtime_payload,
        sizeof(runtime_payload)) == 0);
    assert(oir_module_get_instruction(&rewritten_view, 2u,
        &preserved_instruction) == OIR_STATUS_OK);
    assert(preserved_instruction.opcode_id == OIR_OP_BIT_AND &&
        preserved_instruction.result_value_id == 3u &&
        preserved_instruction.operand_count == 2u);
    oir_optimizer_sccp_result_destroy(&result);
}



static void test_rewrite_preserves_memory_effect_tables(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u },
        { 3u, OIR_MODULE_TYPE_POINTER, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }, { 4u, 3u, 0u, 0u },
        { 5u, 1u, 4u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_BIT_AND, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_LOAD, 0u, 5u, 4u, 1u },
        { 5u, 1u, OIR_OP_RETURN, 0u, 0u, 5u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 1u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const uint32_t parameter_types[] = { 3u };
    const OirModuleBlockParameter block_parameters[] = {
        { 1u, 0u, 4u, 0u }
    };
    const OirModuleAddressSpace address_spaces[] = {
        { OIR_MODULE_ADDRESS_SPACE_PRIVATE, 0u,
          OIR_MODULE_ADDRESS_CAP_READ | OIR_MODULE_ADDRESS_CAP_WRITE, 0u }
    };
    const OirModulePointerDescriptor pointers[] = {
        { 3u, 1u, OIR_MODULE_ADDRESS_SPACE_PRIVATE, 0u }
    };
    const OirModuleMemoryAccess memory_accesses[] = {
        { 4u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u }
    };
    const OirModuleFunctionEffect effects[] = {
        { 1u, OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY |
          OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP, 0u }
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result;
    OirModuleInstruction folded, preserved_load;
    OirModuleMemoryAccess decoded_access;
    OirModuleFunctionEffect decoded_effect;
    uint8_t payload[2048], rewritten_payload[2048];
    size_t payload_length = 0u, rewritten_length = 0u;
    uint32_t rewritten_count = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 6u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 5u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 6u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.parameter_type_ids = parameter_types; input.parameter_type_count = 1u;
    input.block_parameters = block_parameters; input.block_parameter_count = 1u;
    input.address_spaces = address_spaces; input.address_space_count = 1u;
    input.pointer_descriptors = pointers; input.pointer_descriptor_count = 1u;
    input.memory_accesses = memory_accesses; input.memory_access_count = 1u;
    input.function_effects = effects; input.function_effect_count = 1u;

    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.lattice_values[3].bits == 3u);
    assert(oir_optimizer_sccp_rewrite(&view, &result, rewritten_payload,
        sizeof(rewritten_payload), &rewritten_length,
        &rewritten_count) == OIR_STATUS_OK);
    assert(rewritten_count == 1u);
    assert(oir_module_open(rewritten_payload, rewritten_length,
        &rewritten_view) == OIR_STATUS_OK);
    assert(rewritten_view.address_space_count == 1u);
    assert(rewritten_view.pointer_descriptor_count == 1u);
    assert(rewritten_view.memory_access_count == 1u);
    assert(rewritten_view.function_effect_count == 1u);
    assert(rewritten_view.block_parameter_count == 1u);
    assert(oir_module_get_instruction(&rewritten_view, 2u, &folded) ==
        OIR_STATUS_OK);
    assert(folded.opcode_id == OIR_OP_CONST_INT &&
        folded.result_value_id == 3u && folded.operand_count == 1u);
    assert(oir_module_get_instruction(&rewritten_view, 3u,
        &preserved_load) == OIR_STATUS_OK);
    assert(preserved_load.opcode_id == OIR_OP_LOAD &&
        preserved_load.result_value_id == 5u);
    assert(oir_module_get_memory_access(&rewritten_view, 0u,
        &decoded_access) == OIR_STATUS_OK);
    assert(decoded_access.instruction_id == 4u &&
        decoded_access.access_type_id == 1u);
    assert(oir_module_get_function_effect(&rewritten_view, 0u,
        &decoded_effect) == OIR_STATUS_OK);
    assert(decoded_effect.function_id == 1u &&
        decoded_effect.effect_flags == (OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY |
            OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP));
    oir_optimizer_sccp_result_destroy(&result);
}



static void test_sccp_rejects_signed_and_may_trap_folding(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, OIR_MODULE_TYPE_FLAG_SIGNED },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_BIT_SHL, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleInput input;
    OirModuleView view;
    OirOptimizerSccpResult result;
    uint8_t payload[1024];
    size_t payload_length = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 3u;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 5u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[1], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    expect_state(&result.lattice_values[2], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    /* Shift is explicitly MAY_TRAP and is never evaluated by this allow-list. */
    expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_OVERDEFINED);
    oir_optimizer_sccp_result_destroy(&result);
}



static void test_sccp_unsigned_widths_and_comparison_rewrite(void) {
    static const uint8_t name[] = { 'f' };
    const uint16_t widths[] = { 8u, 16u, 32u, 64u };
    uint32_t width_index;
    for (width_index = 0u; width_index < 4u; ++width_index) {
        OirModuleType types[] = {
            { 1u, OIR_MODULE_TYPE_INTEGER, widths[width_index], 0u },
            { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
        };
        const OirModuleFunction functions[] = { { 1u, 0u, 1u, 2u, 1u } };
        const OirModuleBlock blocks[] = { { 1u, 1u, 0u, 4u } };
        const OirModuleValue values[] = {
            { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
            { 3u, 1u, 3u, 0u }
        };
        const OirModuleInstruction instructions[] = {
            { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
            { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
            { 3u, 1u, OIR_OP_BIT_AND, 0u, 3u, 2u, 2u },
            { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
        };
        OirModuleOperand operands[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
            { OIR_OPERAND_VALUE, 1u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 3u, 0u }
        };
        const OirModuleFunctionSignature signature[] = {
            { 2u, 1u, 0u, 0u,
              OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        OirModuleInput input;
        OirModuleView view;
        OirOptimizerSccpResult result;
        uint8_t payload[1024];
        size_t payload_length = 0u;
        uint64_t maximum = widths[width_index] == 64u ? UINT64_MAX :
            ((UINT64_C(1) << widths[width_index]) - UINT64_C(1));
        operands[0].immediate = maximum;
        memset(&input, 0, sizeof(input));
        input.schema_minor = 3u;
        input.types = types; input.type_count = 2u;
        input.functions = functions; input.function_count = 1u;
        input.blocks = blocks; input.block_count = 1u;
        input.values = values; input.value_count = 3u;
        input.instructions = instructions; input.instruction_count = 4u;
        input.operands = operands; input.operand_count = 5u;
        input.strings = name; input.strings_length = sizeof(name);
        input.function_signatures = signature; input.function_signature_count = 1u;
        assert(oir_module_write(payload, sizeof(payload), &input,
            &payload_length) == OIR_STATUS_OK);
        assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
        memset(&result, 0, sizeof(result));
        assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
        expect_state(&result.lattice_values[1], OIR_OPTIMIZER_SCCP_CONSTANT);
        expect_state(&result.lattice_values[2], OIR_OPTIMIZER_SCCP_CONSTANT);
        expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_CONSTANT);
        assert(result.lattice_values[1].bits == maximum);
        assert(result.lattice_values[2].bits == 1u);
        assert(result.lattice_values[3].bits == 1u);
        oir_optimizer_sccp_result_destroy(&result);
    }

    /* Unsigned comparison results retain boolean type and rewrite to CONST_BOOL. */
    {
        const OirModuleType types[] = {
            { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
            { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
            { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
        };
        const OirModuleFunction functions[] = { { 1u, 0u, 1u, 3u, 1u } };
        const OirModuleBlock blocks[] = { { 1u, 1u, 0u, 4u } };
        const OirModuleValue values[] = {
            { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
            { 3u, 2u, 3u, 0u }
        };
        const OirModuleInstruction instructions[] = {
            { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
            { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
            { 3u, 1u, OIR_OP_CMP_GT, 0u, 3u, 2u, 2u },
            { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
        };
        const OirModuleOperand operands[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
            { OIR_OPERAND_VALUE, 1u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 3u, 0u }
        };
        const OirModuleFunctionSignature signature[] = {
            { 3u, 2u, 0u, 0u,
              OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        OirModuleInput input;
        OirModuleView view, rewritten_view;
        OirOptimizerSccpResult result;
        OirModuleInstruction rewritten;
        OirModuleOperand immediate;
        uint8_t payload[1024], rewritten_payload[1024];
        size_t payload_length = 0u, rewritten_length = 0u;
        uint32_t rewritten_count = 0u;
        memset(&input, 0, sizeof(input));
        input.schema_minor = 3u;
        input.types = types; input.type_count = 3u;
        input.functions = functions; input.function_count = 1u;
        input.blocks = blocks; input.block_count = 1u;
        input.values = values; input.value_count = 3u;
        input.instructions = instructions; input.instruction_count = 4u;
        input.operands = operands; input.operand_count = 5u;
        input.strings = name; input.strings_length = sizeof(name);
        input.function_signatures = signature; input.function_signature_count = 1u;
        assert(oir_module_write(payload, sizeof(payload), &input,
            &payload_length) == OIR_STATUS_OK);
        assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
        memset(&result, 0, sizeof(result));
        assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
        expect_state(&result.lattice_values[3], OIR_OPTIMIZER_SCCP_CONSTANT);
        assert(result.lattice_values[3].type_id == 2u &&
            result.lattice_values[3].bits == 1u);
        assert(oir_optimizer_sccp_rewrite(&view, &result, rewritten_payload,
            sizeof(rewritten_payload), &rewritten_length,
            &rewritten_count) == OIR_STATUS_OK);
        assert(rewritten_count == 1u);
        assert(oir_module_open(rewritten_payload, rewritten_length,
            &rewritten_view) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&rewritten_view, 2u,
            &rewritten) == OIR_STATUS_OK);
        assert(rewritten.opcode_id == OIR_OP_CONST_BOOL &&
            rewritten.result_value_id == 3u);
        assert(oir_module_get_operand(&rewritten_view,
            rewritten.first_operand, &immediate) == OIR_STATUS_OK);
        assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE &&
            immediate.immediate == 1u);
        oir_optimizer_sccp_result_destroy(&result);
    }
}



static void test_sccp_pass9_constant_branch_rewrite(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u }, { 2u, 1u, 2u, 1u },
        { 3u, 1u, 3u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_UNREACHABLE, 0u, 0u, 4u, 0u },
        { 4u, 3u, OIR_OP_UNREACHABLE, 0u, 0u, 4u, 0u }
    };
    OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result, second_result;
    OirModuleInstruction branch;
    OirModuleOperand target;
    uint8_t payload[1024], rewritten_payload[1024], second_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u, second_length = 0u;
    uint32_t second_rewritten_count = 0u;
    uint32_t rewritten_count = 0u, selected;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 3u;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;

    for (selected = 0u; selected < 2u; ++selected) {
        operands[0].immediate = selected == 0u ? 1u : 0u;
        payload_length = rewritten_length = 0u;
        assert(oir_module_write(payload, sizeof(payload), &input,
            &payload_length) == OIR_STATUS_OK);
        assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
        memset(&result, 0, sizeof(result));
        assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
        assert(result.edges[0].executable == (selected == 0u ? 1u : 0u));
        assert(result.edges[1].executable == (selected == 0u ? 0u : 1u));
        if (selected == 0u) {
            OirOptimizerSccpEdge saved_edge = result.edges[0];
            uint8_t sentinel[sizeof(rewritten_payload)];
            memset(rewritten_payload, 0xa5, sizeof(rewritten_payload));
            memcpy(sentinel, rewritten_payload, sizeof(sentinel));
            result.edges[0].target_block_id = 3u;
            rewritten_length = 77u;
            rewritten_count = 77u;
            assert(oir_optimizer_sccp_simplify_branches(&view, &result,
                rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
                &rewritten_count) == OIR_STATUS_INVALID_SECTION);
            assert(rewritten_length == 0u && rewritten_count == 0u);
            assert(memcmp(rewritten_payload, sentinel, sizeof(sentinel)) == 0);
            result.edges[0] = saved_edge;
        }
        assert(oir_optimizer_sccp_simplify_branches(&view, &result,
            rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
            &rewritten_count) == OIR_STATUS_OK);
        assert(rewritten_count == 1u);
        assert(oir_module_open(rewritten_payload, rewritten_length,
            &rewritten_view) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&rewritten_view, 1u, &branch) ==
            OIR_STATUS_OK);
        assert(branch.opcode_id == OIR_OP_BRANCH &&
            branch.id == 2u && branch.block_id == 1u &&
            branch.operand_count == 1u);
        assert(oir_module_get_operand(&rewritten_view, branch.first_operand,
            &target) == OIR_STATUS_OK);
        assert(target.kind == OIR_OPERAND_BLOCK &&
            target.reference_id == (selected == 0u ? 2u : 3u));

        /* Reapplying Pass 9 is byte-stable and reports no additional rewrite. */
        memset(&second_result, 0, sizeof(second_result));
        assert(oir_optimizer_sccp_run(&rewritten_view, &second_result) ==
            OIR_STATUS_OK);
        assert(oir_optimizer_sccp_simplify_branches(&rewritten_view,
            &second_result, second_payload, sizeof(second_payload),
            &second_length, &second_rewritten_count) == OIR_STATUS_OK);
        assert(second_rewritten_count == 0u);
        assert(second_length == rewritten_length);
        assert(memcmp(second_payload, rewritten_payload,
            rewritten_length) == 0);
        oir_optimizer_sccp_result_destroy(&second_result);
        oir_optimizer_sccp_result_destroy(&result);
    }
}



static void test_sccp_pass9_parallel_edge_argument_rebuild(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }, { 2u, 1u, 4u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 2u, 2u, 0u },
        { 3u, 2u, 3u, 0u }, { 4u, 2u, 0u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 3u, 3u },
        { 5u, 2u, OIR_OP_RETURN, 0u, 0u, 6u, 1u }
    };
    OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 99u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 2u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 2u, 0u, 4u, 0u }
    };
    const OirModuleEdgeArgument edge_arguments[] = {
        { 4u, 0u, 0u, 2u }, { 4u, 1u, 0u, 3u }
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result;
    OirModuleInstruction branch;
    OirModuleEdgeArgument selected_argument;
    uint8_t payload[1024], rewritten_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u;
    uint32_t rewritten_count = 0u, selected;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 2u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 7u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.block_parameters = parameters; input.block_parameter_count = 1u;
    input.edge_arguments = edge_arguments; input.edge_argument_count = 2u;

    for (selected = 0u; selected < 2u; ++selected) {
        operands[0].immediate = selected == 0u ? 1u : 0u;
        payload_length = rewritten_length = 0u;
        assert(oir_module_write(payload, sizeof(payload), &input,
            &payload_length) == OIR_STATUS_OK);
        assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
        memset(&result, 0, sizeof(result));
        assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
        assert(oir_optimizer_sccp_simplify_branches(&view, &result,
            rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
            &rewritten_count) == OIR_STATUS_OK);
        assert(rewritten_count == 1u);
        assert(oir_module_open(rewritten_payload, rewritten_length,
            &rewritten_view) == OIR_STATUS_OK);
        assert(rewritten_view.edge_argument_count == 1u);
        assert(oir_module_get_instruction(&rewritten_view, 3u, &branch) ==
            OIR_STATUS_OK);
        assert(branch.opcode_id == OIR_OP_BRANCH &&
            branch.operand_count == 1u);
        assert(oir_module_get_edge_argument(&rewritten_view, 0u,
            &selected_argument) == OIR_STATUS_OK);
        assert(selected_argument.terminator_instruction_id == 4u &&
            selected_argument.successor_index == 0u &&
            selected_argument.argument_index == 0u &&
            selected_argument.value_id == (selected == 0u ? 2u : 3u));
        oir_optimizer_sccp_result_destroy(&result);
    }
}



static void test_pass9_preserves_runtime_check_branch(void) {
    static const uint8_t name[] = { 'f' };
    static const uint8_t runtime_payload[] = { 0x5au };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 1u, 2u, 1u } };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u }, { 2u, 1u, 2u, 1u },
        { 3u, 1u, 3u, 1u }
    };
    const OirModuleValue values[] = { { 1u, 1u, 1u, 0u } };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_RETURN, 0u, 0u, 4u, 1u },
        { 4u, 3u, OIR_OP_RETURN, 0u, 0u, 5u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleRuntimeCheckObligation obligation = {
        1u, 1u, OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED, 7u,
        2u, 0u, 1u, 1u, 1u, 2u, 2u, 0u, 1u
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result;
    OirModuleInstruction branch;
    uint8_t payload[1024], rewritten_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u;
    uint32_t rewritten_count = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 4u;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 6u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.runtime_check_obligations = &obligation;
    input.runtime_check_obligation_count = 1u;
    input.runtime_check_payload = runtime_payload;
    input.runtime_check_payload_length = sizeof(runtime_payload);
    input.check_registry_major = 1u;
    input.fault_registry_major = 1u;

    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    expect_state(&result.lattice_values[1], OIR_OPTIMIZER_SCCP_CONSTANT);
    assert(result.lattice_values[1].bits == 0u);

    /* Runtime-check obligations protect the conditional terminator even
       though its boolean condition is constant. */
    assert(oir_optimizer_sccp_simplify_branches(&view, &result,
        rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
        &rewritten_count) == OIR_STATUS_OK);
    assert(rewritten_count == 0u);
    assert(oir_module_open(rewritten_payload, rewritten_length,
        &rewritten_view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&rewritten_view, 1u,
        &branch) == OIR_STATUS_OK);
    assert(branch.opcode_id == OIR_OP_COND_BRANCH &&
        branch.id == 2u && branch.operand_count == 3u);
    assert(rewritten_view.runtime_check_obligation_count == 1u);
    assert(rewritten_view.runtime_check_payload_length ==
        sizeof(runtime_payload));
    assert(rewritten_view.runtime_check_payload[0] == runtime_payload[0]);
    oir_optimizer_sccp_result_destroy(&result);
}



static void test_sccp_pass9_skips_runtime_check_branch(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 1u, 2u, 1u } };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u }, { 2u, 1u, 2u, 1u },
        { 3u, 1u, 3u, 1u }
    };
    const OirModuleValue values[] = { { 1u, 1u, 1u, 0u } };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_UNREACHABLE, 0u, 0u, 4u, 0u },
        { 4u, 3u, OIR_OP_UNREACHABLE, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 2u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleRuntimeCheckObligation obligation = {
        1u, 1u, OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED, 7u,
        2u, 0u, 1u, 1u, 1u, 2u, 3u, 0u, 0u
    };
    OirModuleInput input;
    OirModuleView view, rewritten_view;
    OirOptimizerSccpResult result;
    OirModuleInstruction branch;
    OirModuleRuntimeCheckObligation preserved;
    uint8_t payload[1024], rewritten_payload[1024];
    size_t payload_length = 0u, rewritten_length = 0u;
    uint32_t rewritten_count = 99u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 4u;
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.runtime_check_obligations = &obligation;
    input.runtime_check_obligation_count = 1u;
    input.check_registry_major = 1u;
    input.fault_registry_major = 1u;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    assert(oir_module_open(payload, payload_length, &view) == OIR_STATUS_OK);
    memset(&result, 0, sizeof(result));
    assert(oir_optimizer_sccp_run(&view, &result) == OIR_STATUS_OK);
    assert(oir_optimizer_sccp_simplify_branches(&view, &result,
        rewritten_payload, sizeof(rewritten_payload), &rewritten_length,
        &rewritten_count) == OIR_STATUS_OK);
    assert(rewritten_count == 0u);
    assert(oir_module_open(rewritten_payload, rewritten_length,
        &rewritten_view) == OIR_STATUS_OK);
    assert(rewritten_view.runtime_check_obligation_count == 1u);
    assert(oir_module_get_runtime_check_obligation(&rewritten_view, 0u,
        &preserved) == OIR_STATUS_OK);
    assert(preserved.branch_instruction_id == 2u &&
        preserved.check_instruction_id == 1u &&
        preserved.trap_instruction_id == 3u);
    assert(oir_module_get_instruction(&rewritten_view, 1u, &branch) ==
        OIR_STATUS_OK);
    assert(branch.opcode_id == OIR_OP_COND_BRANCH &&
        branch.operand_count == 3u);
    oir_optimizer_sccp_result_destroy(&result);
}


static void test_deterministic_worklists(void) {
    OirOptimizerSccpWorklist* worklist = NULL;
    uint32_t newly_queued = 0u, id = 0u;

    assert(oir_optimizer_sccp_worklist_create(3u, 4u, &worklist) ==
        OIR_STATUS_OK);
    assert(worklist != NULL);

    /* FIFO order and duplicate suppression are deterministic. */
    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 2u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 1u);
    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 1u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 1u);
    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 2u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 0u);
    assert(oir_optimizer_sccp_worklist_dequeue_block(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 2u);
    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 2u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 1u);
    assert(oir_optimizer_sccp_worklist_dequeue_block(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 1u);
    assert(oir_optimizer_sccp_worklist_dequeue_block(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 2u);
    assert(oir_optimizer_sccp_worklist_dequeue_block(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 0u);

    /* Value worklist is independent and follows the same FIFO rules. */
    assert(oir_optimizer_sccp_worklist_enqueue_value(worklist, 4u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 1u);
    assert(oir_optimizer_sccp_worklist_enqueue_value(worklist, 3u,
        &newly_queued) == OIR_STATUS_OK);
    assert(newly_queued == 1u);
    assert(oir_optimizer_sccp_worklist_dequeue_value(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 4u);
    assert(oir_optimizer_sccp_worklist_dequeue_value(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 3u);
    assert(oir_optimizer_sccp_worklist_dequeue_value(worklist, &id) ==
        OIR_STATUS_OK);
    assert(id == 0u);

    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 0u,
        &newly_queued) == OIR_STATUS_INVALID_ARGUMENT);
    assert(oir_optimizer_sccp_worklist_enqueue_block(worklist, 4u,
        &newly_queued) == OIR_STATUS_INVALID_ARGUMENT);
    assert(oir_optimizer_sccp_worklist_enqueue_value(worklist, 5u,
        &newly_queued) == OIR_STATUS_INVALID_ARGUMENT);

    oir_optimizer_sccp_worklist_destroy(worklist);
}

int main(void) {
    OirOptimizerSccpLatticeValue undefined_value;
    OirOptimizerSccpLatticeValue overdefined_value;
    OirOptimizerSccpLatticeValue constant_a;
    OirOptimizerSccpLatticeValue constant_a_copy;
    OirOptimizerSccpLatticeValue constant_b;
    OirOptimizerSccpLatticeValue type_mismatch;
    OirOptimizerSccpLatticeValue merged;
    OirOptimizerSccpLatticeValue invalid;

    test_successor_indexed_edges();
    test_executable_edge_block_parameter_merge();
    test_sccp_diamond_and_loop_fixed_points();
    test_rewrite_preserves_runtime_check_obligations();
    test_rewrite_preserves_memory_effect_tables();
    test_sccp_rejects_signed_and_may_trap_folding();
    test_sccp_unsigned_widths_and_comparison_rewrite();
    test_sccp_pass9_constant_branch_rewrite();
    test_sccp_pass9_parallel_edge_argument_rebuild();
    test_sccp_pass9_skips_runtime_check_branch();
    test_deterministic_worklists();

    oir_optimizer_sccp_lattice_undefined(&undefined_value);
    oir_optimizer_sccp_lattice_overdefined(&overdefined_value);
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1234),
        &constant_a));
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1234),
        &constant_a_copy));
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1235),
        &constant_b));
    assert(oir_optimizer_sccp_lattice_constant(4u, UINT64_C(0x1234),
        &type_mismatch));

    /* UNDEFINED is the identity element. */
    assert(oir_optimizer_sccp_lattice_merge(&undefined_value, &constant_a,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &undefined_value,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);

    /* Equal exact typed constants remain constant. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &constant_a_copy,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);

    /* Different bits or different OIR type identities become OVERDEFINED. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &constant_b,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &type_mismatch,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);

    /* OVERDEFINED absorbs all further merges. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &overdefined_value,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(oir_optimizer_sccp_lattice_merge(&overdefined_value, &undefined_value,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);

    /* Invalid states and non-canonical bottom/top values fail closed. */
    invalid = constant_a;
    invalid.reserved[2] = 1u;
    merged = constant_b;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));
    assert(memcmp(&merged, &constant_b, sizeof(merged)) == 0);
    invalid = undefined_value;
    invalid.bits = 1u;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));
    invalid = constant_a;
    invalid.state = 99u;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));

    assert(!oir_optimizer_sccp_lattice_constant(0u, 0u, &merged));
    return 0;
}
