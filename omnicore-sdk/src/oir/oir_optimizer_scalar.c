#include "oir_optimizer_scalar.h"

#include "oir_module.h"
#include "oir_cfg_analysis.h"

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
                    &right_type) == OIR_STATUS_OK) {
                if (left_operand.reference_id == right_operand.reference_id &&
                    left_type.kind == OIR_MODULE_TYPE_INTEGER &&
                    (left_type.flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                        OIR_MODULE_TYPE_FLAG_RUNE)) == 0u &&
                    (left_type.bit_width == 8u || left_type.bit_width == 16u ||
                     left_type.bit_width == 32u || left_type.bit_width == 64u ||
                     left_type.bit_width == 128u)) {
                    /* Identity comparisons do not evaluate arithmetic and are
                     * valid for signed and unsigned integer SSA values. */
                    switch (instruction->opcode_id) {
                        case OIR_OP_CMP_EQ:
                        case OIR_OP_CMP_LE:
                        case OIR_OP_CMP_GE:
                            comparison = 1;
                            can_compare = 1;
                            break;
                        case OIR_OP_CMP_NE:
                        case OIR_OP_CMP_LT:
                        case OIR_OP_CMP_GT:
                            comparison = 0;
                            can_compare = 1;
                            break;
                        default:
                            break;
                    }
                } else if (optimizer_unsigned_integer_type(&left_type,
                    &maximum) && optimizer_unsigned_integer_type(&right_type,
                    &maximum)) {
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

        /* Integer shifts have an explicit OIR contract: a non-negative
         * count >= the left width yields zero. Fold only when both operands
         * are same-block unsigned constants, so the MAY_TRAP case (negative
         * dynamic count) is impossible. The count type may differ in width.
         */
        if (!algebraic_only &&
            (instruction->opcode_id == OIR_OP_BIT_SHL ||
             instruction->opcode_id == OIR_OP_BIT_SHR) &&
            instruction->result_value_id != 0u &&
            instruction->operand_count == 2u &&
            protected_instructions[instruction->id] == 0u &&
            operand_owners[instruction->first_operand] == 1u) {
            OirModuleOperand left_operand =
                operands[instruction->first_operand];
            OirModuleOperand count_operand =
                operands[instruction->first_operand + 1u];
            OirModuleValue left_value, count_value;
            OirModuleType count_type;
            OirOptimizerConstant* left_constant;
            OirOptimizerConstant* count_constant;
            OirOptimizerConstant* result_constant;
            uint64_t left_maximum, count_maximum, folded_value;
            if (left_operand.kind == OIR_OPERAND_VALUE &&
                count_operand.kind == OIR_OPERAND_VALUE &&
                left_operand.reference_id != 0u &&
                count_operand.reference_id != 0u &&
                left_operand.reference_id <= module.value_count &&
                count_operand.reference_id <= module.value_count &&
                oir_module_get_value(&module, instruction->result_value_id - 1u,
                    &result_value) == OIR_STATUS_OK &&
                oir_module_get_type(&module, result_value.type_id - 1u,
                    &result_type) == OIR_STATUS_OK &&
                optimizer_unsigned_integer_type(&result_type, &left_maximum) &&
                oir_module_get_value(&module, left_operand.reference_id - 1u,
                    &left_value) == OIR_STATUS_OK &&
                oir_module_get_value(&module, count_operand.reference_id - 1u,
                    &count_value) == OIR_STATUS_OK &&
                left_value.type_id == result_value.type_id &&
                oir_module_get_type(&module, count_value.type_id - 1u,
                    &count_type) == OIR_STATUS_OK &&
                optimizer_unsigned_integer_type(&count_type, &count_maximum)) {
                left_constant = &constants[left_operand.reference_id];
                count_constant = &constants[count_operand.reference_id];
                if (left_constant->known && count_constant->known &&
                    left_constant->type_id == left_value.type_id &&
                    count_constant->type_id == count_value.type_id &&
                    count_constant->value <= count_maximum &&
                    left_constant->block_id == instruction->block_id &&
                    count_constant->block_id == instruction->block_id &&
                    left_constant->instruction_id < instruction->id &&
                    count_constant->instruction_id < instruction->id) {
                    if (count_constant->value >= result_type.bit_width) {
                        folded_value = 0u;
                    } else if (instruction->opcode_id == OIR_OP_BIT_SHL) {
                        folded_value = (left_constant->value <<
                            (uint32_t)count_constant->value) & left_maximum;
                    } else {
                        folded_value = left_constant->value >>
                            (uint32_t)count_constant->value;
                    }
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
                (!optimizer_unsigned_integer_type(&result_type, &maximum) &&
                 !(algebraic_only &&
                   instruction->opcode_id == OIR_OP_BIT_XOR &&
                   left_operand.reference_id == right_operand.reference_id &&
                   result_type.kind == OIR_MODULE_TYPE_INTEGER &&
                   (result_type.flags & OIR_MODULE_TYPE_FLAG_SIGNED) != 0u &&
                   (result_type.flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                       OIR_MODULE_TYPE_FLAG_RUNE)) == 0u &&
                   (result_type.bit_width == 8u ||
                    result_type.bit_width == 16u ||
                    result_type.bit_width == 32u ||
                    result_type.bit_width == 64u ||
                    result_type.bit_width == 128u))) ||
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

            if (algebraic_only &&
                left_operand.reference_id == right_operand.reference_id &&
                (instruction->opcode_id == OIR_OP_SUB ||
                 instruction->opcode_id == OIR_OP_BIT_XOR)) {
                /* Equal SSA bit patterns XOR to zero. x - x remains
                 * restricted to unsigned integers until signed arithmetic
                 * semantics are fully specified. */
                folded_value = 0u;
                can_fold = 1;
            } else if (left_known && right_known && !algebraic_only) {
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


static int optimizer_dce_is_removable(
    const OirModuleView* module,
    const OirModuleInstruction* instruction
) {
    const OirOpcodeDescriptor* descriptor;
    OirModuleValue result_value;
    OirModuleType result_type;
    uint64_t maximum;
    uint32_t i;
    if (!module || !instruction || instruction->result_value_id == 0u)
        return 0;
    descriptor = oir_opcode_lookup(instruction->opcode_id);
    if (!descriptor ||
        (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
        (descriptor->flags & (OIR_OPCODE_FLAG_MAY_TRAP |
            OIR_OPCODE_FLAG_READS_MEMORY | OIR_OPCODE_FLAG_WRITES_MEMORY |
            OIR_OPCODE_FLAG_TERMINATOR)) != 0u ||
        descriptor->result_rule != OIR_OPCODE_RESULT_REQUIRED)
        return 0;
    if (oir_module_get_value(module, instruction->result_value_id - 1u,
        &result_value) != OIR_STATUS_OK ||
        oir_module_get_type(module, result_value.type_id - 1u,
        &result_type) != OIR_STATUS_OK)
        return 0;

    /* Until type-dependent overflow/FP effects have their own descriptor,
       DCE is restricted to bit-exact unsigned operations and constants. */
    if (instruction->opcode_id == OIR_OP_CONST_INT)
        return optimizer_unsigned_integer_type(&result_type, &maximum);
    if (instruction->opcode_id == OIR_OP_CONST_BOOL)
        return optimizer_is_boolean_type(&result_type);
    if (instruction->opcode_id == OIR_OP_BIT_NOT ||
        instruction->opcode_id == OIR_OP_BIT_AND ||
        instruction->opcode_id == OIR_OP_BIT_OR ||
        instruction->opcode_id == OIR_OP_BIT_XOR) {
        if (!optimizer_unsigned_integer_type(&result_type, &maximum) ||
            instruction->operand_count !=
                (instruction->opcode_id == OIR_OP_BIT_NOT ? 1u : 2u))
            return 0;
        for (i = 0u; i < instruction->operand_count; ++i) {
            OirModuleOperand operand;
            OirModuleValue source_value;
            if (oir_module_get_operand(module,
                instruction->first_operand + i, &operand) != OIR_STATUS_OK ||
                operand.kind != OIR_OPERAND_VALUE ||
                operand.reference_id == 0u ||
                oir_module_get_value(module, operand.reference_id - 1u,
                    &source_value) != OIR_STATUS_OK ||
                source_value.type_id != result_value.type_id)
                return 0;
        }
        return 1;
    }
    if (instruction->opcode_id >= OIR_OP_CMP_EQ &&
        instruction->opcode_id <= OIR_OP_CMP_GE) {
        OirModuleOperand left_operand, right_operand;
        OirModuleValue left_value, right_value;
        OirModuleType operand_type;
        if (!optimizer_is_boolean_type(&result_type) ||
            instruction->operand_count != 2u ||
            oir_module_get_operand(module, instruction->first_operand,
                &left_operand) != OIR_STATUS_OK ||
            oir_module_get_operand(module, instruction->first_operand + 1u,
                &right_operand) != OIR_STATUS_OK ||
            left_operand.kind != OIR_OPERAND_VALUE ||
            right_operand.kind != OIR_OPERAND_VALUE ||
            left_operand.reference_id == 0u ||
            right_operand.reference_id == 0u ||
            oir_module_get_value(module, left_operand.reference_id - 1u,
                &left_value) != OIR_STATUS_OK ||
            oir_module_get_value(module, right_operand.reference_id - 1u,
                &right_value) != OIR_STATUS_OK ||
            left_value.type_id != right_value.type_id ||
            oir_module_get_type(module, left_value.type_id - 1u,
                &operand_type) != OIR_STATUS_OK)
            return 0;
        return optimizer_unsigned_integer_type(&operand_type, &maximum);
    }
    return 0;
}

static int optimizer_dce_mark_value(
    const OirModuleView* module,
    uint32_t value_id,
    uint8_t* live_values,
    uint8_t* live_instructions,
    uint32_t* worklist,
    uint32_t* worklist_count
) {
    OirModuleValue value;
    uint32_t instruction_id;
    if (value_id == 0u || value_id > module->value_count) return 0;
    if (live_values[value_id] != 0u) return 1;
    if (oir_module_get_value(module, value_id - 1u, &value) != OIR_STATUS_OK)
        return 0;
    live_values[value_id] = 1u;
    instruction_id = value.defining_instruction_id;
    if (instruction_id != 0u) {
        if (instruction_id > module->instruction_count) return 0;
        if (live_instructions[instruction_id] == 0u) {
            live_instructions[instruction_id] = 1u;
            worklist[(*worklist_count)++] = instruction_id;
        }
    }
    return 1;
}

OirOptimizerPassStatus oir_optimizer_eliminate_dead_pure_values(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_removed_instruction_count
) {
    OirModuleView module;
    OirModuleInput input;
    OirOptimizerPassStatus status = OIR_OPTIMIZER_PASS_INVALID_MODULE;
    OirModuleType* types = NULL;
    OirModuleFunction* functions = NULL;
    OirModuleBlock* blocks = NULL;
    OirModuleValue* values = NULL;
    OirModuleValue* new_values = NULL;
    OirModuleInstruction* instructions = NULL;
    OirModuleInstruction* new_instructions = NULL;
    OirModuleOperand* operands = NULL;
    OirModuleOperand* new_operands = NULL;
    OirModuleFunctionSignature* signatures = NULL;
    uint32_t* parameter_types = NULL;
    OirModuleRuntimeCheckObligation* obligations = NULL;
    OirModuleBlockParameter* block_parameters = NULL;
    OirModuleEdgeArgument* edge_arguments = NULL;
    OirModuleAddressSpace* address_spaces = NULL;
    OirModulePointerDescriptor* pointer_descriptors = NULL;
    OirModuleMemoryAccess* memory_accesses = NULL;
    OirModuleFunctionEffect* function_effects = NULL;
    uint8_t* live_instructions = NULL;
    uint8_t* live_values = NULL;
    uint32_t* worklist = NULL;
    uint32_t* instruction_map = NULL;
    uint32_t* value_map = NULL;
    uint32_t worklist_count = 0u, worklist_read = 0u;
    uint32_t new_instruction_count = 0u, new_value_count = 0u;
    uint32_t new_operand_count = 0u, removed_count = 0u;
    uint32_t i, j;
    uint8_t* output = NULL;
    size_t output_length = 0u;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_removed_instruction_count) *out_removed_instruction_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_removed_instruction_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_INVALID_MODULE;

    /* The remapper below understands every ID-bearing table in schema 1.7.
       Earlier schemas are also accepted because absent tables have count zero. */
    if (module.instruction_count == 0u || module.value_count == 0u)
        return OIR_OPTIMIZER_PASS_NO_CHANGE;

#define DCE_ALLOC(ptr, count, type) do { \
    if ((count) != 0u) { \
        (ptr) = (type*)calloc((size_t)(count), sizeof(type)); \
        if (!(ptr)) { status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup; } \
    } \
} while (0)
    DCE_ALLOC(types, module.type_count, OirModuleType);
    DCE_ALLOC(functions, module.function_count, OirModuleFunction);
    DCE_ALLOC(blocks, module.block_count, OirModuleBlock);
    DCE_ALLOC(values, module.value_count, OirModuleValue);
    DCE_ALLOC(new_values, module.value_count, OirModuleValue);
    DCE_ALLOC(instructions, module.instruction_count, OirModuleInstruction);
    DCE_ALLOC(new_instructions, module.instruction_count, OirModuleInstruction);
    DCE_ALLOC(operands, module.operand_count, OirModuleOperand);
    DCE_ALLOC(new_operands, module.operand_count, OirModuleOperand);
    DCE_ALLOC(signatures, module.function_signature_count, OirModuleFunctionSignature);
    DCE_ALLOC(parameter_types, module.parameter_type_count, uint32_t);
    DCE_ALLOC(obligations, module.runtime_check_obligation_count, OirModuleRuntimeCheckObligation);
    DCE_ALLOC(block_parameters, module.block_parameter_count, OirModuleBlockParameter);
    DCE_ALLOC(edge_arguments, module.edge_argument_count, OirModuleEdgeArgument);
    DCE_ALLOC(address_spaces, module.address_space_count, OirModuleAddressSpace);
    DCE_ALLOC(pointer_descriptors, module.pointer_descriptor_count, OirModulePointerDescriptor);
    DCE_ALLOC(memory_accesses, module.memory_access_count, OirModuleMemoryAccess);
    DCE_ALLOC(function_effects, module.function_effect_count, OirModuleFunctionEffect);
    DCE_ALLOC(live_instructions, module.instruction_count + 1u, uint8_t);
    DCE_ALLOC(live_values, module.value_count + 1u, uint8_t);
    DCE_ALLOC(worklist, module.instruction_count, uint32_t);
    DCE_ALLOC(instruction_map, module.instruction_count + 1u, uint32_t);
    DCE_ALLOC(value_map, module.value_count + 1u, uint32_t);
#undef DCE_ALLOC

    for (i = 0u; i < module.type_count; ++i)
        if (oir_module_get_type(&module, i, &types[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.function_count; ++i)
        if (oir_module_get_function(&module, i, &functions[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.block_count; ++i)
        if (oir_module_get_block(&module, i, &blocks[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.value_count; ++i)
        if (oir_module_get_value(&module, i, &values[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.instruction_count; ++i)
        if (oir_module_get_instruction(&module, i, &instructions[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.operand_count; ++i)
        if (oir_module_get_operand(&module, i, &operands[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.function_signature_count; ++i)
        if (oir_module_get_function_signature(&module, i, &signatures[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.parameter_type_count; ++i)
        if (oir_module_get_parameter_type_id(&module, i, &parameter_types[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.runtime_check_obligation_count; ++i)
        if (oir_module_get_runtime_check_obligation(&module, i, &obligations[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.block_parameter_count; ++i)
        if (oir_module_get_block_parameter(&module, i, &block_parameters[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.edge_argument_count; ++i)
        if (oir_module_get_edge_argument(&module, i, &edge_arguments[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.address_space_count; ++i)
        if (oir_module_get_address_space(&module, i, &address_spaces[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.pointer_descriptor_count; ++i)
        if (oir_module_get_pointer_descriptor(&module, i, &pointer_descriptors[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.memory_access_count; ++i)
        if (oir_module_get_memory_access(&module, i, &memory_accesses[i]) != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < module.function_effect_count; ++i)
        if (oir_module_get_function_effect(&module, i, &function_effects[i]) != OIR_STATUS_OK) goto cleanup;

    /* Require canonical, contiguous block ranges before changing IDs. */
    {
        uint32_t expected_first = 0u;
        for (i = 0u; i < module.block_count; ++i) {
            uint32_t end;
            if (expected_first > module.instruction_count ||
                blocks[i].first_instruction != expected_first ||
                blocks[i].instruction_count >
                    module.instruction_count - expected_first)
                goto cleanup;
            end = expected_first + blocks[i].instruction_count;
            for (j = expected_first; j < end; ++j)
                if (instructions[j].block_id != blocks[i].id) goto cleanup;
            expected_first = end;
        }
        if (expected_first != module.instruction_count) goto cleanup;
    }

    /* Any instruction whose effect is not explicitly PURE and non-trapping
       is a root. Unknown opcodes are roots as well (fail closed). */
    for (i = 0u; i < module.instruction_count; ++i) {
        int removable = optimizer_dce_is_removable(&module,
            &instructions[i]);
        if (!removable) {
            live_instructions[instructions[i].id] = 1u;
            worklist[worklist_count++] = instructions[i].id;
        }
    }

    /* Runtime-check records and memory-access records are explicit roots. */
    for (i = 0u; i < module.runtime_check_obligation_count; ++i) {
        uint32_t refs[4] = { obligations[i].subject_instruction_id,
            obligations[i].check_instruction_id,
            obligations[i].branch_instruction_id,
            obligations[i].trap_instruction_id };
        for (j = 0u; j < 4u; ++j) {
            if (refs[j] != 0u && refs[j] <= module.instruction_count &&
                live_instructions[refs[j]] == 0u) {
                live_instructions[refs[j]] = 1u;
                worklist[worklist_count++] = refs[j];
            }
        }
        if (obligations[i].checked_value_id != 0u &&
            !optimizer_dce_mark_value(&module, obligations[i].checked_value_id,
                live_values, live_instructions, worklist, &worklist_count))
            goto cleanup;
    }
    for (i = 0u; i < module.memory_access_count; ++i) {
        uint32_t id = memory_accesses[i].instruction_id;
        if (id == 0u || id > module.instruction_count) goto cleanup;
        if (live_instructions[id] == 0u) {
            live_instructions[id] = 1u;
            worklist[worklist_count++] = id;
        }
    }
    for (i = 0u; i < module.block_parameter_count; ++i)
        if (!optimizer_dce_mark_value(&module, block_parameters[i].value_id,
            live_values, live_instructions, worklist, &worklist_count)) goto cleanup;
    for (i = 0u; i < module.edge_argument_count; ++i)
        if (!optimizer_dce_mark_value(&module, edge_arguments[i].value_id,
            live_values, live_instructions, worklist, &worklist_count)) goto cleanup;

    while (worklist_read < worklist_count) {
        uint32_t id = worklist[worklist_read++];
        OirModuleInstruction* instruction;
        if (id == 0u || id > module.instruction_count) goto cleanup;
        instruction = &instructions[id - 1u];
        for (j = 0u; j < instruction->operand_count; ++j) {
            OirModuleOperand* operand =
                &operands[instruction->first_operand + j];
            if (operand->kind == OIR_OPERAND_VALUE &&
                !optimizer_dce_mark_value(&module, operand->reference_id,
                    live_values, live_instructions, worklist, &worklist_count))
                goto cleanup;
        }
    }

    /* Keep externally supplied values and all values whose producers survived. */
    for (i = 0u; i < module.value_count; ++i) {
        if (values[i].defining_instruction_id == 0u)
            live_values[values[i].id] = 1u;
        else if (values[i].defining_instruction_id <= module.instruction_count &&
            live_instructions[values[i].defining_instruction_id] != 0u)
            live_values[values[i].id] = 1u;
    }

    for (i = 0u; i < module.value_count; ++i) {
        if (live_values[values[i].id] != 0u)
            value_map[values[i].id] = ++new_value_count;
    }
    for (i = 0u; i < module.instruction_count; ++i) {
        if (live_instructions[instructions[i].id] != 0u)
            instruction_map[instructions[i].id] = ++new_instruction_count;
        else
            removed_count++;
    }
    if (removed_count == 0u) {
        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }

    /* Rebuild each block in original order, preserving block IDs. */
    new_instruction_count = 0u;
    new_operand_count = 0u;
    for (i = 0u; i < module.block_count; ++i) {
        uint32_t old_index;
        blocks[i].first_instruction = new_instruction_count;
        blocks[i].instruction_count = 0u;
        for (old_index = 0u; old_index < module.instruction_count; ++old_index) {
            OirModuleInstruction old_instruction = instructions[old_index];
            OirModuleInstruction rebuilt;
            if (old_instruction.block_id != blocks[i].id ||
                live_instructions[old_instruction.id] == 0u) continue;
            rebuilt = old_instruction;
            rebuilt.id = new_instruction_count + 1u;
            rebuilt.first_operand = new_operand_count;
            if (rebuilt.result_value_id != 0u) {
                if (value_map[rebuilt.result_value_id] == 0u) goto cleanup;
                rebuilt.result_value_id = value_map[rebuilt.result_value_id];
            }
            for (j = 0u; j < old_instruction.operand_count; ++j) {
                OirModuleOperand operand =
                    operands[old_instruction.first_operand + j];
                if (operand.kind == OIR_OPERAND_VALUE) {
                    if (operand.reference_id == 0u ||
                        operand.reference_id > module.value_count ||
                        value_map[operand.reference_id] == 0u) goto cleanup;
                    operand.reference_id = value_map[operand.reference_id];
                }
                new_operands[new_operand_count++] = operand;
            }
            new_instructions[new_instruction_count++] = rebuilt;
            blocks[i].instruction_count++;
        }
    }

    for (i = 0u; i < module.value_count; ++i) {
        if (live_values[values[i].id] == 0u) continue;
        new_values[value_map[values[i].id] - 1u] = values[i];
        new_values[value_map[values[i].id] - 1u].id = value_map[values[i].id];
        if (values[i].defining_instruction_id != 0u) {
            uint32_t mapped = instruction_map[values[i].defining_instruction_id];
            if (mapped == 0u) goto cleanup;
            new_values[value_map[values[i].id] - 1u].defining_instruction_id = mapped;
        }
    }
    for (i = 0u; i < module.runtime_check_obligation_count; ++i) {
        uint32_t* refs[4] = { &obligations[i].subject_instruction_id,
            &obligations[i].check_instruction_id,
            &obligations[i].branch_instruction_id,
            &obligations[i].trap_instruction_id };
        for (j = 0u; j < 4u; ++j) if (*refs[j] != 0u) {
            uint32_t mapped = instruction_map[*refs[j]];
            if (mapped == 0u) goto cleanup;
            *refs[j] = mapped;
        }
        if (obligations[i].checked_value_id != 0u) {
            uint32_t mapped = value_map[obligations[i].checked_value_id];
            if (mapped == 0u) goto cleanup;
            obligations[i].checked_value_id = mapped;
        }
    }
    for (i = 0u; i < module.block_parameter_count; ++i) {
        uint32_t mapped = value_map[block_parameters[i].value_id];
        if (mapped == 0u) goto cleanup;
        block_parameters[i].value_id = mapped;
    }
    for (i = 0u; i < module.edge_argument_count; ++i) {
        uint32_t mapped_instruction =
            instruction_map[edge_arguments[i].terminator_instruction_id];
        uint32_t mapped_value = value_map[edge_arguments[i].value_id];
        if (mapped_instruction == 0u || mapped_value == 0u) goto cleanup;
        edge_arguments[i].terminator_instruction_id = mapped_instruction;
        edge_arguments[i].value_id = mapped_value;
    }
    for (i = 0u; i < module.memory_access_count; ++i) {
        uint32_t mapped = instruction_map[memory_accesses[i].instruction_id];
        if (mapped == 0u) goto cleanup;
        memory_accesses[i].instruction_id = mapped;
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = module.type_count;
    input.functions = functions; input.function_count = module.function_count;
    input.blocks = blocks; input.block_count = module.block_count;
    input.values = new_values; input.value_count = new_value_count;
    input.instructions = new_instructions; input.instruction_count = new_instruction_count;
    input.operands = new_operands; input.operand_count = new_operand_count;
    input.strings = module.strings; input.strings_length = module.strings_length;
    input.schema_minor = module.schema_minor;
    input.function_signatures = signatures;
    input.function_signature_count = module.function_signature_count;
    input.parameter_type_ids = parameter_types;
    input.parameter_type_count = module.parameter_type_count;
    input.runtime_check_obligations = obligations;
    input.runtime_check_obligation_count = module.runtime_check_obligation_count;
    input.runtime_check_payload = module.runtime_check_payload;
    input.runtime_check_payload_length = module.runtime_check_payload_length;
    input.check_registry_major = module.check_registry_major;
    input.check_registry_minor = module.check_registry_minor;
    input.fault_registry_major = module.fault_registry_major;
    input.fault_registry_minor = module.fault_registry_minor;
    input.block_parameters = block_parameters;
    input.block_parameter_count = module.block_parameter_count;
    input.edge_arguments = edge_arguments;
    input.edge_argument_count = module.edge_argument_count;
    input.address_spaces = address_spaces;
    input.address_space_count = module.address_space_count;
    input.pointer_descriptors = pointer_descriptors;
    input.pointer_descriptor_count = module.pointer_descriptor_count;
    input.memory_accesses = memory_accesses;
    input.memory_access_count = module.memory_access_count;
    input.function_effects = function_effects;
    input.function_effect_count = module.function_effect_count;

    output = (uint8_t*)malloc(module_payload_length);
    if (!output) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }
    if (oir_module_write(output, module_payload_length, &input,
            &output_length) != OIR_STATUS_OK) goto cleanup;
    *out_payload = output;
    *out_payload_length = output_length;
    *out_removed_instruction_count = removed_count;
    output = NULL;
    status = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(output);
    free(types); free(functions); free(blocks); free(values); free(new_values);
    free(instructions); free(new_instructions); free(operands); free(new_operands);
    free(signatures); free(parameter_types); free(obligations);
    free(block_parameters); free(edge_arguments); free(address_spaces);
    free(pointer_descriptors); free(memory_accesses); free(function_effects);
    free(live_instructions); free(live_values); free(worklist);
    free(instruction_map); free(value_map);
    return status;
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




/*
 * Pass 4: collapse a conditional branch whose two destinations are identical.
 * The initial implementation is deliberately limited to modules without block
 * parameters, edge arguments or runtime-check obligations. This avoids changing
 * edge identity or runtime safety provenance. External artifact sidecars are
 * independently gated by the stage wrapper.
 */
OirOptimizerPassStatus oir_optimizer_cleanup_local_cfg(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_collapsed_branch_count
) {
    OirModuleView module;
    OirModuleInput input;
    OirModuleType* types = NULL;
    OirModuleFunction* functions = NULL;
    OirModuleBlock* blocks = NULL;
    OirModuleValue* values = NULL;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    OirModuleOperand* new_operands = NULL;
    OirModuleFunctionSignature* signatures = NULL;
    uint32_t* parameter_types = NULL;
    OirModuleRuntimeCheckObligation* obligations = NULL;
    OirModuleBlockParameter* block_parameters = NULL;
    OirModuleEdgeArgument* edge_arguments = NULL;
    OirModuleAddressSpace* address_spaces = NULL;
    OirModulePointerDescriptor* pointer_descriptors = NULL;
    OirModuleMemoryAccess* memory_accesses = NULL;
    OirModuleFunctionEffect* function_effects = NULL;
    uint8_t* collapsed_branches = NULL;
    uint8_t* output = NULL;
    size_t output_length = 0u;
    uint32_t i, j, operand_count = 0u, collapsed = 0u;
    OirOptimizerPassStatus status = OIR_OPTIMIZER_PASS_INVALID_MODULE;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_collapsed_branch_count) *out_collapsed_branch_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_collapsed_branch_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK)
        return OIR_OPTIMIZER_PASS_INVALID_MODULE;

    /* Edge arguments, block parameters and runtime obligations need a richer
       edge/provenance rewrite. Keep this first CFG increment fail-closed. */
    if (module.block_parameter_count != 0u ||
        module.edge_argument_count != 0u ||
        module.runtime_check_obligation_count != 0u)
        return OIR_OPTIMIZER_PASS_NO_CHANGE;

#define CFG_ALLOC(name, count, type) do { \
    if ((count) != 0u) { \
        name = (type*)calloc((count), sizeof(type)); \
        if (!(name)) { status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto cleanup; } \
    } \
} while (0)
    CFG_ALLOC(types, module.type_count, OirModuleType);
    CFG_ALLOC(functions, module.function_count, OirModuleFunction);
    CFG_ALLOC(blocks, module.block_count, OirModuleBlock);
    CFG_ALLOC(values, module.value_count, OirModuleValue);
    CFG_ALLOC(instructions, module.instruction_count, OirModuleInstruction);
    CFG_ALLOC(operands, module.operand_count, OirModuleOperand);
    CFG_ALLOC(new_operands, module.operand_count, OirModuleOperand);
    CFG_ALLOC(signatures, module.function_signature_count, OirModuleFunctionSignature);
    CFG_ALLOC(parameter_types, module.parameter_type_count, uint32_t);
    CFG_ALLOC(obligations, module.runtime_check_obligation_count, OirModuleRuntimeCheckObligation);
    CFG_ALLOC(block_parameters, module.block_parameter_count, OirModuleBlockParameter);
    CFG_ALLOC(edge_arguments, module.edge_argument_count, OirModuleEdgeArgument);
    CFG_ALLOC(address_spaces, module.address_space_count, OirModuleAddressSpace);
    CFG_ALLOC(pointer_descriptors, module.pointer_descriptor_count, OirModulePointerDescriptor);
    CFG_ALLOC(memory_accesses, module.memory_access_count, OirModuleMemoryAccess);
    CFG_ALLOC(function_effects, module.function_effect_count, OirModuleFunctionEffect);
    CFG_ALLOC(collapsed_branches, module.instruction_count, uint8_t);
#undef CFG_ALLOC

#define CFG_READ(count, getter, array) do { \
    for (i = 0u; i < (count); ++i) \
        if ((getter)(&module, i, &(array)[i]) != OIR_STATUS_OK) goto cleanup; \
} while (0)
    CFG_READ(module.type_count, oir_module_get_type, types);
    CFG_READ(module.function_count, oir_module_get_function, functions);
    CFG_READ(module.block_count, oir_module_get_block, blocks);
    CFG_READ(module.value_count, oir_module_get_value, values);
    CFG_READ(module.instruction_count, oir_module_get_instruction, instructions);
    CFG_READ(module.operand_count, oir_module_get_operand, operands);
    CFG_READ(module.function_signature_count, oir_module_get_function_signature, signatures);
    for (i = 0u; i < module.parameter_type_count; ++i)
        if (oir_module_get_parameter_type_id(&module, i, &parameter_types[i]) != OIR_STATUS_OK)
            goto cleanup;
    CFG_READ(module.runtime_check_obligation_count, oir_module_get_runtime_check_obligation, obligations);
    CFG_READ(module.block_parameter_count, oir_module_get_block_parameter, block_parameters);
    CFG_READ(module.edge_argument_count, oir_module_get_edge_argument, edge_arguments);
    CFG_READ(module.address_space_count, oir_module_get_address_space, address_spaces);
    CFG_READ(module.pointer_descriptor_count, oir_module_get_pointer_descriptor, pointer_descriptors);
    CFG_READ(module.memory_access_count, oir_module_get_memory_access, memory_accesses);
    CFG_READ(module.function_effect_count, oir_module_get_function_effect, function_effects);
#undef CFG_READ

    /* The verifier requires canonical contiguous block instruction ranges. */
    {
        uint32_t expected_first = 0u;
        for (i = 0u; i < module.block_count; ++i) {
            if (expected_first > module.instruction_count ||
                blocks[i].first_instruction != expected_first ||
                blocks[i].instruction_count > module.instruction_count - expected_first)
                goto cleanup;
            for (j = expected_first; j < expected_first + blocks[i].instruction_count; ++j)
                if (instructions[j].block_id != blocks[i].id) goto cleanup;
            expected_first += blocks[i].instruction_count;
        }
        if (expected_first != module.instruction_count) goto cleanup;
    }

    {
        uint32_t expected_operand_first = 0u;
        for (i = 0u; i < module.instruction_count; ++i) {
            if (instructions[i].first_operand != expected_operand_first ||
                instructions[i].operand_count > module.operand_count - expected_operand_first)
                goto cleanup;
            expected_operand_first += instructions[i].operand_count;
        }
        if (expected_operand_first != module.operand_count) goto cleanup;
    }

    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        if (instruction->first_operand > module.operand_count ||
            instruction->operand_count > module.operand_count - instruction->first_operand)
            goto cleanup;
        if (instruction->opcode_id == OIR_OP_COND_BRANCH &&
            instruction->operand_count == 3u) {
            OirModuleOperand condition = operands[instruction->first_operand];
            OirModuleOperand true_target = operands[instruction->first_operand + 1u];
            OirModuleOperand false_target = operands[instruction->first_operand + 2u];
            OirModuleOperand selected_target;
            uint32_t block_index;
            int block_found = 0;
            int condition_known = 0;
            if (condition.kind == OIR_OPERAND_VALUE &&
                condition.reference_id != 0u &&
                condition.reference_id <= module.value_count &&
                true_target.kind == OIR_OPERAND_BLOCK &&
                false_target.kind == OIR_OPERAND_BLOCK &&
                true_target.reference_id != 0u &&
                false_target.reference_id != 0u) {
                selected_target = true_target;
                if (true_target.reference_id == false_target.reference_id) {
                    block_found = 1;
                } else {
                    OirModuleValue condition_value;
                    OirModuleType condition_type;
                    if (oir_module_get_value(&module, condition.reference_id - 1u,
                            &condition_value) == OIR_STATUS_OK &&
                        condition_value.type_id != 0u &&
                        oir_module_get_type(&module, condition_value.type_id - 1u,
                            &condition_type) == OIR_STATUS_OK &&
                        condition_type.kind == OIR_MODULE_TYPE_BOOLEAN &&
                        condition_type.bit_width == 1u && condition_type.flags == 0u) {
                        uint32_t definition_index;
                        for (definition_index = 0u; definition_index < i;
                                ++definition_index) {
                            OirModuleInstruction* definition =
                                &instructions[definition_index];
                            if (definition->result_value_id == condition.reference_id &&
                                definition->block_id == instruction->block_id &&
                                definition->opcode_id == OIR_OP_CONST_BOOL &&
                                definition->operand_count == 1u) {
                                OirModuleOperand immediate =
                                    operands[definition->first_operand];
                                if (immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE &&
                                    immediate.immediate <= 1u) {
                                    selected_target = immediate.immediate != 0u
                                        ? true_target : false_target;
                                    condition_known = 1;
                                }
                                break;
                            }
                        }
                    }
                    block_found = condition_known;
                }
                if (block_found) {
                    for (block_index = 0u; block_index < module.block_count;
                            ++block_index) {
                        if (blocks[block_index].id == instruction->block_id) {
                            uint32_t target_index;
                            uint32_t block_end = blocks[block_index].first_instruction +
                                blocks[block_index].instruction_count;
                            if (blocks[block_index].instruction_count == 0u ||
                                i + 1u != block_end) {
                                block_found = 0;
                                break;
                            }
                            for (target_index = 0u; target_index < module.block_count;
                                    ++target_index) {
                                if (blocks[target_index].id ==
                                        selected_target.reference_id &&
                                    blocks[target_index].function_id ==
                                        blocks[block_index].function_id) {
                                    break;
                                }
                            }
                            if (target_index == module.block_count)
                                block_found = 0;
                            break;
                        }
                    }
                    if (block_index == module.block_count) block_found = 0;
                }
            }
            if (block_found) {
                instruction->opcode_id = OIR_OP_BRANCH;
                instruction->operand_count = 1u;
                /* The selected target is copied during operand-table rebuild. */
                operands[instruction->first_operand + 1u] = selected_target;
                collapsed_branches[i] = 1u;
                collapsed++;
            }
        }
    }

    if (collapsed == 0u) {
        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cleanup;
    }

    /* Rebuild operand ownership in instruction order; IDs remain stable. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        uint32_t old_first = instruction->first_operand;
        uint32_t old_count = collapsed_branches[i] ? 3u : instruction->operand_count;
        uint32_t k;
        instruction->first_operand = operand_count;
        if (collapsed_branches[i] != 0u) {
            new_operands[operand_count++] = operands[old_first + 1u];
        } else {
            for (k = 0u; k < old_count; ++k)
                new_operands[operand_count++] = operands[old_first + k];
        }
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = module.type_count;
    input.functions = functions; input.function_count = module.function_count;
    input.blocks = blocks; input.block_count = module.block_count;
    input.values = values; input.value_count = module.value_count;
    input.instructions = instructions; input.instruction_count = module.instruction_count;
    input.operands = new_operands; input.operand_count = operand_count;
    input.strings = module.strings; input.strings_length = module.strings_length;
    input.schema_minor = module.schema_minor;
    input.function_signatures = signatures;
    input.function_signature_count = module.function_signature_count;
    input.parameter_type_ids = parameter_types;
    input.parameter_type_count = module.parameter_type_count;
    input.runtime_check_obligations = obligations;
    input.runtime_check_obligation_count = module.runtime_check_obligation_count;
    input.runtime_check_payload = module.runtime_check_payload;
    input.runtime_check_payload_length = module.runtime_check_payload_length;
    input.check_registry_major = module.check_registry_major;
    input.check_registry_minor = module.check_registry_minor;
    input.fault_registry_major = module.fault_registry_major;
    input.fault_registry_minor = module.fault_registry_minor;
    input.block_parameters = block_parameters;
    input.block_parameter_count = module.block_parameter_count;
    input.edge_arguments = edge_arguments;
    input.edge_argument_count = module.edge_argument_count;
    input.address_spaces = address_spaces;
    input.address_space_count = module.address_space_count;
    input.pointer_descriptors = pointer_descriptors;
    input.pointer_descriptor_count = module.pointer_descriptor_count;
    input.memory_accesses = memory_accesses;
    input.memory_access_count = module.memory_access_count;
    input.function_effects = function_effects;
    input.function_effect_count = module.function_effect_count;

    output = (uint8_t*)malloc(module_payload_length);
    if (!output) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cleanup;
    }
    if (oir_module_write(output, module_payload_length, &input, &output_length) !=
        OIR_STATUS_OK)
        goto cleanup;
    *out_payload = output;
    *out_payload_length = output_length;
    *out_collapsed_branch_count = collapsed;
    output = NULL;
    status = OIR_OPTIMIZER_PASS_CHANGED;

cleanup:
    free(output);
    free(types); free(functions); free(blocks); free(values);
    free(instructions); free(operands); free(new_operands);
    free(signatures); free(parameter_types); free(obligations);
    free(block_parameters); free(edge_arguments); free(address_spaces);
    free(pointer_descriptors); free(memory_accesses); free(function_effects);
    free(collapsed_branches);
    return status;
}


/* O1 candidate: local SSA value forwarding. IDs and instruction records remain
 * stable; only later VALUE references to an identity result are redirected. */
static uint32_t optimizer_forward_resolve(
    const uint32_t* aliases, uint32_t value_id, uint32_t value_count
) {
    uint32_t steps = 0u;
    while (value_id != 0u && value_id <= value_count &&
        aliases[value_id] != 0u && steps < value_count) {
        value_id = aliases[value_id];
        ++steps;
    }
    return steps < value_count ? value_id : 0u;
}

static int optimizer_forward_constant(
    const OirModuleView* module,
    const OirModuleInstruction* instructions,
    const OirModuleOperand* operands,
    const uint32_t* operand_owners,
    uint32_t value_id,
    uint32_t block_id,
    uint32_t before_instruction_id,
    uint32_t expected_type_id,
    uint64_t expected
) {
    OirModuleValue value;
    OirModuleInstruction definition;
    OirModuleType type;
    uint64_t maximum;
    if (value_id == 0u || value_id > module->value_count ||
        oir_module_get_value(module, value_id - 1u, &value) != OIR_STATUS_OK ||
        value.defining_instruction_id == 0u ||
        value.defining_instruction_id >= before_instruction_id ||
        value.defining_instruction_id > module->instruction_count) return 0;
    definition = instructions[value.defining_instruction_id - 1u];
    if (definition.block_id != block_id ||
        definition.opcode_id != OIR_OP_CONST_INT ||
        definition.result_value_id != value_id ||
        definition.operand_count != 1u ||
        value.type_id != expected_type_id ||
        operand_owners[definition.first_operand] != 1u ||
        operands[definition.first_operand].kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
        operands[definition.first_operand].immediate != expected ||
        oir_module_get_type(module, value.type_id - 1u, &type) != OIR_STATUS_OK ||
        !optimizer_unsigned_integer_type(&type, &maximum)) return 0;
    return 1;
}

OirOptimizerPassStatus oir_optimizer_forward_local_ssa_values(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_forwarded_use_count
) {
    OirModuleView module;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    uint32_t* operand_owners = NULL;
    uint32_t* aliases = NULL;
    uint32_t* alias_blocks = NULL;
    uint32_t* alias_instruction_ids = NULL;
    uint8_t* output = NULL;
    uint32_t i, j, expected_instruction = 0u, expected_operand = 0u;
    uint32_t forwarded = 0u;
    size_t operand_base;
    OirOptimizerPassStatus status = OIR_OPTIMIZER_PASS_INVALID_MODULE;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_forwarded_use_count) *out_forwarded_use_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_forwarded_use_count) return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.instruction_count == 0u || module.value_count == 0u ||
        module.operand_count == 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    /* Exclude auxiliary tables that can carry SSA references outside operands. */
    if (module.block_parameter_count != 0u ||
        module.edge_argument_count != 0u ||
        module.runtime_check_obligation_count != 0u ||
        module.runtime_check_payload_length != 0u ||
        module.memory_access_count != 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    instructions = (OirModuleInstruction*)calloc(module.instruction_count,
        sizeof(*instructions));
    operands = (OirModuleOperand*)calloc(module.operand_count, sizeof(*operands));
    operand_owners = (uint32_t*)calloc(module.operand_count,
        sizeof(*operand_owners));
    aliases = (uint32_t*)calloc((size_t)module.value_count + 1u,
        sizeof(*aliases));
    alias_blocks = (uint32_t*)calloc((size_t)module.value_count + 1u,
        sizeof(*alias_blocks));
    alias_instruction_ids = (uint32_t*)calloc(
        (size_t)module.value_count + 1u, sizeof(*alias_instruction_ids));
    if (!instructions || !operands || !operand_owners || !aliases ||
        !alias_blocks || !alias_instruction_ids) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto forward_cleanup;
    }

    for (i = 0u; i < module.instruction_count; ++i) {
        const OirOpcodeDescriptor* descriptor;
        uint32_t kinds[255];
        OirModuleInstruction instruction;
        if (oir_module_get_instruction(&module, i, &instruction) !=
            OIR_STATUS_OK) goto forward_cleanup;
        if (instruction.id != i + 1u ||
            instruction.first_operand != expected_operand ||
            instruction.first_operand > module.operand_count ||
            instruction.operand_count >
                module.operand_count - instruction.first_operand ||
            instruction.operand_count > 255u) goto forward_cleanup;
        descriptor = oir_opcode_lookup(instruction.opcode_id);
        if (!descriptor) { status = OIR_OPTIMIZER_PASS_NO_CHANGE; goto forward_cleanup; }
        instructions[i] = instruction;
        for (j = 0u; j < instruction.operand_count; ++j) {
            uint32_t index = instruction.first_operand + j;
            if (oir_module_get_operand(&module, index, &operands[index]) !=
                OIR_STATUS_OK) goto forward_cleanup;
            if (operand_owners[index] == UINT32_MAX) goto forward_cleanup;
            operand_owners[index]++;
            kinds[j] = operands[index].kind;
        }
        if (!oir_opcode_validate_shape(instruction.opcode_id, kinds,
            instruction.operand_count, instruction.result_value_id != 0u))
            goto forward_cleanup;
        expected_operand += instruction.operand_count;
    }
    if (expected_operand != module.operand_count) goto forward_cleanup;

    for (i = 0u; i < module.block_count; ++i) {
        OirModuleBlock block;
        if (oir_module_get_block(&module, i, &block) != OIR_STATUS_OK ||
            block.first_instruction != expected_instruction ||
            block.first_instruction > module.instruction_count ||
            block.instruction_count >
                module.instruction_count - block.first_instruction)
            goto forward_cleanup;
        for (j = 0u; j < block.instruction_count; ++j) {
            if (instructions[block.first_instruction + j].block_id != block.id)
                goto forward_cleanup;
        }
        expected_instruction += block.instruction_count;
    }
    if (expected_instruction != module.instruction_count)
        goto forward_cleanup;
    for (i = 0u; i < module.operand_count; ++i) {
        if (operand_owners[i] != 1u) goto forward_cleanup;
    }
    for (i = 0u; i < module.value_count; ++i) {
        OirModuleValue value;
        if (oir_module_get_value(&module, i, &value) != OIR_STATUS_OK ||
            value.id != i + 1u || value.defining_instruction_id == 0u ||
            value.defining_instruction_id > module.instruction_count ||
            instructions[value.defining_instruction_id - 1u].result_value_id !=
                value.id) goto forward_cleanup;
    }

    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        OirModuleValue result_value;
        OirModuleType result_type;
        uint32_t source_id = 0u;
        int eligible = 0;

        /* Resolve earlier aliases at each use. */
        for (j = 0u; j < instruction->operand_count; ++j) {
            uint32_t index = instruction->first_operand + j;
            OirModuleOperand* operand = &operands[index];
            if (operand->kind == OIR_OPERAND_VALUE) {
                uint32_t resolved = optimizer_forward_resolve(aliases,
                    operand->reference_id, module.value_count);
                if (operand->reference_id == 0u ||
                    operand->reference_id > module.value_count ||
                    resolved == 0u) goto forward_cleanup;
                if (resolved != operand->reference_id) {
                    uint32_t original = operand->reference_id;
                    if (alias_blocks[original] != instruction->block_id ||
                        instruction->id <= alias_instruction_ids[original]) {
                        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        goto forward_cleanup;
                    }
                    operand->reference_id = resolved;
                    ++forwarded;
                }
            }
        }

        if (instruction->result_value_id == 0u ||
            instruction->result_value_id > module.value_count ||
            instruction->operand_count != 2u ||
            (instruction->opcode_id != OIR_OP_BIT_AND &&
             instruction->opcode_id != OIR_OP_BIT_OR &&
             instruction->opcode_id != OIR_OP_BIT_XOR &&
             instruction->opcode_id != OIR_OP_ADD &&
             instruction->opcode_id != OIR_OP_MUL)) continue;

        {
            const OirOpcodeDescriptor* descriptor =
                oir_opcode_lookup(instruction->opcode_id);
            OirModuleOperand left = operands[instruction->first_operand];
            OirModuleOperand right = operands[instruction->first_operand + 1u];
            uint64_t maximum;
            if (!descriptor || (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
                (descriptor->flags & OIR_OPCODE_FLAG_MAY_TRAP) != 0u ||
                left.kind != OIR_OPERAND_VALUE ||
                right.kind != OIR_OPERAND_VALUE ||
                left.reference_id == 0u || right.reference_id == 0u ||
                left.reference_id > module.value_count ||
                right.reference_id > module.value_count ||
                oir_module_get_value(&module, instruction->result_value_id - 1u,
                    &result_value) != OIR_STATUS_OK ||
                oir_module_get_type(&module, result_value.type_id - 1u,
                    &result_type) != OIR_STATUS_OK ||
                !optimizer_unsigned_integer_type(&result_type, &maximum))
                continue;

            if ((instruction->opcode_id == OIR_OP_BIT_AND ||
                 instruction->opcode_id == OIR_OP_BIT_OR) &&
                left.reference_id == right.reference_id) {
                source_id = left.reference_id;
                eligible = 1;
            } else if (instruction->opcode_id == OIR_OP_BIT_XOR ||
                       instruction->opcode_id == OIR_OP_ADD) {
                if (optimizer_forward_constant(&module, instructions, operands,
                    operand_owners, left.reference_id, instruction->block_id,
                    instruction->id, result_value.type_id, 0u)) {
                    source_id = right.reference_id;
                    eligible = 1;
                } else if (optimizer_forward_constant(&module, instructions,
                    operands, operand_owners, right.reference_id,
                    instruction->block_id, instruction->id, result_value.type_id, 0u)) {
                    source_id = left.reference_id;
                    eligible = 1;
                }
            } else if (instruction->opcode_id == OIR_OP_MUL) {
                if (optimizer_forward_constant(&module, instructions, operands,
                    operand_owners, left.reference_id, instruction->block_id,
                    instruction->id, result_value.type_id, 1u)) {
                    source_id = right.reference_id;
                    eligible = 1;
                } else if (optimizer_forward_constant(&module, instructions,
                    operands, operand_owners, right.reference_id,
                    instruction->block_id, instruction->id, result_value.type_id, 1u)) {
                    source_id = left.reference_id;
                    eligible = 1;
                }
            }
        }

        if (eligible && source_id != 0u &&
            source_id != instruction->result_value_id) {
            OirModuleValue source_value;
            OirModuleInstruction source_definition;
            if (oir_module_get_value(&module, source_id - 1u,
                &source_value) != OIR_STATUS_OK ||
                source_value.type_id != result_value.type_id ||
                source_value.defining_instruction_id == 0u ||
                source_value.defining_instruction_id >= instruction->id ||
                source_value.defining_instruction_id > module.instruction_count)
                continue;
            source_definition = instructions[source_value.defining_instruction_id - 1u];
            if (source_definition.block_id != instruction->block_id ||
                source_definition.result_value_id != source_id) continue;
            aliases[instruction->result_value_id] = source_id;
            alias_blocks[instruction->result_value_id] = instruction->block_id;
            alias_instruction_ids[instruction->result_value_id] = instruction->id;
        }
    }

    /* Validate every rewritten use, including any malformed use that appeared
       before its definition in serialized instruction order. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* instruction = &instructions[i];
        for (j = 0u; j < instruction->operand_count; ++j) {
            OirModuleOperand original;
            uint32_t index = instruction->first_operand + j;
            if (oir_module_get_operand(&module, index, &original) != OIR_STATUS_OK)
                goto forward_cleanup;
            if (original.kind == OIR_OPERAND_VALUE &&
                optimizer_forward_resolve(aliases, original.reference_id,
                    module.value_count) != original.reference_id) {
                uint32_t alias_id = original.reference_id;
                while (alias_id != 0u && alias_id <= module.value_count &&
                    aliases[alias_id] != 0u) {
                    if (alias_blocks[alias_id] != instruction->block_id ||
                        instruction->id <= alias_instruction_ids[alias_id]) {
                        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        goto forward_cleanup;
                    }
                    alias_id = aliases[alias_id];
                }
            }
        }
    }

    if (forwarded == 0u) {
        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto forward_cleanup;
    }
    output = (uint8_t*)malloc(module_payload_length);
    if (!output) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto forward_cleanup;
    }
    memcpy(output, module_payload, module_payload_length);
    operand_base = (size_t)(module.operands - module_payload);
    for (i = 0u; i < module.operand_count; ++i) {
        OirModuleOperand original;
        if (oir_module_get_operand(&module, i, &original) != OIR_STATUS_OK)
            goto forward_cleanup;
        if (original.kind == OIR_OPERAND_VALUE) {
            uint32_t resolved = optimizer_forward_resolve(aliases,
                original.reference_id, module.value_count);
            if (resolved == 0u) goto forward_cleanup;
            if (resolved != original.reference_id) {
                optimizer_put_u32(output + operand_base +
                    (size_t)i * sizeof(OirModuleOperand) +
                    offsetof(OirModuleOperand, reference_id), resolved);
            }
        }
    }
    *out_payload = output;
    *out_payload_length = module_payload_length;
    *out_forwarded_use_count = forwarded;
    output = NULL;
    status = OIR_OPTIMIZER_PASS_CHANGED;

forward_cleanup:
    free(output);
    free(instructions);
    free(operands);
    free(operand_owners);
    free(aliases);
    free(alias_blocks);
    free(alias_instruction_ids);
    return status;
}


/*
 * Pass 6: conservative same-basic-block common-subexpression elimination.
 * The initial allow-list is intentionally limited to unsigned integer
 * BIT_AND/BIT_OR/BIT_XOR. IDs and definitions remain stable; only VALUE
 * operand references are redirected to an earlier equivalent result.
 */
OirOptimizerPassStatus oir_optimizer_eliminate_local_common_subexpressions(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_rewritten_use_count
) {
    OirModuleView module;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    uint32_t* operand_owners = NULL;
    uint32_t* replacements = NULL;
    uint8_t* output = NULL;
    uint32_t i, j, expected_instruction = 0u, expected_operand = 0u;
    uint32_t rewritten = 0u;
    size_t operand_base;
    OirOptimizerPassStatus status = OIR_OPTIMIZER_PASS_INVALID_MODULE;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_rewritten_use_count) *out_rewritten_use_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_rewritten_use_count) return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.instruction_count == 0u || module.value_count == 0u ||
        module.operand_count == 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    /* Until all non-operand SSA reference locations have a remap contract,
       modules containing them are deliberately left untouched. */
    if (module.block_parameter_count != 0u ||
        module.edge_argument_count != 0u ||
        module.runtime_check_obligation_count != 0u ||
        module.runtime_check_payload_length != 0u ||
        module.memory_access_count != 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    instructions = (OirModuleInstruction*)calloc(module.instruction_count,
        sizeof(*instructions));
    operands = (OirModuleOperand*)calloc(module.operand_count, sizeof(*operands));
    operand_owners = (uint32_t*)calloc(module.operand_count,
        sizeof(*operand_owners));
    replacements = (uint32_t*)calloc((size_t)module.value_count + 1u,
        sizeof(*replacements));
    if (!instructions || !operands || !operand_owners || !replacements) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cse_cleanup;
    }

    /* Require canonical, contiguous instruction and operand ownership. */
    for (i = 0u; i < module.instruction_count; ++i) {
        uint32_t kinds[255];
        const OirOpcodeDescriptor* descriptor;
        OirModuleInstruction instruction;
        if (oir_module_get_instruction(&module, i, &instruction) !=
            OIR_STATUS_OK) goto cse_cleanup;
        if (instruction.id != i + 1u || instruction.reserved != 0u ||
            instruction.first_operand != expected_operand ||
            instruction.first_operand > module.operand_count ||
            instruction.operand_count >
                module.operand_count - instruction.first_operand ||
            instruction.operand_count > 255u) goto cse_cleanup;
        descriptor = oir_opcode_lookup(instruction.opcode_id);
        if (!descriptor || descriptor->reserved != 0u) {
            status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            goto cse_cleanup;
        }
        instructions[i] = instruction;
        for (j = 0u; j < instruction.operand_count; ++j) {
            uint32_t index = instruction.first_operand + j;
            if (oir_module_get_operand(&module, index, &operands[index]) !=
                OIR_STATUS_OK) goto cse_cleanup;
            if (operand_owners[index] == UINT32_MAX) goto cse_cleanup;
            operand_owners[index]++;
            kinds[j] = operands[index].kind;
        }
        if (!oir_opcode_validate_shape(instruction.opcode_id, kinds,
            instruction.operand_count, instruction.result_value_id != 0u))
            goto cse_cleanup;
        expected_operand += instruction.operand_count;
    }
    if (expected_operand != module.operand_count) goto cse_cleanup;

    for (i = 0u; i < module.block_count; ++i) {
        OirModuleBlock block;
        if (oir_module_get_block(&module, i, &block) != OIR_STATUS_OK ||
            block.first_instruction != expected_instruction ||
            block.first_instruction > module.instruction_count ||
            block.instruction_count >
                module.instruction_count - block.first_instruction)
            goto cse_cleanup;
        for (j = 0u; j < block.instruction_count; ++j) {
            if (instructions[block.first_instruction + j].block_id != block.id)
                goto cse_cleanup;
        }
        expected_instruction += block.instruction_count;
    }
    if (expected_instruction != module.instruction_count) goto cse_cleanup;

    for (i = 0u; i < module.operand_count; ++i) {
        if (operand_owners[i] != 1u) goto cse_cleanup;
    }
    for (i = 0u; i < module.value_count; ++i) {
        OirModuleValue value;
        if (oir_module_get_value(&module, i, &value) != OIR_STATUS_OK ||
            value.id != i + 1u || value.type_id == 0u ||
            value.type_id > module.type_count ||
            value.defining_instruction_id == 0u ||
            value.defining_instruction_id > module.instruction_count ||
            instructions[value.defining_instruction_id - 1u].result_value_id !=
                value.id) goto cse_cleanup;
    }

    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* current = &instructions[i];
        OirModuleValue result_value;
        OirModuleType result_type;
        const OirOpcodeDescriptor* descriptor;
        uint32_t canonical_operands[2];
        int eligible = 0;

        /* Resolve prior local CSE aliases in this expression's operands. */
        for (j = 0u; j < current->operand_count; ++j) {
            OirModuleOperand* operand =
                &operands[current->first_operand + j];
            uint32_t ref;
            if (operand->kind != OIR_OPERAND_VALUE) continue;
            if (operand->reference_id == 0u ||
                operand->reference_id > module.value_count) goto cse_cleanup;
            ref = operand->reference_id;
            while (replacements[ref] != 0u) {
                ref = replacements[ref];
                if (ref == 0u || ref > module.value_count) goto cse_cleanup;
            }
            if (ref != operand->reference_id) ++rewritten;
            operand->reference_id = ref;
        }

        if (current->result_value_id == 0u ||
            current->result_value_id > module.value_count ||
            current->operand_count != 2u ||
            (current->opcode_id != OIR_OP_BIT_AND &&
             current->opcode_id != OIR_OP_BIT_OR &&
             current->opcode_id != OIR_OP_BIT_XOR)) continue;

        descriptor = oir_opcode_lookup(current->opcode_id);
        if (!descriptor || descriptor->flags != OIR_OPCODE_FLAG_PURE ||
            descriptor->min_operand_count != 2u ||
            descriptor->max_operand_count != 2u ||
            operands[current->first_operand].kind != OIR_OPERAND_VALUE ||
            operands[current->first_operand + 1u].kind != OIR_OPERAND_VALUE)
            continue;
        canonical_operands[0] =
            operands[current->first_operand].reference_id;
        canonical_operands[1] =
            operands[current->first_operand + 1u].reference_id;
        if (canonical_operands[0] == 0u ||
            canonical_operands[1] == 0u ||
            canonical_operands[0] > module.value_count ||
            canonical_operands[1] > module.value_count ||
            oir_module_get_value(&module, current->result_value_id - 1u,
                &result_value) != OIR_STATUS_OK ||
            oir_module_get_type(&module, result_value.type_id - 1u,
                &result_type) != OIR_STATUS_OK) continue;
        {
            uint64_t maximum;
            OirModuleValue left_value, right_value;
            if (!optimizer_unsigned_integer_type(&result_type, &maximum) ||
                oir_module_get_value(&module, canonical_operands[0] - 1u,
                    &left_value) != OIR_STATUS_OK ||
                oir_module_get_value(&module, canonical_operands[1] - 1u,
                    &right_value) != OIR_STATUS_OK ||
                left_value.type_id != result_value.type_id ||
                right_value.type_id != result_value.type_id) continue;
        }
        eligible = 1;
        if (!eligible) continue;

        /* Search only earlier instructions in this exact basic block. */
        for (j = 0u; j < i; ++j) {
            OirModuleInstruction* prior = &instructions[j];
            OirModuleValue prior_value;
            if (prior->block_id != current->block_id ||
                prior->opcode_id != current->opcode_id ||
                prior->result_value_id == 0u ||
                prior->operand_count != 2u) continue;
            if (operands[prior->first_operand].kind != OIR_OPERAND_VALUE ||
                operands[prior->first_operand + 1u].kind != OIR_OPERAND_VALUE)
                continue;
            if (operands[prior->first_operand].reference_id !=
                    canonical_operands[0] ||
                operands[prior->first_operand + 1u].reference_id !=
                    canonical_operands[1]) continue;
            if (oir_module_get_value(&module, prior->result_value_id - 1u,
                &prior_value) != OIR_STATUS_OK ||
                prior_value.type_id != result_value.type_id) continue;

            /* Every use must be after this definition in the same block.
               Uses outside the block disable the entire transformation. */
            {
                uint32_t use_instruction, use_operand;
                for (use_instruction = 0u;
                    use_instruction < module.instruction_count;
                    ++use_instruction) {
                    OirModuleInstruction* user =
                        &instructions[use_instruction];
                    for (use_operand = 0u;
                        use_operand < user->operand_count; ++use_operand) {
                        OirModuleOperand* use =
                            &operands[user->first_operand + use_operand];
                        if (use->kind == OIR_OPERAND_VALUE &&
                            use->reference_id == current->result_value_id) {
                            if (user->block_id != current->block_id ||
                                user->id <= current->id) {
                                status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                                goto cse_cleanup;
                            }
                        }
                    }
                }
            }
            replacements[current->result_value_id] = prior->result_value_id;
            break;
        }
    }

    /* Count and validate rewritten uses before allocating the output. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* user = &instructions[i];
        for (j = 0u; j < user->operand_count; ++j) {
            OirModuleOperand* operand = &operands[user->first_operand + j];
            if (operand->kind == OIR_OPERAND_VALUE) {
                uint32_t original = operand->reference_id;
                uint32_t resolved = original;
                while (resolved != 0u && resolved <= module.value_count &&
                    replacements[resolved] != 0u)
                    resolved = replacements[resolved];
                if (resolved == 0u || resolved > module.value_count)
                    goto cse_cleanup;
                if (resolved != original) {
                    uint32_t definition_id;
                    OirModuleValue value;
                    if (oir_module_get_value(&module, original - 1u,
                        &value) != OIR_STATUS_OK) goto cse_cleanup;
                    definition_id = value.defining_instruction_id;
                    if (definition_id == 0u ||
                        definition_id > module.instruction_count ||
                        instructions[definition_id - 1u].block_id !=
                            user->block_id ||
                        user->id <= definition_id) {
                        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        goto cse_cleanup;
                    }
                    ++rewritten;
                }
            }
        }
    }
    if (rewritten == 0u) {
        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto cse_cleanup;
    }

    output = (uint8_t*)malloc(module_payload_length);
    if (!output) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto cse_cleanup;
    }
    memcpy(output, module_payload, module_payload_length);
    operand_base = (size_t)(module.operands - module_payload);
    for (i = 0u; i < module.operand_count; ++i) {
        OirModuleOperand* operand = &operands[i];
        if (operand->kind == OIR_OPERAND_VALUE) {
            optimizer_put_u32(output + operand_base +
                (size_t)i * sizeof(OirModuleOperand) +
                offsetof(OirModuleOperand, reference_id),
                operand->reference_id);
        }
    }
    *out_payload = output;
    *out_payload_length = module_payload_length;
    *out_rewritten_use_count = rewritten;
    output = NULL;
    status = OIR_OPTIMIZER_PASS_CHANGED;

cse_cleanup:
    free(output);
    free(instructions);
    free(operands);
    free(operand_owners);
    free(replacements);
    return status;
}


static int optimizer_get_block_parameter_at(const OirModuleView* module,
    uint32_t block_id, uint32_t parameter_index,
    OirModuleBlockParameter* out_parameter) {
    uint32_t lo = 0u, hi;
    if (!module || !out_parameter || module->schema_minor < 5u) return 0;
    hi = module->block_parameter_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModuleBlockParameter parameter;
        if (oir_module_get_block_parameter(module, mid, &parameter) !=
            OIR_STATUS_OK) return 0;
        if (parameter.block_id < block_id ||
            (parameter.block_id == block_id &&
             parameter.parameter_index < parameter_index)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= module->block_parameter_count ||
        oir_module_get_block_parameter(module, lo, out_parameter) !=
            OIR_STATUS_OK) return 0;
    return out_parameter->block_id == block_id &&
        out_parameter->parameter_index == parameter_index;
}

static int optimizer_cfg_block_dominates(const OirCfgAnalysis* analysis,
    uint32_t dominator, uint32_t block) {
    uint32_t result = 0u;
    return oir_cfg_analysis_block_dominates(analysis, dominator, block,
        &result) == OIR_STATUS_OK && result != 0u;
}

static int optimizer_value_dominates_use(
    const OirCfgAnalysis* analysis,
    uint32_t definition_block,
    uint32_t definition_instruction,
    uint32_t use_block,
    uint32_t use_instruction
) {
    if (definition_block == 0u || use_block == 0u) return 0;
    if (definition_block == use_block)
        return definition_instruction == 0u ||
            definition_instruction < use_instruction;
    return optimizer_cfg_block_dominates(analysis, definition_block,
        use_block);
}

/* Pass 7: conservative block-parameter copy propagation. */
OirOptimizerPassStatus oir_optimizer_forward_block_parameter_aliases(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_forwarded_use_count
) {
    OirModuleView module;
    OirModuleInstruction* instructions = NULL;
    OirModuleOperand* operands = NULL;
    OirModuleBlockParameter* parameters = NULL;
    OirModuleEdgeArgument* edge_arguments = NULL;
    uint32_t* entry_blocks = NULL;
    uint32_t* incoming_edge_count = NULL;
    uint32_t* parameter_incoming_count = NULL;
    uint32_t* candidate_values = NULL;
    uint32_t* definition_block = NULL;
    uint32_t* definition_instruction = NULL;
    uint32_t* aliases = NULL;
    uint8_t* candidate_mismatch = NULL;
    uint8_t* invalid_alias = NULL;
    OirCfgAnalysis* cfg_analysis = NULL;
    uint8_t* output = NULL;
    uint32_t i, j, expected_operand = 0u, rewritten = 0u;
    size_t operand_base, edge_base;
    OirOptimizerPassStatus status = OIR_OPTIMIZER_PASS_INVALID_MODULE;

    if (out_payload) *out_payload = NULL;
    if (out_payload_length) *out_payload_length = module_payload_length;
    if (out_forwarded_use_count) *out_forwarded_use_count = 0u;
    if (!module_payload || !out_payload || !out_payload_length ||
        !out_forwarded_use_count)
        return OIR_OPTIMIZER_PASS_INVALID_ARGUMENT;
    if (oir_module_open(module_payload, module_payload_length, &module) !=
        OIR_STATUS_OK) return OIR_OPTIMIZER_PASS_INVALID_MODULE;
    if (module.schema_minor < 5u || module.block_parameter_count == 0u ||
        module.edge_argument_count == 0u || module.instruction_count == 0u ||
        module.value_count == 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

    /* These records contain independent value/instruction references whose
       proof/remap contracts are not part of this pass. */
    if (module.runtime_check_obligation_count != 0u ||
        module.runtime_check_payload_length != 0u ||
        module.memory_access_count != 0u) return OIR_OPTIMIZER_PASS_NO_CHANGE;

#define BP_ALLOC(name, count, type) do { \
    if ((count) != 0u) { \
        name = (type*)calloc((size_t)(count), sizeof(type)); \
        if (!(name)) { status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY; goto bp_cleanup; } \
    } \
} while (0)
    BP_ALLOC(instructions, module.instruction_count, OirModuleInstruction);
    BP_ALLOC(operands, module.operand_count, OirModuleOperand);
    BP_ALLOC(parameters, module.block_parameter_count, OirModuleBlockParameter);
    BP_ALLOC(edge_arguments, module.edge_argument_count, OirModuleEdgeArgument);
    BP_ALLOC(entry_blocks, module.function_count + 1u, uint32_t);
    BP_ALLOC(incoming_edge_count, module.block_count + 1u, uint32_t);
    BP_ALLOC(parameter_incoming_count, module.value_count + 1u, uint32_t);
    BP_ALLOC(candidate_values, module.value_count + 1u, uint32_t);
    BP_ALLOC(definition_block, module.value_count + 1u, uint32_t);
    BP_ALLOC(definition_instruction, module.value_count + 1u, uint32_t);
    BP_ALLOC(aliases, module.value_count + 1u, uint32_t);
    BP_ALLOC(candidate_mismatch, module.value_count + 1u, uint8_t);
    BP_ALLOC(invalid_alias, module.value_count + 1u, uint8_t);
#undef BP_ALLOC

    /* Canonical instruction/operand ranges are required before patching refs. */
    for (i = 0u; i < module.instruction_count; ++i) {
        uint32_t kinds[255];
        const OirOpcodeDescriptor* descriptor;
        if (oir_module_get_instruction(&module, i, &instructions[i]) !=
                OIR_STATUS_OK ||
            instructions[i].id != i + 1u ||
            instructions[i].reserved != 0u ||
            instructions[i].first_operand != expected_operand ||
            instructions[i].first_operand > module.operand_count ||
            instructions[i].operand_count >
                module.operand_count - instructions[i].first_operand ||
            instructions[i].operand_count > 255u) goto bp_cleanup;
        descriptor = oir_opcode_lookup(instructions[i].opcode_id);
        if (!descriptor || descriptor->reserved != 0u) {
            status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            goto bp_cleanup;
        }
        for (j = 0u; j < instructions[i].operand_count; ++j) {
            uint32_t index = instructions[i].first_operand + j;
            if (oir_module_get_operand(&module, index, &operands[index]) !=
                OIR_STATUS_OK) goto bp_cleanup;
            kinds[j] = operands[index].kind;
        }
        if (!oir_opcode_validate_shape(instructions[i].opcode_id, kinds,
                instructions[i].operand_count,
                instructions[i].result_value_id != 0u)) goto bp_cleanup;
        expected_operand += instructions[i].operand_count;
    }
    if (expected_operand != module.operand_count) goto bp_cleanup;

    for (i = 0u; i < module.block_parameter_count; ++i) {
        OirModuleValue value;
        if (oir_module_get_block_parameter(&module, i, &parameters[i]) !=
                OIR_STATUS_OK ||
            parameters[i].block_id == 0u ||
            parameters[i].block_id > module.block_count ||
            parameters[i].value_id == 0u ||
            parameters[i].value_id > module.value_count ||
            parameters[i].flags != 0u ||
            oir_module_get_value(&module, parameters[i].value_id - 1u,
                &value) != OIR_STATUS_OK ||
            value.id != parameters[i].value_id ||
            value.defining_instruction_id != 0u) goto bp_cleanup;
        if ((i == 0u && parameters[i].parameter_index != 0u) ||
            (i != 0u &&
             (parameters[i - 1u].block_id > parameters[i].block_id ||
              (parameters[i - 1u].block_id == parameters[i].block_id &&
               parameters[i].parameter_index !=
                   parameters[i - 1u].parameter_index + 1u) ||
              (parameters[i - 1u].block_id < parameters[i].block_id &&
               parameters[i].parameter_index != 0u)))) goto bp_cleanup;
    }
    for (i = 0u; i < module.function_count; ++i) {
        OirModuleFunction function;
        if (oir_module_get_function(&module, i, &function) != OIR_STATUS_OK ||
            function.id != i + 1u || function.entry_block_id == 0u ||
            function.entry_block_id > module.block_count) goto bp_cleanup;
        entry_blocks[function.id] = function.entry_block_id;
    }

    /* Build the count of incoming CFG edges (not unique predecessor blocks). */
    for (i = 0u; i < module.block_count; ++i) {
        OirModuleBlock block;
        OirModuleInstruction* terminator;
        uint32_t successor_count, successor;
        if (oir_module_get_block(&module, i, &block) != OIR_STATUS_OK ||
            block.id != i + 1u || block.function_id == 0u ||
            block.function_id > module.function_count ||
            block.instruction_count == 0u ||
            block.first_instruction > module.instruction_count ||
            block.instruction_count >
                module.instruction_count - block.first_instruction)
            goto bp_cleanup;
        terminator = &instructions[block.first_instruction +
            block.instruction_count - 1u];
        if (terminator->block_id != block.id) goto bp_cleanup;
        if (terminator->opcode_id == OIR_OP_BRANCH) successor_count = 1u;
        else if (terminator->opcode_id == OIR_OP_COND_BRANCH)
            successor_count = 2u;
        else successor_count = 0u;
        for (successor = 0u; successor < successor_count; ++successor) {
            uint32_t operand_index =
                terminator->opcode_id == OIR_OP_BRANCH ? 0u : successor + 1u;
            OirModuleOperand target_operand =
                operands[terminator->first_operand + operand_index];
            uint32_t target;
            if (target_operand.kind != OIR_OPERAND_BLOCK ||
                target_operand.reference_id == 0u ||
                target_operand.reference_id > module.block_count)
                goto bp_cleanup;
            target = target_operand.reference_id;
            if (incoming_edge_count[target] == UINT32_MAX) goto bp_cleanup;
            incoming_edge_count[target]++;
        }
    }

    /* Record exact incoming value agreement for every block parameter. */
    for (i = 0u; i < module.edge_argument_count; ++i) {
        OirModuleEdgeArgument* edge = &edge_arguments[i];
        OirModuleInstruction* terminator;
        OirModuleOperand target_operand;
        OirModuleBlockParameter parameter;
        OirModuleValue incoming, parameter_value;
        uint32_t operand_index, target;
        if (oir_module_get_edge_argument(&module, i, edge) != OIR_STATUS_OK ||
            edge->terminator_instruction_id == 0u ||
            edge->terminator_instruction_id > module.instruction_count)
            goto bp_cleanup;
        if (i != 0u) {
            OirModuleEdgeArgument* previous = &edge_arguments[i - 1u];
            if (previous->terminator_instruction_id >
                    edge->terminator_instruction_id ||
                (previous->terminator_instruction_id ==
                    edge->terminator_instruction_id &&
                 previous->successor_index > edge->successor_index) ||
                (previous->terminator_instruction_id ==
                    edge->terminator_instruction_id &&
                 previous->successor_index == edge->successor_index &&
                 edge->argument_index != previous->argument_index + 1u) ||
                (previous->terminator_instruction_id !=
                    edge->terminator_instruction_id &&
                 edge->argument_index != 0u) ||
                (previous->terminator_instruction_id ==
                    edge->terminator_instruction_id &&
                 previous->successor_index != edge->successor_index &&
                 edge->argument_index != 0u)) goto bp_cleanup;
        } else if (edge->argument_index != 0u) goto bp_cleanup;
        terminator = &instructions[edge->terminator_instruction_id - 1u];
        if (terminator->opcode_id == OIR_OP_BRANCH) {
            if (edge->successor_index != 0u) goto bp_cleanup;
            operand_index = 0u;
        } else if (terminator->opcode_id == OIR_OP_COND_BRANCH) {
            if (edge->successor_index > 1u) goto bp_cleanup;
            operand_index = edge->successor_index + 1u;
        } else goto bp_cleanup;
        target_operand = operands[terminator->first_operand + operand_index];
        if (target_operand.kind != OIR_OPERAND_BLOCK ||
            target_operand.reference_id == 0u ||
            target_operand.reference_id > module.block_count)
            goto bp_cleanup;
        target = target_operand.reference_id;
        if (!optimizer_get_block_parameter_at(&module, target,
                edge->argument_index, &parameter) ||
            edge->value_id == 0u || edge->value_id > module.value_count ||
            oir_module_get_value(&module, edge->value_id - 1u,
                &incoming) != OIR_STATUS_OK ||
            oir_module_get_value(&module, parameter.value_id - 1u,
                &parameter_value) != OIR_STATUS_OK ||
            incoming.type_id != parameter_value.type_id)
            goto bp_cleanup;
        if (parameter_incoming_count[parameter.value_id] == UINT32_MAX)
            goto bp_cleanup;
        parameter_incoming_count[parameter.value_id]++;
        if (candidate_values[parameter.value_id] == 0u)
            candidate_values[parameter.value_id] = edge->value_id;
        else if (candidate_values[parameter.value_id] != edge->value_id)
            candidate_mismatch[parameter.value_id] = 1u;
    }

    /* Resolve every SSA value's defining block, including block parameters. */
    for (i = 0u; i < module.value_count; ++i) {
        OirModuleValue value;
        if (oir_module_get_value(&module, i, &value) != OIR_STATUS_OK ||
            value.id != i + 1u || value.type_id == 0u ||
            value.type_id > module.type_count) goto bp_cleanup;
        if (value.defining_instruction_id != 0u) {
            OirModuleInstruction* definition;
            if (value.defining_instruction_id > module.instruction_count)
                goto bp_cleanup;
            definition = &instructions[value.defining_instruction_id - 1u];
            if (definition->result_value_id != value.id) goto bp_cleanup;
            definition_block[value.id] = definition->block_id;
            definition_instruction[value.id] = definition->id;
        } else {
            uint32_t p;
            for (p = 0u; p < module.block_parameter_count; ++p)
                if (parameters[p].value_id == value.id) break;
            if (p == module.block_parameter_count) goto bp_cleanup;
            definition_block[value.id] = parameters[p].block_id;
        }
    }

    {
        OirStatus analysis_status = oir_cfg_analysis_create_from_module(
            &module, &cfg_analysis);
        if (analysis_status == OIR_STATUS_OUT_OF_MEMORY) {
            status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
            goto bp_cleanup;
        }
        if (analysis_status != OIR_STATUS_OK) {
            status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            goto bp_cleanup;
        }
    }

    for (i = 0u; i < module.block_parameter_count; ++i) {
        OirModuleBlockParameter* parameter = &parameters[i];
        OirModuleValue parameter_value, source_value;
        uint32_t source_id = candidate_values[parameter->value_id];
        OirModuleBlock target_block;
        if (oir_module_get_value(&module, parameter->value_id - 1u,
                &parameter_value) != OIR_STATUS_OK ||
            oir_module_get_block(&module, parameter->block_id - 1u,
                &target_block) != OIR_STATUS_OK) goto bp_cleanup;
        if (entry_blocks[target_block.function_id] == parameter->block_id ||
            incoming_edge_count[parameter->block_id] == 0u ||
            parameter_incoming_count[parameter->value_id] !=
                incoming_edge_count[parameter->block_id] ||
            candidate_mismatch[parameter->value_id] ||
            source_id == 0u || source_id == parameter->value_id ||
            source_id > module.value_count ||
            oir_module_get_value(&module, source_id - 1u,
                &source_value) != OIR_STATUS_OK ||
            source_value.type_id != parameter_value.type_id ||
            definition_block[source_id] == parameter->block_id ||
            !optimizer_cfg_block_dominates(cfg_analysis,
                definition_block[source_id], parameter->block_id))
            continue;
        aliases[parameter->value_id] = source_id;
    }

    /* Do not build alias chains in this first increment. This keeps the pass
       deterministic and idempotent without needing alias-cycle recovery. */
    for (i = 1u; i <= module.value_count; ++i)
        if (aliases[i] != 0u && aliases[aliases[i]] != 0u)
            aliases[i] = 0u;

    /* The chosen source must dominate every rewritten instruction and edge use. */
    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* user = &instructions[i];
        for (j = 0u; j < user->operand_count; ++j) {
            OirModuleOperand* operand =
                &operands[user->first_operand + j];
            uint32_t alias, source;
            if (operand->kind != OIR_OPERAND_VALUE ||
                operand->reference_id == 0u ||
                operand->reference_id > module.value_count) continue;
            alias = operand->reference_id;
            source = aliases[alias];
            if (source != 0u &&
                !optimizer_value_dominates_use(cfg_analysis,
                    definition_block[source], definition_instruction[source],
                    user->block_id, user->id))
                invalid_alias[alias] = 1u;
        }
    }
    for (i = 0u; i < module.edge_argument_count; ++i) {
        OirModuleEdgeArgument* edge = &edge_arguments[i];
        OirModuleInstruction* terminator =
            &instructions[edge->terminator_instruction_id - 1u];
        uint32_t alias = edge->value_id;
        uint32_t source = alias <= module.value_count ? aliases[alias] : 0u;
        if (source != 0u &&
            !optimizer_value_dominates_use(cfg_analysis,
                definition_block[source], definition_instruction[source],
                terminator->block_id, terminator->id))
            invalid_alias[alias] = 1u;
    }
    for (i = 1u; i <= module.value_count; ++i)
        if (invalid_alias[i]) aliases[i] = 0u;

    for (i = 0u; i < module.instruction_count; ++i) {
        OirModuleInstruction* user = &instructions[i];
        for (j = 0u; j < user->operand_count; ++j) {
            OirModuleOperand* operand =
                &operands[user->first_operand + j];
            if (operand->kind == OIR_OPERAND_VALUE &&
                operand->reference_id != 0u &&
                operand->reference_id <= module.value_count &&
                aliases[operand->reference_id] != 0u)
                ++rewritten;
        }
    }
    for (i = 0u; i < module.edge_argument_count; ++i)
        if (edge_arguments[i].value_id != 0u &&
            edge_arguments[i].value_id <= module.value_count &&
            aliases[edge_arguments[i].value_id] != 0u) ++rewritten;
    if (rewritten == 0u) {
        status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        goto bp_cleanup;
    }

    output = (uint8_t*)malloc(module_payload_length);
    if (!output) {
        status = OIR_OPTIMIZER_PASS_OUT_OF_MEMORY;
        goto bp_cleanup;
    }
    memcpy(output, module_payload, module_payload_length);
    operand_base = (size_t)(module.operands - module_payload);
    edge_base = (size_t)(module.edge_arguments - module_payload);
    for (i = 0u; i < module.operand_count; ++i) {
        if (operands[i].kind == OIR_OPERAND_VALUE &&
            operands[i].reference_id != 0u &&
            operands[i].reference_id <= module.value_count &&
            aliases[operands[i].reference_id] != 0u) {
            optimizer_put_u32(output + operand_base +
                (size_t)i * sizeof(OirModuleOperand) +
                offsetof(OirModuleOperand, reference_id),
                aliases[operands[i].reference_id]);
        }
    }
    for (i = 0u; i < module.edge_argument_count; ++i) {
        if (edge_arguments[i].value_id != 0u &&
            edge_arguments[i].value_id <= module.value_count &&
            aliases[edge_arguments[i].value_id] != 0u) {
            optimizer_put_u32(output + edge_base +
                (size_t)i * sizeof(OirModuleEdgeArgument) +
                offsetof(OirModuleEdgeArgument, value_id),
                aliases[edge_arguments[i].value_id]);
        }
    }
    *out_payload = output;
    *out_payload_length = module_payload_length;
    *out_forwarded_use_count = rewritten;
    output = NULL;
    status = OIR_OPTIMIZER_PASS_CHANGED;

bp_cleanup:
    free(output);
    free(instructions);
    free(operands);
    free(parameters);
    free(edge_arguments);
    free(entry_blocks);
    free(incoming_edge_count);
    free(parameter_incoming_count);
    free(candidate_values);
    free(definition_block);
    free(definition_instruction);
    free(aliases);
    free(candidate_mismatch);
    free(invalid_alias);
    oir_cfg_analysis_destroy(cfg_analysis);
    return status;
}
