#include "oir_optimizer_loop_unroll.h"

#include "oir_cfg_analysis.h"
#include "oir_loop_analysis.h"
#include "oir_loop_induction.h"
#include "oir_module.h"
#include "oir_module_owned.h"

#include <stdlib.h>
#include <string.h>

#define OIR_UNROLL_MAX_ITERATIONS 8u
#define OIR_UNROLL_MAX_ADDED_INSTRUCTIONS 256u
#define OIR_UNROLL_MAX_PAYLOAD_GROWTH 65536u

static OirOptimizerPassStatus unroll_status(OirStatus status) {
    if (status == OIR_STATUS_OUT_OF_MEMORY) return OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
    if (status == OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_CHANGED;
    return OIR_OPTIMIZER_PASS_INVALID_MODULE;
}

static int unroll_body_instruction_is_safe(
    const OirModuleView* module, const OirModuleInstruction* instruction) {
    const OirOpcodeDescriptor* descriptor;
    uint32_t i;
    if (!module || !instruction) return 0;
    descriptor = oir_opcode_lookup(instruction->opcode_id);
    if (!descriptor ||
        (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
        (descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
            OIR_OPCODE_FLAG_READS_MEMORY | OIR_OPCODE_FLAG_WRITES_MEMORY |
            OIR_OPCODE_FLAG_TERMINATOR)) != 0u ||
        descriptor->result_rule != OIR_OPCODE_RESULT_REQUIRED ||
        descriptor->min_operand_count != descriptor->max_operand_count ||
        instruction->result_value_id == 0u ||
        instruction->operand_count != descriptor->min_operand_count ||
        instruction->opcode_id == OIR_OP_CAST)
        return 0;
    for (i = 0u; i < instruction->operand_count; ++i) {
        OirModuleOperand operand;
        if (oir_module_get_operand(module,
                instruction->first_operand + i, &operand) != OIR_STATUS_OK)
            return 0;
        if (operand.kind != OIR_OPERAND_VALUE &&
            operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
            return 0;
    }
    return 1;
}

OirOptimizerPassStatus oir_optimizer_loop_unroll(
    const uint8_t* module_payload, size_t module_payload_length,
    uint8_t** out_payload, size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids, uint32_t* out_id_map_count,
    uint32_t** out_clone_instruction_ids, uint32_t** out_clone_origin_ids,
    uint32_t* out_clone_count, uint32_t* out_unrolled_iteration_count) {
    OirModuleView module;
    OirModuleOwnedInput owned;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    OirLoopInductionInfo induction;
    OirLoopInfo loop;
    OirModuleBlock header, preheader;
    OirModuleInstruction header_terminator, condition, preheader_terminator;
    OirModuleOperand condition_operand, true_target, exit_target, preheader_target;
    OirModuleBlockParameter induction_parameter;
    uint32_t eligible = 0u, loop_count = 0u, latch = 0u;
    uint32_t preheader_id = 0u, header_id, exit_id;
    uint32_t preheader_edge_count = 0u, self_edge_count = 0u;
    uint32_t preheader_edge_value = 0u, self_edge_value = 0u;
    uint32_t header_terminator_id, condition_value_id;
    uint32_t body_count, iterations, clone_count = 0u;
    uint32_t clone_index = 0u, block_index, i;
    uint32_t old_instruction_count, old_value_count;
    size_t clone_operand_count = 0u, new_operand_count;
    size_t positive_growth = 0u, output_capacity, written = 0u;
    uint8_t* loop_defined = NULL;
    uint32_t* value_map = NULL;
    OirModuleInstruction* clones = NULL;
    OirModuleOperand* clone_operands = NULL;
    uint32_t* clone_temp_to_new = NULL;
    uint32_t* old_to_new = NULL;
    uint32_t* temp_to_new = NULL;
    uint32_t* clone_ids = NULL;
    uint32_t* clone_origins = NULL;
    OirModuleInstruction* new_instructions = NULL;
    OirModuleOperand* new_operands = NULL;
    OirModuleValue* new_values = NULL;
    OirModuleBlock* new_blocks = NULL;
    OirModuleEdgeArgument* new_edges = NULL;
    uint8_t* payload = NULL;
    OirStatus status;
    OirOptimizerPassStatus result = OIR_OPTIMIZER_PASS_INVALID_MODULE;
    uint32_t instruction_cursor = 0u;
    size_t operand_cursor = 0u;
    uint32_t current_induction;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = 0u;
    if (out_old_to_new_instruction_ids) *out_old_to_new_instruction_ids = NULL;
    if (out_id_map_count) *out_id_map_count = 0u;
    if (out_clone_instruction_ids) *out_clone_instruction_ids = NULL;
    if (out_clone_origin_ids) *out_clone_origin_ids = NULL;
    if (out_clone_count) *out_clone_count = 0u;
    if (out_unrolled_iteration_count) *out_unrolled_iteration_count = 0u;
    memset(&owned, 0, sizeof(owned));
    memset(&induction, 0, sizeof(induction));
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_old_to_new_instruction_ids || !out_id_map_count ||
        !out_clone_instruction_ids || !out_clone_origin_ids ||
        !out_clone_count || !out_unrolled_iteration_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) != OIR_STATUS_OK)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.schema_minor < 5u || module.block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS ||
        module.block_parameter_count != 1u || module.edge_argument_count != 2u ||
        module.runtime_check_obligation_count != 0u ||
        module.memory_access_count != 0u ||
        module.instruction_count < 3u || module.instruction_count > OIR_MODULE_TABLE_COUNT_MAX ||
        module.value_count > OIR_MODULE_TABLE_COUNT_MAX ||
        module.operand_count > OIR_MODULE_TABLE_COUNT_MAX)
        return OIR_OPTIMIZER_PASS_NO_CHANGE;

    /* Require canonical contiguous block ranges before cloning or remapping. */
    {
        uint32_t expected_first = 0u, block_id;
        for (block_id = 1u; block_id <= module.block_count; ++block_id) {
            OirModuleBlock block;
            uint32_t j;
            if (oir_module_get_block(&module, block_id - 1u, &block) !=
                    OIR_STATUS_OK ||
                block.id != block_id || block.first_instruction != expected_first ||
                block.instruction_count == 0u ||
                block.instruction_count > module.instruction_count - expected_first)
                return OIR_OPTIMIZER_PASS_NO_CHANGE;
            for (j = 0u; j < block.instruction_count; ++j) {
                OirModuleInstruction instruction;
                if (oir_module_get_instruction(&module,
                        block.first_instruction + j, &instruction) != OIR_STATUS_OK ||
                    instruction.id != block.first_instruction + j + 1u ||
                    instruction.block_id != block_id)
                    return OIR_OPTIMIZER_PASS_NO_CHANGE;
            }
            expected_first += block.instruction_count;
        }
        if (expected_first != module.instruction_count)
            return OIR_OPTIMIZER_PASS_NO_CHANGE;
    }

    status = oir_cfg_analysis_create_from_module(&module, &cfg);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_create(cfg, &loops);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_get_loop_count(loops, &loop_count);
    if (status != OIR_STATUS_OK) goto cleanup;
    if (loop_count != 1u) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }
    status = oir_loop_analysis_get_loop(loops, 0u, &loop);
    if (status != OIR_STATUS_OK || loop.latch_count != 1u) goto cleanup;
    status = oir_loop_analysis_get_latch(loops, 0u, 0u, &latch);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_get_preheader(loops, cfg, 0u, &preheader_id);
    if (status != OIR_STATUS_OK) goto cleanup;
    header_id = loop.header_block_id;
    if (preheader_id == 0u || header_id != latch ||
        preheader_id == header_id) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    status = oir_loop_induction_analyze(&module, cfg, loops, 0u,
        &induction, &eligible);
    if (status != OIR_STATUS_OK) goto cleanup;
    if (!eligible || induction.multiply_instruction_id != 0u ||
        induction.header_block_id != header_id ||
        induction.latch_block_id != header_id ||
        induction.trip_count == 0u ||
        induction.trip_count > OIR_UNROLL_MAX_ITERATIONS) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    iterations = (uint32_t)induction.trip_count;

    if (oir_module_get_block(&module, header_id - 1u, &header) != OIR_STATUS_OK ||
        oir_module_get_block(&module, preheader_id - 1u, &preheader) != OIR_STATUS_OK ||
        header.instruction_count < 3u || preheader.instruction_count == 0u)
        goto cleanup;
    header_terminator_id = header.first_instruction + header.instruction_count;
    if (oir_module_get_instruction(&module, header_terminator_id - 1u,
            &header_terminator) != OIR_STATUS_OK ||
        header_terminator.block_id != header_id ||
        header_terminator.id != induction.condition_instruction_id + 1u ||
        header_terminator.opcode_id != OIR_OP_COND_BRANCH ||
        header_terminator.operand_count != 3u ||
        oir_module_get_instruction(&module,
            induction.condition_instruction_id - 1u, &condition) != OIR_STATUS_OK ||
        condition.block_id != header_id ||
        condition.id != header_terminator.id - 1u ||
        condition.result_value_id == 0u ||
        oir_module_get_operand(&module, header_terminator.first_operand,
            &condition_operand) != OIR_STATUS_OK ||
        condition_operand.kind != OIR_OPERAND_VALUE ||
        condition_operand.reference_id != condition.result_value_id ||
        oir_module_get_operand(&module, header_terminator.first_operand + 1u,
            &true_target) != OIR_STATUS_OK ||
        true_target.kind != OIR_OPERAND_BLOCK ||
        true_target.reference_id != header_id ||
        oir_module_get_operand(&module, header_terminator.first_operand + 2u,
            &exit_target) != OIR_STATUS_OK ||
        exit_target.kind != OIR_OPERAND_BLOCK ||
        exit_target.reference_id == header_id ||
        oir_module_get_instruction(&module,
            preheader.first_instruction + preheader.instruction_count - 1u,
            &preheader_terminator) != OIR_STATUS_OK ||
        preheader_terminator.block_id != preheader_id ||
        preheader_terminator.opcode_id != OIR_OP_BRANCH ||
        preheader_terminator.operand_count != 1u ||
        oir_module_get_operand(&module, preheader_terminator.first_operand,
            &preheader_target) != OIR_STATUS_OK ||
        preheader_target.kind != OIR_OPERAND_BLOCK ||
        preheader_target.reference_id != header_id) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }
    exit_id = exit_target.reference_id;
    if (exit_id == preheader_id ||
        oir_module_get_block_parameter(&module, 0u,
            &induction_parameter) != OIR_STATUS_OK ||
        induction_parameter.block_id != header_id ||
        induction_parameter.parameter_index != 0u ||
        induction_parameter.value_id != induction.induction_value_id) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }

    /* The exact self-edge and preheader edge arguments are the only CFG args. */
    for (i = 0u; i < module.edge_argument_count; ++i) {
        OirModuleEdgeArgument edge;
        if (oir_module_get_edge_argument(&module, i, &edge) != OIR_STATUS_OK)
            goto cleanup;
        if (edge.argument_index != 0u) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
        if (edge.terminator_instruction_id == preheader_terminator.id &&
            edge.successor_index == 0u) {
            preheader_edge_value = edge.value_id;
            ++preheader_edge_count;
        } else if (edge.terminator_instruction_id == header_terminator.id &&
            edge.successor_index == 0u) {
            self_edge_value = edge.value_id;
            ++self_edge_count;
        } else {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
    }
    if (preheader_edge_count != 1u || self_edge_count != 1u ||
        preheader_edge_value != induction.initial_value_id ||
        self_edge_value != induction.update_value_id) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }

    body_count = header.instruction_count - 2u;
    if (body_count == 0u) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }
    old_instruction_count = module.instruction_count;
    old_value_count = module.value_count;
    for (i = 0u; i < module.block_count; ++i) {
        uint32_t contains = 0u;
        if (oir_loop_analysis_contains(loops, 0u, i + 1u, &contains) !=
            OIR_STATUS_OK) goto cleanup;
        if (contains && i + 1u != header_id) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
    }

    loop_defined = (uint8_t*)calloc((size_t)old_value_count + 1u, 1u);
    value_map = (uint32_t*)calloc((size_t)old_value_count + 1u, sizeof(uint32_t));
    if (!loop_defined || !value_map) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup;
    }
    loop_defined[induction.induction_value_id] = 1u;
    for (i = 0u; i < header.instruction_count; ++i) {
        OirModuleInstruction inst;
        if (oir_module_get_instruction(&module,
                header.first_instruction + i, &inst) != OIR_STATUS_OK)
            goto cleanup;
        if (inst.result_value_id != 0u)
            loop_defined[inst.result_value_id] = 1u;
    }
    condition_value_id = condition.result_value_id;

    /* No loop-defined value may escape through another block or edge. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction inst;
        uint32_t j;
        if (oir_module_get_instruction(&module, i, &inst) != OIR_STATUS_OK)
            goto cleanup;
        for (j = 0u; j < inst.operand_count; ++j) {
            OirModuleOperand operand;
            if (oir_module_get_operand(&module, inst.first_operand + j,
                    &operand) != OIR_STATUS_OK) goto cleanup;
            if (operand.kind != OIR_OPERAND_VALUE) continue;
            if (operand.reference_id == condition_value_id &&
                (inst.id != header_terminator.id ||
                 inst.block_id != header_id)) {
                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
            }
            if (inst.block_id != header_id &&
                loop_defined[operand.reference_id]) {
                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
            }
        }
    }

    clone_count = (iterations - 1u) * body_count;
    if (clone_count > OIR_UNROLL_MAX_ADDED_INSTRUCTIONS ||
        clone_count > OIR_MODULE_TABLE_COUNT_MAX - old_instruction_count ||
        clone_count > OIR_MODULE_TABLE_COUNT_MAX - old_value_count) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    for (i = 0u; i < body_count; ++i) {
        OirModuleInstruction inst;
        if (oir_module_get_instruction(&module, header.first_instruction + i,
                &inst) != OIR_STATUS_OK ||
            !unroll_body_instruction_is_safe(&module, &inst) ||
            inst.result_value_id > old_value_count) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
        if (inst.result_value_id == induction.update_value_id &&
            inst.id != induction.update_instruction_id) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
        if ((size_t)inst.operand_count >
            SIZE_MAX - clone_operand_count) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
        clone_operand_count += inst.operand_count;
    }
    if (clone_count != 0u &&
        clone_operand_count > SIZE_MAX / (size_t)(iterations - 1u)) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    clone_operand_count *= (size_t)(iterations - 1u);
    if (clone_operand_count > OIR_MODULE_TABLE_COUNT_MAX - module.operand_count) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    if ((size_t)clone_count > (SIZE_MAX - 48u) / 40u ||
        clone_operand_count > (SIZE_MAX - 48u - (size_t)clone_count * 40u) / 16u) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    {
        size_t growth_base = (size_t)clone_count * 40u +
            clone_operand_count * 16u;
        positive_growth = growth_base > 48u ? growth_base - 48u : 0u;
    }
    if (positive_growth > OIR_UNROLL_MAX_PAYLOAD_GROWTH) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    if (module.operand_count + clone_operand_count < 2u) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }
    new_operand_count = (size_t)module.operand_count + clone_operand_count - 2u;
    if (new_operand_count > OIR_MODULE_TABLE_COUNT_MAX ||
        module_payload_length > SIZE_MAX - positive_growth) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
    }

    status = oir_module_owned_copy(&module, &owned);
    if (status != OIR_STATUS_OK) { result = unroll_status(status); goto cleanup; }

    clones = (OirModuleInstruction*)calloc(clone_count ? clone_count : 1u,
        sizeof(*clones));
    clone_operands = (OirModuleOperand*)calloc(
        clone_operand_count ? clone_operand_count : 1u, sizeof(*clone_operands));
    clone_temp_to_new = (uint32_t*)calloc((size_t)old_instruction_count +
        clone_count + 1u, sizeof(uint32_t));
    clone_ids = (uint32_t*)calloc(clone_count ? clone_count : 1u, sizeof(uint32_t));
    clone_origins = (uint32_t*)calloc(clone_count ? clone_count : 1u, sizeof(uint32_t));
    new_instructions = (OirModuleInstruction*)calloc(
        (size_t)old_instruction_count + clone_count, sizeof(*new_instructions));
    new_operands = (OirModuleOperand*)calloc(new_operand_count ? new_operand_count : 1u,
        sizeof(*new_operands));
    new_values = (OirModuleValue*)calloc(
        (size_t)old_value_count + clone_count, sizeof(*new_values));
    new_blocks = (OirModuleBlock*)calloc(module.block_count, sizeof(*new_blocks));
    new_edges = (OirModuleEdgeArgument*)calloc(1u, sizeof(*new_edges));
    old_to_new = (uint32_t*)calloc(old_instruction_count, sizeof(uint32_t));
    temp_to_new = (uint32_t*)calloc(
        (size_t)old_instruction_count + clone_count + 1u, sizeof(uint32_t));
    if (!clones || !clone_operands || !clone_temp_to_new || !clone_ids ||
        !clone_origins || !new_instructions || !new_operands || !new_values ||
        !new_blocks || !new_edges || !old_to_new || !temp_to_new) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup;
    }

    current_induction = induction.initial_value_id;
    for (i = 0u; i < iterations - 1u; ++i) {
        uint32_t j, next_induction = 0u;
        memset(value_map, 0, ((size_t)old_value_count + 1u) * sizeof(uint32_t));
        for (j = 0u; j < body_count; ++j) {
            OirModuleInstruction original;
            OirModuleInstruction clone;
            if (oir_module_get_instruction(&module,
                    header.first_instruction + j, &original) != OIR_STATUS_OK)
                goto cleanup;
            clone = original;
            clone.id = old_instruction_count + clone_index + 1u;
            clone.block_id = header_id;
            clone.result_value_id = old_value_count + clone_index + 1u;
            /* The operand start is assigned in the following operand pass. */
            clones[clone_index] = clone;
            clone_origins[clone_index] = original.id;
            {
                OirModuleValue original_value;
                if (oir_module_get_value(&module,
                        original.result_value_id - 1u, &original_value) !=
                        OIR_STATUS_OK) goto cleanup;
                original_value.id = clone.result_value_id;
                original_value.defining_instruction_id = clone.id;
                new_values[old_value_count + clone_index] = original_value;
            }
            value_map[original.result_value_id] = clone.result_value_id;
            if (original.id == induction.update_instruction_id)
                next_induction = clone.result_value_id;
            ++clone_index;
        }
        if (next_induction == 0u) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
        }
        current_induction = next_induction;
    }

    /* Build iteration-specific clone operands in a second deterministic walk. */
    clone_index = 0u;
    {
        size_t clone_operand_cursor = 0u;
        current_induction = induction.initial_value_id;
        for (i = 0u; i < iterations - 1u; ++i) {
            uint32_t j, next_induction = 0u;
            memset(value_map, 0, ((size_t)old_value_count + 1u) * sizeof(uint32_t));
            for (j = 0u; j < body_count; ++j) {
                OirModuleInstruction original;
                OirModuleInstruction* clone;
                uint32_t k;
                if (oir_module_get_instruction(&module,
                        header.first_instruction + j, &original) != OIR_STATUS_OK)
                    goto cleanup;
                clone = &clones[clone_index];
                clone->first_operand = (uint32_t)(module.operand_count +
                    clone_operand_cursor);
                for (k = 0u; k < original.operand_count; ++k) {
                    OirModuleOperand operand;
                    if (oir_module_get_operand(&module,
                            original.first_operand + k, &operand) != OIR_STATUS_OK)
                        goto cleanup;
                    if (operand.kind == OIR_OPERAND_VALUE) {
                        if (operand.reference_id == induction.induction_value_id) {
                            operand.reference_id = current_induction;
                        } else if (loop_defined[operand.reference_id]) {
                            if (value_map[operand.reference_id] == 0u) {
                                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
                            }
                            operand.reference_id = value_map[operand.reference_id];
                        }
                    }
                    clone_operands[clone_operand_cursor++] = operand;
                }
                value_map[original.result_value_id] = clone->result_value_id;
                if (original.id == induction.update_instruction_id)
                    next_induction = clone->result_value_id;
                ++clone_index;
            }
            if (next_induction == 0u) {
                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
            }
            current_induction = next_induction;
        }
        if (clone_operand_cursor != clone_operand_count) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
    }

    /* Rebuild canonical block-order instruction and operand tables. */
    for (block_index = 0u; block_index < module.block_count; ++block_index) {
        OirModuleBlock original_block;
        uint32_t j;
        if (oir_module_get_block(&module, block_index, &original_block) !=
            OIR_STATUS_OK) goto cleanup;
        new_blocks[block_index] = original_block;
        new_blocks[block_index].first_instruction = instruction_cursor;
        new_blocks[block_index].instruction_count = 0u;
        if (original_block.id == header_id) {
            for (i = 0u; i < clone_count; ++i) {
                OirModuleInstruction clone = clones[i];
                uint32_t clone_operand_start =
                    clone.first_operand - module.operand_count;
                {
                    uint32_t k;
                    clone.first_operand = (uint32_t)operand_cursor;
                    for (k = 0u; k < clone.operand_count; ++k)
                        new_operands[operand_cursor++] =
                            clone_operands[(size_t)clone_operand_start + k];
                }
                clone_temp_to_new[clone.id] = instruction_cursor + 1u;
                clone.id = instruction_cursor + 1u;
                new_instructions[instruction_cursor++] = clone;
                new_blocks[block_index].instruction_count++;
                clone_ids[i] = clone.id;
            }
        }
        for (j = 0u; j < original_block.instruction_count; ++j) {
            OirModuleInstruction original, rewritten;
            uint32_t k;
            if (oir_module_get_instruction(&module,
                    original_block.first_instruction + j, &original) !=
                    OIR_STATUS_OK) goto cleanup;
            rewritten = original;
            rewritten.id = instruction_cursor + 1u;
            rewritten.first_operand = (uint32_t)operand_cursor;
            if (original.id == header_terminator.id) {
                OirModuleOperand branch_target;
                rewritten.opcode_id = OIR_OP_BRANCH;
                rewritten.operand_count = 1u;
                memset(&branch_target, 0, sizeof(branch_target));
                branch_target.kind = OIR_OPERAND_BLOCK;
                branch_target.reference_id = exit_id;
                new_operands[operand_cursor++] = branch_target;
            } else {
                for (k = 0u; k < original.operand_count; ++k) {
                    OirModuleOperand operand;
                    if (oir_module_get_operand(&module,
                            original.first_operand + k, &operand) != OIR_STATUS_OK)
                        goto cleanup;
                    if (original.block_id == header_id &&
                        operand.kind == OIR_OPERAND_VALUE &&
                        operand.reference_id == induction.induction_value_id)
                        operand.reference_id = current_induction;
                    new_operands[operand_cursor++] = operand;
                }
            }
            old_to_new[original.id - 1u] = rewritten.id;
            new_instructions[instruction_cursor++] = rewritten;
            new_blocks[block_index].instruction_count++;
        }
    }
    if (instruction_cursor != old_instruction_count + clone_count ||
        operand_cursor != new_operand_count) {
        result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
    }
    for (i = 0u; i < old_instruction_count; ++i)
        temp_to_new[i + 1u] = old_to_new[i];
    for (i = 0u; i < clone_count; ++i) {
        uint32_t temp_id = old_instruction_count + i + 1u;
        if (clone_temp_to_new[temp_id] == 0u) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
        temp_to_new[temp_id] = clone_temp_to_new[temp_id];
    }
    for (i = 0u; i < old_value_count; ++i) {
        if (new_values[i].id == 0u)
            new_values[i] = owned.values[i];
        if (new_values[i].defining_instruction_id != 0u) {
            uint32_t definition = new_values[i].defining_instruction_id;
            if (definition > old_instruction_count) {
                result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
            }
            new_values[i].defining_instruction_id = old_to_new[definition - 1u];
        }
    }
    for (i = 0u; i < clone_count; ++i) {
        uint32_t definition = new_values[old_value_count + i].defining_instruction_id;
        if (definition == 0u || definition > old_instruction_count + clone_count) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
        new_values[old_value_count + i].defining_instruction_id = temp_to_new[definition];
    }

    /* Keep only the preheader -> header argument; the self-edge is removed. */
    {
        uint32_t found = 0u;
        for (i = 0u; i < module.edge_argument_count; ++i) {
            OirModuleEdgeArgument edge;
            if (oir_module_get_edge_argument(&module, i, &edge) != OIR_STATUS_OK)
                goto cleanup;
            if (edge.terminator_instruction_id == header_terminator.id)
                continue;
            if (edge.terminator_instruction_id != preheader_terminator.id ||
                found != 0u) {
                result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup;
            }
            edge.terminator_instruction_id =
                old_to_new[preheader_terminator.id - 1u];
            new_edges[0] = edge;
            found++;
        }
        if (found != 1u) { result = OIR_OPTIMIZER_PASS_NO_CHANGE; goto cleanup; }
    }

    free(owned.instructions); owned.instructions = new_instructions; new_instructions = NULL;
    free(owned.operands); owned.operands = new_operands; new_operands = NULL;
    free(owned.values); owned.values = new_values; new_values = NULL;
    free(owned.blocks); owned.blocks = new_blocks; new_blocks = NULL;
    free(owned.edge_arguments); owned.edge_arguments = new_edges; new_edges = NULL;
    owned.input.instructions = owned.instructions;
    owned.input.instruction_count = old_instruction_count + clone_count;
    owned.input.operands = owned.operands;
    owned.input.operand_count = (uint32_t)new_operand_count;
    owned.input.values = owned.values;
    owned.input.value_count = old_value_count + clone_count;
    owned.input.blocks = owned.blocks;
    owned.input.edge_arguments = owned.edge_arguments;
    owned.input.edge_argument_count = 1u;

    output_capacity = module_payload_length + positive_growth;
    payload = (uint8_t*)malloc(output_capacity ? output_capacity : 1u);
    if (!payload) { result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup; }
    status = oir_module_write(payload, output_capacity, &owned.input, &written);
    if (status != OIR_STATUS_OK) { result = unroll_status(status); goto cleanup; }
    {
        OirModuleView validation;
        if (oir_module_open(payload, written, &validation) != OIR_STATUS_OK) {
            result = OIR_OPTIMIZER_PASS_INVALID_MODULE; goto cleanup;
        }
    }

    *out_payload = payload; payload = NULL;
    *out_payload_length = written;
    *out_old_to_new_instruction_ids = old_to_new; old_to_new = NULL;
    *out_id_map_count = old_instruction_count;
    *out_clone_instruction_ids = clone_ids; clone_ids = NULL;
    *out_clone_origin_ids = clone_origins; clone_origins = NULL;
    *out_clone_count = clone_count;
    *out_unrolled_iteration_count = iterations;
    result = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(loop_defined); free(value_map);
    free(clones); free(clone_operands); free(clone_temp_to_new);
    free(old_to_new); free(temp_to_new);
    free(clone_ids); free(clone_origins);
    free(new_instructions); free(new_operands); free(new_values);
    free(new_blocks); free(new_edges); free(payload);
    oir_module_owned_destroy(&owned);
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    if (result != OIR_OPTIMIZER_PASS_CHANGED) {
        free(*out_payload); *out_payload = NULL; *out_payload_length = 0u;
        free(*out_old_to_new_instruction_ids); *out_old_to_new_instruction_ids = NULL;
        free(*out_clone_instruction_ids); *out_clone_instruction_ids = NULL;
        free(*out_clone_origin_ids); *out_clone_origin_ids = NULL;
        *out_id_map_count = 0u; *out_clone_count = 0u;
        *out_unrolled_iteration_count = 0u;
    }
    return result;
}
