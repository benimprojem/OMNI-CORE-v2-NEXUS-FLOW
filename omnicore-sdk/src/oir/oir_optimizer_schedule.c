#include "oir_optimizer_schedule.h"

#include "oir_module.h"
#include "oir_module_opcode.h"

#include <stdlib.h>
#include <string.h>

static const uint16_t g_pass13_required_opcode_ids[] = {
    OIR_OP_ADD, OIR_OP_SUB, OIR_OP_MUL, OIR_OP_NEG,
    OIR_OP_BIT_AND, OIR_OP_BIT_OR, OIR_OP_BIT_XOR, OIR_OP_BIT_NOT,
    OIR_OP_CMP_EQ, OIR_OP_CMP_NE, OIR_OP_CMP_LT,
    OIR_OP_CMP_LE, OIR_OP_CMP_GT, OIR_OP_CMP_GE
};

typedef struct OirScheduleFact {
    uint32_t cost_index;
    uint32_t functional_unit_index;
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

static int schedule_find_unit(const OccTargetDevice* cpu, const char* id,
                              uint32_t* out_index) {
    uint32_t i;
    if (!cpu || !id || !out_index) return 0;
    for (i = 0u; i < cpu->functional_unit_count; ++i) {
        if (strcmp(cpu->functional_units[i].id, id) == 0) {
            *out_index = i;
            return 1;
        }
    }
    return 0;
}


static int schedule_cpu_valid(const OccTargetDevice* cpu) {
    uint32_t i, j;
    if (!cpu || cpu->scheduling_complete != 1u || cpu->issue_width == 0u ||
        cpu->issue_width > OCC_TARGET_MAX_ISSUE_WIDTH ||
        cpu->functional_unit_count == 0u ||
        cpu->functional_unit_count > OCC_TARGET_MAX_FUNCTIONAL_UNITS ||
        cpu->opcode_cost_count == 0u ||
        cpu->opcode_cost_count > OCC_TARGET_MAX_OPCODE_COSTS) return 0;
    for (i = 0u; i < cpu->functional_unit_count; ++i) {
        const OccTargetFunctionalUnit* unit = &cpu->functional_units[i];
        if (!unit->id[0] || !memchr(unit->id, '\0', sizeof(unit->id)) ||
            unit->capacity_per_cycle == 0u ||
            unit->capacity_per_cycle > OCC_TARGET_MAX_OPCODE_CYCLES) return 0;
        for (j = 0u; j < i; ++j)
            if (strcmp(unit->id, cpu->functional_units[j].id) == 0) return 0;
    }
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        const OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        if (cost->opcode_id == 0u || !oir_opcode_lookup((uint16_t)cost->opcode_id) ||
            cost->opcode_id > UINT16_MAX ||
            !cost->functional_unit_id[0] ||
            !memchr(cost->functional_unit_id, '\0',
                sizeof(cost->functional_unit_id)) ||
            cost->latency_cycles == 0u ||
            cost->latency_cycles > OCC_TARGET_MAX_OPCODE_CYCLES ||
            cost->initiation_interval_cycles == 0u ||
            cost->initiation_interval_cycles > OCC_TARGET_MAX_OPCODE_CYCLES)
            return 0;
        {
            uint32_t unit_index;
            if (!schedule_find_unit(cpu, cost->functional_unit_id, &unit_index))
                return 0;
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
    uint32_t i;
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
        instruction->opcode_id == OIR_OP_CAST) {
        return 0;
    }
    {
        OirModuleValue result;
        if (oir_module_get_value(module, instruction->result_value_id - 1u,
                &result) != OIR_STATUS_OK ||
            !schedule_scalar_type(module, result.type_id)) return 0;
    }
    for (i = 0u; i < instruction->operand_count; ++i) {
        OirModuleOperand operand;
        if (oir_module_get_operand(module,
                instruction->first_operand + i, &operand) != OIR_STATUS_OK)
            return 0;
        if (operand.kind == OIR_OPERAND_VALUE) {
            OirModuleValue value;
            if (operand.reference_id == 0u ||
                oir_module_get_value(module, operand.reference_id - 1u,
                    &value) != OIR_STATUS_OK ||
                !schedule_scalar_type(module, value.type_id)) return 0;
        } else if (operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE &&
                   operand.kind != OIR_OPERAND_FLOAT_IMMEDIATE) {
            return 0;
        }
    }
    return 1;
}

/* Returns 1 when a new order was produced, 0 when this block is not eligible,
 * and -1 for an allocation or structurally invalid input failure. */
static int schedule_one_block(
    const OirModuleView* module,
    const OccTargetDevice* cpu,
    const OirModuleBlock* block,
    uint32_t* local_by_id,
    uint32_t* out_order,
    uint32_t* out_moved) {
    uint32_t body_count, i, j, cost_index, unit_index;
    OirModuleInstruction terminator;
    const OirOpcodeDescriptor* terminator_descriptor;
    OirModuleInstruction* instructions = NULL;
    OirScheduleFact* facts = NULL;
    uint8_t* dependencies = NULL;
    uint8_t* scheduled = NULL;
    uint64_t* ready_cycle = NULL;
    uint64_t* critical_path = NULL;
    uint64_t* last_issue_cycle = NULL;
    uint32_t* order = NULL;
    uint32_t* unit_used = NULL;
    uint32_t scheduled_count = 0u;
    uint32_t moved = 0u;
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
        (terminator_descriptor->flags & OIR_OPCODE_FLAG_TERMINATOR) == 0u)
        return 0;
    body_count = block->instruction_count - 1u;
    instructions = (OirModuleInstruction*)calloc(body_count, sizeof(*instructions));
    facts = (OirScheduleFact*)calloc(body_count, sizeof(*facts));
    dependencies = (uint8_t*)calloc((size_t)body_count * body_count, 1u);
    scheduled = (uint8_t*)calloc(body_count, 1u);
    ready_cycle = (uint64_t*)calloc(body_count, sizeof(*ready_cycle));
    critical_path = (uint64_t*)calloc(body_count, sizeof(*critical_path));
    last_issue_cycle = (uint64_t*)malloc(
        (size_t)cpu->opcode_cost_count * cpu->issue_width *
        sizeof(*last_issue_cycle));
    order = (uint32_t*)malloc((size_t)body_count * sizeof(*order));
    unit_used = (uint32_t*)calloc(cpu->functional_unit_count,
        sizeof(*unit_used));
    if (!instructions || !facts || !dependencies || !scheduled ||
        !ready_cycle || !critical_path || !last_issue_cycle || !order ||
        !unit_used) {
        result = -1;
        goto cleanup;
    }
    for (i = 0u; i < cpu->opcode_cost_count * cpu->issue_width; ++i)
        last_issue_cycle[i] = UINT64_MAX;
    memset(local_by_id, 0,
        ((size_t)module->instruction_count + 1u) * sizeof(*local_by_id));

    /* This block is eligible only when every non-terminator instruction is a
     * mapped pure scalar operation. One unknown operation keeps the block intact.
     */
    for (i = 0u; i < body_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        const OccTargetOpcodeCost* cost;
        if (oir_module_get_instruction(module,
                block->first_instruction + i, instruction) != OIR_STATUS_OK ||
            instruction->block_id != block->id ||
            instruction->id == 0u ||
            !schedule_instruction_shape(module, instruction))
            goto cleanup;
        if (schedule_is_compile_time_constant(instruction->opcode_id)) {
            facts[i].cost_index = UINT32_MAX;
            facts[i].functional_unit_index = UINT32_MAX;
            facts[i].latency = 0u;
            facts[i].initiation_interval = 0u;
        } else {
            if (!schedule_find_cost(cpu, instruction->opcode_id, &cost_index))
                goto cleanup;
            cost = &cpu->opcode_costs[cost_index];
            if (cost->latency_cycles == 0u ||
                cost->initiation_interval_cycles == 0u ||
                !schedule_find_unit(cpu, cost->functional_unit_id, &unit_index))
                goto cleanup;
            facts[i].cost_index = cost_index;
            facts[i].functional_unit_index = unit_index;
            facts[i].latency = cost->latency_cycles;
            facts[i].initiation_interval = cost->initiation_interval_cycles;
        }
        local_by_id[instruction->id] = i + 1u;
    }

    /* Build the exact same-block SSA dependency DAG. Definitions outside this
     * block are live-ins; same-block definitions must precede their uses.
     */
    for (i = 0u; i < body_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        for (j = 0u; j < instruction->operand_count; ++j) {
            OirModuleOperand operand;
            OirModuleValue value;
            uint32_t producer_local;
            if (oir_module_get_operand(module,
                    instruction->first_operand + j, &operand) != OIR_STATUS_OK)
                goto cleanup;
            if (operand.kind != OIR_OPERAND_VALUE) continue;
            if (oir_module_get_value(module, operand.reference_id - 1u,
                    &value) != OIR_STATUS_OK) goto cleanup;
            if (value.defining_instruction_id == 0u ||
                value.defining_instruction_id > module->instruction_count)
                continue;
            producer_local = local_by_id[value.defining_instruction_id];
            if (producer_local == 0u) continue;
            producer_local--;
            if (producer_local >= i) goto cleanup;
            dependencies[(size_t)producer_local * body_count + i] = 1u;
        }
    }

    /* Longest remaining dependency path is the deterministic priority. The
     * verifier's SSA ordering guarantees every DAG edge points forward.
     */
    for (i = body_count; i > 0u; --i) {
        uint32_t current = i - 1u;
        uint64_t tail = 0u;
        for (j = current + 1u; j < body_count; ++j) {
            if (dependencies[(size_t)current * body_count + j] &&
                critical_path[j] > tail) tail = critical_path[j];
        }
        critical_path[current] = tail + facts[current].latency;
    }

    while (scheduled_count < body_count) {
        uint32_t issued_this_cycle = 0u;
        /* Compile-time constants consume no execution resource or issue slot.
         * Place all block-local constants before runtime operations so their
         * SSA values are available at cycle zero. */
        for (i = 0u; i < body_count; ++i) {
            if (!scheduled[i] &&
                schedule_is_compile_time_constant(instructions[i].opcode_id)) {
                scheduled[i] = 1u;
                order[scheduled_count++] = i;
            }
        }
        if (scheduled_count >= body_count) break;
        memset(unit_used, 0,
            (size_t)cpu->functional_unit_count * sizeof(*unit_used));
        for (;;) {
            uint32_t best = UINT32_MAX;
            uint32_t best_lane = UINT32_MAX;
            for (i = 0u; i < body_count; ++i) {
                uint32_t predecessor;
                uint32_t lane, lane_count, available_lane = UINT32_MAX;
                int ready = 1;
                uint32_t fu = facts[i].functional_unit_index;
                uint32_t ci = facts[i].cost_index;
                if (scheduled[i] ||
                    schedule_is_compile_time_constant(instructions[i].opcode_id) ||
                    ready_cycle[i] > cycle ||
                    unit_used[fu] >= cpu->functional_units[fu].capacity_per_cycle)
                    continue;
                lane_count = cpu->functional_units[fu].capacity_per_cycle;
                if (lane_count > cpu->issue_width) lane_count = cpu->issue_width;
                for (lane = 0u; lane < lane_count; ++lane) {
                    uint64_t last = last_issue_cycle[
                        (size_t)ci * cpu->issue_width + lane];
                    if (last == UINT64_MAX ||
                        (cycle >= last &&
                         cycle - last >= facts[i].initiation_interval)) {
                        available_lane = lane;
                        break;
                    }
                }
                if (available_lane == UINT32_MAX) continue;
                for (predecessor = 0u; predecessor < body_count; ++predecessor) {
                    if (dependencies[(size_t)predecessor * body_count + i] &&
                        !scheduled[predecessor]) {
                        ready = 0;
                        break;
                    }
                }
                if (!ready) continue;
                if (best == UINT32_MAX ||
                    critical_path[i] > critical_path[best] ||
                    (critical_path[i] == critical_path[best] && i < best)) {
                    best = i;
                    best_lane = available_lane;
                }
            }
            if (best == UINT32_MAX || issued_this_cycle >= cpu->issue_width)
                break;
            scheduled[best] = 1u;
            order[scheduled_count++] = best;
            ++issued_this_cycle;
            ++unit_used[facts[best].functional_unit_index];
            last_issue_cycle[(size_t)facts[best].cost_index *
                cpu->issue_width + best_lane] = cycle;
            for (j = best + 1u; j < body_count; ++j) {
                if (dependencies[(size_t)best * body_count + j] &&
                    ready_cycle[j] < cycle + facts[best].latency)
                    ready_cycle[j] = cycle + facts[best].latency;
            }
        }
        if (scheduled_count >= body_count) break;
        {
            uint64_t next_cycle = UINT64_MAX;
            for (i = 0u; i < body_count; ++i) {
                uint32_t predecessor;
                uint64_t candidate_cycle;
                int dependencies_ready = 1;
                uint32_t cost_index_for_next;
                if (scheduled[i] ||
                    schedule_is_compile_time_constant(instructions[i].opcode_id))
                    continue;
                for (predecessor = 0u; predecessor < body_count; ++predecessor) {
                    if (dependencies[(size_t)predecessor * body_count + i] &&
                        !scheduled[predecessor]) {
                        dependencies_ready = 0;
                        break;
                    }
                }
                if (!dependencies_ready) continue;
                uint32_t lane, lane_count;
                uint64_t earliest_issue = UINT64_MAX;
                uint32_t fu = facts[i].functional_unit_index;
                candidate_cycle = ready_cycle[i];
                cost_index_for_next = facts[i].cost_index;
                lane_count = cpu->functional_units[fu].capacity_per_cycle;
                if (lane_count > cpu->issue_width) lane_count = cpu->issue_width;
                for (lane = 0u; lane < lane_count; ++lane) {
                    uint64_t last = last_issue_cycle[
                        (size_t)cost_index_for_next * cpu->issue_width + lane];
                    uint64_t lane_ready;
                    if (last == UINT64_MAX) lane_ready = 0u;
                    else {
                        uint64_t interval = facts[i].initiation_interval;
                        if (last > UINT64_MAX - interval) goto cleanup;
                        lane_ready = last + interval;
                    }
                    if (lane_ready < earliest_issue) earliest_issue = lane_ready;
                }
                if (candidate_cycle < earliest_issue)
                    candidate_cycle = earliest_issue;
                if (candidate_cycle <= cycle) candidate_cycle = cycle + 1u;
                if (candidate_cycle < next_cycle) next_cycle = candidate_cycle;
            }
            if (next_cycle == UINT64_MAX) goto cleanup;
            cycle = next_cycle;
        }
    }

    for (i = 0u; i < body_count; ++i) {
        out_order[i] = order[i];
        if (order[i] != i) ++moved;
    }
    if (moved != 0u) {
        *out_moved = moved;
        result = 1;
    }

cleanup:
    free(instructions);
    free(facts);
    free(dependencies);
    free(scheduled);
    free(ready_cycle);
    free(critical_path);
    free(last_issue_cycle);
    free(order);
    free(unit_used);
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
