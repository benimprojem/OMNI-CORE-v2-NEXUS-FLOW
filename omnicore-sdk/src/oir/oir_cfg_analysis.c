#include "oir_cfg_analysis.h"

#include <stdlib.h>
#include <string.h>

struct OirCfgAnalysis {
    uint32_t block_count;
    size_t words;
    uint32_t* block_function;
    uint64_t* predecessors;
    uint8_t* reachable;
    uint64_t* dominators;
};

static int cfg_bit_get(const uint64_t* row, uint32_t id) {
    return (int)((row[id >> 6] >> (id & 63u)) & UINT64_C(1));
}
static void cfg_bit_set(uint64_t* row, uint32_t id) {
    row[id >> 6] |= UINT64_C(1) << (id & 63u);
}

OirStatus oir_cfg_analysis_create(const OirCfgAnalysisInput* input,
    OirCfgAnalysis** out_analysis) {
    OirCfgAnalysis* result = NULL;
    uint64_t* temp = NULL;
    uint32_t* queue = NULL;
    size_t matrix_rows, matrix_words;
    uint32_t f, b, j;
    int changed;

    if (out_analysis) *out_analysis = NULL;
    if (!input || !out_analysis || !input->block_function ||
        !input->entry_block || !input->predecessors ||
        input->block_count == 0u ||
        input->block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS ||
        input->function_count == 0u ||
        input->function_count > input->block_count ||
        input->predecessor_words !=
            ((size_t)input->block_count + 1u + 63u) / 64u)
        return OIR_STATUS_INVALID_ARGUMENT;

    matrix_rows = (size_t)input->block_count + 1u;
    if (matrix_rows > SIZE_MAX / input->predecessor_words)
        return OIR_STATUS_INVALID_ARGUMENT;
    matrix_words = matrix_rows * input->predecessor_words;
    if (matrix_words > SIZE_MAX / sizeof(uint64_t) ||
        matrix_rows > SIZE_MAX / sizeof(uint32_t) ||
        matrix_rows > SIZE_MAX / sizeof(uint8_t))
        return OIR_STATUS_INVALID_ARGUMENT;
    for (f = 1u; f <= input->function_count; ++f) {
        if (input->entry_block[f] == 0u ||
            input->entry_block[f] > input->block_count ||
            input->block_function[input->entry_block[f]] != f)
            return OIR_STATUS_INVALID_ARGUMENT;
    }
    for (b = 1u; b <= input->block_count; ++b) {
        if (input->block_function[b] == 0u ||
            input->block_function[b] > input->function_count)
            return OIR_STATUS_INVALID_ARGUMENT;
        for (j = 1u; j <= input->block_count; ++j) {
            const uint64_t* row = input->predecessors +
                (size_t)b * input->predecessor_words;
            if (cfg_bit_get(row, j) &&
                input->block_function[j] != input->block_function[b])
                return OIR_STATUS_INVALID_ARGUMENT;
        }
    }

    result = (OirCfgAnalysis*)calloc(1u, sizeof(*result));
    if (!result) return OIR_STATUS_OUT_OF_MEMORY;
    result->block_count = input->block_count;
    result->words = input->predecessor_words;
    result->block_function = (uint32_t*)malloc(
        matrix_rows * sizeof(uint32_t));
    result->predecessors = (uint64_t*)malloc(
        matrix_words * sizeof(uint64_t));
    result->reachable = (uint8_t*)calloc(matrix_rows, sizeof(uint8_t));
    result->dominators = (uint64_t*)calloc(matrix_words, sizeof(uint64_t));
    temp = (uint64_t*)malloc(result->words * sizeof(uint64_t));
    queue = (uint32_t*)malloc(matrix_rows * sizeof(uint32_t));
    if (!result->block_function || !result->predecessors ||
        !result->reachable || !result->dominators || !temp || !queue) {
        free(temp);
        free(queue);
        oir_cfg_analysis_destroy(result);
        return OIR_STATUS_OUT_OF_MEMORY;
    }
    memcpy(result->block_function, input->block_function,
        matrix_rows * sizeof(uint32_t));
    memcpy(result->predecessors, input->predecessors,
        matrix_words * sizeof(uint64_t));

    for (f = 1u; f <= input->function_count; ++f) {
        uint32_t entry = input->entry_block[f];
        uint32_t head = 0u, tail = 0u;
        result->reachable[entry] = 1u;
        queue[tail++] = entry;
        /* Reverse-adjacency BFS: O(B^2) over the dense predecessor matrix,
           rather than repeated whole-graph fixed-point scans. */
        while (head < tail) {
            uint32_t current = queue[head++];
            for (b = 1u; b <= input->block_count; ++b) {
                const uint64_t* pred_row;
                if (input->block_function[b] != f || result->reachable[b])
                    continue;
                pred_row = input->predecessors +
                    (size_t)b * result->words;
                if (cfg_bit_get(pred_row, current)) {
                    result->reachable[b] = 1u;
                    queue[tail++] = b;
                }
            }
        }

        for (b = 1u; b <= input->block_count; ++b) {
            uint64_t* row = result->dominators + (size_t)b * result->words;
            if (input->block_function[b] != f) continue;
            if (result->reachable[b]) {
                for (j = 1u; j <= input->block_count; ++j)
                    if (input->block_function[j] == f &&
                        result->reachable[j]) cfg_bit_set(row, j);
            } else {
                cfg_bit_set(row, b);
            }
            if (b == entry) {
                memset(row, 0, result->words * sizeof(uint64_t));
                cfg_bit_set(row, b);
            }
        }

        changed = 1;
        while (changed) {
            changed = 0;
            for (b = 1u; b <= input->block_count; ++b) {
                uint64_t* row = result->dominators + (size_t)b * result->words;
                const uint64_t* pred_row;
                int have_predecessor = 0;
                if (input->block_function[b] != f || b == entry ||
                    !result->reachable[b]) continue;
                memset(temp, 0xFF, result->words * sizeof(uint64_t));
                pred_row = input->predecessors + (size_t)b * result->words;
                for (j = 1u; j <= input->block_count; ++j) {
                    if (input->block_function[j] == f &&
                        result->reachable[j] && cfg_bit_get(pred_row, j)) {
                        const uint64_t* pred_dom = result->dominators +
                            (size_t)j * result->words;
                        size_t k;
                        for (k = 0u; k < result->words; ++k)
                            temp[k] &= pred_dom[k];
                        have_predecessor = 1;
                    }
                }
                if (!have_predecessor) {
                    free(temp);
                    free(queue);
                    oir_cfg_analysis_destroy(result);
                    return OIR_STATUS_INVALID_ARGUMENT;
                }
                cfg_bit_set(temp, b);
                if (memcmp(row, temp, result->words * sizeof(uint64_t)) != 0) {
                    memcpy(row, temp, result->words * sizeof(uint64_t));
                    changed = 1;
                }
            }
        }
    }

    free(temp);
    free(queue);
    *out_analysis = result;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_create_from_module(const OirModuleView* module,
    OirCfgAnalysis** out_analysis) {
    OirCfgAnalysisInput input;
    uint32_t* block_function = NULL;
    uint32_t* entry_block = NULL;
    uint64_t* predecessors = NULL;
    uint8_t* covered = NULL;
    size_t words, rows, matrix_words;
    uint32_t i, j;
    OirStatus status = OIR_STATUS_INVALID_ARGUMENT;

    if (out_analysis) *out_analysis = NULL;
    if (!module || !out_analysis || module->block_count == 0u ||
        module->function_count == 0u ||
        module->block_count > OIR_CFG_ANALYSIS_MAX_BLOCKS ||
        module->function_count > module->block_count ||
        module->instruction_count == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;

    words = ((size_t)module->block_count + 1u + 63u) / 64u;
    rows = (size_t)module->block_count + 1u;
    if (rows > SIZE_MAX / words) return OIR_STATUS_OVERFLOW;
    matrix_words = rows * words;
    if (matrix_words > SIZE_MAX / sizeof(uint64_t) ||
        rows > SIZE_MAX / sizeof(uint32_t) ||
        (size_t)module->instruction_count > SIZE_MAX / sizeof(uint8_t))
        return OIR_STATUS_OVERFLOW;

    block_function = (uint32_t*)calloc(rows, sizeof(uint32_t));
    entry_block = (uint32_t*)calloc((size_t)module->function_count + 1u,
        sizeof(uint32_t));
    predecessors = (uint64_t*)calloc(matrix_words, sizeof(uint64_t));
    covered = (uint8_t*)calloc((size_t)module->instruction_count,
        sizeof(uint8_t));
    if (!block_function || !entry_block || !predecessors || !covered) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto done;
    }

    for (i = 0u; i < module->function_count; ++i) {
        OirModuleFunction function;
        if (oir_module_get_function(module, i, &function) != OIR_STATUS_OK ||
            function.id != i + 1u || function.entry_block_id == 0u ||
            function.entry_block_id > module->block_count) goto done;
        entry_block[function.id] = function.entry_block_id;
    }

    for (i = 0u; i < module->block_count; ++i) {
        OirModuleBlock block;
        OirModuleInstruction last;
        const OirOpcodeDescriptor* last_desc;
        uint32_t k;
        if (oir_module_get_block(module, i, &block) != OIR_STATUS_OK ||
            block.id != i + 1u || block.function_id == 0u ||
            block.function_id > module->function_count ||
            block.instruction_count == 0u ||
            block.first_instruction > module->instruction_count ||
            block.instruction_count >
                module->instruction_count - block.first_instruction)
            goto done;
        block_function[block.id] = block.function_id;
        for (k = 0u; k < block.instruction_count; ++k) {
            uint32_t index = block.first_instruction + k;
            OirModuleInstruction instruction;
            const OirOpcodeDescriptor* descriptor;
            if (covered[index] ||
                oir_module_get_instruction(module, index, &instruction) != OIR_STATUS_OK ||
                instruction.id != index + 1u ||
                instruction.block_id != block.id) goto done;
            descriptor = oir_opcode_lookup(instruction.opcode_id);
            if (!descriptor) goto done;
            if ((descriptor->flags & OIR_OPCODE_FLAG_TERMINATOR) != 0u &&
                k + 1u != block.instruction_count) goto done;
            covered[index] = 1u;
        }
        if (oir_module_get_instruction(module,
                block.first_instruction + block.instruction_count - 1u,
                &last) != OIR_STATUS_OK) goto done;
        last_desc = oir_opcode_lookup(last.opcode_id);
        if (!last_desc ||
            (last_desc->flags & OIR_OPCODE_FLAG_TERMINATOR) == 0u)
            goto done;

        if (last.opcode_id == OIR_OP_BRANCH ||
            last.opcode_id == OIR_OP_COND_BRANCH) {
            uint32_t successor_count =
                last.opcode_id == OIR_OP_BRANCH ? 1u : 2u;
            uint32_t successor;
            if (last.result_value_id != 0u ||
                last.operand_count != (last.opcode_id == OIR_OP_BRANCH ? 1u : 3u) ||
                last.first_operand > module->operand_count ||
                last.operand_count > module->operand_count - last.first_operand)
                goto done;
            if (last.opcode_id == OIR_OP_COND_BRANCH) {
                OirModuleOperand condition;
                OirModuleValue condition_value;
                if (oir_module_get_operand(module, last.first_operand,
                        &condition) != OIR_STATUS_OK ||
                    condition.kind != OIR_OPERAND_VALUE ||
                    condition.reference_id == 0u ||
                    condition.reference_id > module->value_count ||
                    oir_module_get_value(module, condition.reference_id - 1u,
                        &condition_value) != OIR_STATUS_OK ||
                    condition_value.id != condition.reference_id)
                    goto done;
            }
            for (successor = 0u; successor < successor_count; ++successor) {
                OirModuleOperand operand;
                uint32_t operand_index =
                    last.opcode_id == OIR_OP_BRANCH ? 0u : successor + 1u;
                uint32_t target;
                if (oir_module_get_operand(module,
                        last.first_operand + operand_index, &operand) != OIR_STATUS_OK ||
                    operand.kind != OIR_OPERAND_BLOCK ||
                    operand.reference_id == 0u ||
                    operand.reference_id > module->block_count)
                    goto done;
                target = operand.reference_id;
                predecessors[(size_t)target * words + (block.id >> 6)] |=
                    UINT64_C(1) << (block.id & 63u);
            }
        } else if (last.opcode_id != OIR_OP_RETURN &&
                   last.opcode_id != OIR_OP_UNREACHABLE) {
            goto done;
        }
    }

    /* All block owners are now known, so forward edges can be checked. */
    for (i = 1u; i <= module->block_count; ++i) {
        for (j = 1u; j <= module->block_count; ++j) {
            const uint64_t* row = predecessors + (size_t)i * words;
            if (cfg_bit_get(row, j) &&
                block_function[i] != block_function[j]) goto done;
        }
    }

    for (j = 0u; j < module->instruction_count; ++j)
        if (!covered[j]) goto done;

    memset(&input, 0, sizeof(input));
    input.block_count = module->block_count;
    input.function_count = module->function_count;
    input.predecessor_words = words;
    input.block_function = block_function;
    input.entry_block = entry_block;
    input.predecessors = predecessors;
    status = oir_cfg_analysis_create(&input, out_analysis);

done:
    free(block_function);
    free(entry_block);
    free(predecessors);
    free(covered);
    return status;
}

void oir_cfg_analysis_destroy(OirCfgAnalysis* analysis) {
    if (!analysis) return;
    free(analysis->block_function);
    free(analysis->predecessors);
    free(analysis->reachable);
    free(analysis->dominators);
    free(analysis);
}

OirStatus oir_cfg_analysis_is_reachable(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_reachable) {
    if (!analysis || !out_reachable || block_id == 0u ||
        block_id > analysis->block_count) return OIR_STATUS_INVALID_ARGUMENT;
    *out_reachable = analysis->reachable[block_id] ? 1u : 0u;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_block_dominates(const OirCfgAnalysis* analysis,
    uint32_t dominator_block_id, uint32_t block_id, uint32_t* out_dominates) {
    const uint64_t* row;
    if (!analysis || !out_dominates || dominator_block_id == 0u ||
        block_id == 0u || dominator_block_id > analysis->block_count ||
        block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    row = analysis->dominators + (size_t)block_id * analysis->words;
    *out_dominates = cfg_bit_get(row, dominator_block_id) ? 1u : 0u;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_get_block_count(const OirCfgAnalysis* analysis,
    uint32_t* out_block_count) {
    if (!analysis || !out_block_count) return OIR_STATUS_INVALID_ARGUMENT;
    *out_block_count = analysis->block_count;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_get_block_function(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_function_id) {
    if (!analysis || !out_function_id || block_id == 0u ||
        block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_function_id = analysis->block_function[block_id];
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_get_predecessor_count(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t* out_count) {
    const uint64_t* row;
    uint32_t predecessor, count = 0u;
    if (!analysis || !out_count || block_id == 0u ||
        block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    row = analysis->predecessors + (size_t)block_id * analysis->words;
    for (predecessor = 1u; predecessor <= analysis->block_count; ++predecessor)
        if (cfg_bit_get(row, predecessor)) ++count;
    *out_count = count;
    return OIR_STATUS_OK;
}

OirStatus oir_cfg_analysis_get_predecessor(const OirCfgAnalysis* analysis,
    uint32_t block_id, uint32_t predecessor_index, uint32_t* out_predecessor) {
    const uint64_t* row;
    uint32_t predecessor, index = 0u;
    if (!analysis || !out_predecessor || block_id == 0u ||
        block_id > analysis->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    row = analysis->predecessors + (size_t)block_id * analysis->words;
    for (predecessor = 1u; predecessor <= analysis->block_count; ++predecessor) {
        if (!cfg_bit_get(row, predecessor)) continue;
        if (index == predecessor_index) {
            *out_predecessor = predecessor;
            return OIR_STATUS_OK;
        }
        ++index;
    }
    return OIR_STATUS_INVALID_ARGUMENT;
}

OirStatus oir_cfg_analysis_copy_predecessor_row(
    const OirCfgAnalysis* analysis, uint32_t block_id,
    uint64_t* out_words, size_t out_word_count) {
    if (!analysis || !out_words || block_id == 0u ||
        block_id > analysis->block_count || out_word_count != analysis->words)
        return OIR_STATUS_INVALID_ARGUMENT;
    memcpy(out_words,
        analysis->predecessors + (size_t)block_id * analysis->words,
        analysis->words * sizeof(uint64_t));
    return OIR_STATUS_OK;
}
