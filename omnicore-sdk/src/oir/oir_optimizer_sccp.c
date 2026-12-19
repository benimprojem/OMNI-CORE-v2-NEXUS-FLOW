#include "oir_optimizer_sccp.h"

#include <string.h>

static int lattice_value_valid(const OirOptimizerSccpLatticeValue* value) {
    size_t i;
    if (!value) return 0;
    for (i = 0u; i < sizeof(value->reserved); ++i)
        if (value->reserved[i] != 0u) return 0;
    switch ((OirOptimizerSccpLatticeState)value->state) {
        case OIR_OPTIMIZER_SCCP_UNDEFINED:
        case OIR_OPTIMIZER_SCCP_OVERDEFINED:
            return value->type_id == 0u && value->bits == 0u;
        case OIR_OPTIMIZER_SCCP_CONSTANT:
            return value->type_id != 0u;
        default:
            return 0;
    }
}

void oir_optimizer_sccp_lattice_undefined(
    OirOptimizerSccpLatticeValue* out_value
) {
    if (!out_value) return;
    memset(out_value, 0, sizeof(*out_value));
    out_value->state = (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED;
}

void oir_optimizer_sccp_lattice_overdefined(
    OirOptimizerSccpLatticeValue* out_value
) {
    if (!out_value) return;
    memset(out_value, 0, sizeof(*out_value));
    out_value->state = (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED;
}

int oir_optimizer_sccp_lattice_constant(
    uint32_t type_id,
    uint64_t bits,
    OirOptimizerSccpLatticeValue* out_value
) {
    OirOptimizerSccpLatticeValue value;
    if (!out_value || type_id == 0u) return 0;
    memset(&value, 0, sizeof(value));
    value.type_id = type_id;
    value.bits = bits;
    value.state = (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT;
    *out_value = value;
    return 1;
}

int oir_optimizer_sccp_lattice_merge(
    const OirOptimizerSccpLatticeValue* left,
    const OirOptimizerSccpLatticeValue* right,
    OirOptimizerSccpLatticeValue* out_value
) {
    OirOptimizerSccpLatticeValue merged;
    if (!out_value || !lattice_value_valid(left) ||
        !lattice_value_valid(right)) return 0;

    if (left->state == (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED) {
        merged = *right;
    } else if (right->state ==
        (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED) {
        merged = *left;
    } else if (left->state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED ||
        right->state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED) {
        oir_optimizer_sccp_lattice_overdefined(&merged);
    } else if (left->type_id == right->type_id &&
        left->bits == right->bits) {
        merged = *left;
    } else {
        oir_optimizer_sccp_lattice_overdefined(&merged);
    }

    *out_value = merged;
    return 1;
}

#include "oir_cfg_analysis.h"

#include <stdlib.h>
#include <string.h>

void oir_optimizer_sccp_edges_destroy(OirOptimizerSccpEdge* edges) {
    free(edges);
}

OirStatus oir_optimizer_sccp_edges_create(
    const OirModuleView* module,
    OirOptimizerSccpEdge** out_edges,
    uint32_t* out_edge_count
) {
    OirCfgAnalysis* cfg = NULL;
    OirOptimizerSccpEdge* edges = NULL;
    OirStatus status;
    uint32_t capacity, count = 0u, i;

    if (out_edges) *out_edges = NULL;
    if (out_edge_count) *out_edge_count = 0u;
    if (!module || !out_edges || !out_edge_count ||
        module->block_count == 0u ||
        module->block_count > UINT32_MAX / 2u)
        return OIR_STATUS_INVALID_ARGUMENT;

    status = oir_cfg_analysis_create_from_module(module, &cfg);
    if (status != OIR_STATUS_OK) return status;

    capacity = module->block_count * 2u;
    if ((size_t)capacity > SIZE_MAX / sizeof(*edges)) {
        oir_cfg_analysis_destroy(cfg);
        return OIR_STATUS_OVERFLOW;
    }
    edges = (OirOptimizerSccpEdge*)calloc(
        capacity ? (size_t)capacity : 1u, sizeof(*edges));
    if (!edges) {
        oir_cfg_analysis_destroy(cfg);
        return OIR_STATUS_OUT_OF_MEMORY;
    }

    for (i = 0u; i < module->block_count; ++i) {
        OirModuleBlock block;
        OirModuleInstruction terminator;
        const OirOpcodeDescriptor* descriptor;
        uint32_t successor_count = 0u, successor;

        if (oir_module_get_block(module, i, &block) != OIR_STATUS_OK ||
            block.id != i + 1u || block.instruction_count == 0u ||
            block.first_instruction > module->instruction_count ||
            block.instruction_count >
                module->instruction_count - block.first_instruction) {
            status = OIR_STATUS_INVALID_SECTION;
            goto edge_cleanup;
        }
        if (oir_module_get_instruction(module,
                block.first_instruction + block.instruction_count - 1u,
                &terminator) != OIR_STATUS_OK ||
            terminator.block_id != block.id) {
            status = OIR_STATUS_INVALID_SECTION;
            goto edge_cleanup;
        }
        descriptor = oir_opcode_lookup(terminator.opcode_id);
        if (!descriptor ||
            (descriptor->flags & OIR_OPCODE_FLAG_TERMINATOR) == 0u) {
            status = OIR_STATUS_INVALID_SECTION;
            goto edge_cleanup;
        }

        if (terminator.opcode_id == OIR_OP_BRANCH) {
            if (terminator.operand_count != 1u) {
                status = OIR_STATUS_INVALID_SECTION;
                goto edge_cleanup;
            }
            successor_count = 1u;
        } else if (terminator.opcode_id == OIR_OP_COND_BRANCH) {
            OirModuleOperand condition;
            if (terminator.operand_count != 3u ||
                oir_module_get_operand(module, terminator.first_operand,
                    &condition) != OIR_STATUS_OK ||
                condition.kind != OIR_OPERAND_VALUE ||
                condition.reference_id == 0u ||
                condition.reference_id > module->value_count) {
                status = OIR_STATUS_INVALID_SECTION;
                goto edge_cleanup;
            }
            successor_count = 2u;
        } else if (terminator.opcode_id != OIR_OP_RETURN &&
                   terminator.opcode_id != OIR_OP_UNREACHABLE) {
            status = OIR_STATUS_INVALID_SECTION;
            goto edge_cleanup;
        }

        for (successor = 0u; successor < successor_count; ++successor) {
            OirModuleOperand target_operand;
            OirModuleBlock target_block;
            uint32_t operand_index =
                terminator.opcode_id == OIR_OP_BRANCH ? 0u : successor + 1u;
            if (count >= capacity ||
                oir_module_get_operand(module,
                    terminator.first_operand + operand_index,
                    &target_operand) != OIR_STATUS_OK ||
                target_operand.kind != OIR_OPERAND_BLOCK ||
                target_operand.reference_id == 0u ||
                target_operand.reference_id > module->block_count ||
                oir_module_get_block(module,
                    target_operand.reference_id - 1u,
                    &target_block) != OIR_STATUS_OK ||
                target_block.function_id != block.function_id) {
                status = OIR_STATUS_INVALID_SECTION;
                goto edge_cleanup;
            }
            edges[count].terminator_instruction_id = terminator.id;
            edges[count].successor_index = successor;
            edges[count].target_block_id = target_operand.reference_id;
            edges[count].executable = 0u;
            ++count;
        }
    }

    oir_cfg_analysis_destroy(cfg);
    *out_edges = edges;
    *out_edge_count = count;
    return OIR_STATUS_OK;

edge_cleanup:
    oir_cfg_analysis_destroy(cfg);
    free(edges);
    return status;
}

OirStatus oir_optimizer_sccp_edge_mark_executable(
    OirOptimizerSccpEdge* edges,
    uint32_t edge_count,
    uint32_t terminator_instruction_id,
    uint32_t successor_index,
    uint32_t* out_newly_marked
) {
    uint32_t i, found = UINT32_MAX;
    if (out_newly_marked) *out_newly_marked = 0u;
    if ((!edges && edge_count != 0u) || !out_newly_marked ||
        terminator_instruction_id == 0u || successor_index > 1u)
        return OIR_STATUS_INVALID_ARGUMENT;

    for (i = 0u; i < edge_count; ++i) {
        if (edges[i].terminator_instruction_id == 0u ||
            edges[i].target_block_id == 0u ||
            edges[i].successor_index > 1u ||
            edges[i].executable > 1u ||
            edges[i].reserved[0] != 0u ||
            edges[i].reserved[1] != 0u ||
            edges[i].reserved[2] != 0u)
            return OIR_STATUS_INVALID_SECTION;
        if (edges[i].terminator_instruction_id == terminator_instruction_id &&
            edges[i].successor_index == successor_index) {
            if (found != UINT32_MAX) return OIR_STATUS_INVALID_SECTION;
            found = i;
        }
    }
    if (found == UINT32_MAX) return OIR_STATUS_INVALID_ARGUMENT;
    if (edges[found].executable == 0u) {
        edges[found].executable = 1u;
        *out_newly_marked = 1u;
    }
    return OIR_STATUS_OK;
}

OirStatus oir_optimizer_sccp_merge_block_parameter(
    const OirModuleView* module,
    const OirOptimizerSccpEdge* edges,
    uint32_t edge_count,
    uint32_t block_id,
    uint32_t parameter_index,
    const OirOptimizerSccpLatticeValue* lattice_values,
    uint32_t lattice_value_count,
    OirOptimizerSccpLatticeValue* out_value
) {
    uint32_t parameter_count = 0u, i, found_edges = 0u;
    uint32_t* parameter_types = NULL;
    uint8_t* argument_seen = NULL;
    OirOptimizerSccpLatticeValue merged;
    OirStatus status = OIR_STATUS_INVALID_SECTION;
    int is_entry = 0;

    if (!module || (!edges && edge_count != 0u) || !lattice_values ||
        !out_value || block_id == 0u || block_id > module->block_count ||
        lattice_value_count < module->value_count + 1u)
        return OIR_STATUS_INVALID_ARGUMENT;

    for (i = 0u; i < module->block_parameter_count; ++i) {
        OirModuleBlockParameter parameter;
        if (oir_module_get_block_parameter(module, i, &parameter) !=
            OIR_STATUS_OK) return OIR_STATUS_INVALID_SECTION;
        if (parameter.block_id == block_id) ++parameter_count;
    }
    if (parameter_count == 0u || parameter_index >= parameter_count)
        return OIR_STATUS_INVALID_ARGUMENT;

    parameter_types = (uint32_t*)calloc(parameter_count,
        sizeof(*parameter_types));
    argument_seen = (uint8_t*)calloc(parameter_count,
        sizeof(*argument_seen));
    if (!parameter_types || !argument_seen) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto parameter_merge_cleanup;
    }

    {
        uint32_t expected_index = 0u;
        for (i = 0u; i < module->block_parameter_count; ++i) {
            OirModuleBlockParameter parameter;
            OirModuleValue value;
            if (oir_module_get_block_parameter(module, i, &parameter) !=
                OIR_STATUS_OK) goto parameter_merge_cleanup;
            if (parameter.block_id != block_id) continue;
            if (parameter.parameter_index != expected_index ||
                parameter.flags != 0u || parameter.value_id == 0u ||
                parameter.value_id > module->value_count ||
                oir_module_get_value(module, parameter.value_id - 1u,
                    &value) != OIR_STATUS_OK ||
                value.id != parameter.value_id ||
                value.defining_instruction_id != 0u ||
                value.type_id == 0u || value.type_id > module->type_count)
                goto parameter_merge_cleanup;
            parameter_types[expected_index] = value.type_id;
            ++expected_index;
        }
        if (expected_index != parameter_count)
            goto parameter_merge_cleanup;
    }

    for (i = 0u; i < module->function_count; ++i) {
        OirModuleFunction function;
        if (oir_module_get_function(module, i, &function) != OIR_STATUS_OK)
            goto parameter_merge_cleanup;
        if (function.entry_block_id == block_id) {
            is_entry = 1;
            break;
        }
    }
    if (is_entry) {
        oir_optimizer_sccp_lattice_overdefined(&merged);
        *out_value = merged;
        status = OIR_STATUS_OK;
        goto parameter_merge_cleanup;
    }

    oir_optimizer_sccp_lattice_undefined(&merged);
    for (i = 0u; i < edge_count; ++i) {
        const OirOptimizerSccpEdge* edge = &edges[i];
        uint32_t j, supplied = 0u;
        if (edge->terminator_instruction_id == 0u ||
            edge->terminator_instruction_id > module->instruction_count ||
            edge->successor_index > 1u ||
            edge->target_block_id == 0u ||
            edge->target_block_id > module->block_count ||
            edge->executable > 1u ||
            edge->reserved[0] != 0u || edge->reserved[1] != 0u ||
            edge->reserved[2] != 0u) goto parameter_merge_cleanup;
        if (!edge->executable || edge->target_block_id != block_id) continue;

        memset(argument_seen, 0, parameter_count * sizeof(*argument_seen));
        for (j = 0u; j < module->edge_argument_count; ++j) {
            OirModuleEdgeArgument argument;
            OirModuleValue incoming_value;
            OirOptimizerSccpLatticeValue incoming_lattice, validated;
            uint32_t argument_index;
            if (oir_module_get_edge_argument(module, j, &argument) !=
                OIR_STATUS_OK) goto parameter_merge_cleanup;
            if (argument.terminator_instruction_id !=
                    edge->terminator_instruction_id ||
                argument.successor_index != edge->successor_index)
                continue;
            argument_index = argument.argument_index;
            if (argument_index >= parameter_count ||
                argument_seen[argument_index] ||
                argument.value_id == 0u ||
                argument.value_id > module->value_count ||
                oir_module_get_value(module, argument.value_id - 1u,
                    &incoming_value) != OIR_STATUS_OK ||
                incoming_value.type_id != parameter_types[argument_index])
                goto parameter_merge_cleanup;
            argument_seen[argument_index] = 1u;
            ++supplied;

            incoming_lattice = lattice_values[argument.value_id];
            if (!oir_optimizer_sccp_lattice_merge(&incoming_lattice,
                    &incoming_lattice, &validated))
                goto parameter_merge_cleanup;
            if (incoming_lattice.state ==
                    (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT &&
                incoming_lattice.type_id != incoming_value.type_id)
                goto parameter_merge_cleanup;
            if (argument_index == parameter_index) {
                OirOptimizerSccpLatticeValue next;
                if (!oir_optimizer_sccp_lattice_merge(&merged,
                        &incoming_lattice, &next))
                    goto parameter_merge_cleanup;
                merged = next;
            }
        }
        if (supplied != parameter_count)
            goto parameter_merge_cleanup;
        for (j = 0u; j < parameter_count; ++j)
            if (!argument_seen[j]) goto parameter_merge_cleanup;
        ++found_edges;
    }

    if (found_edges == 0u)
        oir_optimizer_sccp_lattice_undefined(&merged);
    *out_value = merged;
    status = OIR_STATUS_OK;

parameter_merge_cleanup:
    free(parameter_types);
    free(argument_seen);
    return status;
}


typedef struct OirOptimizerSccpQueue {
    uint32_t* items;
    uint8_t* pending;
    uint32_t capacity;
    uint32_t head;
    uint32_t count;
} OirOptimizerSccpQueue;

struct OirOptimizerSccpWorklist {
    OirOptimizerSccpQueue blocks;
    OirOptimizerSccpQueue values;
};

static int sccp_queue_init(OirOptimizerSccpQueue* queue, uint32_t capacity) {
    size_t slots = capacity ? (size_t)capacity : 1u;
    if (!queue || slots > SIZE_MAX / sizeof(*queue->items)) return 0;
    queue->items = (uint32_t*)calloc(slots, sizeof(*queue->items));
    queue->pending = (uint8_t*)calloc(slots + 1u, sizeof(*queue->pending));
    if (!queue->items || !queue->pending) {
        free(queue->items);
        free(queue->pending);
        memset(queue, 0, sizeof(*queue));
        return 0;
    }
    queue->capacity = capacity;
    return 1;
}

static void sccp_queue_destroy(OirOptimizerSccpQueue* queue) {
    if (!queue) return;
    free(queue->items);
    free(queue->pending);
    memset(queue, 0, sizeof(*queue));
}

static OirStatus sccp_queue_enqueue(
    OirOptimizerSccpQueue* queue, uint32_t id, uint32_t* out_new
) {
    uint32_t tail;
    if (out_new) *out_new = 0u;
    if (!queue || !out_new || id == 0u || id > queue->capacity)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (queue->pending[id]) return OIR_STATUS_OK;
    if (queue->count >= queue->capacity) return OIR_STATUS_OVERFLOW;
    tail = (queue->head + queue->count) % queue->capacity;
    queue->items[tail] = id;
    queue->pending[id] = 1u;
    ++queue->count;
    *out_new = 1u;
    return OIR_STATUS_OK;
}

static OirStatus sccp_queue_dequeue(
    OirOptimizerSccpQueue* queue, uint32_t* out_id
) {
    if (!queue || !out_id) return OIR_STATUS_INVALID_ARGUMENT;
    *out_id = 0u;
    if (queue->count == 0u) return OIR_STATUS_OK;
    *out_id = queue->items[queue->head];
    queue->pending[*out_id] = 0u;
    queue->items[queue->head] = 0u;
    queue->head = (queue->head + 1u) % queue->capacity;
    --queue->count;
    return OIR_STATUS_OK;
}

OirStatus oir_optimizer_sccp_worklist_create(
    uint32_t block_count, uint32_t value_count,
    OirOptimizerSccpWorklist** out_worklist
) {
    OirOptimizerSccpWorklist* worklist;
    if (out_worklist) *out_worklist = NULL;
    if (!out_worklist || block_count > OIR_MODULE_TABLE_COUNT_MAX ||
        value_count > OIR_MODULE_TABLE_COUNT_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    worklist = (OirOptimizerSccpWorklist*)calloc(1u, sizeof(*worklist));
    if (!worklist) return OIR_STATUS_OUT_OF_MEMORY;
    if (!sccp_queue_init(&worklist->blocks, block_count) ||
        !sccp_queue_init(&worklist->values, value_count)) {
        sccp_queue_destroy(&worklist->blocks);
        sccp_queue_destroy(&worklist->values);
        free(worklist);
        return OIR_STATUS_OUT_OF_MEMORY;
    }
    *out_worklist = worklist;
    return OIR_STATUS_OK;
}

void oir_optimizer_sccp_worklist_destroy(
    OirOptimizerSccpWorklist* worklist
) {
    if (!worklist) return;
    sccp_queue_destroy(&worklist->blocks);
    sccp_queue_destroy(&worklist->values);
    free(worklist);
}

OirStatus oir_optimizer_sccp_worklist_enqueue_block(
    OirOptimizerSccpWorklist* worklist, uint32_t block_id,
    uint32_t* out_newly_queued
) {
    if (!worklist) {
        if (out_newly_queued) *out_newly_queued = 0u;
        return OIR_STATUS_INVALID_ARGUMENT;
    }
    return sccp_queue_enqueue(&worklist->blocks, block_id, out_newly_queued);
}

OirStatus oir_optimizer_sccp_worklist_dequeue_block(
    OirOptimizerSccpWorklist* worklist, uint32_t* out_block_id
) {
    return worklist
        ? sccp_queue_dequeue(&worklist->blocks, out_block_id)
        : OIR_STATUS_INVALID_ARGUMENT;
}

OirStatus oir_optimizer_sccp_worklist_enqueue_value(
    OirOptimizerSccpWorklist* worklist, uint32_t value_id,
    uint32_t* out_newly_queued
) {
    if (!worklist) {
        if (out_newly_queued) *out_newly_queued = 0u;
        return OIR_STATUS_INVALID_ARGUMENT;
    }
    return sccp_queue_enqueue(&worklist->values, value_id, out_newly_queued);
}

OirStatus oir_optimizer_sccp_worklist_dequeue_value(
    OirOptimizerSccpWorklist* worklist, uint32_t* out_value_id
) {
    return worklist
        ? sccp_queue_dequeue(&worklist->values, out_value_id)
        : OIR_STATUS_INVALID_ARGUMENT;
}


static int sccp_unsigned_type(
    const OirModuleType* type, uint64_t* out_maximum
) {
    if (!type || !out_maximum ||
        type->kind != OIR_MODULE_TYPE_INTEGER ||
        (type->flags & (OIR_MODULE_TYPE_FLAG_SIGNED |
            OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u)
        return 0;
    switch (type->bit_width) {
        case 8u: *out_maximum = UINT8_MAX; return 1;
        case 16u: *out_maximum = UINT16_MAX; return 1;
        case 32u: *out_maximum = UINT32_MAX; return 1;
        case 64u: *out_maximum = UINT64_MAX; return 1;
        default: return 0;
    }
}

static int sccp_bool_type(const OirModuleType* type) {
    return type && type->kind == OIR_MODULE_TYPE_BOOLEAN &&
        type->bit_width == 1u && type->flags == 0u;
}

static int sccp_lattice_is_valid(
    const OirOptimizerSccpLatticeValue* value
) {
    OirOptimizerSccpLatticeValue ignored;
    return oir_optimizer_sccp_lattice_merge(value, value, &ignored);
}

OirStatus oir_optimizer_sccp_evaluate_instruction(
    const OirModuleView* module,
    uint32_t instruction_id,
    const OirOptimizerSccpLatticeValue* lattice_values,
    uint32_t lattice_value_count,
    OirOptimizerSccpLatticeValue* out_value
) {
    OirModuleInstruction instruction;
    OirModuleValue result_value;
    OirModuleType result_type;
    const OirOpcodeDescriptor* descriptor;
    OirOptimizerSccpLatticeValue result;
    OirModuleOperand operands[2];
    OirModuleValue operand_values[2];
    OirModuleType operand_types[2];
    OirOptimizerSccpLatticeValue operand_lattice[2];
    uint32_t i, operand_kinds[2];
    uint64_t maximum = 0u, computed = 0u, other_maximum = 0u;

    if (!module || !lattice_values || !out_value ||
        instruction_id == 0u ||
        instruction_id > module->instruction_count ||
        lattice_value_count < module->value_count + 1u)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (oir_module_get_instruction(module, instruction_id - 1u,
            &instruction) != OIR_STATUS_OK ||
        instruction.id != instruction_id ||
        instruction.result_value_id == 0u ||
        instruction.result_value_id > module->value_count ||
        instruction.first_operand > module->operand_count ||
        instruction.operand_count >
            module->operand_count - instruction.first_operand ||
        oir_module_get_value(module, instruction.result_value_id - 1u,
            &result_value) != OIR_STATUS_OK ||
        result_value.type_id == 0u ||
        result_value.type_id > module->type_count ||
        oir_module_get_type(module, result_value.type_id - 1u,
            &result_type) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;

    descriptor = oir_opcode_lookup(instruction.opcode_id);
    if (!descriptor ||
        instruction.operand_count < descriptor->min_operand_count ||
        instruction.operand_count > descriptor->max_operand_count)
        return OIR_STATUS_INVALID_SECTION;
    if (instruction.operand_count > 2u)
        goto unsupported;
    for (i = 0u; i < instruction.operand_count; ++i) {
        if (oir_module_get_operand(module,
                instruction.first_operand + i, &operands[i]) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        operand_kinds[i] = operands[i].kind;
    }
    if (!oir_opcode_validate_shape(instruction.opcode_id, operand_kinds,
            instruction.operand_count, 1))
        return OIR_STATUS_INVALID_SECTION;

    if ((descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
        (descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
            OIR_OPCODE_FLAG_READS_MEMORY | OIR_OPCODE_FLAG_WRITES_MEMORY |
            OIR_OPCODE_FLAG_TERMINATOR)) != 0u)
        goto unsupported;

    if (instruction.opcode_id == OIR_OP_CONST_BOOL ||
        instruction.opcode_id == OIR_OP_CONST_INT) {
        uint64_t type_maximum;
        if (instruction.operand_count != 1u ||
            operands[0].kind != OIR_OPERAND_INTEGER_IMMEDIATE)
            return OIR_STATUS_INVALID_SECTION;
        if (instruction.opcode_id == OIR_OP_CONST_BOOL) {
            if (!sccp_bool_type(&result_type) || operands[0].immediate > 1u)
                goto unsupported;
        } else if (!sccp_unsigned_type(&result_type, &type_maximum) ||
            operands[0].immediate > type_maximum) {
            goto unsupported;
        }
        if (!oir_optimizer_sccp_lattice_constant(result_value.type_id,
                operands[0].immediate, &result))
            return OIR_STATUS_INVALID_SECTION;
        *out_value = result;
        return OIR_STATUS_OK;
    }

    if (instruction.opcode_id == OIR_OP_BIT_NOT) {
        if (instruction.operand_count != 1u ||
            !sccp_unsigned_type(&result_type, &maximum) ||
            operands[0].kind != OIR_OPERAND_VALUE)
            goto unsupported;
    } else if (instruction.opcode_id == OIR_OP_BIT_AND ||
        instruction.opcode_id == OIR_OP_BIT_OR ||
        instruction.opcode_id == OIR_OP_BIT_XOR) {
        if (instruction.operand_count != 2u ||
            !sccp_unsigned_type(&result_type, &maximum) ||
            operands[0].kind != OIR_OPERAND_VALUE ||
            operands[1].kind != OIR_OPERAND_VALUE)
            goto unsupported;
    } else if (instruction.opcode_id >= OIR_OP_CMP_EQ &&
        instruction.opcode_id <= OIR_OP_CMP_GE) {
        if (instruction.operand_count != 2u ||
            !sccp_bool_type(&result_type) ||
            operands[0].kind != OIR_OPERAND_VALUE ||
            operands[1].kind != OIR_OPERAND_VALUE)
            goto unsupported;
    } else {
        goto unsupported;
    }

    for (i = 0u; i < instruction.operand_count; ++i) {
        uint32_t value_id = operands[i].reference_id;
        if (value_id == 0u || value_id > module->value_count ||
            oir_module_get_value(module, value_id - 1u,
                &operand_values[i]) != OIR_STATUS_OK ||
            operand_values[i].type_id == 0u ||
            operand_values[i].type_id > module->type_count ||
            oir_module_get_type(module, operand_values[i].type_id - 1u,
                &operand_types[i]) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        operand_lattice[i] = lattice_values[value_id];
        if (!sccp_lattice_is_valid(&operand_lattice[i]))
            return OIR_STATUS_INVALID_SECTION;
    }

    /* Validate static OIR types before lattice state can defer propagation. */
    if (instruction.opcode_id == OIR_OP_BIT_NOT) {
        if (operand_values[0].type_id != result_value.type_id)
            return OIR_STATUS_INVALID_SECTION;
        if (!sccp_unsigned_type(&operand_types[0], &maximum))
            goto unsupported;
    } else if (instruction.opcode_id == OIR_OP_BIT_AND ||
        instruction.opcode_id == OIR_OP_BIT_OR ||
        instruction.opcode_id == OIR_OP_BIT_XOR) {
        if (operand_values[0].type_id != result_value.type_id ||
            operand_values[1].type_id != result_value.type_id)
            return OIR_STATUS_INVALID_SECTION;
        if (!sccp_unsigned_type(&operand_types[0], &maximum) ||
            !sccp_unsigned_type(&operand_types[1], &other_maximum) ||
            other_maximum != maximum)
            goto unsupported;
    } else {
        if (operand_values[0].type_id != operand_values[1].type_id)
            return OIR_STATUS_INVALID_SECTION;
        if (!sccp_unsigned_type(&operand_types[0], &maximum) ||
            !sccp_unsigned_type(&operand_types[1], &other_maximum) ||
            other_maximum != maximum)
            goto unsupported;
    }

    for (i = 0u; i < instruction.operand_count; ++i) {
        if (operand_lattice[i].state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED)
            goto overdefined;
        if (operand_lattice[i].state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED)
            goto undefined;
        if (operand_lattice[i].type_id != operand_values[i].type_id)
            return OIR_STATUS_INVALID_SECTION;
    }

    if (instruction.opcode_id == OIR_OP_BIT_NOT) {
        if (operand_lattice[0].bits > maximum)
            goto unsupported;
        computed = (~operand_lattice[0].bits) & maximum;
    } else if (instruction.opcode_id == OIR_OP_BIT_AND ||
        instruction.opcode_id == OIR_OP_BIT_OR ||
        instruction.opcode_id == OIR_OP_BIT_XOR) {
        if (operand_lattice[0].bits > maximum ||
            operand_lattice[1].bits > maximum)
            goto unsupported;
        switch (instruction.opcode_id) {
            case OIR_OP_BIT_AND:
                computed = operand_lattice[0].bits & operand_lattice[1].bits;
                break;
            case OIR_OP_BIT_OR:
                computed = operand_lattice[0].bits | operand_lattice[1].bits;
                break;
            default:
                computed = operand_lattice[0].bits ^ operand_lattice[1].bits;
                break;
        }
    } else {
        int comparison;
        if (operand_lattice[0].bits > maximum ||
            operand_lattice[1].bits > maximum)
            goto unsupported;
        switch (instruction.opcode_id) {
            case OIR_OP_CMP_EQ:
                comparison = operand_lattice[0].bits == operand_lattice[1].bits;
                break;
            case OIR_OP_CMP_NE:
                comparison = operand_lattice[0].bits != operand_lattice[1].bits;
                break;
            case OIR_OP_CMP_LT:
                comparison = operand_lattice[0].bits < operand_lattice[1].bits;
                break;
            case OIR_OP_CMP_LE:
                comparison = operand_lattice[0].bits <= operand_lattice[1].bits;
                break;
            case OIR_OP_CMP_GT:
                comparison = operand_lattice[0].bits > operand_lattice[1].bits;
                break;
            default:
                comparison = operand_lattice[0].bits >= operand_lattice[1].bits;
                break;
        }
        computed = (uint64_t)(comparison != 0);
    }
    if (!oir_optimizer_sccp_lattice_constant(result_value.type_id,
            computed, &result))
        return OIR_STATUS_INVALID_SECTION;
    *out_value = result;
    return OIR_STATUS_OK;

undefined:
    oir_optimizer_sccp_lattice_undefined(&result);
    *out_value = result;
    return OIR_STATUS_OK;
overdefined:
unsupported:
    oir_optimizer_sccp_lattice_overdefined(&result);
    *out_value = result;
    return OIR_STATUS_OK;
}


static int sccp_lattice_equal(
    const OirOptimizerSccpLatticeValue* left,
    const OirOptimizerSccpLatticeValue* right
) {
    return left->state == right->state &&
        left->type_id == right->type_id && left->bits == right->bits &&
        memcmp(left->reserved, right->reserved,
            sizeof(left->reserved)) == 0;
}

static OirStatus sccp_update_value(
    OirOptimizerSccpLatticeValue* lattice_values,
    uint32_t value_id,
    const OirOptimizerSccpLatticeValue* candidate,
    OirOptimizerSccpWorklist* worklist
) {
    OirOptimizerSccpLatticeValue merged;
    uint32_t queued = 0u;
    if (!lattice_values || value_id == 0u || !candidate || !worklist)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (!oir_optimizer_sccp_lattice_merge(&lattice_values[value_id],
            candidate, &merged))
        return OIR_STATUS_INVALID_SECTION;
    if (sccp_lattice_equal(&merged, &lattice_values[value_id]))
        return OIR_STATUS_OK;
    lattice_values[value_id] = merged;
    return oir_optimizer_sccp_worklist_enqueue_value(worklist, value_id, &queued);
}

static OirStatus sccp_schedule_value_users(
    const OirModuleView* module, const OirOptimizerSccpEdge* edges,
    uint32_t edge_count, const uint8_t* executable_blocks, uint32_t value_id,
    OirOptimizerSccpWorklist* worklist
) {
    uint32_t i, queued;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction instruction;
        uint32_t j;
        if (oir_module_get_instruction(module, i, &instruction) != OIR_STATUS_OK ||
            instruction.block_id == 0u || instruction.block_id > module->block_count)
            return OIR_STATUS_INVALID_SECTION;
        if (!executable_blocks[instruction.block_id]) continue;
        if (instruction.first_operand > module->operand_count ||
            instruction.operand_count > module->operand_count - instruction.first_operand)
            return OIR_STATUS_INVALID_SECTION;
        for (j = 0u; j < instruction.operand_count; ++j) {
            OirModuleOperand operand;
            if (oir_module_get_operand(module, instruction.first_operand + j,
                    &operand) != OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (operand.kind == OIR_OPERAND_VALUE && operand.reference_id == value_id) {
                OirStatus status = oir_optimizer_sccp_worklist_enqueue_block(
                    worklist, instruction.block_id, &queued);
                if (status != OIR_STATUS_OK) return status;
                break;
            }
        }
    }
    for (i = 0u; i < module->edge_argument_count; ++i) {
        OirModuleEdgeArgument argument;
        uint32_t j;
        if (oir_module_get_edge_argument(module, i, &argument) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (argument.value_id != value_id) continue;
        for (j = 0u; j < edge_count; ++j) {
            if (edges[j].terminator_instruction_id == argument.terminator_instruction_id &&
                edges[j].successor_index == argument.successor_index) {
                if (edges[j].executable) {
                    OirStatus status = oir_optimizer_sccp_worklist_enqueue_block(
                        worklist, edges[j].target_block_id, &queued);
                    if (status != OIR_STATUS_OK) return status;
                }
                break;
            }
        }
        if (j == edge_count) return OIR_STATUS_INVALID_SECTION;
    }
    return OIR_STATUS_OK;
}

static OirStatus sccp_drain_value_worklist(
    const OirModuleView* module, const OirOptimizerSccpEdge* edges,
    uint32_t edge_count, const uint8_t* executable_blocks,
    OirOptimizerSccpWorklist* worklist
) {
    uint32_t value_id = 0u;
    OirStatus status;
    for (;;) {
        status = oir_optimizer_sccp_worklist_dequeue_value(worklist, &value_id);
        if (status != OIR_STATUS_OK || value_id == 0u) return status;
        status = sccp_schedule_value_users(module, edges, edge_count,
            executable_blocks, value_id, worklist);
        if (status != OIR_STATUS_OK) return status;
    }
}

static OirStatus sccp_mark_edge_and_schedule(
    OirOptimizerSccpEdge* edges, uint32_t edge_count,
    uint32_t terminator_id, uint32_t successor_index,
    uint8_t* executable_blocks, OirOptimizerSccpWorklist* worklist
) {
    uint32_t newly_marked = 0u, i, queued = 0u;
    OirStatus status = oir_optimizer_sccp_edge_mark_executable(
        edges, edge_count, terminator_id, successor_index, &newly_marked);
    if (status != OIR_STATUS_OK || !newly_marked) return status;
    for (i = 0u; i < edge_count; ++i) {
        if (edges[i].terminator_instruction_id == terminator_id &&
            edges[i].successor_index == successor_index) {
            executable_blocks[edges[i].target_block_id] = 1u;
            return oir_optimizer_sccp_worklist_enqueue_block(
                worklist, edges[i].target_block_id, &queued);
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}

static OirStatus sccp_process_executable_block(
    const OirModuleView* module, uint32_t block_id,
    OirOptimizerSccpEdge* edges, uint32_t edge_count,
    uint8_t* executable_blocks,
    OirOptimizerSccpLatticeValue* lattice_values,
    OirOptimizerSccpWorklist* worklist
) {
    OirModuleBlock block;
    uint32_t i;
    OirStatus status;
    if (block_id == 0u || block_id > module->block_count ||
        oir_module_get_block(module, block_id - 1u, &block) != OIR_STATUS_OK ||
        block.id != block_id || block.instruction_count == 0u ||
        block.first_instruction > module->instruction_count ||
        block.instruction_count > module->instruction_count - block.first_instruction)
        return OIR_STATUS_INVALID_SECTION;

    for (i = 0u; i < module->block_parameter_count; ++i) {
        OirModuleBlockParameter parameter;
        OirOptimizerSccpLatticeValue candidate;
        if (oir_module_get_block_parameter(module, i, &parameter) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (parameter.block_id != block_id) continue;
        status = oir_optimizer_sccp_merge_block_parameter(module, edges, edge_count,
            block_id, parameter.parameter_index, lattice_values,
            module->value_count + 1u, &candidate);
        if (status != OIR_STATUS_OK) return status;
        status = sccp_update_value(lattice_values, parameter.value_id,
            &candidate, worklist);
        if (status != OIR_STATUS_OK) return status;
    }

    for (i = 0u; i < block.instruction_count; ++i) {
        OirModuleInstruction instruction;
        uint32_t instruction_index = block.first_instruction + i;
        if (oir_module_get_instruction(module, instruction_index, &instruction) != OIR_STATUS_OK ||
            instruction.id != instruction_index + 1u || instruction.block_id != block_id)
            return OIR_STATUS_INVALID_SECTION;

        if (instruction.result_value_id != 0u) {
            OirOptimizerSccpLatticeValue candidate;
            status = oir_optimizer_sccp_evaluate_instruction(module, instruction.id,
                lattice_values, module->value_count + 1u, &candidate);
            if (status != OIR_STATUS_OK) return status;
            status = sccp_update_value(lattice_values, instruction.result_value_id,
                &candidate, worklist);
            if (status != OIR_STATUS_OK) return status;
        }

        if (i + 1u == block.instruction_count) {
            if (instruction.opcode_id == OIR_OP_BRANCH) {
                status = sccp_mark_edge_and_schedule(edges, edge_count,
                    instruction.id, 0u, executable_blocks, worklist);
                if (status != OIR_STATUS_OK) return status;
            } else if (instruction.opcode_id == OIR_OP_COND_BRANCH) {
                OirModuleOperand condition_operand;
                OirModuleValue condition_value;
                OirModuleType condition_type;
                OirOptimizerSccpLatticeValue condition;
                uint32_t successor;
                if (instruction.operand_count != 3u ||
                    oir_module_get_operand(module, instruction.first_operand,
                        &condition_operand) != OIR_STATUS_OK ||
                    condition_operand.kind != OIR_OPERAND_VALUE ||
                    condition_operand.reference_id == 0u ||
                    condition_operand.reference_id > module->value_count ||
                    oir_module_get_value(module, condition_operand.reference_id - 1u,
                        &condition_value) != OIR_STATUS_OK ||
                    condition_value.type_id == 0u ||
                    condition_value.type_id > module->type_count ||
                    oir_module_get_type(module, condition_value.type_id - 1u,
                        &condition_type) != OIR_STATUS_OK ||
                    !sccp_bool_type(&condition_type))
                    return OIR_STATUS_INVALID_SECTION;
                condition = lattice_values[condition_operand.reference_id];
                if (!sccp_lattice_is_valid(&condition)) return OIR_STATUS_INVALID_SECTION;
                if (condition.state == (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED)
                    continue;
                if (condition.state == (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT) {
                    if (condition.type_id != condition_value.type_id || condition.bits > 1u)
                        return OIR_STATUS_INVALID_SECTION;
                    successor = condition.bits == 0u ? 1u : 0u;
                    status = sccp_mark_edge_and_schedule(edges, edge_count,
                        instruction.id, successor, executable_blocks, worklist);
                    if (status != OIR_STATUS_OK) return status;
                } else {
                    for (successor = 0u; successor < 2u; ++successor) {
                        status = sccp_mark_edge_and_schedule(edges, edge_count,
                            instruction.id, successor, executable_blocks, worklist);
                        if (status != OIR_STATUS_OK) return status;
                    }
                }
            }
        }
    }
    return OIR_STATUS_OK;
}

void oir_optimizer_sccp_result_destroy(OirOptimizerSccpResult* result) {
    if (!result) return;
    free(result->lattice_values);
    oir_optimizer_sccp_edges_destroy(result->edges);
    memset(result, 0, sizeof(*result));
}

OirStatus oir_optimizer_sccp_run(
    const OirModuleView* module, OirOptimizerSccpResult* out_result
) {
    OirOptimizerSccpResult result;
    OirOptimizerSccpWorklist* worklist = NULL;
    uint8_t* executable_blocks = NULL;
    uint32_t i, block_id, queued;
    OirStatus status;

    if (!out_result) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_result, 0, sizeof(*out_result));
    memset(&result, 0, sizeof(result));
    if (!module || module->block_count == 0u || module->function_count == 0u ||
        module->value_count == UINT32_MAX || module->block_count == UINT32_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;

    result.value_count = module->value_count;
    status = oir_optimizer_sccp_edges_create(module, &result.edges, &result.edge_count);
    if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
    if ((size_t)module->value_count + 1u > SIZE_MAX / sizeof(*result.lattice_values)) {
        status = OIR_STATUS_OVERFLOW;
        goto sccp_run_cleanup;
    }
    result.lattice_values = (OirOptimizerSccpLatticeValue*)calloc(
        (size_t)module->value_count + 1u, sizeof(*result.lattice_values));
    executable_blocks = (uint8_t*)calloc(
        (size_t)module->block_count + 1u, sizeof(*executable_blocks));
    if (!result.lattice_values || !executable_blocks) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto sccp_run_cleanup;
    }
    for (i = 0u; i <= module->value_count; ++i)
        oir_optimizer_sccp_lattice_undefined(&result.lattice_values[i]);

    status = oir_optimizer_sccp_worklist_create(module->block_count,
        module->value_count, &worklist);
    if (status != OIR_STATUS_OK) goto sccp_run_cleanup;

    /* Each function can be an externally visible entry point. */
    for (i = 0u; i < module->function_count; ++i) {
        OirModuleFunction function;
        if (oir_module_get_function(module, i, &function) != OIR_STATUS_OK ||
            function.entry_block_id == 0u || function.entry_block_id > module->block_count) {
            status = OIR_STATUS_INVALID_SECTION;
            goto sccp_run_cleanup;
        }
        executable_blocks[function.entry_block_id] = 1u;
        status = oir_optimizer_sccp_worklist_enqueue_block(worklist,
            function.entry_block_id, &queued);
        if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
    }

    for (;;) {
        do {
            status = oir_optimizer_sccp_worklist_dequeue_block(worklist, &block_id);
            if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
            if (block_id == 0u) break;
            status = sccp_process_executable_block(module, block_id, result.edges,
                result.edge_count, executable_blocks, result.lattice_values, worklist);
            if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
            status = sccp_drain_value_worklist(module, result.edges,
                result.edge_count, executable_blocks, worklist);
            if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
        } while (block_id != 0u);

        /* At fixed point, unresolved reachable branch conditions become top. */
        {
            uint32_t promoted = 0u;
            for (i = 0u; i < module->block_count; ++i) {
                OirModuleBlock block;
                OirModuleInstruction terminator;
                OirModuleOperand condition_operand;
                OirOptimizerSccpLatticeValue condition, top;
                if (!executable_blocks[i + 1u]) continue;
                if (oir_module_get_block(module, i, &block) != OIR_STATUS_OK ||
                    block.instruction_count == 0u ||
                    block.first_instruction > module->instruction_count ||
                    block.instruction_count > module->instruction_count - block.first_instruction ||
                    oir_module_get_instruction(module,
                        block.first_instruction + block.instruction_count - 1u,
                        &terminator) != OIR_STATUS_OK) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto sccp_run_cleanup;
                }
                if (terminator.opcode_id != OIR_OP_COND_BRANCH) continue;
                if (oir_module_get_operand(module, terminator.first_operand,
                        &condition_operand) != OIR_STATUS_OK ||
                    condition_operand.kind != OIR_OPERAND_VALUE ||
                    condition_operand.reference_id == 0u ||
                    condition_operand.reference_id > module->value_count) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto sccp_run_cleanup;
                }
                condition = result.lattice_values[condition_operand.reference_id];
                if (condition.state != (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED) continue;
                oir_optimizer_sccp_lattice_overdefined(&top);
                status = sccp_update_value(result.lattice_values,
                    condition_operand.reference_id, &top, worklist);
                if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
                status = oir_optimizer_sccp_worklist_enqueue_block(worklist,
                    block.id, &queued);
                if (status != OIR_STATUS_OK) goto sccp_run_cleanup;
                ++promoted;
            }
            if (promoted == 0u) break;
        }
    }

    *out_result = result;
    memset(&result, 0, sizeof(result));
    status = OIR_STATUS_OK;

sccp_run_cleanup:
    oir_optimizer_sccp_worklist_destroy(worklist);
    free(executable_blocks);
    oir_optimizer_sccp_result_destroy(&result);
    return status;
}


static OirStatus sccp_rewrite_internal(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_rewritten_count,
    int simplify_branches
) {
    OirModuleInput input;
    OirModuleType* types = NULL;
    OirModuleFunction* functions = NULL;
    OirModuleBlock* blocks = NULL;
    OirModuleValue* values = NULL;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    OirModuleFunctionSignature* signatures = NULL;
    uint32_t* parameter_types = NULL;
    OirModuleRuntimeCheckObligation* obligations = NULL;
    OirModuleBlockParameter* block_parameters = NULL;
    OirModuleEdgeArgument* edge_arguments = NULL;
    OirModuleAddressSpace* address_spaces = NULL;
    OirModulePointerDescriptor* pointer_descriptors = NULL;
    OirModuleMemoryAccess* memory_accesses = NULL;
    OirModuleFunctionEffect* function_effects = NULL;
    uint8_t* branch_successors = NULL;
    uint32_t edge_argument_cursor = 0u;
    uint32_t i, operand_cursor = 0u, rewritten = 0u;
    size_t written = 0u;
    OirStatus status = OIR_STATUS_INVALID_ARGUMENT;

    if (out_written) *out_written = 0u;
    if (out_rewritten_count) *out_rewritten_count = 0u;
    if (!module || !analysis || !analysis->lattice_values ||
        analysis->value_count != module->value_count || !output ||
        !out_written || !out_rewritten_count ||
        (simplify_branches && analysis->edge_count != 0u &&
         !analysis->edges))
        return OIR_STATUS_INVALID_ARGUMENT;
    if (simplify_branches) {
        OirOptimizerSccpEdge* expected_edges = NULL;
        uint32_t expected_count = 0u, edge_index;
        status = oir_optimizer_sccp_edges_create(module, &expected_edges,
            &expected_count);
        if (status != OIR_STATUS_OK) return status;
        if (expected_count != analysis->edge_count) {
            free(expected_edges);
            return OIR_STATUS_INVALID_SECTION;
        }
        for (edge_index = 0u; edge_index < expected_count; ++edge_index) {
            const OirOptimizerSccpEdge* actual = &analysis->edges[edge_index];
            const OirOptimizerSccpEdge* expected = &expected_edges[edge_index];
            if (actual->terminator_instruction_id !=
                    expected->terminator_instruction_id ||
                actual->successor_index != expected->successor_index ||
                actual->target_block_id != expected->target_block_id ||
                actual->executable > 1u || actual->reserved[0] != 0u ||
                actual->reserved[1] != 0u || actual->reserved[2] != 0u) {
                free(expected_edges);
                return OIR_STATUS_INVALID_SECTION;
            }
        }
        free(expected_edges);
    }
    memset(&input, 0, sizeof(input));

    for (i = 0u; i <= module->value_count; ++i) {
        const OirOptimizerSccpLatticeValue* lattice =
            &analysis->lattice_values[i];
        if (!sccp_lattice_is_valid(lattice) ||
            (lattice->state == (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT &&
             lattice->type_id > module->type_count))
            return OIR_STATUS_INVALID_SECTION;
    }

#define SCCP_ALLOC_TABLE(target, count, type) do { \
    if ((count) != 0u) { \
        target = (type*)calloc((size_t)(count), sizeof(type)); \
        if (!(target)) { status = OIR_STATUS_OUT_OF_MEMORY; goto rewrite_cleanup; } \
    } \
} while (0)

    SCCP_ALLOC_TABLE(types, module->type_count, OirModuleType);
    SCCP_ALLOC_TABLE(functions, module->function_count, OirModuleFunction);
    SCCP_ALLOC_TABLE(blocks, module->block_count, OirModuleBlock);
    SCCP_ALLOC_TABLE(values, module->value_count, OirModuleValue);
    SCCP_ALLOC_TABLE(instructions, module->instruction_count, OirModuleInstruction);
    SCCP_ALLOC_TABLE(operands, module->operand_count, OirModuleOperand);
    SCCP_ALLOC_TABLE(signatures, module->function_signature_count,
        OirModuleFunctionSignature);
    SCCP_ALLOC_TABLE(parameter_types, module->parameter_type_count, uint32_t);
    SCCP_ALLOC_TABLE(obligations, module->runtime_check_obligation_count,
        OirModuleRuntimeCheckObligation);
    SCCP_ALLOC_TABLE(block_parameters, module->block_parameter_count,
        OirModuleBlockParameter);
    SCCP_ALLOC_TABLE(edge_arguments, module->edge_argument_count,
        OirModuleEdgeArgument);
    SCCP_ALLOC_TABLE(address_spaces, module->address_space_count,
        OirModuleAddressSpace);
    SCCP_ALLOC_TABLE(pointer_descriptors, module->pointer_descriptor_count,
        OirModulePointerDescriptor);
    SCCP_ALLOC_TABLE(memory_accesses, module->memory_access_count,
        OirModuleMemoryAccess);
    SCCP_ALLOC_TABLE(function_effects, module->function_effect_count,
        OirModuleFunctionEffect);
    if (simplify_branches && module->instruction_count != 0u) {
        branch_successors = (uint8_t*)malloc(
            (size_t)module->instruction_count + 1u);
        if (!branch_successors) {
            status = OIR_STATUS_OUT_OF_MEMORY;
            goto rewrite_cleanup;
        }
        memset(branch_successors, 0xff,
            (size_t)module->instruction_count + 1u);
    }

    for (i = 0u; i < module->type_count; ++i)
        if (oir_module_get_type(module, i, &types[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->function_count; ++i)
        if (oir_module_get_function(module, i, &functions[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->block_count; ++i)
        if (oir_module_get_block(module, i, &blocks[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->value_count; ++i)
        if (oir_module_get_value(module, i, &values[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->function_signature_count; ++i)
        if (oir_module_get_function_signature(module, i, &signatures[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->parameter_type_count; ++i)
        if (oir_module_get_parameter_type_id(module, i, &parameter_types[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->runtime_check_obligation_count; ++i)
        if (oir_module_get_runtime_check_obligation(module, i, &obligations[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->block_parameter_count; ++i)
        if (oir_module_get_block_parameter(module, i, &block_parameters[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->edge_argument_count; ++i)
        if (oir_module_get_edge_argument(module, i, &edge_arguments[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->address_space_count; ++i)
        if (oir_module_get_address_space(module, i, &address_spaces[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->pointer_descriptor_count; ++i)
        if (oir_module_get_pointer_descriptor(module, i, &pointer_descriptors[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->memory_access_count; ++i)
        if (oir_module_get_memory_access(module, i, &memory_accesses[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }
    for (i = 0u; i < module->function_effect_count; ++i)
        if (oir_module_get_function_effect(module, i, &function_effects[i]) != OIR_STATUS_OK)
            { status = OIR_STATUS_INVALID_SECTION; goto rewrite_cleanup; }

    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction instruction;
        uint32_t j, new_opcode = 0u;
        int has_runtime_obligation = 0, has_memory_metadata = 0;
        OirOptimizerSccpLatticeValue lattice;
        OirModuleValue result_value;
        uint32_t selected_successor = UINT32_MAX;
        OirModuleOperand selected_target;
        OirModuleType result_type;
        uint64_t maximum = 0u;
        if (oir_module_get_instruction(module, i, &instruction) != OIR_STATUS_OK ||
            instruction.id == 0u || instruction.id > module->instruction_count ||
            instruction.first_operand > module->operand_count ||
            instruction.operand_count > module->operand_count - instruction.first_operand) {
            status = OIR_STATUS_INVALID_SECTION;
            goto rewrite_cleanup;
        }

        if (!simplify_branches &&
            instruction.result_value_id != 0u &&
            instruction.result_value_id <= module->value_count &&
            (instruction.opcode_id == OIR_OP_BIT_AND ||
             instruction.opcode_id == OIR_OP_BIT_OR ||
             instruction.opcode_id == OIR_OP_BIT_XOR ||
             instruction.opcode_id == OIR_OP_BIT_NOT ||
             (instruction.opcode_id >= OIR_OP_CMP_EQ &&
              instruction.opcode_id <= OIR_OP_CMP_GE))) {
            lattice = analysis->lattice_values[instruction.result_value_id];
            if (lattice.state == (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT) {
                const OirOpcodeDescriptor* source_descriptor =
                    oir_opcode_lookup(instruction.opcode_id);
                uint32_t source_kinds[2];
                if (!source_descriptor ||
                    (source_descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
                    (source_descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
                        OIR_OPCODE_FLAG_READS_MEMORY |
                        OIR_OPCODE_FLAG_WRITES_MEMORY |
                        OIR_OPCODE_FLAG_TERMINATOR)) != 0u ||
                    instruction.operand_count < source_descriptor->min_operand_count ||
                    instruction.operand_count > source_descriptor->max_operand_count ||
                    instruction.operand_count > 2u) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                for (j = 0u; j < instruction.operand_count; ++j) {
                    OirModuleOperand source_operand;
                    if (oir_module_get_operand(module,
                            instruction.first_operand + j,
                            &source_operand) != OIR_STATUS_OK) {
                        status = OIR_STATUS_INVALID_SECTION;
                        goto rewrite_cleanup;
                    }
                    source_kinds[j] = source_operand.kind;
                }
                if (!oir_opcode_validate_shape(instruction.opcode_id,
                        source_kinds, instruction.operand_count, 1)) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                if (oir_module_get_value(module, instruction.result_value_id - 1u,
                        &result_value) != OIR_STATUS_OK ||
                    result_value.defining_instruction_id != instruction.id ||
                    result_value.type_id != lattice.type_id ||
                    oir_module_get_type(module, result_value.type_id - 1u,
                        &result_type) != OIR_STATUS_OK) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                if (instruction.opcode_id >= OIR_OP_CMP_EQ &&
                    instruction.opcode_id <= OIR_OP_CMP_GE) {
                    if (sccp_bool_type(&result_type) && lattice.bits <= 1u)
                        new_opcode = OIR_OP_CONST_BOOL;
                } else if (sccp_unsigned_type(&result_type, &maximum) &&
                    lattice.bits <= maximum) {
                    new_opcode = OIR_OP_CONST_INT;
                }

                if (new_opcode != 0u) {
                    for (j = 0u; j < module->runtime_check_obligation_count; ++j) {
                        OirModuleRuntimeCheckObligation* obligation = &obligations[j];
                        if (obligation->subject_instruction_id == instruction.id ||
                            obligation->check_instruction_id == instruction.id ||
                            obligation->branch_instruction_id == instruction.id ||
                            obligation->trap_instruction_id == instruction.id) {
                            has_runtime_obligation = 1;
                            break;
                        }
                    }
                    for (j = 0u; j < module->memory_access_count; ++j)
                        if (memory_accesses[j].instruction_id == instruction.id) {
                            has_memory_metadata = 1;
                            break;
                        }
                    if (has_runtime_obligation || has_memory_metadata)
                        new_opcode = 0u;
                }
            }
        }

        if (simplify_branches &&
            instruction.opcode_id == OIR_OP_COND_BRANCH) {
            OirModuleOperand branch_operands[3];
            OirModuleValue condition_value;
            OirModuleType condition_type;
            OirModuleBlock owner_block;
            uint32_t branch_kinds[3], k, has_runtime_obligation = 0u;
            if (instruction.result_value_id != 0u ||
                instruction.operand_count != 3u ||
                instruction.block_id == 0u ||
                instruction.block_id > module->block_count ||
                instruction.id != i + 1u ||
                oir_module_get_block(module, instruction.block_id - 1u,
                    &owner_block) != OIR_STATUS_OK ||
                owner_block.instruction_count == 0u ||
                owner_block.first_instruction > module->instruction_count ||
                owner_block.instruction_count >
                    module->instruction_count - owner_block.first_instruction ||
                owner_block.first_instruction + owner_block.instruction_count !=
                    i + 1u) {
                status = OIR_STATUS_INVALID_SECTION;
                goto rewrite_cleanup;
            }
            for (k = 0u; k < 3u; ++k) {
                if (oir_module_get_operand(module, instruction.first_operand + k,
                        &branch_operands[k]) != OIR_STATUS_OK) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                branch_kinds[k] = branch_operands[k].kind;
            }
            if (!oir_opcode_validate_shape(instruction.opcode_id,
                    branch_kinds, 3u, 0) ||
                branch_operands[0].reference_id == 0u ||
                branch_operands[0].reference_id > module->value_count ||
                branch_operands[1].reference_id == 0u ||
                branch_operands[1].reference_id > module->block_count ||
                branch_operands[2].reference_id == 0u ||
                branch_operands[2].reference_id > module->block_count ||
                oir_module_get_value(module,
                    branch_operands[0].reference_id - 1u,
                    &condition_value) != OIR_STATUS_OK ||
                condition_value.type_id == 0u ||
                condition_value.type_id > module->type_count ||
                oir_module_get_type(module, condition_value.type_id - 1u,
                    &condition_type) != OIR_STATUS_OK ||
                !sccp_bool_type(&condition_type)) {
                status = OIR_STATUS_INVALID_SECTION;
                goto rewrite_cleanup;
            }
            lattice = analysis->lattice_values[branch_operands[0].reference_id];
            if (!sccp_lattice_is_valid(&lattice)) {
                status = OIR_STATUS_INVALID_SECTION;
                goto rewrite_cleanup;
            }
            if (lattice.state == (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT) {
                if (lattice.type_id != condition_value.type_id ||
                    lattice.bits > 1u) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                for (k = 0u; k < module->runtime_check_obligation_count; ++k) {
                    if (obligations[k].subject_instruction_id == instruction.id ||
                        obligations[k].check_instruction_id == instruction.id ||
                        obligations[k].branch_instruction_id == instruction.id ||
                        obligations[k].trap_instruction_id == instruction.id) {
                        has_runtime_obligation = 1u;
                        break;
                    }
                }
                if (!has_runtime_obligation) {
                    uint32_t edge_index, found_selected = 0u, found_other = 0u;
                    selected_successor = lattice.bits == 1u ? 0u : 1u;
                    if (analysis->edge_count != 0u && !analysis->edges) {
                        status = OIR_STATUS_INVALID_SECTION;
                        goto rewrite_cleanup;
                    }
                    for (edge_index = 0u; edge_index < analysis->edge_count;
                         ++edge_index) {
                        const OirOptimizerSccpEdge* edge =
                            &analysis->edges[edge_index];
                        if (edge->terminator_instruction_id != instruction.id)
                            continue;
                        if (edge->successor_index == selected_successor &&
                            edge->executable == 1u &&
                            edge->target_block_id ==
                                branch_operands[selected_successor + 1u].reference_id)
                            found_selected++;
                        else if (edge->successor_index == (selected_successor ^ 1u) &&
                            edge->executable == 0u &&
                            edge->target_block_id ==
                                branch_operands[(selected_successor ^ 1u) + 1u].reference_id)
                            found_other++;
                        else {
                            status = OIR_STATUS_INVALID_SECTION;
                            goto rewrite_cleanup;
                        }
                    }
                    if (found_selected != 1u || found_other != 1u) {
                        status = OIR_STATUS_INVALID_SECTION;
                        goto rewrite_cleanup;
                    }
                    selected_target = branch_operands[selected_successor + 1u];
                    branch_successors[instruction.id] =
                        (uint8_t)selected_successor;
                }
            }
        }

        instructions[i] = instruction;
        instructions[i].first_operand = operand_cursor;
        if (selected_successor != UINT32_MAX) {
            instructions[i].opcode_id = OIR_OP_BRANCH;
            instructions[i].operand_count = 1u;
            operands[operand_cursor++] = selected_target;
            ++rewritten;
        } else if (new_opcode != 0u) {
            OirModuleOperand constant_operand;
            const OirOpcodeDescriptor* descriptor =
                oir_opcode_lookup((uint16_t)new_opcode);
            if (!descriptor || (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
                (descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
                    OIR_OPCODE_FLAG_READS_MEMORY | OIR_OPCODE_FLAG_WRITES_MEMORY |
                    OIR_OPCODE_FLAG_TERMINATOR)) != 0u ||
                operand_cursor >= module->operand_count) {
                status = OIR_STATUS_INVALID_SECTION;
                goto rewrite_cleanup;
            }
            memset(&constant_operand, 0, sizeof(constant_operand));
            constant_operand.kind = OIR_OPERAND_INTEGER_IMMEDIATE;
            constant_operand.immediate = lattice.bits;
            operands[operand_cursor++] = constant_operand;
            instructions[i].opcode_id = (uint16_t)new_opcode;
            instructions[i].operand_count = 1u;
            ++rewritten;
        } else {
            for (j = 0u; j < instruction.operand_count; ++j) {
                if (operand_cursor >= module->operand_count ||
                    oir_module_get_operand(module,
                        instruction.first_operand + j,
                        &operands[operand_cursor]) != OIR_STATUS_OK) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                ++operand_cursor;
            }
        }
    }

    if (simplify_branches) {
        for (i = 0u; i < module->edge_argument_count; ++i) {
            OirModuleEdgeArgument edge_argument = edge_arguments[i];
            uint8_t selected = edge_argument.terminator_instruction_id <=
                module->instruction_count ?
                branch_successors[edge_argument.terminator_instruction_id] : 0xffu;
            if (selected != 0xffu) {
                if (edge_argument.successor_index > 1u) {
                    status = OIR_STATUS_INVALID_SECTION;
                    goto rewrite_cleanup;
                }
                if (edge_argument.successor_index != (uint32_t)selected)
                    continue;
                edge_argument.successor_index = 0u;
            }
            edge_arguments[edge_argument_cursor++] = edge_argument;
        }
    } else {
        edge_argument_cursor = module->edge_argument_count;
    }

    input.types = types; input.type_count = module->type_count;
    input.functions = functions; input.function_count = module->function_count;
    input.blocks = blocks; input.block_count = module->block_count;
    input.values = values; input.value_count = module->value_count;
    input.instructions = instructions; input.instruction_count = module->instruction_count;
    input.operands = operands; input.operand_count = operand_cursor;
    input.strings = module->strings; input.strings_length = module->strings_length;
    input.schema_minor = module->schema_minor;
    input.function_signatures = signatures;
    input.function_signature_count = module->function_signature_count;
    input.parameter_type_ids = parameter_types;
    input.parameter_type_count = module->parameter_type_count;
    input.runtime_check_obligations = obligations;
    input.runtime_check_obligation_count = module->runtime_check_obligation_count;
    input.runtime_check_payload = module->runtime_check_payload;
    input.runtime_check_payload_length = module->runtime_check_payload_length;
    input.check_registry_major = module->check_registry_major;
    input.check_registry_minor = module->check_registry_minor;
    input.fault_registry_major = module->fault_registry_major;
    input.fault_registry_minor = module->fault_registry_minor;
    input.block_parameters = block_parameters;
    input.block_parameter_count = module->block_parameter_count;
    input.edge_arguments = edge_arguments;
    input.edge_argument_count = edge_argument_cursor;
    input.address_spaces = address_spaces;
    input.address_space_count = module->address_space_count;
    input.pointer_descriptors = pointer_descriptors;
    input.pointer_descriptor_count = module->pointer_descriptor_count;
    input.memory_accesses = memory_accesses;
    input.memory_access_count = module->memory_access_count;
    input.function_effects = function_effects;
    input.function_effect_count = module->function_effect_count;

    status = oir_module_write(output, output_capacity, &input, &written);
    if (status == OIR_STATUS_OK) {
        *out_written = written;
        *out_rewritten_count = rewritten;
    }

rewrite_cleanup:
    free(types); free(functions); free(blocks); free(values);
    free(instructions); free(operands); free(signatures); free(parameter_types);
    free(obligations); free(block_parameters); free(edge_arguments);
    free(address_spaces); free(pointer_descriptors); free(memory_accesses);
    free(function_effects); free(branch_successors);
#undef SCCP_ALLOC_TABLE
    return status;
}

OirStatus oir_optimizer_sccp_rewrite(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_rewritten_count
) {
    return sccp_rewrite_internal(module, analysis, output, output_capacity,
        out_written, out_rewritten_count, 0);
}

OirStatus oir_optimizer_sccp_simplify_branches(
    const OirModuleView* module,
    const OirOptimizerSccpResult* analysis,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written,
    uint32_t* out_simplified_count
) {
    return sccp_rewrite_internal(module, analysis, output, output_capacity,
        out_written, out_simplified_count, 1);
}

