#include "oir_optimizer_licm.h"

#include "oir_cfg_analysis.h"
#include "oir_licm_eligibility.h"
#include "oir_licm_operands.h"
#include "oir_licm_types.h"
#include "oir_loop_analysis.h"
#include "oir_module.h"

#include <stdlib.h>
#include <string.h>

#define OIR_OPTIMIZER_LICM_MAX_LOOP_SCAN_WORK UINT64_C(16777216)

static int licm_preheader_has_unconditional_branch(
    const OirModuleView* module,
    uint32_t preheader_id,
    uint32_t header_id) {
    OirModuleBlock block;
    OirModuleInstruction terminator;
    OirModuleOperand target;
    uint32_t index;
    if (oir_module_get_block(module, preheader_id - 1u, &block) != OIR_STATUS_OK ||
        block.instruction_count == 0u)
        return 0;
    index = block.first_instruction + block.instruction_count - 1u;
    if (oir_module_get_instruction(module, index, &terminator) != OIR_STATUS_OK ||
        terminator.block_id != preheader_id ||
        terminator.opcode_id != OIR_OP_BRANCH ||
        terminator.operand_count != 1u ||
        oir_module_get_operand(module, terminator.first_operand, &target) !=
            OIR_STATUS_OK)
        return 0;
    return target.kind == OIR_OPERAND_BLOCK &&
        target.reference_id == header_id;
}

static void licm_append_instruction(
    uint32_t instruction_id,
    uint32_t block_id,
    uint32_t* new_to_old,
    uint32_t* new_blocks,
    uint32_t* old_to_new,
    uint32_t* cursor) {
    new_to_old[*cursor] = instruction_id;
    new_blocks[*cursor] = block_id;
    old_to_new[instruction_id - 1u] = *cursor + 1u;
    ++(*cursor);
}

OirOptimizerPassStatus oir_optimizer_licm(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids,
    uint32_t* out_id_map_count,
    uint32_t* out_moved_instruction_count) {
    OirModuleView module;
    OirCfgAnalysis* cfg = NULL;
    OirLoopAnalysis* loops = NULL;
    uint32_t* moved_to_block = NULL;
    uint32_t* moved_head = NULL;
    uint32_t* moved_tail = NULL;
    uint32_t* moved_next = NULL;
    uint32_t* new_to_old = NULL;
    uint32_t* old_to_new = NULL;
    uint32_t* new_blocks = NULL;
    uint8_t* rewritten = NULL;
    uint32_t loop_count = 0u, block_count = 0u;
    uint32_t moved_count = 0u, cursor = 0u, loop_index, instruction_id;
    OirOptimizerPassStatus result = OIR_OPTIMIZER_PASS_INVALID_MODULE;
    OirStatus status;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = 0u;
    if (out_old_to_new_instruction_ids) *out_old_to_new_instruction_ids = NULL;
    if (out_id_map_count) *out_id_map_count = 0u;
    if (out_moved_instruction_count) *out_moved_instruction_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_old_to_new_instruction_ids || !out_id_map_count ||
        !out_moved_instruction_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;

    status = oir_cfg_analysis_create_from_module(&module, &cfg);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_create(cfg, &loops);
    if (status != OIR_STATUS_OK) goto cleanup;
    status = oir_loop_analysis_get_loop_count(loops, &loop_count);
    if (status != OIR_STATUS_OK) goto cleanup;
    if (loop_count != 0u && module.instruction_count != 0u) {
        uint64_t scan_items = (uint64_t)module.instruction_count +
            (uint64_t)module.runtime_check_obligation_count +
            (uint64_t)module.block_parameter_count;
        if (scan_items == 0u ||
            (uint64_t)module.instruction_count >
                OIR_OPTIMIZER_LICM_MAX_LOOP_SCAN_WORK / 4u /
                    loop_count / scan_items) {
            result = OIR_OPTIMIZER_PASS_NO_CHANGE;
            goto cleanup;
        }
    }
    /* The lookup-heavy eligibility helpers rescan instruction, obligation
       and block-parameter tables. Bound their combined worst-case work. */
    if (module.instruction_count == 0u && loop_count != 0u) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }
    status = oir_cfg_analysis_get_block_count(cfg, &block_count);
    if (status != OIR_STATUS_OK || block_count != module.block_count)
        goto cleanup;

    moved_to_block = (uint32_t*)calloc(
        (size_t)module.instruction_count + 1u, sizeof(uint32_t));
    if (!moved_to_block) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }

    /* Loop order and candidate order are stable: loop header, then instruction ID. */
    for (loop_index = 0u; loop_index < loop_count; ++loop_index) {
        OirLoopInfo loop;
        uint32_t preheader = 0u;
        if (oir_loop_analysis_get_loop(loops, loop_index, &loop) != OIR_STATUS_OK)
            goto cleanup;
        if (oir_loop_analysis_get_preheader(loops, cfg, loop_index,
                &preheader) != OIR_STATUS_OK)
            goto cleanup;
        if (preheader == 0u ||
            !licm_preheader_has_unconditional_branch(&module, preheader,
                loop.header_block_id))
            continue;

        for (instruction_id = 1u;
             instruction_id <= module.instruction_count; ++instruction_id) {
            OirModuleInstruction instruction;
            uint32_t in_loop = 0u, referenced = 0u, eligible = 0u;
            if (moved_to_block[instruction_id] != 0u) continue;
            if (oir_module_get_instruction(&module, instruction_id - 1u,
                    &instruction) != OIR_STATUS_OK)
                goto cleanup;
            if (instruction.block_id == 0u ||
                !oir_licm_opcode_has_safe_effects(instruction.opcode_id))
                continue;
            if (oir_loop_analysis_contains(loops, loop_index,
                    instruction.block_id, &in_loop) != OIR_STATUS_OK)
                goto cleanup;
            if (!in_loop) continue;
            if (oir_licm_instruction_has_runtime_check_reference(&module,
                    instruction_id, &referenced) != OIR_STATUS_OK)
                goto cleanup;
            if (referenced) continue;
            if (oir_licm_instruction_has_safe_types(&module,
                    instruction_id, &eligible) != OIR_STATUS_OK)
                goto cleanup;
            if (!eligible) continue;
            if (oir_licm_instruction_operands_dominate_preheader(&module,
                    cfg, loops, loop_index, instruction_id, preheader,
                    &eligible) != OIR_STATUS_OK)
                goto cleanup;
            if (!eligible) continue;
            moved_to_block[instruction_id] = preheader;
            moved_count++;
        }
    }

    if (moved_count == 0u) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }

    moved_head = (uint32_t*)calloc((size_t)block_count + 1u,
        sizeof(uint32_t));
    moved_tail = (uint32_t*)calloc((size_t)block_count + 1u,
        sizeof(uint32_t));
    moved_next = (uint32_t*)calloc(
        (size_t)module.instruction_count + 1u, sizeof(uint32_t));
    if (!moved_head || !moved_tail || !moved_next) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }
    for (instruction_id = 1u;
         instruction_id <= module.instruction_count; ++instruction_id) {
        uint32_t destination = moved_to_block[instruction_id];
        if (destination == 0u) continue;
        if (moved_head[destination] == 0u)
            moved_head[destination] = instruction_id;
        else
            moved_next[moved_tail[destination]] = instruction_id;
        moved_tail[destination] = instruction_id;
    }

    new_to_old = (uint32_t*)malloc(
        (size_t)module.instruction_count * sizeof(uint32_t));
    old_to_new = (uint32_t*)calloc(
        module.instruction_count ? (size_t)module.instruction_count : 1u,
        sizeof(uint32_t));
    new_blocks = (uint32_t*)malloc(
        (size_t)module.instruction_count * sizeof(uint32_t));
    if ((module.instruction_count &&
         (!new_to_old || !old_to_new || !new_blocks))) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }

    for (uint32_t block_id = 1u; block_id <= module.block_count; ++block_id) {
        OirModuleBlock block;
        uint32_t i;
        if (oir_module_get_block(&module, block_id - 1u, &block) != OIR_STATUS_OK)
            goto cleanup;
        if (moved_head[block_id] == 0u) {
            for (i = 0u; i < block.instruction_count; ++i) {
                OirModuleInstruction instruction;
                if (oir_module_get_instruction(&module,
                        block.first_instruction + i, &instruction) != OIR_STATUS_OK)
                    goto cleanup;
                licm_append_instruction(instruction.id, block_id, new_to_old,
                    new_blocks, old_to_new, &cursor);
            }
            continue;
        }
        if (block.instruction_count == 0u) goto cleanup;
        for (i = 0u; i + 1u < block.instruction_count; ++i) {
            OirModuleInstruction instruction;
            if (oir_module_get_instruction(&module,
                    block.first_instruction + i, &instruction) != OIR_STATUS_OK)
                goto cleanup;
            licm_append_instruction(instruction.id, block_id, new_to_old,
                new_blocks, old_to_new, &cursor);
        }
        /* Insert moved expressions immediately before the existing branch. */
        for (instruction_id = moved_head[block_id];
             instruction_id != 0u;
             instruction_id = moved_next[instruction_id])
            licm_append_instruction(instruction_id, block_id, new_to_old,
                new_blocks, old_to_new, &cursor);
        {
            OirModuleInstruction terminator;
            if (oir_module_get_instruction(&module,
                    block.first_instruction + block.instruction_count - 1u,
                    &terminator) != OIR_STATUS_OK)
                goto cleanup;
            licm_append_instruction(terminator.id, block_id, new_to_old,
                new_blocks, old_to_new, &cursor);
        }
    }
    if (cursor != module.instruction_count) goto cleanup;

    rewritten = (uint8_t*)malloc(module_payload_length ?
        module_payload_length : 1u);
    if (!rewritten) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }
    status = oir_module_rewrite_instruction_order(rewritten,
        module_payload_length, module_payload, module_payload_length,
        new_to_old, old_to_new, new_blocks, module.instruction_count,
        out_payload_length);
    if (status != OIR_STATUS_OK) {
        result = status == OIR_STATUS_OUT_OF_MEMORY ?
            OIR_OPTIMIZER_PASS_OUT_OF_MEMORY : OIR_OPTIMIZER_PASS_INVALID_MODULE;
        goto cleanup;
    }
    *out_payload = rewritten;
    rewritten = NULL;
    *out_old_to_new_instruction_ids = old_to_new;
    old_to_new = NULL;
    *out_id_map_count = module.instruction_count;
    *out_moved_instruction_count = moved_count;
    result = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(moved_to_block);
    free(moved_head);
    free(moved_tail);
    free(moved_next);
    free(new_to_old);
    free(old_to_new);
    free(new_blocks);
    free(rewritten);
    oir_loop_analysis_destroy(loops);
    oir_cfg_analysis_destroy(cfg);
    return result;
}
