#include "oir_module.h"
#include "oir_module_owned.h"
#include "oir_module_opcode.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 1u, 2u, 1u } };
    const OirModuleBlock blocks[] = { { 1u, 1u, 0u, 2u } };
    const OirModuleValue values[] = { { 1u, 1u, 1u, 0u } };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_RETURN, 0u, 0u, 1u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    const OirModuleFunctionSignature signatures[] = {
        { 2u, 1u, 0u, 0u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleInput input;
    OirModuleView view, rebuilt, malformed;
    OirModuleOwnedInput owned;
    uint8_t original[1024], output[1024];
    size_t original_length = 0u, output_length = 0u;
    OirModuleInstruction decoded;

    memset(&malformed, 0, sizeof(malformed));
    malformed.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    malformed.type_count = 1u;
    memset(&owned, 0xA5, sizeof(owned));
    assert(oir_module_owned_copy(&malformed, &owned) ==
        OIR_STATUS_INVALID_ARGUMENT);
    assert(owned.input.types == NULL && owned.types == NULL);

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 2u;
    input.operands = operands; input.operand_count = 2u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = 3u;
    input.function_signatures = signatures;
    input.function_signature_count = 1u;

    assert(oir_module_write(original, sizeof(original), &input,
        &original_length) == OIR_STATUS_OK);
    assert(oir_module_open(original, original_length, &view) == OIR_STATUS_OK);
    assert(oir_module_owned_copy(&view, &owned) == OIR_STATUS_OK);

    assert(owned.input.type_count == input.type_count);
    assert(owned.input.function_count == input.function_count);
    assert(owned.input.block_count == input.block_count);
    assert(owned.input.value_count == input.value_count);
    assert(owned.input.instruction_count == input.instruction_count);
    assert(owned.input.operand_count == input.operand_count);
    assert(owned.input.strings != view.strings);
    assert(owned.input.instructions != (const void*)view.instructions);

    /* The snapshot is independent and can be safely edited before serialization. */
    owned.instructions[0].opcode_id = OIR_OP_CONST_INT;
    owned.operands[0].immediate = 19u;
    assert(oir_module_write(output, sizeof(output), &owned.input,
        &output_length) == OIR_STATUS_OK);
    assert(oir_module_open(output, output_length, &rebuilt) == OIR_STATUS_OK);
    assert(oir_module_get_instruction(&rebuilt, 0u, &decoded) == OIR_STATUS_OK);
    assert(decoded.id == 1u && decoded.opcode_id == OIR_OP_CONST_INT);

    /* Append helpers keep the public serialization view synchronized. */
    {
        OirModuleValue added_value = { 2u, 1u, 0u, 0u };
        OirModuleOperand added_operand = {
            OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 23u
        };
        OirModuleInstruction added_instruction = {
            3u, 1u, OIR_OP_CONST_INT, 0u, 2u, 2u, 1u
        };
        assert(oir_module_owned_append_value(&owned, &added_value) ==
            OIR_STATUS_OK);
        assert(oir_module_owned_append_operand(&owned, &added_operand) ==
            OIR_STATUS_OK);
        assert(oir_module_owned_append_instruction(&owned, &added_instruction) ==
            OIR_STATUS_OK);
        assert(owned.input.value_count == 2u);
        assert(owned.input.operand_count == 3u);
        assert(owned.input.instruction_count == 3u);
        assert(owned.input.values == owned.values);
        assert(owned.input.operands == owned.operands);
        assert(owned.input.instructions == owned.instructions);
        assert(oir_module_owned_append_value(&owned, &added_value) ==
            OIR_STATUS_INVALID_ARGUMENT);
        {
            OirModuleBlockParameter parameter = { 1u, 1u, 2u, 0u };
            OirModuleEdgeArgument edge = { 2u, 0u, 0u, 2u };
            assert(oir_module_owned_append_block_parameter(&owned, &parameter) ==
                OIR_STATUS_INVALID_ARGUMENT); /* schema 1.3 has no CFG tables */
            assert(oir_module_owned_append_edge_argument(&owned, &edge) ==
                OIR_STATUS_INVALID_ARGUMENT);
            assert(owned.input.block_parameter_count == 0u);
            assert(owned.input.edge_argument_count == 0u);
        }
    }

    oir_module_owned_destroy(&owned); /* destruction is idempotent */
    assert(owned.input.types == NULL && owned.input.instructions == NULL);
    return 0;
}
