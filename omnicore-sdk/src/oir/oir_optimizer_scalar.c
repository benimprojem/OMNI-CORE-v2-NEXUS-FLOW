#include "oir_optimizer_scalar.h"

#include "oir_module.h"

#include <stdlib.h>
#include <string.h>

typedef struct OirOptimizerConstant {
    uint32_t type_id;
    uint32_t block_id;
    uint32_t instruction_id;
    uint64_t value;
    uint8_t known;
} OirOptimizerConstant;

static void optimizer_put_u16(uint8_t* p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void optimizer_put_u32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void optimizer_put_u64(uint8_t* p, uint64_t value) {
    optimizer_put_u32(p, (uint32_t)value);
    optimizer_put_u32(p + 4u, (uint32_t)(value >> 32));
}

static int optimizer_unsigned_integer_type(
    const OirModuleType* type,
    uint64_t* out_maximum
) {
    uint64_t maximum;
    if (!type || !out_maximum || type->kind != OIR_MODULE_TYPE_INTEGER ||
        (type->flags & (OIR_MODULE_TYPE_FLAG_SIGNED |
            OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u) {
        return 0;
    }
    switch (type->bit_width) {
        case 8u: maximum = UINT8_MAX; break;
        case 16u: maximum = UINT16_MAX; break;
        case 32u: maximum = UINT32_MAX; break;
        case 64u: maximum = UINT64_MAX; break;
        default: return 0;
    }
    *out_maximum = maximum;
    return 1;
}

static int optimizer_is_boolean_type(const OirModuleType* type) {
    return type && type->kind == OIR_MODULE_TYPE_BOOLEAN &&
        type->bit_width == 1u && type->flags == 0u;
}

static int optimizer_is_runtime_obligation_instruction(
    const OirModuleView* module,
    uint8_t* protected_instructions
) {
    uint32_t i;
    for (i = 0u; i < module->runtime_check_obligation_count; ++i) {
        OirModuleRuntimeCheckObligation obligation;
        if (oir_module_get_runtime_check_obligation(module, i,
            &obligation) != OIR_STATUS_OK) return 0;
        if (obligation.subject_instruction_id <= module->instruction_count)
            protected_instructions[obligation.subject_instruction_id] = 1u;
        if (obligation.check_instruction_id <= module->instruction_count)
            protected_instructions[obligation.check_instruction_id] = 1u;
        if (obligation.branch_instruction_id <= module->instruction_count)
            protected_instructions[obligation.branch_instruction_id] = 1u;
        if (obligation.trap_instruction_id <= module->instruction_count)
            protected_instructions[obligation.trap_instruction_id] = 1u;
    }
    return 1;
}

static OirOptimizerPassStatus optimizer_transform_unsigned_integer(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_folded_instruction_count,
    int algebraic_only
) {
    OirModuleView module;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    OirOptimizerConstant* constants = NULL;
    uint32_t* operand_owners = NULL;
    uint32_t* operand_map = NULL;
    uint8_t* operand_used = NULL;
    uint8_t* protected_instructions = NULL;
    uint8_t* folded = NULL;
    uint16_t* folded_opcodes = NULL;
    uint64_t* folded_values = NULL;
    OirOptimizerPassStatus result = OIR_OPTIMIZER_PASS_INVALID_MODULE;
    uint32_t i, j, folded_count = 0u, new_operand_count = 0u;
    size_t instruction_offset, operand_offset, tail_offset;
    size_t prefix_length, tail_length, new_payload_length;
    uint8_t* new_payload = NULL;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_folded_instruction_count) *out_folded_instruction_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_folded_instruction_count) return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.instruction_count == 0u || module.operand_count == 0u ||
        module.value_count == 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    instructions = (OirModuleInstruction*)calloc(
        module.instruction_count, sizeof(*instructions));
    operands = (OirModuleOperand*)calloc(module.operand_count, sizeof(*operands));
    constants = (OirOptimizerConstant*)calloc(
        (size_t)module.value_count + 1u, sizeof(*constants));
    operand_owners = (uint32_t*)calloc(module.operand_count,
        sizeof(*operand_owners));
    operand_map = (uint32_t*)malloc(
        (size_t)module.operand_count * sizeof(*operand_map));
    operand_used = (uint8_t*)calloc(module.operand_count, sizeof(*operand_used));
    protected_instructions = (uint8_t*)calloc(
        (size_t)module.instruction_count + 1u, sizeof(*protected_instructions));
    folded = (uint8_t*)calloc(module.instruction_count, sizeof(*folded));
    folded_opcodes = (uint16_t*)calloc(module.instruction_count,
        sizeof(*folded_opcodes));
    folded_values = (uint64_t*)calloc(module.instruction_count,
        sizeof(*folded_values));
    if (!instructions || !operands || !constants || !operand_owners ||
        !operand_map || !operand_used || !protected_instructions ||
        !folded || !folded_opcodes || !folded_values) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }

    for (i = 0u; i < module.instruction_count; ++i) {
        if (oir_module_get_instruction(&module, i, &instructions[i]) !=
            OIR_STATUS_OK) goto cleanup;
        if (instructions[i].first_operand > module.operand_count ||
            instructions[i].operand_count >
                module.operand_count - instructions[i].first_operand) {
            goto cleanup;
        }
        for (j = 0u; j < instructions[i].operand_count; ++j) {
            uint32_t index = instructions[i].first_operand + j;
            if (operand_owners[index] == UINT32_MAX) goto cleanup;
            operand_owners[index]++;
        }
    }
    for (i = 0u; i < module.operand_count; ++i) {
        if (oir_module_get_operand(&module, i, &operands[i]) != OIR_STATUS_OK)
            goto cleanup;
    }
    if (!optimizer_is_runtime_obligation_instruction(&module,
        protected_instructions)) goto cleanup;

    /* The scan is deterministic instruction-ID order. Only same-block,
       earlier constants are eligible; no dominance or memory reasoning. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        OirModuleValue result_value;
        OirModuleType result_type;
        uint64_t maximum;

        if (instruction->opcode_id == OIR_OP_CONST_INT &&
            instruction->result_value_id != 0u &&
            instruction->operand_count == 1u &&
            oir_module_get_value(&module, instruction->result_value_id - 1u,
                &result_value) == OIR_STATUS_OK &&
            oir_module_get_type(&module, result_value.type_id - 1u,
                &result_type) == OIR_STATUS_OK &&
            optimizer_unsigned_integer_type(&result_type, &maximum)) {
            OirModuleOperand immediate =
                operands[instruction->first_operand];
            if (immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE &&
                immediate.immediate <= maximum) {
                OirOptimizerConstant* constant =
                    &constants[instruction->result_value_id];
                constant->known = 1u;
                constant->type_id = result_value.type_id;
                constant->block_id = instruction->block_id;
                constant->instruction_id = instruction->id;
                constant->value = immediate.immediate;
            }
            continue;
        }

        if (!algebraic_only && instruction->opcode_id == OIR_OP_BIT_NOT &&
            instruction->result_value_id != 0u &&
            instruction->operand_count == 1u &&
            protected_instructions[instruction->id] == 0u &&
            operand_owners[instruction->first_operand] == 1u) {
            OirModuleOperand operand = operands[instruction->first_operand];
            OirModuleValue source_value, result_value;
            OirModuleType source_type, result_type;
            if (operand.kind == OIR_OPERAND_VALUE &&
                operand.reference_id != 0u &&
                operand.reference_id <= module.value_count &&
                oir_module_get_value(&module, operand.reference_id - 1u,
                    &source_value) == OIR_STATUS_OK &&
                oir_module_get_value(&module, instruction->result_value_id - 1u,
                    &result_value) == OIR_STATUS_OK &&
                source_value.type_id == result_value.type_id &&
                oir_module_get_type(&module, source_value.type_id - 1u,
                    &source_type) == OIR_STATUS_OK &&
                oir_module_get_type(&module, result_value.type_id - 1u,
                    &result_type) == OIR_STATUS_OK &&
                optimizer_unsigned_integer_type(&source_type, &maximum) &&
                optimizer_unsigned_integer_type(&result_type, &maximum)) {
                OirOptimizerConstant* source_constant =
                    &constants[operand.reference_id];
                if (source_constant->known &&
                    source_constant->type_id == source_value.type_id &&
                    source_constant->block_id == instruction->block_id &&
                    source_constant->instruction_id < instruction->id) {
                    OirOptimizerConstant* result_constant =
                        &constants[instruction->result_value_id];
                    folded[i] = 1u;
                    folded_opcodes[i] = OIR_OP_CONST_INT;
                    folded_values[i] = maximum ^ source_constant->value;
                    result_constant->known = 1u;
                    result_constant->type_id = result_value.type_id;
                    result_constant->block_id = instruction->block_id;
                    result_constant->instruction_id = instruction->id;
                    result_constant->value = folded_values[i];
                    folded_count++;
                }
            }
            continue;
        }

        if (!algebraic_only && instruction->opcode_id >= OIR_OP_CMP_EQ &&
            instruction->opcode_id <= OIR_OP_CMP_GE &&
            instruction->result_value_id != 0u &&
            instruction->operand_count == 2u &&
            protected_instructions[instruction->id] == 0u &&
            operand_owners[instruction->first_operand] == 1u) {
            OirModuleOperand left_operand =
                operands[instruction->first_operand];
            OirModuleOperand right_operand =
                operands[instruction->first_operand + 1u];
            OirModuleValue left_value, right_value;
            OirModuleValue comparison_result;
            OirModuleType left_type, right_type, result_type;
            OirOptimizerConstant* left_constant;
            OirOptimizerConstant* right_constant;
            uint64_t maximum;
            int comparison = 0;
            int can_compare = 0;

            if (left_operand.kind == OIR_OPERAND_VALUE &&
                right_operand.kind == OIR_OPERAND_VALUE &&
                left_operand.reference_id != 0u &&
                right_operand.reference_id != 0u &&
                left_operand.reference_id <= module.value_count &&
                right_operand.reference_id <= module.value_count &&
                oir_module_get_value(&module, instruction->result_value_id - 1u,
                    &comparison_result) == OIR_STATUS_OK &&
                oir_module_get_type(&module, comparison_result.type_id - 1u,
                    &result_type) == OIR_STATUS_OK &&
                optimizer_is_boolean_type(&result_type) &&
                oir_module_get_value(&module, left_operand.reference_id - 1u,
                    &left_value) == OIR_STATUS_OK &&
                oir_module_get_value(&module, right_operand.reference_id - 1u,
                    &right_value) == OIR_STATUS_OK &&
                left_value.type_id == right_value.type_id &&
                oir_module_get_type(&module, left_value.type_id - 1u,
                    &left_type) == OIR_STATUS_OK &&
                oir_module_get_type(&module, right_value.type_id - 1u,
                    &right_type) == OIR_STATUS_OK &&
                optimizer_unsigned_integer_type(&left_type, &maximum) &&
                optimizer_unsigned_integer_type(&right_type, &maximum)) {
                left_constant = &constants[left_operand.reference_id];
                right_constant = &constants[right_operand.reference_id];
                if (left_constant->known && right_constant->known &&
                    left_constant->type_id == left_value.type_id &&
                    right_constant->type_id == right_value.type_id &&
                    left_constant->block_id == instruction->block_id &&
                    right_constant->block_id == instruction->block_id &&
                    left_constant->instruction_id < instruction->id &&
                    right_constant->instruction_id < instruction->id) {
                    switch (instruction->opcode_id) {
                        case OIR_OP_CMP_EQ:
                            comparison = left_constant->value == right_constant->value;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_NE:
                            comparison = left_constant->value != right_constant->value;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_LT:
                            comparison = left_constant->value < right_constant->value;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_LE:
                            comparison = left_constant->value <= right_constant->value;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_GT:
                            comparison = left_constant->value > right_constant->value;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_GE:
                            comparison = left_constant->value >= right_constant->value;
                            can_compare = 1;
                            break;
                        default:
                            break;
                    }
                }
            }
            if (can_compare) {
                OirOptimizerConstant* result_constant =
                    &constants[instruction->result_value_id];
                folded[i] = 1u;
                folded_opcodes[i] = OIR_OP_CONST_BOOL;
                folded_values[i] = (uint64_t)(comparison != 0);
                result_constant->known = 1u;
                result_constant->type_id = comparison_result.type_id;
                result_constant->block_id = instruction->block_id;
                result_constant->instruction_id = instruction->id;
                result_constant->value = folded_values[i];
                folded_count++;
            }
            continue;
        }

        if ((instruction->opcode_id != OIR_OP_ADD &&
             instruction->opcode_id != OIR_OP_SUB &&
             instruction->opcode_id != OIR_OP_MUL &&
             instruction->opcode_id != OIR_OP_DIV &&
             instruction->opcode_id != OIR_OP_REM &&
             instruction->opcode_id != OIR_OP_BIT_AND &&
             instruction->opcode_id != OIR_OP_BIT_OR &&
             instruction->opcode_id != OIR_OP_BIT_XOR) ||
            instruction->result_value_id == 0u ||
            instruction->operand_count != 2u ||
            protected_instructions[instruction->id] != 0u ||
            operand_owners[instruction->first_operand] != 1u) {
            continue;
        }

        {
            OirModuleOperand left_operand =
                operands[instruction->first_operand];
            OirModuleOperand right_operand =
                operands[instruction->first_operand + 1u];
            OirModuleValue left_value, right_value;
            OirOptimizerConstant* left_constant;
            OirOptimizerConstant* right_constant;
            OirOptimizerConstant* result_constant;
            uint64_t folded_value;
            int left_known, right_known;
            int can_fold = 0;

            if (left_operand.kind != OIR_OPERAND_VALUE ||
                right_operand.kind != OIR_OPERAND_VALUE ||
                left_operand.reference_id == 0u ||
                right_operand.reference_id == 0u ||
                left_operand.reference_id > module.value_count ||
                right_operand.reference_id > module.value_count ||
                oir_module_get_value(&module, instruction->result_value_id - 1u,
                    &result_value) != OIR_STATUS_OK ||
                oir_module_get_type(&module, result_value.type_id - 1u,
                    &result_type) != OIR_STATUS_OK ||
                !optimizer_unsigned_integer_type(&result_type, &maximum) ||
                oir_module_get_value(&module, left_operand.reference_id - 1u,
                    &left_value) != OIR_STATUS_OK ||
                oir_module_get_value(&module, right_operand.reference_id - 1u,
                    &right_value) != OIR_STATUS_OK ||
                left_value.type_id != result_value.type_id ||
                right_value.type_id != result_value.type_id) {
                continue;
            }

            left_constant = &constants[left_operand.reference_id];
            right_constant = &constants[right_operand.reference_id];
            left_known = left_constant->known != 0u;
            right_known = right_constant->known != 0u;
            if ((left_known &&
                    (left_constant->type_id != result_value.type_id ||
                     left_constant->block_id != instruction->block_id ||
                     left_constant->instruction_id >= instruction->id)) ||
                (right_known &&
                    (right_constant->type_id != result_value.type_id ||
                     right_constant->block_id != instruction->block_id ||
                     right_constant->instruction_id >= instruction->id))) {
                continue;
            }

            if (left_known && right_known && !algebraic_only) {
                switch (instruction->opcode_id) {
                case OIR_OP_ADD:
                    if (left_constant->value <= maximum - right_constant->value) {
                        folded_value = left_constant->value + right_constant->value;
                        can_fold = 1;
                    }
                    break;
                case OIR_OP_SUB:
                    if (left_constant->value >= right_constant->value) {
                        folded_value = left_constant->value - right_constant->value;
                        can_fold = 1;
                    }
                    break;
                case OIR_OP_MUL:
                    if (right_constant->value == 0u ||
                        left_constant->value <= maximum / right_constant->value) {
                        folded_value = left_constant->value * right_constant->value;
                        can_fold = 1;
                    }
                    break;
                case OIR_OP_DIV:
                    if (right_constant->value != 0u) {
                        folded_value = left_constant->value / right_constant->value;
                        can_fold = 1;
                    }
                    break;
                case OIR_OP_REM:
                    if (right_constant->value != 0u) {
                        folded_value = left_constant->value % right_constant->value;
                        can_fold = 1;
                    }
                    break;
                case OIR_OP_BIT_AND:
                    folded_value = left_constant->value & right_constant->value;
                    can_fold = 1;
                    break;
                case OIR_OP_BIT_OR:
                    folded_value = left_constant->value | right_constant->value;
                    can_fold = 1;
                    break;
                case OIR_OP_BIT_XOR:
                    folded_value = left_constant->value ^ right_constant->value;
                    can_fold = 1;
                    break;
                default:
                    break;
                }
            } else if (algebraic_only && (left_known != right_known)) {
                /* Local algebraic pass: one same-block unsigned constant and
                 * one SSA value. The non-constant definition remains intact.
                 */
                switch (instruction->opcode_id) {
                    case OIR_OP_MUL:
                        if ((left_known && left_constant->value == 0u) ||
                            (right_known && right_constant->value == 0u)) {
                            folded_value = 0u;
                            can_fold = 1;
                        }
                        break;
                    case OIR_OP_BIT_AND:
                        if ((left_known && left_constant->value == 0u) ||
                            (right_known && right_constant->value == 0u)) {
                            folded_value = 0u;
                            can_fold = 1;
                        }
                        break;
                    case OIR_OP_BIT_OR:
                        if ((left_known && left_constant->value == maximum) ||
                            (right_known && right_constant->value == maximum)) {
                            folded_value = maximum;
                            can_fold = 1;
                        }
                        break;
                    case OIR_OP_REM:
                        if (right_known && right_constant->value == 1u) {
                            folded_value = 0u;
                            can_fold = 1;
                        }
                        break;
                    default:
                        break;
                }
            }
            if (!can_fold) continue;

            folded[i] = 1u;
            folded_opcodes[i] = OIR_OP_CONST_INT;
            folded_values[i] = folded_value;
            result_constant = &constants[instruction->result_value_id];
            result_constant->known = 1u;
            result_constant->type_id = result_value.type_id;
            result_constant->block_id = instruction->block_id;
            result_constant->instruction_id = instruction->id;
            result_constant->value = folded_value;
            folded_count++;
        }
    }

    if (folded_count == 0u) {
        result = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }

    /* Compact the operand table, removing operands made dead by folding.
       Shared operands are preserved; folded instructions only rewrite an
       exclusive first operand, so no other instruction can observe mutation. */
    for (i = 0u; i < module.instruction_count; ++i) {
        uint32_t count = folded[i] ? 1u : instructions[i].operand_count;
        for (j = 0u; j < count; ++j)
            operand_used[instructions[i].first_operand + j] = 1u;
    }
    for (i = 0u; i < module.operand_count; ++i) {
        if (operand_used[i]) operand_map[i] = new_operand_count++;
        else operand_map[i] = UINT32_MAX;
    }

    instruction_offset = (size_t)(module.instructions - module_payload);
    operand_offset = (size_t)(module.operands - module_payload);
    tail_offset = (size_t)(module.strings - module_payload);
    prefix_length = operand_offset;
    if (tail_offset != operand_offset +
            (size_t)module.operand_count * 16u ||
        instruction_offset > operand_offset ||
        (size_t)module.instruction_count * 24u >
            operand_offset - instruction_offset ||
        tail_offset > module_payload_length ||
        new_operand_count > module.operand_count) {
        goto cleanup;
    }
    tail_length = module_payload_length - tail_offset;
    new_payload_length = prefix_length +
        (size_t)new_operand_count * 16u + tail_length;
    new_payload = (uint8_t*)malloc(new_payload_length);
    if (!new_payload) {
        result = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }
    memcpy(new_payload, module_payload, prefix_length);
    for (i = 0u; i < module.operand_count; ++i) {
        if (operand_used[i]) {
            OirModuleOperand operand = operands[i];
            uint8_t* destination = new_payload + operand_offset +
                (size_t)operand_map[i] * 16u;
            for (j = 0u; j < module.instruction_count; ++j) {
                if (folded[j] &&
                    instructions[j].first_operand == i) {
                    operand.kind = OIR_OPERAND_INTEGER_IMMEDIATE;
                    operand.reference_id = 0u;
                    operand.immediate = folded_values[j];
                    break;
                }
            }
            optimizer_put_u32(destination, operand.kind);
            optimizer_put_u32(destination + 4u, operand.reference_id);
            optimizer_put_u64(destination + 8u, operand.immediate);
        }
    }
    memcpy(new_payload + operand_offset +
        (size_t)new_operand_count * 16u, module_payload + tail_offset,
        tail_length);
    optimizer_put_u32(new_payload + 28u, new_operand_count);

    for (i = 0u; i < module.instruction_count; ++i) {
        uint8_t* record = new_payload + instruction_offset +
            (size_t)i * 24u;
        uint32_t old_first = instructions[i].first_operand;
        uint32_t old_count = instructions[i].operand_count;
        uint32_t new_count = folded[i] ? 1u : old_count;
        uint32_t new_first = new_count != 0u
            ? operand_map[old_first] : new_operand_count;
        if (new_count != 0u && new_first == UINT32_MAX) goto cleanup;
        if (folded[i]) optimizer_put_u16(record + 8u, folded_opcodes[i]);
        optimizer_put_u32(record + 16u, new_first);
        optimizer_put_u32(record + 20u, new_count);
    }

    *out_payload = new_payload;
    *out_payload_length = new_payload_length;
    *out_folded_instruction_count = folded_count;
    new_payload = NULL;
    result = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(new_payload);
    free(instructions);
    free(operands);
    free(constants);
    free(operand_owners);
    free(operand_map);
    free(operand_used);
    free(protected_instructions);
    free(folded);
    free(folded_opcodes);
    free(folded_values);
    return result;
}

OirOptimizerPassStatus oir_optimizer_fold_unsigned_integer_constants(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_folded_instruction_count
) {
    return optimizer_transform_unsigned_integer(module_payload,
        module_payload_length, out_payload, out_payload_length,
        out_folded_instruction_count, 0);
}

OirOptimizerPassStatus oir_optimizer_simplify_unsigned_integer_identities(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_simplified_instruction_count
) {
    return optimizer_transform_unsigned_integer(module_payload,
        module_payload_length, out_payload, out_payload_length,
        out_simplified_instruction_count, 1);
}

