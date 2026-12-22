#include "oir_licm_operands.h"

#include "oir_licm_eligibility.h"

static OirStatus licm_find_instruction(
    const OirModuleView* module,
    uint32_t instruction_id,
    OirModuleInstruction* out_instruction
) {
    uint32_t i;
    uint32_t matches = 0u;
    OirModuleInstruction found;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction current;
        if (oir_module_get_instruction(module, i, &current) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_ARGUMENT;
        if (current.id == instruction_id) {
            found = current;
            matches++;
        }
    }
    if (matches != 1u) return OIR_STATUS_INVALID_ARGUMENT;
    *out_instruction = found;
    return OIR_STATUS_OK;
}

static OirStatus licm_value_definition_block(
    const OirModuleView* module,
    const OirModuleValue* value,
    uint32_t* out_block_id
) {
    uint32_t i;
    uint32_t matches = 0u;
    uint32_t block_id = 0u;

    if (value->defining_instruction_id != 0u) {
        OirModuleInstruction definition;
        OirStatus status = licm_find_instruction(module,
            value->defining_instruction_id, &definition);
        if (status != OIR_STATUS_OK ||
            definition.result_value_id == 0u) {
            return OIR_STATUS_INVALID_ARGUMENT;
        }
        *out_block_id = definition.block_id;
        return OIR_STATUS_OK;
    }

    /* A zero defining-instruction ID is valid only for a block parameter. */
    for (i = 0u; i < module->block_parameter_count; ++i) {
        OirModuleBlockParameter parameter;
        if (oir_module_get_block_parameter(module, i, &parameter) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_ARGUMENT;
        if (parameter.value_id == value->id) {
            block_id = parameter.block_id;
            matches++;
        }
    }
    if (matches != 1u || block_id == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_block_id = block_id;
    return OIR_STATUS_OK;
}

OirStatus oir_licm_instruction_operands_dominate_preheader(
    const OirModuleView* module,
    const OirCfgAnalysis* cfg,
    const OirLoopAnalysis* loops,
    uint32_t loop_index,
    uint32_t instruction_id,
    uint32_t preheader_block_id,
    uint32_t* out_eligible
) {
    OirModuleInstruction candidate;
    OirLoopInfo loop;
    uint32_t candidate_in_loop = 0u;
    uint32_t candidate_function = 0u;
    uint32_t preheader_function = 0u;
    uint32_t i;
    OirStatus status;

    if (out_eligible) *out_eligible = 0u;
    if (!module || !cfg || !loops || !out_eligible ||
        instruction_id == 0u || preheader_block_id == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;

    status = oir_loop_analysis_get_loop(loops, loop_index, &loop);
    if (status != OIR_STATUS_OK) return status;
    status = licm_find_instruction(module, instruction_id, &candidate);
    if (status != OIR_STATUS_OK) return status;
    if (candidate.block_id == 0u ||
        !oir_licm_opcode_has_safe_effects(candidate.opcode_id) ||
        candidate.result_value_id == 0u ||
        candidate.result_value_id > module->value_count ||
        candidate.first_operand > module->operand_count ||
        candidate.operand_count >
            module->operand_count - candidate.first_operand)
        return OIR_STATUS_OK;

    {
        OirModuleValue result_value;
        if (oir_module_get_value(module, candidate.result_value_id - 1u,
                &result_value) != OIR_STATUS_OK ||
            result_value.defining_instruction_id != candidate.id)
            return OIR_STATUS_OK;
    }

    status = oir_loop_analysis_contains(loops, loop_index,
        candidate.block_id, &candidate_in_loop);
    if (status != OIR_STATUS_OK) return status;
    if (!candidate_in_loop) return OIR_STATUS_OK;

    status = oir_cfg_analysis_get_block_function(cfg, candidate.block_id,
        &candidate_function);
    if (status != OIR_STATUS_OK) return status;
    status = oir_cfg_analysis_get_block_function(cfg, preheader_block_id,
        &preheader_function);
    if (status != OIR_STATUS_OK) return status;
    if (candidate_function != loop.function_id ||
        preheader_function != loop.function_id)
        return OIR_STATUS_OK;

    for (i = 0u; i < candidate.operand_count; ++i) {
        OirModuleOperand operand;
        uint32_t operand_index;
        operand_index = candidate.first_operand + i;
        if (oir_module_get_operand(module, operand_index, &operand) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_ARGUMENT;

        if (operand.kind == OIR_OPERAND_INTEGER_IMMEDIATE ||
            operand.kind == OIR_OPERAND_FLOAT_IMMEDIATE)
            continue;
        if (operand.kind != OIR_OPERAND_VALUE ||
            operand.reference_id == 0u ||
            operand.reference_id > module->value_count)
            return OIR_STATUS_OK;

        {
            OirModuleValue value;
            uint32_t definition_block = 0u;
            uint32_t definition_function = 0u;
            uint32_t definition_in_loop = 0u;
            uint32_t dominates_preheader = 0u;

            status = oir_module_get_value(module,
                operand.reference_id - 1u, &value);
            if (status != OIR_STATUS_OK) return OIR_STATUS_INVALID_ARGUMENT;
            status = licm_value_definition_block(module, &value,
                &definition_block);
            if (status != OIR_STATUS_OK) return OIR_STATUS_OK;
            status = oir_cfg_analysis_get_block_function(cfg,
                definition_block, &definition_function);
            if (status != OIR_STATUS_OK ||
                definition_function != loop.function_id)
                return OIR_STATUS_OK;
            status = oir_loop_analysis_contains(loops, loop_index,
                definition_block, &definition_in_loop);
            if (status != OIR_STATUS_OK) return status;
            if (definition_in_loop) return OIR_STATUS_OK;
            status = oir_cfg_analysis_block_dominates(cfg,
                definition_block, preheader_block_id,
                &dominates_preheader);
            if (status != OIR_STATUS_OK) return status;
            if (!dominates_preheader) return OIR_STATUS_OK;
        }
    }

    *out_eligible = 1u;
    return OIR_STATUS_OK;
}


OirStatus oir_licm_instruction_has_runtime_check_reference(
    const OirModuleView* module,
    uint32_t instruction_id,
    uint32_t* out_referenced
) {
    uint32_t i;
    if (out_referenced) *out_referenced = 0u;
    if (!module || !out_referenced || instruction_id == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction instruction;
        if (oir_module_get_instruction(module, i, &instruction) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_ARGUMENT;
        if (instruction.id == instruction_id) break;
    }
    if (i == module->instruction_count) return OIR_STATUS_INVALID_ARGUMENT;
    for (i = 0u; i < module->runtime_check_obligation_count; ++i) {
        OirModuleRuntimeCheckObligation obligation;
        if (oir_module_get_runtime_check_obligation(module, i, &obligation) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_ARGUMENT;
        if (obligation.subject_instruction_id == instruction_id ||
            obligation.check_instruction_id == instruction_id ||
            obligation.branch_instruction_id == instruction_id ||
            obligation.trap_instruction_id == instruction_id) {
            *out_referenced = 1u;
            return OIR_STATUS_OK;
        }
    }
    return OIR_STATUS_OK;
}

