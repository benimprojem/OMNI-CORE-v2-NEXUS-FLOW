#include "oir_optimizer_schedule.h"

#include "oir_module.h"
#include "oir_module_opcode.h"

#include <stdlib.h>
#include <string.h>

#define OIR_SCHEDULE_MAX_RESOURCE_CAPACITY OCC_TARGET_MAX_RESOURCE_CAPACITY

static const uint16_t g_pass13_required_opcode_ids[] = {
    OIR_OP_ADD, OIR_OP_SUB, OIR_OP_MUL, OIR_OP_NEG,
    OIR_OP_BIT_AND, OIR_OP_BIT_OR, OIR_OP_BIT_XOR, OIR_OP_BIT_NOT,
    OIR_OP_CMP_EQ, OIR_OP_CMP_NE, OIR_OP_CMP_LT,
    OIR_OP_CMP_LE, OIR_OP_CMP_GT, OIR_OP_CMP_GE
};

typedef struct OirScheduleFact {
    uint32_t cost_index;
    uint32_t latency;
    uint32_t initiation_interval;
} OirScheduleFact;

static int schedule_scalar_type(const OirModuleView* module, uint32_t type_id) {
    OirModuleType type;
    if (!module || type_id == 0u ||
        oir_module_get_type(module, type_id - 1u, &type) != OIR_STATUS_OK)
        return 0;
    return type.kind == OIR_MODULE_TYPE_INTEGER ||
        type.kind == OIR_MODULE_TYPE_FLOAT ||
        type.kind == OIR_MODULE_TYPE_BOOLEAN;
}

/* Pass 13 currently has evidence only for the canonical 64-bit integer
 * operation domain. Floating-point arithmetic and narrower integer forms
 * remain untouched until they have distinct target cost facts. */
static int schedule_integer64_type(const OirModuleView* module, uint32_t type_id) {
    OirModuleType type;
    if (!module || type_id == 0u ||
        oir_module_get_type(module, type_id - 1u, &type) != OIR_STATUS_OK)
        return 0;
    return type.kind == OIR_MODULE_TYPE_INTEGER && type.bit_width == 64u;
}

static int schedule_comparison_opcode(uint16_t opcode_id) {
    return opcode_id == OIR_OP_CMP_EQ || opcode_id == OIR_OP_CMP_NE ||
        opcode_id == OIR_OP_CMP_LT || opcode_id == OIR_OP_CMP_LE ||
        opcode_id == OIR_OP_CMP_GT || opcode_id == OIR_OP_CMP_GE;
}

static int schedule_find_cost(const OccTargetDevice* cpu, uint16_t opcode_id,
                              uint32_t* out_index) {
    uint32_t i;
    if (!cpu || !out_index) return 0;
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        if (cpu->opcode_costs[i].opcode_id == opcode_id) {
            *out_index = i;
            return 1;
        }
    }
    return 0;
}

static int schedule_compare_alternatives(const OccTargetDevice* cpu,
                                          const OccTargetResourceAlternative* a,
                                          const OccTargetResourceAlternative* b) {
    uint32_t i, common = a->resource_count < b->resource_count ?
        a->resource_count : b->resource_count;
    for (i = 0u; i < common; ++i) {
        int cmp = strcmp(cpu->execution_resources[a->resource_indices[i]].id,
            cpu->execution_resources[b->resource_indices[i]].id);
        if (cmp != 0) return cmp;
    }
    if (a->resource_count == b->resource_count) return 0;
    return a->resource_count < b->resource_count ? -1 : 1;
}

static int schedule_cpu_valid(const OccTargetDevice* cpu) {
    uint32_t i, j;
    if (!cpu || cpu->scheduling_complete != 1u || cpu->issue_width == 0u ||
        cpu->issue_width > OCC_TARGET_MAX_ISSUE_WIDTH ||
        cpu->execution_resource_count == 0u ||
        cpu->execution_resource_count > OCC_TARGET_MAX_EXECUTION_RESOURCES ||
        cpu->opcode_cost_count == 0u ||
        cpu->opcode_cost_count > OCC_TARGET_MAX_OPCODE_COSTS) return 0;
    for (i = 0u; i < cpu->execution_resource_count; ++i) {
        const OccTargetExecutionResource* resource = &cpu->execution_resources[i];
        if (!resource->id[0] || !memchr(resource->id, '\0', sizeof(resource->id)) ||
            resource->capacity_per_cycle == 0u ||
            resource->capacity_per_cycle > OCC_TARGET_MAX_RESOURCE_CAPACITY) return 0;
        for (j = 0u; j < i; ++j)
            if (strcmp(resource->id, cpu->execution_resources[j].id) == 0) return 0;
    }
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        const OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        uint32_t a, b;
        if (cost->opcode_id == 0u || cost->opcode_id > UINT16_MAX ||
            !oir_opcode_lookup((uint16_t)cost->opcode_id) ||
            cost->latency_cycles == 0u ||
            cost->latency_cycles > OCC_TARGET_MAX_OPCODE_CYCLES ||
            cost->initiation_interval_cycles == 0u ||
            cost->initiation_interval_cycles > OCC_TARGET_MAX_OPCODE_CYCLES ||
            cost->alternative_count == 0u ||
            cost->alternative_count > OCC_TARGET_MAX_OPCODE_ALTERNATIVES) return 0;
        for (a = 0u; a < cost->alternative_count; ++a) {
            const OccTargetResourceAlternative* alt = &cost->alternatives[a];
            if (alt->resource_count == 0u ||
                alt->resource_count > OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE) return 0;
            for (b = 0u; b < alt->resource_count; ++b) {
                if (alt->resource_indices[b] >= cpu->execution_resource_count) return 0;
                if (b > 0u && strcmp(
                        cpu->execution_resources[alt->resource_indices[b - 1u]].id,
                        cpu->execution_resources[alt->resource_indices[b]].id) >= 0)
                    return 0;
            }
            if (a > 0u && schedule_compare_alternatives(cpu,
                    &cost->alternatives[a - 1u], alt) >= 0) return 0;
        }
        for (j = 0u; j < i; ++j)
            if (cpu->opcode_costs[j].opcode_id == cost->opcode_id) return 0;
    }
    for (i = 0u; i < sizeof(g_pass13_required_opcode_ids) /
            sizeof(g_pass13_required_opcode_ids[0]); ++i) {
        uint32_t cost_index;
        if (!schedule_find_cost(cpu, g_pass13_required_opcode_ids[i],
                &cost_index)) return 0;
    }
    return 1;
}

int oir_optimizer_schedule_validate_cpu_profile(const OccTargetDevice* cpu) {
    return schedule_cpu_valid(cpu);
}

static int schedule_is_compile_time_constant(uint16_t opcode_id) {
    return opcode_id == OIR_OP_CONST_INT ||
        opcode_id == OIR_OP_CONST_FLOAT ||
        opcode_id == OIR_OP_CONST_BOOL;
}

static int schedule_instruction_shape(const OirModuleView* module,
                                      const OirModuleInstruction* instruction) {
    const OirOpcodeDescriptor* descriptor;
    int is_constant, is_comparison;
    uint32_t i, result_type_id;
    if (!module || !instruction ||
        instruction->result_value_id == 0u ||
        instruction->reserved != 0u ||
        instruction->operand_count > OIR_OPCODE_MAX_FIXED_OPERANDS)
        return 0;
    descriptor = oir_opcode_lookup(instruction->opcode_id);
    if (!descriptor ||
        (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
        (descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
            OIR_OPCODE_FLAG_READS_MEMORY | OIR_OPCODE_FLAG_WRITES_MEMORY |
            OIR_OPCODE_FLAG_TERMINATOR)) != 0u ||
        descriptor->result_rule != OIR_OPCODE_RESULT_REQUIRED ||
        descriptor->min_operand_count != descriptor->max_operand_count ||
        instruction->operand_count != descriptor->min_operand_count ||
        instruction->opcode_id == OIR_OP_CAST) return 0;
    is_constant = schedule_is_compile_time_constant(instruction->opcode_id);
    is_comparison = schedule_comparison_opcode(instruction->opcode_id);
    {
        OirModuleValue result;
        if (oir_module_get_value(module, instruction->result_value_id - 1u,
                &result) != OIR_STATUS_OK) return 0;
        result_type_id = result.type_id;
    }
    if (result_type_id == 0u) return 0;
    if (is_constant) {
        if (!schedule_scalar_type(module, result_type_id)) return 0;
    } else if (is_comparison) {
        OirModuleType result_type;
        if (oir_module_get_type(module, result_type_id - 1u,
                &result_type) != OIR_STATUS_OK ||
            result_type.kind != OIR_MODULE_TYPE_BOOLEAN ||
            result_type.bit_width != 1u) return 0;
    } else if (!schedule_integer64_type(module, result_type_id)) {
        return 0;
    }
    for (i = 0u; i < instruction->operand_count; ++i) {
        OirModuleOperand operand;
        if (oir_module_get_operand(module,
                instruction->first_operand + i, &operand) != OIR_STATUS_OK) return 0;
        if (is_constant) {
            if (operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE &&
                operand.kind != OIR_OPERAND_FLOAT_IMMEDIATE) return 0;
        } else if (operand.kind == OIR_OPERAND_VALUE) {
            OirModuleValue value;
            if (operand.reference_id == 0u ||
                oir_module_get_value(module, operand.reference_id - 1u,
                    &value) != OIR_STATUS_OK ||
                !schedule_integer64_type(module, value.type_id)) return 0;
        } else if (operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE) {
            return 0;
        }
    }
    return 1;
}

/* Find the first canonical alternative whose complete resource group is
 * available. No resource is reserved until every member has a free lane. */
static int schedule_find_available_alternative(
    const OccTargetDevice* cpu, const OccTargetOpcodeCost* cost,
    const uint64_t* lane_available, uint64_t cycle,
    uint32_t* out_alternative, uint32_t out_lanes[OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE]) {
    uint32_t a;
    for (a = 0u; a < cost->alternative_count; ++a) {
        const OccTargetResourceAlternative* alt = &cost->alternatives[a];
        uint32_t r;
        int available = 1;
        uint32_t lanes[OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE];
        for (r = 0u; r < alt->resource_count; ++r) {
            uint32_t resource_index = alt->resource_indices[r];
            uint32_t lane, capacity = cpu->execution_resources[resource_index].capacity_per_cycle;
            lanes[r] = UINT32_MAX;
            for (lane = 0u; lane < capacity; ++lane) {
                if (lane_available[(size_t)resource_index *
                        OIR_SCHEDULE_MAX_RESOURCE_CAPACITY + lane] <= cycle) {
                    lanes[r] = lane;
                    break;
                }
            }
            if (lanes[r] == UINT32_MAX) { available = 0; break; }
        }
        if (available) {
            memcpy(out_lanes, lanes, (size_t)alt->resource_count * sizeof(*lanes));
            *out_alternative = a;
            return 1;
        }
    }
    return 0;
}

/* Returns 1 when a new order was produced, 0 when this block is not eligible,
 * and -1 for an allocation or structurally invalid input failure. */
static int schedule_one_block(
    const OirModuleView* module, const OccTargetDevice* cpu,
    const OirModuleBlock* block, uint32_t* local_by_id,
    uint32_t* out_order, uint32_t* out_moved) {
    uint32_t body_count, i, j, cost_index;
    OirModuleInstruction terminator;
    const OirOpcodeDescriptor* terminator_descriptor;
    OirModuleInstruction* instructions = NULL;
    OirScheduleFact* facts = NULL;
    uint8_t* dependencies = NULL;
    uint8_t* scheduled = NULL;
    uint64_t* ready_cycle = NULL;
    uint64_t* critical_path = NULL;
    uint64_t* lane_available = NULL;
    uint32_t* order = NULL;
    uint32_t scheduled_count = 0u, moved = 0u;
    uint64_t cycle = 0u;
    int result = 0;
    if (!module || !cpu || !block || !local_by_id || !out_order ||
        !out_moved || block->instruction_count < 3u ||
        block->instruction_count > OIR_OPTIMIZER_SCHEDULE_MAX_BLOCK_INSTRUCTIONS + 1u)
        return 0;
    if (oir_module_get_instruction(module,
            block->first_instruction + block->instruction_count - 1u,
            &terminator) != OIR_STATUS_OK ||
        terminator.block_id != block->id ||
        (terminator_descriptor = oir_opcode_lookup(terminator.opcode_id)) == NULL ||
        (terminator_descriptor->flags & OIR_OPCODE_FLAG_TERMINATOR) == 0u) return 0;
    body_count = block->instruction_count - 1u;
    instructions = (OirModuleInstruction*)calloc(body_count, sizeof(*instructions));
    facts = (OirScheduleFact*)calloc(body_count, sizeof(*facts));
    dependencies = (uint8_t*)calloc((size_t)body_count * body_count, 1u);
    scheduled = (uint8_t*)calloc(body_count, 1u);
    ready_cycle = (uint64_t*)calloc(body_count, sizeof(*ready_cycle));
    critical_path = (uint64_t*)calloc(body_count, sizeof(*critical_path));
    lane_available = (uint64_t*)calloc(
        (size_t)cpu->execution_resource_count * OIR_SCHEDULE_MAX_RESOURCE_CAPACITY,
        sizeof(*lane_available));
    order = (uint32_t*)malloc((size_t)body_count * sizeof(*order));
    if (!instructions || !facts || !dependencies || !scheduled ||
        !ready_cycle || !critical_path || !lane_available || !order) {
        result = -1; goto cleanup;
    }
    memset(local_by_id, 0, ((size_t)module->instruction_count + 1u) * sizeof(*local_by_id));
    for (i = 0u; i < body_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        if (oir_module_get_instruction(module, block->first_instruction + i,
                instruction) != OIR_STATUS_OK ||
            instruction->block_id != block->id || instruction->id == 0u ||
            !schedule_instruction_shape(module, instruction)) goto cleanup;
        if (schedule_is_compile_time_constant(instruction->opcode_id)) {
            facts[i].cost_index = UINT32_MAX;
            facts[i].latency = 0u;
            facts[i].initiation_interval = 0u;
        } else {
            const OccTargetOpcodeCost* cost;
            if (!schedule_find_cost(cpu, instruction->opcode_id, &cost_index)) goto cleanup;
            cost = &cpu->opcode_costs[cost_index];
            facts[i].cost_index = cost_index;
            facts[i].latency = cost->latency_cycles;
            facts[i].initiation_interval = cost->initiation_interval_cycles;
        }
        local_by_id[instruction->id] = i + 1u;
    }
    for (i = 0u; i < body_count; ++i) {
        for (j = 0u; j < instructions[i].operand_count; ++j) {
            OirModuleOperand operand;
            OirModuleValue value;
            uint32_t producer_local;
            if (oir_module_get_operand(module, instructions[i].first_operand + j,
                    &operand) != OIR_STATUS_OK) goto cleanup;
            if (operand.kind != OIR_OPERAND_VALUE) continue;
            if (oir_module_get_value(module, operand.reference_id - 1u,
                    &value) != OIR_STATUS_OK) goto cleanup;
            if (value.defining_instruction_id == 0u ||
                value.defining_instruction_id > module->instruction_count) continue;
            producer_local = local_by_id[value.defining_instruction_id];
            if (producer_local == 0u) continue;
            --producer_local;
            if (producer_local >= i) goto cleanup;
            dependencies[(size_t)producer_local * body_count + i] = 1u;
        }
    }
    for (i = body_count; i > 0u; --i) {
        uint32_t current = i - 1u;
        uint64_t tail = 0u;
        for (j = current + 1u; j < body_count; ++j)
            if (dependencies[(size_t)current * body_count + j] &&
                critical_path[j] > tail) tail = critical_path[j];
        if (tail > UINT64_MAX - facts[current].latency) goto cleanup;
        critical_path[current] = tail + facts[current].latency;
    }

    while (scheduled_count < body_count) {
        uint32_t issued = 0u;
        for (i = 0u; i < body_count; ++i) {
            if (!scheduled[i] && schedule_is_compile_time_constant(instructions[i].opcode_id)) {
                scheduled[i] = 1u;
                order[scheduled_count++] = i;
            }
        }
        if (scheduled_count == body_count) break;
        while (issued < cpu->issue_width) {
            uint32_t best = UINT32_MAX, best_alt = UINT32_MAX;
            uint32_t best_lanes[OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE];
            for (i = 0u; i < body_count; ++i) {
                uint32_t predecessor, alt, lanes[OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE];
                int ready = 1;
                const OccTargetOpcodeCost* cost;
                if (scheduled[i] || schedule_is_compile_time_constant(instructions[i].opcode_id) ||
                    ready_cycle[i] > cycle) continue;
                for (predecessor = 0u; predecessor < body_count; ++predecessor)
                    if (dependencies[(size_t)predecessor * body_count + i] &&
                        !scheduled[predecessor]) { ready = 0; break; }
                if (!ready) continue;
                cost = &cpu->opcode_costs[facts[i].cost_index];
                if (!schedule_find_available_alternative(cpu, cost, lane_available,
                        cycle, &alt, lanes)) continue;
                if (best == UINT32_MAX || critical_path[i] > critical_path[best] ||
                    (critical_path[i] == critical_path[best] && i < best)) {
                    best = i; best_alt = alt;
                    memcpy(best_lanes, lanes,
                        (size_t)cost->alternatives[alt].resource_count * sizeof(*lanes));
                }
            }
            if (best == UINT32_MAX) break;
            {
                const OccTargetOpcodeCost* cost = &cpu->opcode_costs[facts[best].cost_index];
                const OccTargetResourceAlternative* alt = &cost->alternatives[best_alt];
                uint32_t r;
                uint64_t next_available;
                if (cycle > UINT64_MAX - facts[best].initiation_interval ||
                    cycle > UINT64_MAX - facts[best].latency) goto cleanup;
                next_available = cycle + facts[best].initiation_interval;
                /* Atomic reservation: validation above found every lane; only
                 * now are all resources in the chosen group committed. */
                for (r = 0u; r < alt->resource_count; ++r) {
                    size_t slot = (size_t)alt->resource_indices[r] *
                        OIR_SCHEDULE_MAX_RESOURCE_CAPACITY + best_lanes[r];
                    lane_available[slot] = next_available;
                }
                scheduled[best] = 1u;
                order[scheduled_count++] = best;
                ++issued;
                for (j = best + 1u; j < body_count; ++j)
                    if (dependencies[(size_t)best * body_count + j] &&
                        ready_cycle[j] < cycle + facts[best].latency)
                        ready_cycle[j] = cycle + facts[best].latency;
            }
        }
        if (scheduled_count == body_count) break;
        {
            uint64_t next_cycle = UINT64_MAX;
            for (i = 0u; i < body_count; ++i) {
                uint32_t predecessor, a;
                int ready = 1;
                uint64_t earliest = UINT64_MAX;
                const OccTargetOpcodeCost* cost;
                if (scheduled[i] || schedule_is_compile_time_constant(instructions[i].opcode_id))
                    continue;
                for (predecessor = 0u; predecessor < body_count; ++predecessor)
                    if (dependencies[(size_t)predecessor * body_count + i] &&
                        !scheduled[predecessor]) { ready = 0; break; }
                if (!ready) continue;
                cost = &cpu->opcode_costs[facts[i].cost_index];
                for (a = 0u; a < cost->alternative_count; ++a) {
                    const OccTargetResourceAlternative* alt = &cost->alternatives[a];
                    uint64_t candidate = ready_cycle[i];
                    uint32_t r;
                    for (r = 0u; r < alt->resource_count; ++r) {
                        uint32_t resource = alt->resource_indices[r], lane;
                        uint64_t lane_ready = UINT64_MAX;
                        for (lane = 0u; lane < cpu->execution_resources[resource].capacity_per_cycle; ++lane) {
                            uint64_t value = lane_available[(size_t)resource *
                                OIR_SCHEDULE_MAX_RESOURCE_CAPACITY + lane];
                            if (value < lane_ready) lane_ready = value;
                        }
                        if (candidate < lane_ready) candidate = lane_ready;
                    }
                    if (candidate < earliest) earliest = candidate;
                }
                if (earliest <= cycle) {
                    if (cycle == UINT64_MAX) goto cleanup;
                    earliest = cycle + 1u;
                }
                if (earliest < next_cycle) next_cycle = earliest;
            }
            if (next_cycle == UINT64_MAX) goto cleanup;
            cycle = next_cycle;
        }
    }
    for (i = 0u; i < body_count; ++i) {
        out_order[i] = order[i];
        if (order[i] != i) ++moved;
    }
    if (moved != 0u) { *out_moved = moved; result = 1; }
cleanup:
    free(instructions); free(facts); free(dependencies); free(scheduled);
    free(ready_cycle); free(critical_path); free(lane_available); free(order);
    return result;
}

OirOptimizerPassStatus oir_optimizer_schedule_basic_blocks(
    const uint8_t* module_payload, size_t module_payload_length,
    const OccTargetDevice* cpu,
    uint8_t** out_payload, size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids, uint32_t* out_id_map_count,
    uint32_t* out_reordered_block_count, uint32_t* out_moved_instruction_count) {
    OirModuleView module;
    uint32_t* new_to_old = NULL;
    uint32_t* old_to_new = NULL;
    uint32_t* new_blocks = NULL;
    uint32_t* local_by_id = NULL;
    uint32_t* block_order = NULL;
    uint8_t* rewritten = NULL;
    uint32_t block_id, cursor = 0u, reordered_blocks = 0u, moved_count = 0u;
    uint32_t expected_first = 0u;
    int changed = 0;
    OirStatus status;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_old_to_new_instruction_ids) *out_old_to_new_instruction_ids = NULL;
    if (out_id_map_count) *out_id_map_count = 0u;
    if (out_reordered_block_count) *out_reordered_block_count = 0u;
    if (out_moved_instruction_count) *out_moved_instruction_count = 0u;
    if (!module_payload || !cpu || !out_payload || !out_payload_length ||
        !out_old_to_new_instruction_ids || !out_id_map_count ||
        !out_reordered_block_count || !out_moved_instruction_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
            OIR_STATUS_OK)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.schema_minor < 5u || module.block_count == 0u ||
        module.instruction_count == 0u ||
        module.block_count > OIR_MODULE_TABLE_COUNT_MAX ||
        !schedule_cpu_valid(cpu) ||
        module.runtime_check_obligation_count != 0u)
        return OIR_OPTIMIZER_PASS_NO_CHANGE;

    new_to_old = (uint32_t*)calloc(module.instruction_count, sizeof(*new_to_old));
    old_to_new = (uint32_t*)calloc(module.instruction_count, sizeof(*old_to_new));
    new_blocks = (uint32_t*)calloc(module.instruction_count, sizeof(*new_blocks));
    local_by_id = (uint32_t*)calloc(
        (size_t)module.instruction_count + 1u, sizeof(*local_by_id));
    block_order = (uint32_t*)calloc(
        OIR_OPTIMIZER_SCHEDULE_MAX_BLOCK_INSTRUCTIONS, sizeof(*block_order));
    if (!new_to_old || !old_to_new || !new_blocks || !local_by_id || !block_order) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto allocation_failure;
    }

    for (block_id = 1u; block_id <= module.block_count; ++block_id) {
        OirModuleBlock block;
        uint32_t moved = 0u;
        int block_result;
        uint32_t i;
        if (oir_module_get_block(&module, block_id - 1u, &block) !=
                OIR_STATUS_OK ||
            block.id != block_id || block.first_instruction != expected_first ||
            block.instruction_count == 0u ||
            block.instruction_count > module.instruction_count - expected_first)
            goto invalid_module;
        block_result = schedule_one_block(&module, cpu, &block,
            local_by_id, block_order, &moved);
        if (block_result < 0) {
            status = OIR_STATUS_OUT_OF_MEMORY;
            goto allocation_failure;
        }
        if (block_result == 1) {
            ++reordered_blocks;
            moved_count += moved;
            changed = 1;
            for (i = 0u; i < block.instruction_count - 1u; ++i) {
                uint32_t old_position = block.first_instruction + block_order[i];
                OirModuleInstruction instruction;
                if (oir_module_get_instruction(&module, old_position,
                        &instruction) != OIR_STATUS_OK) goto invalid_module;
                new_to_old[cursor] = instruction.id;
                new_blocks[cursor] = block_id;
                old_to_new[instruction.id - 1u] = cursor + 1u;
                ++cursor;
            }
            {
                OirModuleInstruction terminator;
                if (oir_module_get_instruction(&module,
                        block.first_instruction + block.instruction_count - 1u,
                        &terminator) != OIR_STATUS_OK) goto invalid_module;
                new_to_old[cursor] = terminator.id;
                new_blocks[cursor] = block_id;
                old_to_new[terminator.id - 1u] = cursor + 1u;
                ++cursor;
            }
        } else {
            for (i = 0u; i < block.instruction_count; ++i) {
                OirModuleInstruction instruction;
                if (oir_module_get_instruction(&module,
                        block.first_instruction + i, &instruction) != OIR_STATUS_OK)
                    goto invalid_module;
                new_to_old[cursor] = instruction.id;
                new_blocks[cursor] = block_id;
                old_to_new[instruction.id - 1u] = cursor + 1u;
                ++cursor;
            }
        }
        expected_first += block.instruction_count;
    }
    if (expected_first != module.instruction_count ||
        cursor != module.instruction_count) goto invalid_module;
    if (!changed) {
        free(new_to_old); free(old_to_new); free(new_blocks);
        free(local_by_id); free(block_order);
        return OIR_OPTIMIZER_PASS_NO_CHANGE;
    }
    rewritten = (uint8_t*)malloc(module_payload_length);
    if (!rewritten) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto allocation_failure;
    }
    status = oir_module_rewrite_instruction_order(rewritten,
        module_payload_length, module_payload, module_payload_length,
        new_to_old, old_to_new, new_blocks, module.instruction_count,
        out_payload_length);
    if (status != OIR_STATUS_OK) goto invalid_module;
    *out_payload = rewritten;
    rewritten = NULL;
    *out_old_to_new_instruction_ids = old_to_new;
    old_to_new = NULL;
    *out_id_map_count = module.instruction_count;
    *out_reordered_block_count = reordered_blocks;
    *out_moved_instruction_count = moved_count;
    free(new_to_old); free(new_blocks); free(local_by_id); free(block_order);
    return OIR_OPTIMIZER_PASS_CHANGED;

allocation_failure:
    free(rewritten); free(new_to_old); free(old_to_new); free(new_blocks);
    free(local_by_id); free(block_order);
    return status == OIR_STATUS_OUT_OF_MEMORY ?
        OIR_OPTIMIZER_PASS_OUT_OF_MEMORY : OIR_OPTIMIZER_PASS_INVALID_MODULE;
invalid_module:
    free(rewritten); free(new_to_old); free(old_to_new); free(new_blocks);
    free(local_by_id); free(block_order);
    return OIR_OPTIMIZER_PASS_INVALID_MODULE;
}
