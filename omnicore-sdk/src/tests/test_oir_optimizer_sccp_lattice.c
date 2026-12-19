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
    oir_optimizer_sccp_result_destroy(&sccp_result);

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
    OirOptimizerSccpResult sccp_result;
    uint32_t edge_count = 0u, newly_marked = 0u, i;
    uint8_t payload[1024];
    size_t payload_length = 0u;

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

    oir_optimizer_sccp_edges_destroy(edges);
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
