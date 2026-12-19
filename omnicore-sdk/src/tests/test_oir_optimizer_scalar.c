#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_optimizer_scalar.h"
#include "oir_module.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_integer_fixture(
    uint8_t* output,
    size_t capacity,
    uint16_t width,
    uint32_t type_flags,
    uint16_t opcode,
    uint64_t left,
    uint64_t right,
    size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, width, type_flags },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, opcode, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, left },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, right },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int build_absorbing_identity_fixture(
    uint8_t* output,
    size_t capacity,
    uint16_t opcode,
    uint64_t known_value,
    size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u },
        { 4u, 1u, 4u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CAST, 0u, 2u, 1u, 2u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 3u, 1u },
        { 4u, 1u, opcode, 0u, 4u, 4u, 2u },
        { 5u, 1u, OIR_OP_RETURN, 0u, 0u, 6u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 2u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_TYPE, 1u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, known_value },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 6u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void assert_absorbing_fold(
    uint16_t opcode,
    uint64_t known_value,
    uint64_t expected
) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleInstruction preserved_definition;
    OirModuleOperand immediate;

    assert(build_absorbing_identity_fixture(input, sizeof(input), opcode,
        known_value, &input_length));
    /* Constant folding must not consume one-constant algebraic identities. */
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL);
    assert(output_length == input_length);
    assert(folded_count == 0u);
    assert(oir_optimizer_simplify_unsigned_integer_identities(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL);
    assert(folded_count == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 1u, &preserved_definition) == OIR_STATUS_OK);
    assert(preserved_definition.opcode_id == OIR_OP_CAST);
    assert(oir_module_get_instruction(&view, 3u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_INT);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.immediate == expected);
    free(output);
}

static int build_same_value_fixture(uint8_t* output, size_t capacity,
    uint16_t opcode, uint32_t integer_flags, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, integer_flags },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 3u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, opcode, 0u, 2u, 1u, 2u },
        { 3u, 1u, OIR_OP_RETURN, 0u, 0u, 3u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 17u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 2u;
    input.instructions = instructions; input.instruction_count = 3u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) == OIR_STATUS_OK;
}

static void assert_same_value_identity(uint16_t opcode, uint32_t integer_flags) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t simplified = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;
    assert(build_same_value_fixture(input, sizeof(input), opcode, integer_flags, &input_length));
    assert(oir_optimizer_simplify_unsigned_integer_identities(input,
        input_length, &output, &output_length, &simplified) ==
        OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && simplified == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 1u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_INT);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.immediate == 0u);
    free(output);
}

static int build_unary_fixture(
    uint8_t* output,
    size_t capacity,
    uint16_t opcode,
    uint64_t immediate_value,
    size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 3u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, opcode, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_RETURN, 0u, 0u, 2u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, immediate_value },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 2u;
    input.instructions = instructions; input.instruction_count = 3u;
    input.operands = operands; input.operand_count = 2u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void assert_unary_fold(uint16_t opcode, uint64_t input_value,
    uint64_t expected) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;
    assert(build_unary_fixture(input, sizeof(input), opcode, input_value,
        &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL);
    assert(folded_count == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 1u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_INT);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.immediate == expected);
    free(output);
}

static int build_comparison_fixture(
    uint8_t* output,
    size_t capacity,
    uint16_t opcode,
    uint64_t left,
    uint64_t right,
    size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u },
        { 3u, 2u, 3u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, opcode, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, left },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, right },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int build_same_value_comparison_fixture(
    uint8_t* output, size_t capacity, uint16_t opcode,
    uint32_t integer_flags, size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, integer_flags },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 3u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 2u, 2u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, opcode, 0u, 2u, 1u, 2u },
        { 3u, 1u, OIR_OP_RETURN, 0u, 0u, 3u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 17u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 2u;
    input.instructions = instructions; input.instruction_count = 3u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void assert_same_value_comparison(uint16_t opcode,
    uint32_t integer_flags, uint64_t expected) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;
    assert(build_same_value_comparison_fixture(input, sizeof(input), opcode,
        integer_flags, &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && folded_count == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 1u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_BOOL);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.immediate == expected);
    free(output);
}

static void assert_comparison_fold(
    uint16_t opcode,
    uint64_t left,
    uint64_t right,
    uint64_t expected
) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;

    assert(build_comparison_fixture(input, sizeof(input), opcode,
        left, right, &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL);
    assert(folded_count == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 2u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_BOOL);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.immediate == expected);
    free(output);
}

static void assert_folded(
    uint16_t opcode,
    uint16_t width,
    uint64_t left,
    uint64_t right,
    uint64_t expected
) {
    uint8_t input[1024], *output = NULL;
    uint8_t original[1024];
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;

    assert(build_integer_fixture(input, sizeof(input), width, 0u, opcode,
        left, right, &input_length));
    memcpy(original, input, input_length);
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL);
    assert(folded_count == 1u);
    assert(output_length + 16u == input_length);
    assert(memcmp(input, original, input_length) == 0);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(view.operand_count == 3u);
    assert(oir_module_get_instruction(&view, 2u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_INT);
    assert(instruction.result_value_id == 3u);
    assert(instruction.operand_count == 1u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
    assert(immediate.reference_id == 0u);
    assert(immediate.immediate == expected);
    free(output);
}

static void assert_not_folded(
    uint16_t opcode,
    uint16_t width,
    uint32_t type_flags,
    uint64_t left,
    uint64_t right
) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 99u;
    assert(build_integer_fixture(input, sizeof(input), width, type_flags,
        opcode, left, right, &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) ==
        OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL);
    assert(output_length == input_length);
    assert(folded_count == 0u);
}


static int build_dce_fixture(uint8_t* output, size_t capacity,
    size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u },
        { 4u, 1u, 4u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_BIT_XOR, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_DIV, 0u, 4u, 4u, 2u },
        { 5u, 1u, OIR_OP_RETURN, 0u, 0u, 6u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 7u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static int build_shift_fixture(uint8_t* output, size_t capacity,
    uint16_t opcode, uint32_t count_type_flags, uint64_t left,
    uint64_t count, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 8u, count_type_flags },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 1u, 3u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, opcode, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, left },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, count },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 5u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void assert_shift_fold(uint16_t opcode, uint64_t left,
    uint64_t count, uint64_t expected) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 0u;
    OirModuleView view;
    OirModuleInstruction instruction;
    OirModuleOperand immediate;
    assert(build_shift_fixture(input, sizeof(input), opcode, 0u, left,
        count, &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && folded_count == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 2u, &instruction) == OIR_STATUS_OK);
    assert(instruction.opcode_id == OIR_OP_CONST_INT);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &immediate) == OIR_STATUS_OK);
    assert(immediate.immediate == expected);
    free(output);
}

static void assert_signed_shift_count_not_folded(uint16_t opcode) {
    uint8_t input[1024], *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t folded_count = 99u;
    assert(build_shift_fixture(input, sizeof(input), opcode,
        OIR_MODULE_TYPE_FLAG_SIGNED, 0x80000001u, UINT8_MAX,
        &input_length));
    assert(oir_optimizer_fold_unsigned_integer_constants(input, input_length,
        &output, &output_length, &folded_count) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && output_length == input_length && folded_count == 0u);
}

static void test_dead_pure_value_elimination(void) {
    uint8_t input[1024];
    uint8_t* output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t removed = 0u;
    OirModuleView view;
    OirModuleBlock block;
    OirModuleInstruction instruction;
    OirModuleValue value;
    OirModuleOperand operand;

    assert(build_dce_fixture(input, sizeof(input), &input_length));
    assert(oir_optimizer_eliminate_dead_pure_values(input, input_length,
        &output, &output_length, &removed) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL);
    assert(removed == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(view.instruction_count == 4u);
    assert(view.value_count == 3u);
    assert(view.operand_count == 5u);
    assert(oir_module_get_block(&view, 0u, &block) == OIR_STATUS_OK);
    assert(block.first_instruction == 0u);
    assert(block.instruction_count == 4u);
    assert(oir_module_get_instruction(&view, 0u, &instruction) == OIR_STATUS_OK);
    assert(instruction.id == 1u && instruction.opcode_id == OIR_OP_CONST_INT);
    assert(instruction.result_value_id == 1u);
    assert(oir_module_get_value(&view, 0u, &value) == OIR_STATUS_OK);
    assert(value.id == 1u && value.defining_instruction_id == 1u);
    assert(oir_module_get_instruction(&view, 2u, &instruction) == OIR_STATUS_OK);
    assert(instruction.id == 3u && instruction.opcode_id == OIR_OP_DIV);
    assert(instruction.result_value_id == 3u);
    assert(oir_module_get_instruction(&view, 3u, &instruction) == OIR_STATUS_OK);
    assert(instruction.id == 4u && instruction.opcode_id == OIR_OP_RETURN);
    assert(instruction.first_operand == 4u);
    assert(oir_module_get_operand(&view, instruction.first_operand,
        &operand) == OIR_STATUS_OK);
    assert(operand.kind == OIR_OPERAND_VALUE && operand.reference_id == 1u);
    {
        uint8_t* second_output = NULL;
        size_t second_length = 0u;
        uint32_t second_removed = 99u;
        assert(oir_optimizer_eliminate_dead_pure_values(output, output_length,
            &second_output, &second_length, &second_removed) ==
            OIR_OPTIMIZER_PASS_NO_CHANGE);
        assert(second_output == NULL);
        assert(second_length == output_length);
        assert(second_removed == 0u);
    }
    free(output);
}


static void test_local_cfg_cleanup_same_destination(void) {
    const uint8_t name[] = { 'm' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u },
        { 2u, 1u, 2u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u }
    };
    OirModuleInput input;
    uint8_t payload[512];
    size_t payload_length = 0u, output_length = 0u;
    uint8_t* output = NULL;
    uint32_t collapsed = 0u;
    OirModuleView view;
    OirModuleInstruction branch;
    OirModuleOperand target;
    OirModuleOperand different_operands[4];

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 2u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 3u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);

    assert(oir_optimizer_cleanup_local_cfg(payload, payload_length,
        &output, &output_length, &collapsed) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && collapsed == 1u);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(view.instruction_count == 3u);
    assert(view.operand_count == 2u);
    assert(oir_module_get_instruction(&view, 1u, &branch) == OIR_STATUS_OK);
    assert(branch.id == 2u && branch.opcode_id == OIR_OP_BRANCH);
    assert(branch.first_operand == 1u && branch.operand_count == 1u);
    assert(oir_module_get_operand(&view, branch.first_operand, &target) ==
        OIR_STATUS_OK);
    assert(target.kind == OIR_OPERAND_BLOCK && target.reference_id == 2u);
    {
        uint8_t* second_output = NULL;
        size_t second_length = 0u;
        uint32_t second_collapsed = 99u;
        assert(oir_optimizer_cleanup_local_cfg(output, output_length,
            &second_output, &second_length, &second_collapsed) ==
            OIR_OPTIMIZER_PASS_NO_CHANGE);
        assert(second_output == NULL && second_collapsed == 0u);
        assert(second_length == output_length);
    }
    free(output);

    /* A non-canonical boolean immediate is not a known branch condition. */
    memcpy(different_operands, operands, sizeof(operands));
    different_operands[0].immediate = 2u;
    different_operands[3].reference_id = 1u;
    input.operands = different_operands;
    assert(oir_module_write(payload, sizeof(payload), &input,
        &payload_length) == OIR_STATUS_OK);
    output = NULL;
    collapsed = 99u;
    assert(oir_optimizer_cleanup_local_cfg(payload, payload_length,
        &output, &output_length, &collapsed) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && collapsed == 0u);
}



static int build_local_forward_fixture(uint8_t* output, size_t capacity,
    size_t* out_length, uint32_t integer_flags) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, integer_flags },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 9u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }, { 4u, 1u, 4u, 0u },
        { 5u, 1u, 5u, 0u }, { 6u, 1u, 6u, 0u },
        { 7u, 1u, 7u, 0u }, { 8u, 1u, 8u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_ADD, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_CONST_INT, 0u, 4u, 4u, 1u },
        { 5u, 1u, OIR_OP_MUL, 0u, 5u, 5u, 2u },
        { 6u, 1u, OIR_OP_BIT_AND, 0u, 6u, 7u, 2u },
        { 7u, 1u, OIR_OP_BIT_OR, 0u, 7u, 9u, 2u },
        { 8u, 1u, OIR_OP_BIT_XOR, 0u, 8u, 11u, 2u },
        { 9u, 1u, OIR_OP_RETURN, 0u, 0u, 13u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 9u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u },
        { OIR_OPERAND_VALUE, 7u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 8u, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 8u;
    input.instructions = instructions; input.instruction_count = 9u;
    input.operands = operands; input.operand_count = 14u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void test_local_ssa_value_forwarding(void) {
    uint8_t input[1024], original[1024];
    uint8_t* output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t forwarded = 0u;
    OirModuleView view;
    OirModuleOperand operand;
    uint32_t i;

    assert(build_local_forward_fixture(input, sizeof(input), &input_length, 0u));
    memcpy(original, input, input_length);
    assert(oir_optimizer_forward_local_ssa_values(input, input_length,
        &output, &output_length, &forwarded) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && output_length == input_length);
    assert(forwarded == 7u);
    assert(memcmp(input, original, input_length) == 0);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(view.instruction_count == 9u && view.value_count == 8u);
    {
        static const uint32_t forwarded_operands[] = {
            5u, 7u, 8u, 9u, 10u, 11u, 13u
        };
        for (i = 0u; i < sizeof(forwarded_operands) /
                sizeof(forwarded_operands[0]); ++i) {
            assert(oir_module_get_operand(&view, forwarded_operands[i],
                &operand) == OIR_STATUS_OK);
            assert(operand.kind == OIR_OPERAND_VALUE &&
                operand.reference_id == 1u);
        }
        assert(oir_module_get_operand(&view, 6u, &operand) == OIR_STATUS_OK);
        assert(operand.reference_id == 4u);
        assert(oir_module_get_operand(&view, 12u, &operand) == OIR_STATUS_OK);
        assert(operand.reference_id == 2u);
    }
    {
        uint8_t* second = NULL;
        size_t second_length = 0u;
        uint32_t second_forwarded = 99u;
        assert(oir_optimizer_forward_local_ssa_values(output, output_length,
            &second, &second_length, &second_forwarded) ==
            OIR_OPTIMIZER_PASS_NO_CHANGE);
        assert(second == NULL && second_length == output_length);
        assert(second_forwarded == 0u);
    }
    free(output);

    /* Signed arithmetic identities are intentionally outside this pass. */
    output = NULL;
    forwarded = 99u;
    assert(build_local_forward_fixture(input, sizeof(input), &input_length,
        OIR_MODULE_TYPE_FLAG_SIGNED));
    assert(oir_optimizer_forward_local_ssa_values(input, input_length,
        &output, &output_length, &forwarded) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && forwarded == 0u);
}

static int build_block_parameter_alias_fixture(uint8_t* output,
    size_t capacity, size_t* out_length, int mismatch) {
    static const uint8_t name[] = { 'm', 'a', 'i', 'n' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 4u, 3u, 1u }
    };
    const OirModuleBlock blocks_positive[] = {
        { 1u, 1u, 0u, 3u },
        { 2u, 1u, 3u, 1u },
        { 3u, 1u, 4u, 1u },
        { 4u, 1u, 5u, 1u }
    };
    const OirModuleBlock blocks_mismatch[] = {
        { 1u, 1u, 0u, 3u },
        { 2u, 1u, 3u, 1u },
        { 3u, 1u, 4u, 2u },
        { 4u, 1u, 6u, 1u }
    };
    const OirModuleValue values_positive[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 1u, 0u, 0u }
    };
    const OirModuleValue values_mismatch[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 1u, 0u, 0u },
        { 4u, 1u, 5u, 0u }
    };
    const OirModuleInstruction instructions_positive[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_BOOL, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 2u, 3u },
        { 4u, 2u, OIR_OP_BRANCH, 0u, 0u, 5u, 1u },
        { 5u, 3u, OIR_OP_BRANCH, 0u, 0u, 6u, 1u },
        { 6u, 4u, OIR_OP_RETURN, 0u, 0u, 7u, 1u }
    };
    const OirModuleInstruction instructions_mismatch[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_BOOL, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 2u, 3u },
        { 4u, 2u, OIR_OP_BRANCH, 0u, 0u, 5u, 1u },
        { 5u, 3u, OIR_OP_CONST_INT, 0u, 4u, 6u, 1u },
        { 6u, 3u, OIR_OP_BRANCH, 0u, 0u, 7u, 1u },
        { 7u, 4u, OIR_OP_RETURN, 0u, 0u, 8u, 1u }
    };
    const OirModuleOperand operands_positive[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleOperand operands_mismatch[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 99u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 4u, 0u, 3u, 0u }
    };
    const OirModuleEdgeArgument edges_positive[] = {
        { 4u, 0u, 0u, 1u },
        { 5u, 0u, 0u, 1u }
    };
    const OirModuleEdgeArgument edges_mismatch[] = {
        { 4u, 0u, 0u, 1u },
        { 6u, 0u, 0u, 4u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleInput input;
    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = mismatch ? blocks_mismatch : blocks_positive;
    input.block_count = 4u;
    input.values = mismatch ? values_mismatch : values_positive;
    input.value_count = mismatch ? 4u : 3u;
    input.instructions = mismatch ? instructions_mismatch : instructions_positive;
    input.instruction_count = mismatch ? 7u : 6u;
    input.operands = mismatch ? operands_mismatch : operands_positive;
    input.operand_count = mismatch ? 10u : 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature;
    input.function_signature_count = 1u;
    input.block_parameters = parameters;
    input.block_parameter_count = 1u;
    input.edge_arguments = mismatch ? edges_mismatch : edges_positive;
    input.edge_argument_count = 2u;
    return oir_module_write(output, capacity, &input, out_length) ==
        OIR_STATUS_OK;
}

static void test_block_parameter_copy_propagation(void) {
    uint8_t input[2048], original[2048];
    uint8_t* output = NULL;
    size_t input_length = 0u, output_length = 0u;
    uint32_t forwarded = 0u;
    OirModuleView view;
    OirModuleInstruction ret;
    OirModuleOperand operand;

    assert(build_block_parameter_alias_fixture(input, sizeof(input),
        &input_length, 0));
    memcpy(original, input, input_length);
    assert(oir_optimizer_forward_block_parameter_aliases(input, input_length,
        &output, &output_length, &forwarded) == OIR_OPTIMIZER_PASS_CHANGED);
    assert(output != NULL && output_length == input_length);
    assert(forwarded == 1u);
    assert(memcmp(input, original, input_length) == 0);
    assert(oir_module_open(output, output_length, &view) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&view, 5u, &ret) == OIR_STATUS_OK);
    assert(ret.opcode_id == OIR_OP_RETURN && ret.operand_count == 1u);
    assert(oir_module_get_operand(&view, ret.first_operand, &operand) ==
        OIR_STATUS_OK);
    assert(operand.kind == OIR_OPERAND_VALUE && operand.reference_id == 1u);
    {
        OirModuleEdgeArgument edge;
        assert(oir_module_get_edge_argument(&view, 0u, &edge) == OIR_STATUS_OK);
        assert(edge.value_id == 1u);
        assert(oir_module_get_edge_argument(&view, 1u, &edge) == OIR_STATUS_OK);
        assert(edge.value_id == 1u);
    }
    {
        uint8_t* second = NULL;
        size_t second_length = 0u;
        uint32_t second_forwarded = 99u;
        assert(oir_optimizer_forward_block_parameter_aliases(output,
            output_length, &second, &second_length, &second_forwarded) ==
            OIR_OPTIMIZER_PASS_NO_CHANGE);
        assert(second == NULL && second_length == output_length);
        assert(second_forwarded == 0u);
    }
    free(output);

    /* Different values on the two incoming edges are not a common copy. */
    output = NULL;
    forwarded = 99u;
    assert(build_block_parameter_alias_fixture(input, sizeof(input),
        &input_length, 1));
    assert(oir_optimizer_forward_block_parameter_aliases(input, input_length,
        &output, &output_length, &forwarded) == OIR_OPTIMIZER_PASS_NO_CHANGE);
    assert(output == NULL && output_length == input_length && forwarded == 0u);
}

int main(void) {
    uint8_t malformed[] = { 0u, 1u, 2u };
    uint8_t* output = NULL;
    size_t output_length = 0u;
    uint32_t folded_count = 0u;

    test_local_ssa_value_forwarding();
    test_block_parameter_copy_propagation();
    test_dead_pure_value_elimination();
    test_local_cfg_cleanup_same_destination();
    /* Shift counts may use a distinct unsigned integer type. */
    assert_shift_fold(OIR_OP_BIT_SHL, 0x80000001u, 1u, 2u);
    assert_shift_fold(OIR_OP_BIT_SHR, 0x80000001u, 1u, 0x40000000u);
    assert_shift_fold(OIR_OP_BIT_SHL, 0x80000001u, 32u, 0u);
    assert_signed_shift_count_not_folded(OIR_OP_BIT_SHL);
    assert_folded(OIR_OP_ADD, 32u, 2u, 3u, 5u);
    assert_folded(OIR_OP_SUB, 32u, 8u, 3u, 5u);
    assert_folded(OIR_OP_MUL, 32u, 5u, 3u, 15u);
    assert_folded(OIR_OP_DIV, 32u, 15u, 3u, 5u);
    assert_folded(OIR_OP_REM, 32u, 17u, 5u, 2u);
    assert_folded(OIR_OP_BIT_AND, 32u, 5u, 3u, 1u);
    assert_folded(OIR_OP_BIT_OR, 32u, 5u, 2u, 7u);
    assert_folded(OIR_OP_BIT_XOR, 32u, 7u, 3u, 4u);
    assert_unary_fold(OIR_OP_BIT_NOT, 5u, UINT32_MAX ^ UINT64_C(5));
    /* Identical SSA operands cancel without evaluating their definition. */
    assert_same_value_identity(OIR_OP_SUB, 0u);
    assert_same_value_identity(OIR_OP_BIT_XOR, 0u);
    assert_same_value_identity(OIR_OP_BIT_XOR, OIR_MODULE_TYPE_FLAG_SIGNED);
    /* One-constant absorbing identities retain the other SSA definition. */
    assert_absorbing_fold(OIR_OP_MUL, 0u, 0u);
    assert_absorbing_fold(OIR_OP_BIT_AND, 0u, 0u);
    assert_absorbing_fold(OIR_OP_BIT_OR, UINT32_MAX, UINT32_MAX);
    assert_absorbing_fold(OIR_OP_REM, 1u, 0u);
    /* Identical SSA integer comparisons fold without signed arithmetic. */
    assert_same_value_comparison(OIR_OP_CMP_EQ, 0u, 1u);
    assert_same_value_comparison(OIR_OP_CMP_LE, 0u, 1u);
    assert_same_value_comparison(OIR_OP_CMP_GE, 0u, 1u);
    assert_same_value_comparison(OIR_OP_CMP_NE, 0u, 0u);
    assert_same_value_comparison(OIR_OP_CMP_LT, 0u, 0u);
    assert_same_value_comparison(OIR_OP_CMP_GT, 0u, 0u);
    assert_same_value_comparison(OIR_OP_CMP_EQ, OIR_MODULE_TYPE_FLAG_SIGNED, 1u);
    assert_same_value_comparison(OIR_OP_CMP_LE, OIR_MODULE_TYPE_FLAG_SIGNED, 1u);
    assert_same_value_comparison(OIR_OP_CMP_GE, OIR_MODULE_TYPE_FLAG_SIGNED, 1u);
    assert_same_value_comparison(OIR_OP_CMP_NE, OIR_MODULE_TYPE_FLAG_SIGNED, 0u);
    assert_same_value_comparison(OIR_OP_CMP_LT, OIR_MODULE_TYPE_FLAG_SIGNED, 0u);
    assert_same_value_comparison(OIR_OP_CMP_GT, OIR_MODULE_TYPE_FLAG_SIGNED, 0u);
    /* Unsigned comparisons fold to canonical boolean constants. */
    assert_comparison_fold(OIR_OP_CMP_EQ, 5u, 5u, 1u);
    assert_comparison_fold(OIR_OP_CMP_NE, 5u, 3u, 1u);
    assert_comparison_fold(OIR_OP_CMP_LT, 2u, 3u, 1u);
    assert_comparison_fold(OIR_OP_CMP_LE, 3u, 3u, 1u);
    assert_comparison_fold(OIR_OP_CMP_GT, 4u, 3u, 1u);
    assert_comparison_fold(OIR_OP_CMP_GE, 3u, 3u, 1u);
    assert_comparison_fold(OIR_OP_CMP_LT, 5u, 3u, 0u);
    assert_folded(OIR_OP_ADD, 64u, UINT64_MAX - 1u, 1u, UINT64_MAX);

    /* Overflow/underflow, signed and 128-bit operations fail closed. */
    assert_not_folded(OIR_OP_ADD, 8u, 0u, 250u, 10u);
    assert_not_folded(OIR_OP_SUB, 8u, 0u, 3u, 5u);
    assert_not_folded(OIR_OP_MUL, 8u, 0u, 20u, 20u);
    assert_not_folded(OIR_OP_DIV, 32u, 0u, 12u, 0u);
    assert_not_folded(OIR_OP_REM, 32u, 0u, 12u, 0u);
    assert_not_folded(OIR_OP_ADD, 32u, OIR_MODULE_TYPE_FLAG_SIGNED, 2u, 3u);
    assert_not_folded(OIR_OP_ADD, 128u, 0u, 2u, 3u);

    assert(oir_optimizer_fold_unsigned_integer_constants(malformed,
        sizeof(malformed), &output, &output_length, &folded_count) ==
        OIR_OPTIMIZER_PASS_INVALID_MODULE);
    assert(oir_optimizer_fold_unsigned_integer_constants(NULL, 0u, &output,
        &output_length, &folded_count) == OIR_OPTIMIZER_PASS_INVALID_ARGUMENT);

    puts("OIR scalar optimizer constant-fold tests passed.");
    return 0;
}
