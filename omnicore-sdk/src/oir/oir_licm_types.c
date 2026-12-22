#include "oir_licm_types.h"

#include "oir_module_opcode.h"

static int licm_get_instruction(const OirModuleView* module,
    uint32_t id, OirModuleInstruction* out) {
    uint32_t i, matches = 0u;
    OirModuleInstruction found;
    for (i = 0u; i < module->instruction_count; ++i) {
        OirModuleInstruction item;
        if (oir_module_get_instruction(module, i, &item) != OIR_STATUS_OK)
            return 0;
        if (item.id == id) { found = item; ++matches; }
    }
    if (matches != 1u) return 0;
    *out = found;
    return 1;
}

static int licm_get_value_type(const OirModuleView* module,
    uint32_t value_id, OirModuleValue* out_value, OirModuleType* out_type) {
    if (!value_id || value_id > module->value_count ||
        oir_module_get_value(module, value_id - 1u, out_value) != OIR_STATUS_OK ||
        out_value->id != value_id || !out_value->type_id ||
        out_value->type_id > module->type_count ||
        oir_module_get_type(module, out_value->type_id - 1u, out_type) !=
            OIR_STATUS_OK || out_type->id != out_value->type_id)
        return 0;
    return 1;
}

static int licm_numeric_scalar(const OirModuleType* type) {
    if (!type) return 0;
    if (type->kind == OIR_MODULE_TYPE_INTEGER)
        return (type->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
            OIR_MODULE_TYPE_FLAG_RUNE)) == 0u &&
            (type->bit_width == 8u || type->bit_width == 16u ||
             type->bit_width == 32u || type->bit_width == 64u ||
             type->bit_width == 128u);
    if (type->kind == OIR_MODULE_TYPE_FLOAT)
        return type->bit_width == 32u || type->bit_width == 64u ||
            type->bit_width == 128u;
    return 0;
}

static int licm_bitwise_scalar(const OirModuleType* type) {
    if (!type) return 0;
    if (type->kind == OIR_MODULE_TYPE_INTEGER)
        return (type->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
            OIR_MODULE_TYPE_FLAG_RUNE)) == 0u &&
            (type->bit_width == 8u || type->bit_width == 16u ||
             type->bit_width == 32u || type->bit_width == 64u ||
             type->bit_width == 128u);
    return (type->kind == OIR_MODULE_TYPE_BIT && type->bit_width == 1u) ||
        (type->kind == OIR_MODULE_TYPE_BYTE && type->bit_width == 8u);
}

static int licm_operand_value_type(const OirModuleView* module,
    const OirModuleInstruction* instruction, uint32_t ordinal,
    OirModuleValue* out_value, OirModuleType* out_type) {
    OirModuleOperand operand;
    if (ordinal >= instruction->operand_count ||
        instruction->first_operand > module->operand_count ||
        instruction->operand_count >
            module->operand_count - instruction->first_operand ||
        oir_module_get_operand(module,
            instruction->first_operand + ordinal, &operand) != OIR_STATUS_OK ||
        operand.kind != OIR_OPERAND_VALUE)
        return 0;
    return licm_get_value_type(module, operand.reference_id,
        out_value, out_type);
}

OirStatus oir_licm_instruction_has_safe_types(
    const OirModuleView* module,
    uint32_t instruction_id,
    uint32_t* out_eligible
) {
    OirModuleInstruction instruction;
    OirModuleValue result_value, a_value, b_value;
    OirModuleType result_type, a_type, b_type;
    uint32_t i;

    if (out_eligible) *out_eligible = 0u;
    if (!module || !out_eligible || instruction_id == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (!licm_get_instruction(module, instruction_id, &instruction) ||
        !instruction.result_value_id ||
        !licm_get_value_type(module, instruction.result_value_id,
            &result_value, &result_type) ||
        result_value.defining_instruction_id != instruction.id)
        return OIR_STATUS_OK;

    switch (instruction.opcode_id) {
    case OIR_OP_CONST_INT:
    case OIR_OP_CONST_FLOAT:
    case OIR_OP_CONST_BOOL: {
        OirModuleOperand immediate;
        if (instruction.operand_count != 1u ||
            instruction.first_operand >= module->operand_count ||
            oir_module_get_operand(module, instruction.first_operand,
                &immediate) != OIR_STATUS_OK)
            return OIR_STATUS_OK;
        if (instruction.opcode_id == OIR_OP_CONST_INT) {
            if (result_type.kind != OIR_MODULE_TYPE_INTEGER ||
                immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
                return OIR_STATUS_OK;
            if ((result_type.flags & OIR_MODULE_TYPE_FLAG_CHAR) != 0u &&
                immediate.immediate > 255u) return OIR_STATUS_OK;
            if ((result_type.flags & OIR_MODULE_TYPE_FLAG_RUNE) != 0u &&
                (immediate.immediate > 0x10FFFFu ||
                 (immediate.immediate >= 0xD800u &&
                  immediate.immediate <= 0xDFFFu))) return OIR_STATUS_OK;
        } else if (instruction.opcode_id == OIR_OP_CONST_FLOAT) {
            if (result_type.kind != OIR_MODULE_TYPE_FLOAT ||
                immediate.kind != OIR_OPERAND_FLOAT_IMMEDIATE)
                return OIR_STATUS_OK;
        } else if (result_type.kind != OIR_MODULE_TYPE_BOOLEAN ||
            result_type.bit_width != 1u ||
            immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
            immediate.immediate > 1u) return OIR_STATUS_OK;
        *out_eligible = 1u;
        return OIR_STATUS_OK;
    }
    case OIR_OP_ADD:
    case OIR_OP_SUB:
    case OIR_OP_MUL:
        if (instruction.operand_count != 2u ||
            !licm_numeric_scalar(&result_type) ||
            !licm_operand_value_type(module, &instruction, 0u,
                &a_value, &a_type) ||
            !licm_operand_value_type(module, &instruction, 1u,
                &b_value, &b_type) ||
            a_value.type_id != result_value.type_id ||
            b_value.type_id != result_value.type_id)
            return OIR_STATUS_OK;
        break;
    case OIR_OP_NEG:
        if (instruction.operand_count != 1u ||
            !licm_numeric_scalar(&result_type) ||
            !licm_operand_value_type(module, &instruction, 0u,
                &a_value, &a_type) ||
            a_value.type_id != result_value.type_id)
            return OIR_STATUS_OK;
        break;
    case OIR_OP_BIT_AND:
    case OIR_OP_BIT_OR:
    case OIR_OP_BIT_XOR:
        if (instruction.operand_count != 2u ||
            !licm_bitwise_scalar(&result_type) ||
            !licm_operand_value_type(module, &instruction, 0u,
                &a_value, &a_type) ||
            !licm_operand_value_type(module, &instruction, 1u,
                &b_value, &b_type) ||
            a_value.type_id != result_value.type_id ||
            b_value.type_id != result_value.type_id)
            return OIR_STATUS_OK;
        break;
    case OIR_OP_BIT_NOT:
        if (instruction.operand_count != 1u ||
            !licm_bitwise_scalar(&result_type) ||
            !licm_operand_value_type(module, &instruction, 0u,
                &a_value, &a_type) ||
            a_value.type_id != result_value.type_id)
            return OIR_STATUS_OK;
        break;
    case OIR_OP_CMP_EQ:
    case OIR_OP_CMP_NE:
    case OIR_OP_CMP_LT:
    case OIR_OP_CMP_LE:
    case OIR_OP_CMP_GT:
    case OIR_OP_CMP_GE:
        if (instruction.operand_count != 2u ||
            result_type.kind != OIR_MODULE_TYPE_BOOLEAN ||
            result_type.bit_width != 1u ||
            !licm_operand_value_type(module, &instruction, 0u,
                &a_value, &a_type) ||
            !licm_operand_value_type(module, &instruction, 1u,
                &b_value, &b_type) ||
            a_value.type_id != b_value.type_id)
            return OIR_STATUS_OK;
        if (instruction.opcode_id == OIR_OP_CMP_EQ ||
            instruction.opcode_id == OIR_OP_CMP_NE) {
            if (!licm_numeric_scalar(&a_type) &&
                a_type.kind != OIR_MODULE_TYPE_BOOLEAN &&
                !licm_bitwise_scalar(&a_type))
                return OIR_STATUS_OK;
        } else if (!licm_numeric_scalar(&a_type)) return OIR_STATUS_OK;
        break;
    default:
        return OIR_STATUS_OK;
    }

    /* Keep the implementation warning-clean and explicitly document that
       every accepted operand has been resolved through the canonical table. */
    for (i = 0u; i < 0u; ++i) { /* no-op */ }
    *out_eligible = 1u;
    return OIR_STATUS_OK;
}
