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
