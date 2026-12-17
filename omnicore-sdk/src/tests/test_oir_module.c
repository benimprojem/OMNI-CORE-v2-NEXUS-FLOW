#include "oir_module.h"
#include "oir_module_opcode.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    static const uint8_t name[] = { 'f', 'o', 'o' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, OIR_MODULE_TYPE_FLAG_SIGNED },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FLOAT, 32u, 0u },
        { 4u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u },
        { 5u, OIR_MODULE_TYPE_BIT, 1u, 0u },
        { 6u, OIR_MODULE_TYPE_BYTE, 8u, 0u },
        { 7u, OIR_MODULE_TYPE_BIT_VECTOR, 16u, OIR_MODULE_TYPE_FLAG_HARD },
        { 8u, OIR_MODULE_TYPE_BYTE_BLOCK, 32u, OIR_MODULE_TYPE_FLAG_CONST }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 3u, 4u, 1u } };
    const OirModuleFunctionSignature signatures[] = {
        { 4u, 1u, 0u, 1u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const uint32_t parameter_type_ids[] = { 2u };
    const OirModuleBlock blocks[] = { { 1u, 1u, 0u, 2u } };
    const OirModuleValue values[] = { { 1u, 1u, 1u, 0u } };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_RETURN, 0u, 0u, 1u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_VALUE, 1u, 0u }
    };
    OirModuleInput input;
    OirModuleView view;
    OirModuleInstruction decoded;
    uint8_t payload[1024], legacy_payload[512];
    size_t written = 0, legacy_written = 0;

    /* Bitwise opcode IDs are stable wire identifiers with explicit shapes. */
    {
        const uint32_t binary_kinds[] = { OIR_OPERAND_VALUE, OIR_OPERAND_VALUE };
        const uint32_t unary_kinds[] = { OIR_OPERAND_VALUE };
        const OirOpcodeDescriptor* bit_and = oir_opcode_lookup(OIR_OP_BIT_AND);
        const OirOpcodeDescriptor* bit_or = oir_opcode_lookup(OIR_OP_BIT_OR);
        const OirOpcodeDescriptor* bit_xor = oir_opcode_lookup(OIR_OP_BIT_XOR);
        const OirOpcodeDescriptor* bit_not = oir_opcode_lookup(OIR_OP_BIT_NOT);
        const OirOpcodeDescriptor* bit_shl = oir_opcode_lookup(OIR_OP_BIT_SHL);
        const OirOpcodeDescriptor* bit_shr = oir_opcode_lookup(OIR_OP_BIT_SHR);
        assert(OIR_OPCODE_REGISTRY_MAJOR == 1u && OIR_OPCODE_REGISTRY_MINOR == 3u);
        assert(bit_and && strcmp(bit_and->name, "bit.and") == 0);
        assert(bit_or && strcmp(bit_or->name, "bit.or") == 0);
        assert(bit_xor && strcmp(bit_xor->name, "bit.xor") == 0);
        assert(bit_not && strcmp(bit_not->name, "bit.not") == 0);
        assert(bit_shl && strcmp(bit_shl->name, "bit.shl") == 0);
        assert(bit_shr && strcmp(bit_shr->name, "bit.shr") == 0);
        assert((bit_shl->flags & (OIR_OPCODE_FLAG_PURE | OIR_OPCODE_FLAG_MAY_TRAP)) ==
            (OIR_OPCODE_FLAG_PURE | OIR_OPCODE_FLAG_MAY_TRAP));
        assert((bit_shr->flags & (OIR_OPCODE_FLAG_PURE | OIR_OPCODE_FLAG_MAY_TRAP)) ==
            (OIR_OPCODE_FLAG_PURE | OIR_OPCODE_FLAG_MAY_TRAP));
        assert(oir_opcode_lookup_name("bit.shl") == bit_shl);
        assert(oir_opcode_lookup_name("bit.shr") == bit_shr);
        assert(oir_opcode_lookup_name("bit.xor") == bit_xor);
        assert(oir_opcode_validate_shape(OIR_OP_BIT_AND, binary_kinds, 2u, 1));
        assert(oir_opcode_validate_shape(OIR_OP_BIT_OR, binary_kinds, 2u, 1));
        assert(oir_opcode_validate_shape(OIR_OP_BIT_XOR, binary_kinds, 2u, 1));
        assert(oir_opcode_validate_shape(OIR_OP_BIT_NOT, unary_kinds, 1u, 1));
        assert(oir_opcode_validate_shape(OIR_OP_BIT_SHL, binary_kinds, 2u, 1));
        assert(oir_opcode_validate_shape(OIR_OP_BIT_SHR, binary_kinds, 2u, 1));
        assert(!oir_opcode_validate_shape(OIR_OP_BIT_NOT, binary_kinds, 2u, 1));
        assert(!oir_opcode_validate_shape(OIR_OP_BIT_AND, unary_kinds, 1u, 1));
    }

    /* Initialize the shared fixture before the schema 1.4 round-trip below. */
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 8u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 2u;
    input.operands = operands; input.operand_count = 2u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = 3u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.parameter_type_ids = parameter_type_ids; input.parameter_type_count = 1u;

    /* Schema 1.6 round-trips typed pointers, address spaces, memory access
       contracts and conservative per-function effect summaries. */
    {
        OirModuleInput v16 = input;
        OirModuleView v16_view;
        OirModuleType types16[9];
        OirModuleInput v17;
        OirModuleView v17_view;
        OirModuleType types17[15];
        OirModuleBlock block16 = { 1u, 1u, 0u, 4u };
        OirModuleValue values16[] = {
            { 1u, 1u, 2u, 0u },
            { 2u, 9u, 1u, 0u }
        };
        OirModuleInstruction instructions16[] = {
            { 1u, 1u, OIR_OP_CONST_INT, 0u, 2u, 0u, 1u },
            { 2u, 1u, OIR_OP_LOAD, 0u, 1u, 1u, 1u },
            { 3u, 1u, OIR_OP_STORE, 0u, 0u, 2u, 2u },
            { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
        };
        OirModuleOperand operands16[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 1u, 0u },
            { OIR_OPERAND_VALUE, 1u, 0u }
        };
        OirModuleAddressSpace address_spaces16[] = {
            { OIR_MODULE_ADDRESS_SPACE_SHARED, 0u,
              OIR_MODULE_ADDRESS_CAP_READ | OIR_MODULE_ADDRESS_CAP_WRITE |
              OIR_MODULE_ADDRESS_CAP_ATOMIC, 0u }
        };
        OirModulePointerDescriptor pointers16[] = { { 9u, 1u, 2u, 0u } };
        OirModuleMemoryAccess accesses16[] = {
            { 2u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u },
            { 3u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u }
        };
        OirModuleFunctionEffect effects16[] = {
            { 1u, OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY |
                  OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY |
                  OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP, 0u }
        };
        OirModuleAddressSpace decoded_space;
        OirModulePointerDescriptor decoded_pointer;
        OirModuleMemoryAccess decoded_access;
        OirModuleFunctionEffect decoded_effect;
        size_t expected16, written16 = 0u;
        memcpy(types16, types, sizeof(types));
        types16[8] = (OirModuleType){ 9u, OIR_MODULE_TYPE_POINTER, 0u, 0u };
        v16.schema_minor = 6u;
        v16.types = types16; v16.type_count = 9u;
        v16.blocks = &block16;
        v16.values = values16; v16.value_count = 2u;
        v16.instructions = instructions16; v16.instruction_count = 4u;
        v16.operands = operands16; v16.operand_count = 5u;
        v16.address_spaces = address_spaces16; v16.address_space_count = 1u;
        v16.pointer_descriptors = pointers16; v16.pointer_descriptor_count = 1u;
        v16.memory_accesses = accesses16; v16.memory_access_count = 2u;
        v16.function_effects = effects16; v16.function_effect_count = 1u;
        expected16 = 84u + 9u*12u + 20u + 16u + 2u*16u +
            4u*24u + 5u*16u + sizeof(name) + 24u + 4u +
            16u + 16u + 2u*24u + 12u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) == OIR_STATUS_OK);
        assert(written16 == expected16);
        assert(oir_module_open(payload, written16, &v16_view) == OIR_STATUS_OK);
        assert(v16_view.schema_minor == 6u && v16_view.address_space_count == 1u &&
            v16_view.pointer_descriptor_count == 1u && v16_view.memory_access_count == 2u &&
            v16_view.function_effect_count == 1u);
        assert(oir_module_get_address_space(&v16_view, 0u, &decoded_space) == OIR_STATUS_OK);
        assert(decoded_space.id == OIR_MODULE_ADDRESS_SPACE_SHARED &&
            decoded_space.capabilities == address_spaces16[0].capabilities);
        assert(oir_module_get_pointer_descriptor(&v16_view, 0u, &decoded_pointer) == OIR_STATUS_OK);
        assert(decoded_pointer.pointer_type_id == 9u && decoded_pointer.pointee_type_id == 1u);
        assert(oir_module_get_memory_access(&v16_view, 1u, &decoded_access) == OIR_STATUS_OK);
        assert(decoded_access.instruction_id == 3u && decoded_access.access_type_id == 1u);
        assert(oir_module_get_function_effect(&v16_view, 0u, &decoded_effect) == OIR_STATUS_OK);
        assert(decoded_effect.function_id == 1u &&
            decoded_effect.effect_flags == effects16[0].effect_flags);

        /* Schema 1.7 preserves scalar identity in the existing 12-byte type records. */
        memcpy(types17,types16,sizeof(types16));
        types17[2].flags=OIR_MODULE_TYPE_FLAG_FLOAT_BINARY;
        types17[9]=(OirModuleType){10u,OIR_MODULE_TYPE_INTEGER,128u,OIR_MODULE_TYPE_FLAG_SIGNED};
        types17[10]=(OirModuleType){11u,OIR_MODULE_TYPE_INTEGER,128u,0u};
        types17[11]=(OirModuleType){12u,OIR_MODULE_TYPE_FLOAT,128u,OIR_MODULE_TYPE_FLAG_FLOAT_BINARY};
        types17[12]=(OirModuleType){13u,OIR_MODULE_TYPE_FLOAT,128u,OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL};
        types17[13]=(OirModuleType){14u,OIR_MODULE_TYPE_INTEGER,8u,OIR_MODULE_TYPE_FLAG_CHAR};
        types17[14]=(OirModuleType){15u,OIR_MODULE_TYPE_INTEGER,32u,OIR_MODULE_TYPE_FLAG_RUNE};
        v17=v16; v17.schema_minor=7u; v17.types=types17; v17.type_count=15u;
        expected16=84u+15u*12u+20u+16u+2u*16u+4u*24u+5u*16u+
            sizeof(name)+24u+4u+16u+16u+2u*24u+12u;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_OK);
        assert(written16==expected16);
        assert(oir_module_open(payload,written16,&v17_view)==OIR_STATUS_OK);
        assert(v17_view.schema_minor==7u&&v17_view.type_count==15u);
        {
            OirModuleType decoded_type;
            assert(oir_module_get_type(&v17_view,11u,&decoded_type)==OIR_STATUS_OK);
            assert(decoded_type.flags==OIR_MODULE_TYPE_FLAG_FLOAT_BINARY&&decoded_type.bit_width==128u);
            assert(oir_module_get_type(&v17_view,12u,&decoded_type)==OIR_STATUS_OK);
            assert(decoded_type.flags==OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL&&decoded_type.bit_width==128u);
            assert(oir_module_get_type(&v17_view,13u,&decoded_type)==OIR_STATUS_OK);
            assert(decoded_type.flags==OIR_MODULE_TYPE_FLAG_CHAR&&decoded_type.bit_width==8u);
            assert(oir_module_get_type(&v17_view,14u,&decoded_type)==OIR_STATUS_OK);
            assert(decoded_type.flags==OIR_MODULE_TYPE_FLAG_RUNE&&decoded_type.bit_width==32u);
        }
        types17[11].flags=OIR_MODULE_TYPE_FLAG_FLOAT_BINARY|OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_INVALID_SECTION);
        types17[11].flags=OIR_MODULE_TYPE_FLAG_FLOAT_BINARY;
        types17[13].bit_width=16u;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_INVALID_SECTION);
        types17[13].bit_width=8u;
        types17[14].flags=OIR_MODULE_TYPE_FLAG_RUNE|OIR_MODULE_TYPE_FLAG_SIGNED;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_INVALID_SECTION);
        types17[14].flags=OIR_MODULE_TYPE_FLAG_RUNE;
        types17[2].flags=0u;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_INVALID_SECTION);
        types17[2].flags=OIR_MODULE_TYPE_FLAG_FLOAT_BINARY;
        v17.schema_minor=6u;
        assert(oir_module_write(payload,sizeof(payload),&v17,&written16)==OIR_STATUS_INVALID_SECTION);
        v17.schema_minor=7u;

        pointers16[0].flags = 1u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        pointers16[0].flags = 0u;
        pointers16[0].pointee_type_id = 9u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        pointers16[0].pointee_type_id = 1u;
        address_spaces16[0].capabilities = OIR_MODULE_ADDRESS_CAP_READ;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        address_spaces16[0].capabilities = OIR_MODULE_ADDRESS_CAP_READ |
            OIR_MODULE_ADDRESS_CAP_WRITE | OIR_MODULE_ADDRESS_CAP_ATOMIC;
        accesses16[1].instruction_id = 4u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        accesses16[1].instruction_id = 3u;
        v16.memory_access_count = 1u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        v16.memory_access_count = 2u;
        accesses16[0].atomic_order = OIR_MODULE_ATOMIC_ORDER_RELEASE;
        accesses16[0].flags = OIR_MODULE_MEMORY_ACCESS_ATOMIC;
        accesses16[0].sync_scope_id = OIR_MODULE_SYNC_SCOPE_PROCESS;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        accesses16[0].atomic_order = OIR_MODULE_ATOMIC_ORDER_NONE;
        accesses16[0].flags = 0u;
        accesses16[0].sync_scope_id = 0u;
        effects16[0].effect_flags |= 0x80000000u;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
        effects16[0].effect_flags &= ~0x80000000u;
        v16.function_effect_count = 0u;
        v16.function_effects = NULL;
        assert(oir_module_write(payload, sizeof(payload), &v16, &written16) ==
            OIR_STATUS_INVALID_SECTION);
    }

    /* Schema 1.5 round-trips canonical block-parameter SSA records while
       retaining the preceding schema 1.4 layout as an unchanged prefix. */
    {
        OirModuleInput v15 = input;
        OirModuleView v15_view;
        OirModuleValue parameter_value = { 1u, 1u, 0u, 0u };
        OirModuleBlockParameter parameter = { 1u, 0u, 1u, 0u };
        OirModuleBlockParameter decoded_parameter;
        size_t v15_written = 0u;
        size_t expected = 68u + 8u*12u + 20u + 16u + 16u +
            24u*2u + 16u*2u + sizeof(name) + 24u + 4u + 16u;
        v15.schema_minor = 5u;
        v15.values = &parameter_value;
        v15.block_parameters = &parameter;
        v15.block_parameter_count = 1u;
        assert(oir_module_write(payload, sizeof(payload), &v15, &v15_written) == OIR_STATUS_OK);
        assert(v15_written == expected);
        assert(oir_module_open(payload, v15_written, &v15_view) == OIR_STATUS_OK);
        assert(v15_view.schema_minor == 5u && v15_view.block_parameter_count == 1u);
        assert(v15_view.edge_argument_count == 0u);
        assert(oir_module_get_block_parameter(&v15_view, 0u, &decoded_parameter) == OIR_STATUS_OK);
        assert(decoded_parameter.block_id == 1u && decoded_parameter.parameter_index == 0u &&
            decoded_parameter.value_id == 1u && decoded_parameter.flags == 0u);
        parameter.flags = 1u;
        assert(oir_module_write(payload, sizeof(payload), &v15, &v15_written) ==
            OIR_STATUS_INVALID_SECTION);
        parameter.flags = 0u;
        v15.block_parameters = NULL;
        assert(oir_module_write(payload, sizeof(payload), &v15, &v15_written) ==
            OIR_STATUS_INVALID_ARGUMENT);
    }

    /* Schema 1.4 round-trips the fixed obligation envelope and bounded payload. */
    {
        OirModuleInput v14 = input;
        OirModuleView v14_view;
        OirModuleRuntimeCheckObligation obligation = {
            1u, 1u, OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED, 7u,
            1u, 0u, 1u, 1u, 1u, 2u, 2u, 0u, 3u
        };
        OirModuleRuntimeCheckObligation decoded_obligation;
        const uint8_t payload_bytes[] = { 0x11u, 0x22u, 0x33u };
        size_t v14_written = 0u, undersized_written = 0u;
        size_t v14_expected = 60u + 8u*12u + 20u + 16u + 16u +
            24u*2u + 16u*2u + sizeof(name) + 24u + 4u + 52u +
            sizeof(payload_bytes);
        uint8_t undersized[512];
        {
            OirModuleInput empty_v14 = input;
            size_t empty_written = 0u;
            empty_v14.schema_minor = 4u;
            if (oir_module_write(payload, sizeof(payload), &empty_v14,
                    &empty_written) != OIR_STATUS_OK) {
                fprintf(stderr, "OIR_MODULE 1.4 empty envelope rejected\\n");
                assert(0);
            }
        }
        v14.schema_minor = 4u;
        v14.runtime_check_obligations = &obligation;
        v14.runtime_check_obligation_count = 1u;
        v14.runtime_check_payload = payload_bytes;
        v14.runtime_check_payload_length = sizeof(payload_bytes);
        v14.check_registry_major = 1u;
        v14.check_registry_minor = 0u;
        v14.fault_registry_major = 1u;
        v14.fault_registry_minor = 0u;
        {
            OirStatus write_status = oir_module_write(payload, sizeof(payload),
                &v14, &v14_written);
            if (write_status != OIR_STATUS_OK) {
                fprintf(stderr, "OIR_MODULE 1.4 write failed: status=%u expected=%zu\n",
                    (unsigned)write_status, v14_expected);
            }
            assert(write_status == OIR_STATUS_OK);
            assert(v14_written == v14_expected);
        }
        memset(undersized, 0xA5, sizeof(undersized));
        assert(oir_module_write(undersized, v14_expected - 1u, &v14,
            &undersized_written) == OIR_STATUS_BUFFER_TOO_SMALL);
        assert(undersized[0] == 0xA5u && undersized[v14_expected - 1u] == 0xA5u);
        assert(oir_module_open(payload, v14_written, &v14_view) == OIR_STATUS_OK);
        assert(v14_view.schema_minor == 4u && v14_view.runtime_check_obligation_count == 1u);
        assert(v14_view.runtime_check_payload_length == sizeof(payload_bytes));
        assert(v14_view.check_registry_major == 1u && v14_view.fault_registry_major == 1u);
        assert(oir_module_get_runtime_check_obligation(&v14_view, 0u,
            &decoded_obligation) == OIR_STATUS_OK);
        assert(decoded_obligation.obligation_id == 1u &&
            decoded_obligation.check_kind_id == 1u &&
            decoded_obligation.checked_value_id == 1u &&
            decoded_obligation.payload_length == 3u);
        assert(memcmp(v14_view.runtime_check_payload, payload_bytes,
            sizeof(payload_bytes)) == 0);

        /* Payload spans must be packed, bounded, and start at offset zero. */
        payload[60u + 8u*12u + 20u + 16u + 16u + 24u*2u +
            16u*2u + sizeof(name) + 24u + 4u + 44u] = 1u;
        assert(oir_module_open(payload, v14_written, &v14_view) == OIR_STATUS_INVALID_SECTION);
    }

    /* Runtime-check opcodes must never be serialized into legacy schema 1.3:
       their required obligation/provenance table is introduced by schema 1.4. */
    {
        const OirModuleBlock check_block[] = { { 1u, 1u, 0u, 1u } };
        const OirModuleValue check_value[] = { { 1u, 1u, 1u, 0u } };
        const OirModuleInstruction check_instruction[] = {
            { 1u, 1u, OIR_OP_CHECK, 0u, 1u, 0u, 3u }
        };
        const OirModuleOperand check_operands[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
            { OIR_OPERAND_VALUE, 1u, 0u },
            { OIR_OPERAND_TYPE, 1u, 0u }
        };
        OirModuleInput legacy_check;
        size_t legacy_check_written = 0u;
        memset(&legacy_check, 0, sizeof(legacy_check));
        legacy_check.types = types; legacy_check.type_count = 8u;
        legacy_check.functions = functions; legacy_check.function_count = 1u;
        legacy_check.blocks = check_block; legacy_check.block_count = 1u;
        legacy_check.values = check_value; legacy_check.value_count = 1u;
        legacy_check.instructions = check_instruction; legacy_check.instruction_count = 1u;
        legacy_check.operands = check_operands; legacy_check.operand_count = 3u;
        legacy_check.strings = name; legacy_check.strings_length = sizeof(name);
        legacy_check.schema_minor = 3u;
        legacy_check.function_signatures = signatures;
        legacy_check.function_signature_count = 1u;
        legacy_check.parameter_type_ids = parameter_type_ids;
        legacy_check.parameter_type_count = 1u;
        assert(oir_module_write(payload, sizeof(payload), &legacy_check,
            &legacy_check_written) == OIR_STATUS_INVALID_SECTION);
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 8u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 1u;
    input.instructions = instructions; input.instruction_count = 2u;
    input.operands = operands; input.operand_count = 2u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = 3u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.parameter_type_ids = parameter_type_ids; input.parameter_type_count = 1u;

    assert(oir_module_write(payload, sizeof(payload), &input, &written) == OIR_STATUS_OK);
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_OK);
    assert(payload[0] == OIR_MODULE_SCHEMA_MAJOR && payload[2] == input.schema_minor);
    assert(view.type_count == 8u && view.function_count == 1u);
    assert(view.schema_minor == 3u && view.function_signature_count == 1u &&
        view.parameter_type_count == 1u);
    {
        OirModuleFunctionSignature signature;
        uint32_t parameter_type_id = 0u;
        assert(oir_module_get_function_signature(&view, 0u, &signature) == OIR_STATUS_OK);
        assert(signature.function_type_id == 4u && signature.return_type_id == 1u);
        memset(&signature, 0, sizeof(signature));
        assert(oir_module_find_function_signature(&view, 4u, &signature) == OIR_STATUS_OK);
        assert(signature.function_type_id == 4u && signature.parameter_count == 1u);
        assert(signature.parameter_count == 1u && signature.calling_convention ==
            OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL);
        assert(oir_module_get_parameter_type_id(&view, 0u, &parameter_type_id) == OIR_STATUS_OK);
        assert(parameter_type_id == 2u);
    }
    /* Void/zero-parameter signatures are valid; missing and duplicate
       signatures are rejected by the schema 1.3 codec. */
    {
        const OirModuleFunctionSignature void_signature[] = {
            { 4u, 0u, 0u, 0u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        const OirModuleFunctionSignature duplicate_signatures[] = {
            { 4u, 0u, 0u, 0u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u },
            { 4u, 0u, 0u, 0u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        OirModuleInput variant = input;
        OirModuleView variant_view;
        size_t variant_written = 0u;
        OirModuleFunctionSignature decoded_signature;
        variant.function_signatures = void_signature;
        variant.function_signature_count = 1u;
        variant.parameter_type_ids = NULL;
        variant.parameter_type_count = 0u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_OK);
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) == OIR_STATUS_OK);
        assert(oir_module_get_function_signature(&variant_view, 0u,
            &decoded_signature) == OIR_STATUS_OK);
        assert(decoded_signature.return_type_id == 0u &&
            decoded_signature.parameter_count == 0u);
        variant.function_signatures = NULL;
        variant.function_signature_count = 0u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_INVALID_SECTION);
        variant.function_signatures = duplicate_signatures;
        variant.function_signature_count = 2u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_INVALID_SECTION);
    }

    {
        OirModuleType signed_type, unsigned_type, float_type;
        assert(oir_module_get_type(&view, 0u, &signed_type) == OIR_STATUS_OK);
        assert(oir_module_get_type(&view, 1u, &unsigned_type) == OIR_STATUS_OK);
        assert(oir_module_get_type(&view, 2u, &float_type) == OIR_STATUS_OK);
        assert(signed_type.bit_width == 32u && unsigned_type.bit_width == 32u);
        assert(signed_type.flags == OIR_MODULE_TYPE_FLAG_SIGNED);
        assert(unsigned_type.flags == 0u);
        assert(float_type.kind == OIR_MODULE_TYPE_FLOAT && float_type.flags == 0u);
        {
            OirModuleType bit_type, byte_type, bit_vector_type, byte_block_type;
            assert(oir_module_get_type(&view, 4u, &bit_type) == OIR_STATUS_OK);
            assert(oir_module_get_type(&view, 5u, &byte_type) == OIR_STATUS_OK);
            assert(oir_module_get_type(&view, 6u, &bit_vector_type) == OIR_STATUS_OK);
            assert(oir_module_get_type(&view, 7u, &byte_block_type) == OIR_STATUS_OK);
            assert(bit_type.kind == OIR_MODULE_TYPE_BIT && bit_type.bit_width == 1u);
            assert(byte_type.kind == OIR_MODULE_TYPE_BYTE && byte_type.bit_width == 8u);
            assert(bit_vector_type.kind == OIR_MODULE_TYPE_BIT_VECTOR &&
                bit_vector_type.bit_width == 16u &&
                bit_vector_type.flags == OIR_MODULE_TYPE_FLAG_HARD);
            assert(byte_block_type.kind == OIR_MODULE_TYPE_BYTE_BLOCK &&
                byte_block_type.bit_width == 32u &&
                byte_block_type.flags == OIR_MODULE_TYPE_FLAG_CONST);
        }
    }
    assert(view.block_count == 1u && view.value_count == 1u);
    assert(view.instruction_count == 2u && view.operand_count == 2u);
    assert(oir_module_get_instruction(&view, 1u, &decoded) == OIR_STATUS_OK);
    assert(decoded.opcode_id == OIR_OP_RETURN && decoded.operand_count == 1u);
    {
        OirModuleInstruction constant;
        OirModuleOperand immediate;
        assert(oir_module_get_instruction(&view, 0u, &constant) == OIR_STATUS_OK);
        assert(constant.opcode_id == OIR_OP_CONST_INT && constant.operand_count == 1u);
        assert(oir_module_get_operand(&view, 0u, &immediate) == OIR_STATUS_OK);
        assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
        assert(immediate.immediate == 42u);
    }

    /* A function record must reference a FUNCTION type, not merely any type ID. */
    payload[152] = 1u;
    payload[153] = 0u;
    payload[154] = 0u;
    payload[155] = 0u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[152] = 4u;

    /* Schema 1.3 rejects unknown conventions and non-value parameter types. */
    payload[291] = 2u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[291] = 1u;
    payload[299] = 4u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[299] = 2u;
    /* A signature must point at a FUNCTION type. */
    payload[275] = 1u;
    payload[276] = payload[277] = payload[278] = 0u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[275] = 4u;
    payload[276] = payload[277] = payload[278] = 0u;

    /* Schema 1.3 validates signature flags, return types and parameter slices. */
    {
        OirModuleInput variant = input;
        OirModuleView variant_view;
        OirModuleFunctionSignature multi_signature[] = {
            { 4u, 1u, 0u, 2u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        uint32_t multi_parameters[] = { 2u, 3u };
        size_t variant_written = 0u;

        variant.function_signatures = multi_signature;
        variant.function_signature_count = 1u;
        variant.parameter_type_ids = multi_parameters;
        variant.parameter_type_count = 2u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_OK);
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) == OIR_STATUS_OK);
        assert(variant_view.parameter_type_count == 2u);

        /* Unknown function flags are not silently accepted. */
        legacy_payload[295] = 1u;
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) ==
            OIR_STATUS_INVALID_SECTION);
        legacy_payload[295] = 0u;

        /* A FUNCTION type is not a legal return value type. */
        legacy_payload[279] = 4u;
        legacy_payload[280] = legacy_payload[281] = legacy_payload[282] = 0u;
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) ==
            OIR_STATUS_INVALID_SECTION);
        legacy_payload[279] = 1u;
        legacy_payload[280] = legacy_payload[281] = legacy_payload[282] = 0u;

        /* The parameter slice must remain within the parameter table. */
        legacy_payload[283] = 1u;
        legacy_payload[284] = legacy_payload[285] = legacy_payload[286] = 0u;
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) ==
            OIR_STATUS_INVALID_SECTION);
        legacy_payload[283] = 0u;
        legacy_payload[284] = legacy_payload[285] = legacy_payload[286] = 0u;
        legacy_payload[287] = 3u;
        legacy_payload[288] = legacy_payload[289] = legacy_payload[290] = 0u;
        assert(oir_module_open(legacy_payload, variant_written, &variant_view) ==
            OIR_STATUS_INVALID_SECTION);

        /* An extra parameter-table entry must not be left unreferenced. */
        variant.function_signatures = signatures;
        variant.function_signature_count = 1u;
        variant.parameter_type_ids = multi_parameters;
        variant.parameter_type_count = 2u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_INVALID_SECTION);
    }

    /* Multiple signatures may use disjoint slices; overlapping slices fail. */
    {
        OirModuleType extended_types[9];
        OirModuleFunctionSignature two_signatures[2] = {
            { 4u, 1u, 0u, 1u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u },
            { 9u, 1u, 1u, 1u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
        };
        uint32_t two_parameters[] = { 2u, 3u };
        OirModuleInput variant = input;
        size_t variant_written = 0u;
        memcpy(extended_types, types, sizeof(types));
        extended_types[8] = (OirModuleType){ 9u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u };
        variant.types = extended_types;
        variant.type_count = 9u;
        variant.function_signatures = two_signatures;
        variant.function_signature_count = 2u;
        variant.parameter_type_ids = two_parameters;
        variant.parameter_type_count = 2u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_OK);

        two_signatures[1].first_parameter_type = 0u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &variant, &variant_written) == OIR_STATUS_INVALID_SECTION);
    }

    /* Unknown type flags are rejected rather than silently reinterpreted. */
    payload[53] = 0x80u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[53] = 0u;
    /* Signedness flags are only valid on integer types. */
    payload[76] = 0x01u;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[76] = 0u;
    /* Corrupt an instruction opcode; structural validation must reject it. */
    payload[200] = 0xffu;
    assert(oir_module_open(payload, written, &view) == OIR_STATUS_INVALID_SECTION);
    payload[200] = 0u;

    /* Schema 1.1 remains readable when it contains only the original type kinds. */
    {
        OirModuleInput legacy_input = input;
        legacy_input.type_count = 4u;
        legacy_input.schema_minor = 2u;
        legacy_input.function_signatures = NULL;
        legacy_input.function_signature_count = 0u;
        legacy_input.parameter_type_ids = NULL;
        legacy_input.parameter_type_count = 0u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &legacy_input, &legacy_written) == OIR_STATUS_OK);
        legacy_payload[2] = 1u;
        legacy_payload[3] = 0u;
        assert(oir_module_open(legacy_payload, legacy_written, &view) == OIR_STATUS_OK);
        assert(view.type_count == 4u);
    }

    /* New type kinds are not legal under the old 1.1 schema minor. */
    {
        OirModuleInput schema11_input = input;
        schema11_input.schema_minor = 2u;
        schema11_input.function_signatures = NULL;
        schema11_input.function_signature_count = 0u;
        schema11_input.parameter_type_ids = NULL;
        schema11_input.parameter_type_count = 0u;
        assert(oir_module_write(legacy_payload, sizeof(legacy_payload),
            &schema11_input, &legacy_written) == OIR_STATUS_OK);
        legacy_payload[2] = 1u;
        legacy_payload[3] = 0u;
        assert(oir_module_open(legacy_payload, legacy_written, &view) == OIR_STATUS_INVALID_SECTION);
    }
    return 0;
}
