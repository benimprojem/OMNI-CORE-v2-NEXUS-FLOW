#include "oir_loop_induction.h"

#include <string.h>

static int induction_immediate_fits(uint16_t width, uint64_t value) {
    if (width == 64u) return 1;
    if (width == 8u || width == 16u || width == 32u)
        return (value >> width) == 0u;
    return 0;
}

static OirStatus induction_find_instruction(
    const OirModuleView* module, uint32_t id,
    OirModuleInstruction* out_instruction) {
    uint32_t i, matches = 0u;
    OirModuleInstruction found;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction current;
        if (oir_module_get_instruction(module, i, &current) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (current.id == id) {
            found = current;
            ++matches;
        }
    }
    if (matches != 1u) return OIR_STATUS_INVALID_SECTION;
    *out_instruction = found;
    return OIR_STATUS_OK;
}

static OirStatus induction_value_definition_block(
    const OirModuleView* module, const OirModuleValue* value,
    uint32_t* out_block) {
    uint32_t i, matches = 0u, block = 0u;
    if (value->defining_instruction_id != 0u) {
        OirModuleInstruction definition;
        OirStatus status = induction_find_instruction(module,
            value->defining_instruction_id, &definition);
        if (status != OIR_STATUS_OK ||
            definition.result_value_id != value->id)
            return OIR_STATUS_INVALID_SECTION;
        *out_block = definition.block_id;
        return OIR_STATUS_OK;
    }
    for (i = 0u; i < module->block_parameter_count; ++i) {
        OirModuleBlockParameter parameter;
        if (oir_module_get_block_parameter(module, i, &parameter) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_SECTION;
        if (parameter.value_id == value->id) {
            block = parameter.block_id;
            ++matches;
        }
    }
    if (matches != 1u || block == 0u)
        return OIR_STATUS_INVALID_SECTION;
    *out_block = block;
    return OIR_STATUS_OK;
}

static OirStatus induction_find_edge_argument(
    const OirModuleView* module,
    uint32_t terminator_id,
    uint32_t successor_index,
    uint32_t argument_index,
    uint32_t* out_value_id) {
    uint32_t i, matches = 0u, value_id = 0u;
    for (i = 0u; i < module->edge_argument_count; ++i) {
        OirModuleEdgeArgument edge;
        if (oir_module_get_edge_argument(module, i, &edge) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (edge.terminator_instruction_id == terminator_id &&
            edge.successor_index == successor_index &&
            edge.argument_index == argument_index) {
            value_id = edge.value_id;
            ++matches;
        }
    }
    if (matches != 1u || value_id == 0u)
        return OIR_STATUS_INVALID_SECTION;
    *out_value_id = value_id;
    return OIR_STATUS_OK;
}

static OirStatus induction_find_single_incoming_edges(
    const OirModuleView* module,
    uint32_t header_block_id,
    uint32_t preheader_block_id,
    uint32_t latch_block_id,
    uint32_t* out_preheader_terminator,
    uint32_t* out_latch_terminator,
    uint32_t* out_preheader_successor,
    uint32_t* out_latch_successor) {
    uint32_t block_id, incoming_count = 0u;
    uint32_t preheader_count = 0u, latch_count = 0u;
    *out_preheader_terminator = 0u;
    *out_latch_terminator = 0u;
    *out_preheader_successor = 0u;
    *out_latch_successor = 0u;
    for (block_id = 1u; block_id <= module->block_count; ++block_id) {
        OirModuleBlock block;
        OirModuleInstruction terminator;
        uint32_t successor_count = 0u, successor_index;
        if (oir_module_get_block(module, block_id - 1u, &block) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (block.instruction_count == 0u) return OIR_STATUS_INVALID_SECTION;
        if (oir_module_get_instruction(module,
                block.first_instruction + block.instruction_count - 1u,
                &terminator) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (terminator.opcode_id == OIR_OP_BRANCH) successor_count = 1u;
        else if (terminator.opcode_id == OIR_OP_COND_BRANCH) successor_count = 2u;
        else continue;
        for (successor_index = 0u; successor_index < successor_count;
             ++successor_index) {
            OirModuleOperand target;
            uint32_t operand_index = terminator.first_operand +
                (terminator.opcode_id == OIR_OP_BRANCH ? 0u :
                    successor_index + 1u);
            if (oir_module_get_operand(module, operand_index, &target) !=
                OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (target.kind != OIR_OPERAND_BLOCK ||
                target.reference_id != header_block_id)
                continue;
            ++incoming_count;
            if (block_id == preheader_block_id) {
                ++preheader_count;
                *out_preheader_terminator = terminator.id;
                *out_preheader_successor = successor_index;
            } else if (block_id == latch_block_id) {
                ++latch_count;
                *out_latch_terminator = terminator.id;
                *out_latch_successor = successor_index;
            } else {
                *out_preheader_terminator = 0u;
                *out_latch_terminator = 0u;
                *out_preheader_successor = 0u;
                *out_latch_successor = 0u;
                return OIR_STATUS_OK;
            }
        }
    }
    if (incoming_count != 2u || preheader_count != 1u || latch_count != 1u) {
        *out_preheader_terminator = 0u;
        *out_latch_terminator = 0u;
        *out_preheader_successor = 0u;
        *out_latch_successor = 0u;
    }
    return OIR_STATUS_OK;
}


/* A recurrence value may only replace uses that execute within the loop.
 * Live-outs, edge exports and runtime-check obligations are deliberately
 * excluded until Pass 11 has explicit provenance/SSA rewrite rules for them. */
static OirStatus induction_candidate_uses_are_loop_local(
    const OirModuleView* module, const OirLoopAnalysis* loops,
    uint32_t loop_index, uint32_t candidate_instruction_id,
    uint32_t candidate_value_id, uint32_t* out_safe) {
    uint32_t i;
    *out_safe = 0u;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction instruction;
        uint32_t j, in_loop = 0u;
        if (oir_module_get_instruction(module, i, &instruction) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_SECTION;
        if (instruction.id == candidate_instruction_id) continue;
        for (j = 0u; j < instruction.operand_count; ++j) {
            OirModuleOperand operand;
            if (oir_module_get_operand(module, instruction.first_operand + j,
                    &operand) != OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (operand.kind != OIR_OPERAND_VALUE ||
                operand.reference_id != candidate_value_id)
                continue;
            if (oir_loop_analysis_contains(loops, loop_index,
                    instruction.block_id, &in_loop) != OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (!in_loop) return OIR_STATUS_OK;
        }
    }
    for (i = 0u; i < module->edge_argument_count; ++i) {
        OirModuleEdgeArgument edge;
        OirModuleInstruction terminator;
        OirModuleOperand target;
        uint32_t target_operand, in_loop = 0u;
        if (oir_module_get_edge_argument(module, i, &edge) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (edge.value_id != candidate_value_id) continue;
        if (induction_find_instruction(module, edge.terminator_instruction_id,
                &terminator) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (terminator.opcode_id == OIR_OP_BRANCH) target_operand = 0u;
        else if (terminator.opcode_id == OIR_OP_COND_BRANCH)
            target_operand = edge.successor_index + 1u;
        else return OIR_STATUS_INVALID_SECTION;
        if (target_operand >= terminator.operand_count ||
            oir_module_get_operand(module,
                terminator.first_operand + target_operand, &target) !=
                    OIR_STATUS_OK || target.kind != OIR_OPERAND_BLOCK)
            return OIR_STATUS_INVALID_SECTION;
        if (oir_loop_analysis_contains(loops, loop_index,
                terminator.block_id, &in_loop) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (!in_loop) return OIR_STATUS_OK;
        if (oir_loop_analysis_contains(loops, loop_index,
                target.reference_id, &in_loop) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (!in_loop) return OIR_STATUS_OK;
    }
    for (i = 0u; i < module->runtime_check_obligation_count; ++i) {
        OirModuleRuntimeCheckObligation obligation;
        if (oir_module_get_runtime_check_obligation(module, i,
                &obligation) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (obligation.checked_value_id == candidate_value_id)
            return OIR_STATUS_OK;
    }
    *out_safe = 1u;
    return OIR_STATUS_OK;
}

OirStatus oir_loop_induction_analyze(
    const OirModuleView* module,
    const OirCfgAnalysis* cfg,
    const OirLoopAnalysis* loops,
    uint32_t loop_index,
    OirLoopInductionInfo* out_info,
    uint32_t* out_eligible) {
    OirLoopInfo loop;
    OirModuleBlock header;
    OirLoopInductionInfo info;
    uint32_t preheader = 0u, latch = 0u;
    uint32_t preheader_term = 0u, latch_term = 0u;
    uint32_t preheader_successor = 0u, latch_successor = 0u;
    uint32_t preheader_value = 0u, latch_value = 0u;
    uint32_t header_parameter_count = 0u;
    uint32_t parameter_index = 0u;
    OirModuleBlockParameter parameter;
    OirModuleValue induction_value, initial_value, update_value, step_value;
    OirModuleValue bound_value;
    OirModuleType induction_type;
    OirModuleInstruction update, step_definition, initial_definition;
    OirModuleInstruction latch_terminator, condition, bound_definition;
    OirModuleOperand left, right, immediate, initial_immediate;
    OirModuleOperand branch_condition, bound_operand;
    uint32_t initial_block = 0u, step_block = 0u;
    uint32_t initial_in_loop = 0u, step_in_loop = 0u;
    uint32_t dominates = 0u;
    uint32_t bound_block = 0u, bound_in_loop = 0u;
    uint64_t maximum_value, trip_count, step_amount;
    uint32_t candidate_loop_count = 0u, other_index;
    uint32_t multiply_matches = 0u;
    uint32_t multiply_instruction_id = 0u, multiply_result_value_id = 0u;
    uint32_t stride_value_id = 0u;
    uint64_t stride_immediate = 0u, initial_product = 0u;
    uint64_t recurrence_delta = 0u, final_product = 0u;
    OirStatus status;

    if (out_info) memset(out_info, 0, sizeof(*out_info));
    if (out_eligible) *out_eligible = 0u;
    if (!module || !cfg || !loops || !out_info || !out_eligible)
        return OIR_STATUS_INVALID_ARGUMENT;
    status = oir_loop_analysis_get_loop(loops, loop_index, &loop);
    if (status != OIR_STATUS_OK) return status;
    if (loop.latch_count != 1u) return OIR_STATUS_OK;

    /* Pass 11 deliberately excludes both an induction loop nested inside
       another loop and a loop containing another natural loop. Strength
       reduction is limited to a single isolated loop region. */
    status = oir_loop_analysis_get_loop_count(loops, &candidate_loop_count);
    if (status != OIR_STATUS_OK) return status;
    for (other_index = 0u; other_index < candidate_loop_count; ++other_index) {
        OirLoopInfo other_loop;
        uint32_t current_contains_other = 0u;
        uint32_t other_contains_current = 0u;
        if (other_index == loop_index) continue;
        status = oir_loop_analysis_get_loop(loops, other_index, &other_loop);
        if (status != OIR_STATUS_OK) return status;
        status = oir_loop_analysis_contains(loops, loop_index,
            other_loop.header_block_id, &current_contains_other);
        if (status != OIR_STATUS_OK) return status;
        status = oir_loop_analysis_contains(loops, other_index,
            loop.header_block_id, &other_contains_current);
        if (status != OIR_STATUS_OK) return status;
        if (current_contains_other || other_contains_current)
            return OIR_STATUS_OK;
    }

    status = oir_loop_analysis_get_latch(loops, loop_index, 0u, &latch);
    if (status != OIR_STATUS_OK) return status;
    status = oir_loop_analysis_get_preheader(loops, cfg, loop_index,
        &preheader);
    if (status != OIR_STATUS_OK || preheader == 0u)
        return status == OIR_STATUS_OK ? OIR_STATUS_OK : status;

    status = oir_module_get_block(module, loop.header_block_id - 1u, &header);
    if (status != OIR_STATUS_OK || header.id != loop.header_block_id)
        return OIR_STATUS_INVALID_SECTION;
    for (parameter_index = 0u;
         parameter_index < module->block_parameter_count; ++parameter_index) {
        OirModuleBlockParameter current;
        if (oir_module_get_block_parameter(module, parameter_index,
                &current) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (current.block_id == loop.header_block_id) ++header_parameter_count;
    }
    if (header_parameter_count != 1u) return OIR_STATUS_OK;

    status = induction_find_single_incoming_edges(module,
        loop.header_block_id, preheader, latch,
        &preheader_term, &latch_term,
        &preheader_successor, &latch_successor);
    if (status != OIR_STATUS_OK) return status;
    if (preheader_term == 0u || latch_term == 0u)
        return OIR_STATUS_OK;

    for (parameter_index = 0u;
         parameter_index < module->block_parameter_count; ++parameter_index) {
        if (oir_module_get_block_parameter(module, parameter_index,
                &parameter) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (parameter.block_id == loop.header_block_id) break;
    }
    if (parameter_index == module->block_parameter_count ||
        parameter.value_id == 0u || parameter.value_id > module->value_count)
        return OIR_STATUS_OK;
    status = induction_find_edge_argument(module, preheader_term,
        preheader_successor, parameter.parameter_index, &preheader_value);
    if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
    status = induction_find_edge_argument(module, latch_term,
        latch_successor, parameter.parameter_index, &latch_value);
    if (status != OIR_STATUS_OK) return OIR_STATUS_OK;

    status = oir_module_get_value(module, parameter.value_id - 1u,
        &induction_value);
    if (status != OIR_STATUS_OK || induction_value.id != parameter.value_id ||
        induction_value.defining_instruction_id != 0u ||
        induction_value.type_id == 0u ||
        induction_value.type_id > module->type_count ||
        oir_module_get_type(module, induction_value.type_id - 1u,
            &induction_type) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (induction_type.kind != OIR_MODULE_TYPE_INTEGER ||
        (induction_type.flags & (OIR_MODULE_TYPE_FLAG_SIGNED |
            OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u ||
        (induction_type.bit_width != 8u && induction_type.bit_width != 16u &&
         induction_type.bit_width != 32u && induction_type.bit_width != 64u))
        return OIR_STATUS_OK;

    if (preheader_value > module->value_count ||
        oir_module_get_value(module, preheader_value - 1u,
            &initial_value) != OIR_STATUS_OK ||
        initial_value.type_id != induction_value.type_id ||
        latch_value > module->value_count ||
        oir_module_get_value(module, latch_value - 1u, &update_value) !=
            OIR_STATUS_OK ||
        update_value.type_id != induction_value.type_id)
        return OIR_STATUS_OK;

    status = induction_value_definition_block(module, &initial_value,
        &initial_block);
    if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
    status = oir_loop_analysis_contains(loops, loop_index,
        initial_block, &initial_in_loop);
    if (status != OIR_STATUS_OK) return status;
    if (initial_in_loop) return OIR_STATUS_OK;
    status = oir_cfg_analysis_block_dominates(cfg, initial_block,
        preheader, &dominates);
    if (status != OIR_STATUS_OK || !dominates) return OIR_STATUS_OK;

    status = induction_find_instruction(module,
        initial_value.defining_instruction_id, &initial_definition);
    if (status != OIR_STATUS_OK ||
        initial_definition.opcode_id != OIR_OP_CONST_INT ||
        initial_definition.operand_count != 1u ||
        oir_module_get_operand(module, initial_definition.first_operand,
            &initial_immediate) != OIR_STATUS_OK ||
        initial_immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
        !induction_immediate_fits(induction_type.bit_width,
            initial_immediate.immediate))
        return OIR_STATUS_OK;

    status = induction_find_instruction(module,
        update_value.defining_instruction_id, &update);
    if (status != OIR_STATUS_OK || update.block_id != latch ||
        update.opcode_id != OIR_OP_ADD || update.result_value_id != latch_value ||
        update.operand_count != 2u)
        return OIR_STATUS_OK;
    if (oir_module_get_operand(module, update.first_operand, &left) !=
            OIR_STATUS_OK ||
        oir_module_get_operand(module, update.first_operand + 1u, &right) !=
            OIR_STATUS_OK ||
        left.kind != OIR_OPERAND_VALUE || right.kind != OIR_OPERAND_VALUE)
        return OIR_STATUS_OK;
    if (left.reference_id == parameter.value_id)
        info.step_value_id = right.reference_id;
    else if (right.reference_id == parameter.value_id)
        info.step_value_id = left.reference_id;
    else return OIR_STATUS_OK;
    if (info.step_value_id == parameter.value_id ||
        info.step_value_id == 0u ||
        info.step_value_id > module->value_count ||
        oir_module_get_value(module, info.step_value_id - 1u,
            &step_value) != OIR_STATUS_OK ||
        step_value.type_id != induction_value.type_id)
        return OIR_STATUS_OK;
    status = induction_value_definition_block(module, &step_value, &step_block);
    if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
    status = oir_loop_analysis_contains(loops, loop_index,
        step_block, &step_in_loop);
    if (status != OIR_STATUS_OK) return status;
    if (step_in_loop) return OIR_STATUS_OK;
    status = oir_cfg_analysis_block_dominates(cfg, step_block, preheader,
        &dominates);
    if (status != OIR_STATUS_OK || !dominates) return OIR_STATUS_OK;
    status = induction_find_instruction(module,
        step_value.defining_instruction_id, &step_definition);
    if (status != OIR_STATUS_OK ||
        step_definition.opcode_id != OIR_OP_CONST_INT ||
        step_definition.operand_count != 1u ||
        oir_module_get_operand(module, step_definition.first_operand,
            &immediate) != OIR_STATUS_OK ||
        immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
        immediate.immediate == 0u ||
        !induction_immediate_fits(induction_type.bit_width,
            immediate.immediate))
        return OIR_STATUS_OK;

    /* The initial supported form is a post-tested unsigned '<' loop:
     * the latch condition compares the just-computed update with an invariant
     * constant, and the true edge is the unique backedge. */
    status = induction_find_instruction(module, latch_term,
        &latch_terminator);
    if (status != OIR_STATUS_OK ||
        latch_terminator.opcode_id != OIR_OP_COND_BRANCH ||
        latch_successor != 0u || latch_terminator.operand_count != 3u ||
        oir_module_get_operand(module, latch_terminator.first_operand,
            &branch_condition) != OIR_STATUS_OK ||
        branch_condition.kind != OIR_OPERAND_VALUE)
        return OIR_STATUS_OK;
    if (branch_condition.reference_id == 0u ||
        branch_condition.reference_id > module->value_count ||
        oir_module_get_value(module, branch_condition.reference_id - 1u,
            &bound_value) != OIR_STATUS_OK ||
        bound_value.defining_instruction_id == 0u)
        return OIR_STATUS_OK;
    status = induction_find_instruction(module,
        bound_value.defining_instruction_id, &condition);
    if (status != OIR_STATUS_OK || condition.block_id != latch ||
        condition.opcode_id != OIR_OP_CMP_LT ||
        condition.result_value_id != branch_condition.reference_id ||
        condition.operand_count != 2u ||
        oir_module_get_operand(module, condition.first_operand, &left) !=
            OIR_STATUS_OK ||
        oir_module_get_operand(module, condition.first_operand + 1u,
            &right) != OIR_STATUS_OK ||
        left.kind != OIR_OPERAND_VALUE ||
        left.reference_id != latch_value ||
        right.kind != OIR_OPERAND_VALUE ||
        right.reference_id == 0u ||
        right.reference_id > module->value_count ||
        oir_module_get_value(module, right.reference_id - 1u,
            &bound_value) != OIR_STATUS_OK ||
        bound_value.type_id != induction_value.type_id ||
        bound_value.defining_instruction_id == 0u)
        return OIR_STATUS_OK;
    status = induction_value_definition_block(module, &bound_value,
        &bound_block);
    if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
    status = oir_loop_analysis_contains(loops, loop_index,
        bound_block, &bound_in_loop);
    if (status != OIR_STATUS_OK) return status;
    if (bound_in_loop) return OIR_STATUS_OK;
    status = oir_cfg_analysis_block_dominates(cfg, bound_block, preheader,
        &dominates);
    if (status != OIR_STATUS_OK || !dominates) return OIR_STATUS_OK;
    status = induction_find_instruction(module,
        bound_value.defining_instruction_id, &bound_definition);
    if (status != OIR_STATUS_OK ||
        bound_definition.opcode_id != OIR_OP_CONST_INT ||
        bound_definition.operand_count != 1u ||
        oir_module_get_operand(module, bound_definition.first_operand,
            &bound_operand) != OIR_STATUS_OK ||
        bound_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
        !induction_immediate_fits(induction_type.bit_width,
            bound_operand.immediate))
        return OIR_STATUS_OK;

    maximum_value = induction_type.bit_width == 64u ? UINT64_MAX :
        (((uint64_t)1u << induction_type.bit_width) - 1u);
    step_amount = immediate.immediate;
    if (step_amount == 0u ||
        initial_immediate.immediate > maximum_value)
        return OIR_STATUS_OK;
    if (initial_immediate.immediate >= bound_operand.immediate) {
        trip_count = 1u;
    } else {
        uint64_t distance = bound_operand.immediate -
            initial_immediate.immediate;
        trip_count = distance / step_amount;
        if (distance % step_amount) ++trip_count;
        if (trip_count == 0u) return OIR_STATUS_OK;
    }
    if (trip_count > (maximum_value - initial_immediate.immediate) /
            step_amount)
        return OIR_STATUS_OK;
    /*
     * Find exactly one loop-local MUL(induction, invariant-constant-stride).
     * Since the language does not define modular integer wrap, prove the
     * entire monotonic recurrence range using division-based overflow checks.
     */
    {
        uint32_t instruction_index;
        uint64_t final_induction;
        for (instruction_index = 0u;
             instruction_index < module->instruction_count;
             ++instruction_index) {
            OirModuleInstruction candidate;
            OirModuleOperand lhs, rhs;
            OirModuleValue stride_value, result_value;
            OirModuleInstruction stride_definition;
            uint32_t in_loop = 0u, stride_block = 0u, stride_in_loop = 0u;
            uint32_t candidate_stride_id = 0u;
            uint64_t candidate_stride = 0u;
            if (oir_module_get_instruction(module, instruction_index,
                    &candidate) != OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (candidate.opcode_id != OIR_OP_MUL ||
                candidate.operand_count != 2u)
                continue;
            status = oir_loop_analysis_contains(loops, loop_index,
                candidate.block_id, &in_loop);
            if (status != OIR_STATUS_OK) return status;
            if (!in_loop) continue;
            /* The recurrence update is emitted once per latch execution.
             * Restrict the source MUL to the loop header so it executes
             * exactly once on every iteration; a MUL in a conditional or
             * secondary loop block is not a valid recurrence candidate. */
            if (candidate.block_id != loop.header_block_id)
                return OIR_STATUS_OK;
            if (oir_module_get_operand(module, candidate.first_operand,
                    &lhs) != OIR_STATUS_OK ||
                oir_module_get_operand(module, candidate.first_operand + 1u,
                    &rhs) != OIR_STATUS_OK ||
                lhs.kind != OIR_OPERAND_VALUE ||
                rhs.kind != OIR_OPERAND_VALUE)
                continue;
            if (lhs.reference_id == parameter.value_id)
                candidate_stride_id = rhs.reference_id;
            else if (rhs.reference_id == parameter.value_id)
                candidate_stride_id = lhs.reference_id;
            else
                continue;
            if (++multiply_matches != 1u) return OIR_STATUS_OK;
            if (candidate_stride_id == 0u ||
                candidate_stride_id > module->value_count ||
                oir_module_get_value(module, candidate_stride_id - 1u,
                    &stride_value) != OIR_STATUS_OK ||
                stride_value.type_id != induction_value.type_id ||
                candidate.result_value_id == 0u ||
                candidate.result_value_id > module->value_count ||
                oir_module_get_value(module, candidate.result_value_id - 1u,
                    &result_value) != OIR_STATUS_OK ||
                result_value.type_id != induction_value.type_id ||
                result_value.defining_instruction_id != candidate.id)
                return OIR_STATUS_OK;
            status = induction_value_definition_block(module, &stride_value,
                &stride_block);
            if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
            status = oir_loop_analysis_contains(loops, loop_index,
                stride_block, &stride_in_loop);
            if (status != OIR_STATUS_OK) return status;
            if (stride_in_loop ||
                oir_cfg_analysis_block_dominates(cfg, stride_block, preheader,
                    &dominates) != OIR_STATUS_OK || !dominates ||
                induction_find_instruction(module,
                    stride_value.defining_instruction_id,
                    &stride_definition) != OIR_STATUS_OK ||
                stride_definition.result_value_id != stride_value.id ||
                stride_definition.opcode_id != OIR_OP_CONST_INT ||
                stride_definition.operand_count != 1u ||
                oir_module_get_operand(module, stride_definition.first_operand,
                    &immediate) != OIR_STATUS_OK ||
                immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
                immediate.immediate == 0u ||
                !induction_immediate_fits(induction_type.bit_width,
                    immediate.immediate))
                return OIR_STATUS_OK;
            {
                uint32_t uses_are_local = 0u;
                status = induction_candidate_uses_are_loop_local(module,
                    loops, loop_index, candidate.id, candidate.result_value_id,
                    &uses_are_local);
                if (status != OIR_STATUS_OK) return status;
                if (!uses_are_local) return OIR_STATUS_OK;
            }
            candidate_stride = immediate.immediate;
            if (candidate_stride == 0u ||
                initial_immediate.immediate > maximum_value / candidate_stride ||
                step_amount > maximum_value / candidate_stride)
                return OIR_STATUS_OK;
            if (trip_count > (maximum_value - initial_immediate.immediate) /
                    step_amount)
                return OIR_STATUS_OK;
            final_induction = initial_immediate.immediate +
                trip_count * step_amount;
            if (final_induction > maximum_value / candidate_stride)
                return OIR_STATUS_OK;
            initial_product = initial_immediate.immediate * candidate_stride;
            recurrence_delta = step_amount * candidate_stride;
            final_product = final_induction * candidate_stride;
            multiply_instruction_id = candidate.id;
            multiply_result_value_id = candidate.result_value_id;
            stride_value_id = candidate_stride_id;
            stride_immediate = candidate_stride;
        }
    }
    /* No candidate is a valid induction-only analysis result; the caller
       must not perform strength reduction unless multiply_instruction_id is set. */

    info.header_block_id = loop.header_block_id;
    info.preheader_block_id = preheader;
    info.latch_block_id = latch;
    info.induction_value_id = parameter.value_id;
    info.initial_value_id = preheader_value;
    info.update_value_id = latch_value;
    info.update_instruction_id = update.id;
    info.initial_immediate = initial_immediate.immediate;
    info.step_immediate = step_amount;
    info.integer_bit_width = induction_type.bit_width;
    info.bound_value_id = right.reference_id;
    info.condition_instruction_id = condition.id;
    info.bound_immediate = bound_operand.immediate;
    info.trip_count = trip_count;
    info.multiply_instruction_id = multiply_instruction_id;
    info.multiply_result_value_id = multiply_result_value_id;
    info.stride_value_id = stride_value_id;
    info.stride_immediate = stride_immediate;
    info.initial_product = initial_product;
    info.recurrence_delta = recurrence_delta;
    info.final_product = final_product;
    info.reserved = 0u;
    *out_info = info;
    *out_eligible = 1u;
    return OIR_STATUS_OK;
}
