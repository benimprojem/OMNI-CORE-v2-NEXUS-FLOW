#include "oir_optimizer_strength_reduction.h"

#include "oir_cfg_analysis.h"
#include "oir_loop_analysis.h"
#include "oir_loop_induction.h"
#include "oir_module.h"
#include "oir_module_owned.h"

#include <stdlib.h>
#include <string.h>

static int strength_edge_compare(const void* left, const void* right) {
    const OirModuleEdgeArgument* a = (const OirModuleEdgeArgument*)left;
    const OirModuleEdgeArgument* b = (const OirModuleEdgeArgument*)right;
    if (a->terminator_instruction_id != b->terminator_instruction_id)
        return a->terminator_instruction_id < b->terminator_instruction_id ? -1 : 1;
    if (a->successor_index != b->successor_index)
        return a->successor_index < b->successor_index ? -1 : 1;
    if (a->argument_index != b->argument_index)
        return a->argument_index < b->argument_index ? -1 : 1;
    return 0;
}

static OirOptimizerPassStatus strength_status(OirStatus status) {
    if (status == OIR_STATUS_OUT_OF_MEMORY) return OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
    if (status == OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_CHANGED;
    return OIR_OPTIMIZER_PASS_INVALID_MODULE;
}

static uint32_t strength_last_instruction(
    const OirModuleOwnedInput* owned, uint32_t block_id) {
    OirModuleBlock block;
    if (!owned || block_id == 0u || block_id > owned->input.block_count)
        return 0u;
    block = owned->blocks[block_id - 1u];
    if (block.instruction_count == 0u) return 0u;
    return owned->instructions[block.first_instruction +
        block.instruction_count - 1u].id;
}

OirOptimizerPassStatus oir_optimizer_loop_strength_reduction(
    const uint8_t* module_payload, size_t module_payload_length,
    uint8_t** out_payload, size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids, uint32_t* out_id_map_count,
    uint32_t out_generated_instruction_ids[3],
    uint32_t* out_replaced_multiply_instruction_id) {
    OirModuleView module;
    OirModuleOwnedInput owned;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirLoopInductionInfo selected;
    uint32_t eligible = 0u, loop_count = 0u, loop_index;
    uint32_t preheader_term, latch_term, old_instruction_count;
    uint32_t generated_temp_ids[3], generated_final_ids[3];
    uint32_t new_value_ids[4], old_to_new_count = 0u;
    uint32_t* old_to_new = NULL;
    uint32_t* temp_to_new = NULL;
    OirModuleInstruction* ordered = NULL;
    OirModuleBlock* blocks = NULL;
    uint8_t* payload = NULL;
    size_t capacity, written = 0u;
    OirStatus status;
    OirOptimizerPassStatus result = OIR_OPTIMIZER_PASS_INVALID_MODULE;
    uint32_t cursor = 0u, block_index, i;
    uint32_t candidate_id;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = 0u;
    if (out_old_to_new_instruction_ids) *out_old_to_new_instruction_ids = NULL;
    if (out_id_map_count) *out_id_map_count = 0u;
    if (out_replaced_multiply_instruction_id)
        *out_replaced_multiply_instruction_id = 0u;
    if (out_generated_instruction_ids)
        memset(out_generated_instruction_ids, 0, 3u * sizeof(uint32_t));
    memset(&owned, 0, sizeof(owned));
    memset(&selected, 0, sizeof(selected));
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_old_to_new_instruction_ids || !out_id_map_count ||
        !out_generated_instruction_ids || !out_replaced_multiply_instruction_id)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) != OIR_STATUS_OK)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.schema_minor < 5u || module.runtime_check_obligation_count != 0u ||
        module.memory_access_count != 0u ||
        module.instruction_count == 0u ||
        module.instruction_count > OIR_MODULE_TABLE_COUNT_MAX - 3u ||
        module.value_count > OIR_MODULE_TABLE_COUNT_MAX - 4u ||
        module.operand_count > OIR_MODULE_TABLE_COUNT_MAX - 4u ||
        module.block_parameter_count >= OIR_MODULE_TABLE_COUNT_MAX ||
        module.edge_argument_count > OIR_MODULE_TABLE_COUNT_MAX - 2u)
        return OIR_OPTIMIZER_PASS_NO_CHANGE;

    status = oir_cfg_analysis_create_from_module(&module, &cfg);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_create(cfg, &loops);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_get_loop_count(loops, &loop_count);
    if (status != OIR_STATUS_OK) goto cleanup;
    if (loop_count == 0u) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }

    /* Deliberately transform one independently proven canonical loop per call.
       Ambiguous/multiple candidates remain unchanged rather than choosing by accident. */
    for (loop_index = 0u; loop_index < loop_count; ++loop_index) {
        OirLoopInductionInfo current;
        uint32_t current_eligible = 0u;
        status = oir_loop_induction_analyze(&module, cfg, loops, loop_index,
            &current, &current_eligible);
        if (status != OIR_STATUS_OK) goto cleanup;
        if (!current_eligible || current.multiply_instruction_id == 0u) continue;
        if (eligible != 0u) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }
        selected = current;
        eligible = 1u;
    }
    if (!eligible) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }

    old_instruction_count = module.instruction_count;
    candidate_id = selected.multiply_instruction_id;
    status = oir_module_owned_copy(&module, &owned);
    if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }

    /* Existing module must use canonical contiguous block instruction ranges. */
    {
        uint32_t expected_first = 0u;
        for (block_index = 0u; block_index < owned.input.block_count; ++block_index) {
            OirModuleBlock* block = &owned.blocks[block_index];
            uint32_t j;
            if (block->first_instruction != expected_first ||
                block->instruction_count == 0u ||
                block->instruction_count > old_instruction_count - expected_first) {
                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
            }
            for (j = 0u; j < block->instruction_count; ++j) {
                OirModuleInstruction* inst =
                    &owned.instructions[block->first_instruction + j];
                if (inst->id != block->first_instruction + j + 1u ||
                    inst->block_id != block->id) {
                    result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
                }
            }
            expected_first += block->instruction_count;
        }
        if (expected_first != old_instruction_count) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
    }

    preheader_term = strength_last_instruction(&owned, selected.preheader_block_id);
    latch_term = strength_last_instruction(&owned, selected.latch_block_id);
    if (!preheader_term || !latch_term ||
        owned.instructions[preheader_term - 1u].opcode_id != OIR_OP_BRANCH ||
        owned.instructions[latch_term - 1u].opcode_id != OIR_OP_COND_BRANCH) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }

    new_value_ids[0] = owned.input.value_count + 1u; /* initial product */
    new_value_ids[1] = owned.input.value_count + 2u; /* recurrence delta */
    new_value_ids[2] = owned.input.value_count + 3u; /* header parameter */
    new_value_ids[3] = owned.input.value_count + 4u; /* next product */

    {
        OirModuleValue value;
        memset(&value, 0, sizeof(value));
        value.id = new_value_ids[0]; value.type_id =
            owned.values[selected.multiply_result_value_id - 1u].type_id;
        status = oir_module_owned_append_value(&owned, &value);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        value.id = new_value_ids[1];
        status = oir_module_owned_append_value(&owned, &value);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        value.id = new_value_ids[2];
        status = oir_module_owned_append_value(&owned, &value);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        value.id = new_value_ids[3];
        status = oir_module_owned_append_value(&owned, &value);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
    }

    {
        OirModuleOperand operand;
        memset(&operand, 0, sizeof(operand));
        operand.kind = OIR_OPERAND_INTEGER_IMMEDIATE;
        operand.immediate = selected.initial_product;
        status = oir_module_owned_append_operand(&owned, &operand);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        operand.immediate = selected.recurrence_delta;
        status = oir_module_owned_append_operand(&owned, &operand);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        operand.kind = OIR_OPERAND_VALUE;
        operand.reference_id = new_value_ids[2];
        operand.immediate = 0u;
        status = oir_module_owned_append_operand(&owned, &operand);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        operand.reference_id = new_value_ids[1];
        status = oir_module_owned_append_operand(&owned, &operand);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
    }

    generated_temp_ids[0] = old_instruction_count + 1u;
    generated_temp_ids[1] = old_instruction_count + 2u;
    generated_temp_ids[2] = old_instruction_count + 3u;
    {
        OirModuleInstruction inst;
        memset(&inst, 0, sizeof(inst));
        inst.id = generated_temp_ids[0]; inst.block_id = selected.preheader_block_id;
        inst.opcode_id = OIR_OP_CONST_INT; inst.result_value_id = new_value_ids[0];
        inst.first_operand = module.operand_count; inst.operand_count = 1u;
        status = oir_module_owned_append_instruction(&owned, &inst);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        inst.id = generated_temp_ids[1]; inst.result_value_id = new_value_ids[1];
        inst.first_operand = module.operand_count + 1u;
        status = oir_module_owned_append_instruction(&owned, &inst);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        inst.id = generated_temp_ids[2]; inst.block_id = selected.latch_block_id;
        inst.opcode_id = OIR_OP_ADD; inst.result_value_id = new_value_ids[3];
        inst.first_operand = module.operand_count + 2u; inst.operand_count = 2u;
        status = oir_module_owned_append_instruction(&owned, &inst);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
    }

    {
        OirModuleBlockParameter parameter;
        OirModuleEdgeArgument edge;
        memset(&parameter, 0, sizeof(parameter));
        parameter.block_id = selected.header_block_id;
        parameter.parameter_index = 1u;
        parameter.value_id = new_value_ids[2];
        status = oir_module_owned_append_block_parameter(&owned, &parameter);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }

        memset(&edge, 0, sizeof(edge));
        edge.terminator_instruction_id = preheader_term;
        edge.successor_index = 0u; edge.argument_index = 1u;
        edge.value_id = new_value_ids[0];
        status = oir_module_owned_append_edge_argument(&owned, &edge);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
        edge.terminator_instruction_id = latch_term;
        edge.successor_index = 0u; edge.value_id = new_value_ids[3];
        status = oir_module_owned_append_edge_argument(&owned, &edge);
        if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
    }

    /* Redirect only the candidate result's already-proven loop-local uses. */
    owned.values[new_value_ids[0] - 1u].defining_instruction_id =
        generated_temp_ids[0];
    owned.values[new_value_ids[1] - 1u].defining_instruction_id =
        generated_temp_ids[1];
    owned.values[new_value_ids[3] - 1u].defining_instruction_id =
        generated_temp_ids[2];
    for (i = 0u; i < module.operand_count; ++i) {
        if (owned.operands[i].kind == OIR_OPERAND_VALUE &&
            owned.operands[i].reference_id == selected.multiply_result_value_id)
            owned.operands[i].reference_id = new_value_ids[2];
    }
    for (i = 0u; i < owned.input.edge_argument_count; ++i) {
        if (owned.edge_arguments[i].value_id == selected.multiply_result_value_id)
            owned.edge_arguments[i].value_id = new_value_ids[2];
    }

    ordered = (OirModuleInstruction*)calloc(
        (size_t)owned.input.instruction_count, sizeof(*ordered));
    blocks = (OirModuleBlock*)calloc(owned.input.block_count, sizeof(*blocks));
    old_to_new = (uint32_t*)calloc(old_instruction_count, sizeof(uint32_t));
    temp_to_new = (uint32_t*)calloc((size_t)owned.input.instruction_count + 1u,
        sizeof(uint32_t));
    if (!ordered || !blocks || !old_to_new || !temp_to_new) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup;
    }

    for (block_index = 0u; block_index < module.block_count; ++block_index) {
        OirModuleBlock block = owned.blocks[block_index];
        uint32_t j;
        blocks[block_index] = block;
        blocks[block_index].first_instruction = cursor;
        blocks[block_index].instruction_count = 0u;
        for (j = 0u; j < block.instruction_count; ++j) {
            OirModuleInstruction inst = owned.instructions[block.first_instruction + j];
            if (inst.id == (block.id == selected.preheader_block_id ?
                    preheader_term : 0u)) {
                ordered[cursor] = owned.instructions[generated_temp_ids[0] - 1u];
                temp_to_new[generated_temp_ids[0]] = cursor + 1u;
                ordered[cursor].id = cursor + 1u; ++cursor;
                blocks[block_index].instruction_count++;
                ordered[cursor] = owned.instructions[generated_temp_ids[1] - 1u];
                temp_to_new[generated_temp_ids[1]] = cursor + 1u;
                ordered[cursor].id = cursor + 1u; ++cursor;
                blocks[block_index].instruction_count++;
            }
            if (inst.id == (block.id == selected.latch_block_id ?
                    latch_term : 0u)) {
                ordered[cursor] = owned.instructions[generated_temp_ids[2] - 1u];
                temp_to_new[generated_temp_ids[2]] = cursor + 1u;
                ordered[cursor].id = cursor + 1u; ++cursor;
                blocks[block_index].instruction_count++;
            }
            if (inst.id == 0u || inst.id > old_instruction_count) {
                result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
            }
            old_to_new[inst.id - 1u] = cursor + 1u;
            ordered[cursor] = inst;
            ordered[cursor].id = cursor + 1u; ++cursor;
            blocks[block_index].instruction_count++;
        }
    }
    if (cursor != owned.input.instruction_count) {
        result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
    }
    for (i = 1u; i <= old_instruction_count; ++i) temp_to_new[i] = old_to_new[i - 1u];
    for (i = old_instruction_count + 1u; i <= owned.input.instruction_count; ++i)
        if (temp_to_new[i] == 0u) { result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup; }

    for (i = 0u; i < owned.input.value_count; ++i) {
        uint32_t old_def = owned.values[i].defining_instruction_id;
        if (old_def != 0u) {
            if (old_def > owned.input.instruction_count) {
                result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
            }
            owned.values[i].defining_instruction_id = temp_to_new[old_def];
        }
    }
    for (i = 0u; i < owned.input.edge_argument_count; ++i) {
        uint32_t old_term = owned.edge_arguments[i].terminator_instruction_id;
        if (old_term == 0u || old_term > owned.input.instruction_count) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
        owned.edge_arguments[i].terminator_instruction_id = temp_to_new[old_term];
    }
    qsort(owned.edge_arguments, owned.input.edge_argument_count,
        sizeof(*owned.edge_arguments), strength_edge_compare);
    /* Block-parameter records are canonical by block ID then parameter index. */
    for (i = 1u; i < owned.input.block_parameter_count; ++i) {
        OirModuleBlockParameter item = owned.block_parameters[i];
        uint32_t j = i;
        while (j > 0u &&
            (owned.block_parameters[j - 1u].block_id > item.block_id ||
             (owned.block_parameters[j - 1u].block_id == item.block_id &&
              owned.block_parameters[j - 1u].parameter_index >
                  item.parameter_index))) {
            owned.block_parameters[j] = owned.block_parameters[j - 1u];
            --j;
        }
        owned.block_parameters[j] = item;
    }

    free(owned.instructions);
    free(owned.blocks);
    owned.instructions = ordered; ordered = NULL;
    owned.blocks = blocks; blocks = NULL;
    owned.input.instructions = owned.instructions;
    owned.input.blocks = owned.blocks;

    if (module_payload_length > SIZE_MAX - 512u) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup;
    }
    capacity = module_payload_length + 512u;
    payload = (uint8_t*)malloc(capacity);
    if (!payload) { result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup; }
    status = oir_module_write(payload, capacity, &owned.input, &written);
    if (status != OIR_STATUS_OK) { result = strength_status(status); goto cleanup; }
    {
        OirModuleView validation;
        if (oir_module_open(payload, written, &validation) != OIR_STATUS_OK) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
    }

    generated_final_ids[0] = temp_to_new[generated_temp_ids[0]];
    generated_final_ids[1] = temp_to_new[generated_temp_ids[1]];
    generated_final_ids[2] = temp_to_new[generated_temp_ids[2]];
    out_generated_instruction_ids[0] = generated_final_ids[0];
    out_generated_instruction_ids[1] = generated_final_ids[1];
    out_generated_instruction_ids[2] = generated_final_ids[2];
    *out_replaced_multiply_instruction_id = candidate_id;
    *out_payload = payload; payload = NULL;
    *out_payload_length = written;
    *out_old_to_new_instruction_ids = old_to_new; old_to_new = NULL;
    *out_id_map_count = old_instruction_count;
    result = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(old_to_new);
    free(temp_to_new);
    free(ordered);
    free(blocks);
    free(payload);
    oir_module_owned_destroy(&owned);
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    if (result != OIR_OPTIMIZER_PASS_CHANGED) {
        free(*out_payload); *out_payload = NULL; *out_payload_length = 0u;
        free(*out_old_to_new_instruction_ids);
        *out_old_to_new_instruction_ids = NULL; *out_id_map_count = 0u;
        memset(out_generated_instruction_ids, 0, 3u * sizeof(uint32_t));
        *out_replaced_multiply_instruction_id = 0u;
    }
    return result;
}
