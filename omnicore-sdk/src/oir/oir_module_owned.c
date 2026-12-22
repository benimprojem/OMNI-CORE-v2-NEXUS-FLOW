#include "oir_module_owned.h"

#include <stdlib.h>
#include <string.h>

static void* owned_array(uint32_t count, size_t element_size) {
    if (count == 0u) return NULL;
    if (element_size == 0u ||
        (size_t)count > SIZE_MAX / element_size) return NULL;
    return calloc((size_t)count, element_size);
}

void oir_module_owned_destroy(OirModuleOwnedInput* owned) {
    if (!owned) return;
    free(owned->types);
    free(owned->functions);
    free(owned->blocks);
    free(owned->values);
    free(owned->instructions);
    free(owned->operands);
    free(owned->strings);
    free(owned->function_signatures);
    free(owned->parameter_type_ids);
    free(owned->runtime_check_obligations);
    free(owned->runtime_check_payload);
    free(owned->block_parameters);
    free(owned->edge_arguments);
    free(owned->address_spaces);
    free(owned->pointer_descriptors);
    free(owned->memory_accesses);
    free(owned->function_effects);
    memset(owned, 0, sizeof(*owned));
}

#define OWNED_ALLOC(field, count_field, type) do { \
    owned->field = (type*)owned_array(source->count_field, sizeof(type)); \
    if (source->count_field != 0u && !owned->field) goto allocation_failure; \
} while (0)

#define OWNED_GET(field, count_field, getter, type) do { \
    uint32_t owned_i; \
    for (owned_i = 0u; owned_i < source->count_field; ++owned_i) { \
        if (getter(source, owned_i, &((type*)owned->field)[owned_i]) != \
                OIR_STATUS_OK) goto invalid_source; \
    } \
} while (0)

OirStatus oir_module_owned_copy(
    const OirModuleView* source,
    OirModuleOwnedInput* out_owned
) {
    OirModuleOwnedInput owned;
    if (!source || !out_owned) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_owned, 0, sizeof(*out_owned));
    memset(&owned, 0, sizeof(owned));

    if (source->schema_minor < 1u ||
        source->schema_minor > OIR_MODULE_SCHEMA_MINOR ||
        (source->type_count && !source->types) ||
        (source->function_count && !source->functions) ||
        (source->block_count && !source->blocks) ||
        (source->value_count && !source->values) ||
        (source->instruction_count && !source->instructions) ||
        (source->operand_count && !source->operands) ||
        (source->strings_length && !source->strings) ||
        (source->function_signature_count && !source->function_signatures) ||
        (source->parameter_type_count && !source->parameter_type_ids) ||
        (source->runtime_check_obligation_count &&
            !source->runtime_check_obligations) ||
        (source->runtime_check_payload_length &&
            !source->runtime_check_payload) ||
        (source->block_parameter_count && !source->block_parameters) ||
        (source->edge_argument_count && !source->edge_arguments) ||
        (source->address_space_count && !source->address_spaces) ||
        (source->pointer_descriptor_count && !source->pointer_descriptors) ||
        (source->memory_access_count && !source->memory_accesses) ||
        (source->function_effect_count && !source->function_effects))
        return OIR_STATUS_INVALID_ARGUMENT;

    if (source->type_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->function_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->block_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->value_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->instruction_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->operand_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->strings_length > OIR_MODULE_STRING_BYTES_MAX ||
        source->function_signature_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->parameter_type_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->runtime_check_obligation_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->runtime_check_payload_length > OIR_MODULE_RUNTIME_CHECK_PAYLOAD_MAX ||
        source->block_parameter_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->edge_argument_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->address_space_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->pointer_descriptor_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->memory_access_count > OIR_MODULE_TABLE_COUNT_MAX ||
        source->function_effect_count > OIR_MODULE_TABLE_COUNT_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;

    OWNED_ALLOC(types, type_count, OirModuleType);
    OWNED_ALLOC(functions, function_count, OirModuleFunction);
    OWNED_ALLOC(blocks, block_count, OirModuleBlock);
    OWNED_ALLOC(values, value_count, OirModuleValue);
    OWNED_ALLOC(instructions, instruction_count, OirModuleInstruction);
    OWNED_ALLOC(operands, operand_count, OirModuleOperand);
    OWNED_ALLOC(strings, strings_length, uint8_t);
    OWNED_ALLOC(function_signatures, function_signature_count,
        OirModuleFunctionSignature);
    OWNED_ALLOC(parameter_type_ids, parameter_type_count, uint32_t);
    OWNED_ALLOC(runtime_check_obligations, runtime_check_obligation_count,
        OirModuleRuntimeCheckObligation);
    OWNED_ALLOC(runtime_check_payload, runtime_check_payload_length, uint8_t);
    OWNED_ALLOC(block_parameters, block_parameter_count,
        OirModuleBlockParameter);
    OWNED_ALLOC(edge_arguments, edge_argument_count, OirModuleEdgeArgument);
    OWNED_ALLOC(address_spaces, address_space_count, OirModuleAddressSpace);
    OWNED_ALLOC(pointer_descriptors, pointer_descriptor_count,
        OirModulePointerDescriptor);
    OWNED_ALLOC(memory_accesses, memory_access_count, OirModuleMemoryAccess);
    OWNED_ALLOC(function_effects, function_effect_count, OirModuleFunctionEffect);

    OWNED_GET(types, type_count, oir_module_get_type, OirModuleType);
    OWNED_GET(functions, function_count, oir_module_get_function,
        OirModuleFunction);
    OWNED_GET(blocks, block_count, oir_module_get_block, OirModuleBlock);
    OWNED_GET(values, value_count, oir_module_get_value, OirModuleValue);
    OWNED_GET(instructions, instruction_count, oir_module_get_instruction,
        OirModuleInstruction);
    OWNED_GET(operands, operand_count, oir_module_get_operand, OirModuleOperand);
    OWNED_GET(function_signatures, function_signature_count,
        oir_module_get_function_signature, OirModuleFunctionSignature);
    OWNED_GET(runtime_check_obligations, runtime_check_obligation_count,
        oir_module_get_runtime_check_obligation, OirModuleRuntimeCheckObligation);
    OWNED_GET(block_parameters, block_parameter_count,
        oir_module_get_block_parameter, OirModuleBlockParameter);
    OWNED_GET(edge_arguments, edge_argument_count,
        oir_module_get_edge_argument, OirModuleEdgeArgument);
    OWNED_GET(address_spaces, address_space_count,
        oir_module_get_address_space, OirModuleAddressSpace);
    OWNED_GET(pointer_descriptors, pointer_descriptor_count,
        oir_module_get_pointer_descriptor, OirModulePointerDescriptor);
    OWNED_GET(memory_accesses, memory_access_count,
        oir_module_get_memory_access, OirModuleMemoryAccess);
    OWNED_GET(function_effects, function_effect_count,
        oir_module_get_function_effect, OirModuleFunctionEffect);

    if (source->parameter_type_count != 0u) {
        uint32_t i;
        for (i = 0u; i < source->parameter_type_count; ++i) {
            if (oir_module_get_parameter_type_id(source, i,
                    &owned.parameter_type_ids[i]) != OIR_STATUS_OK)
                goto invalid_source;
        }
    }
    if (source->strings_length != 0u) {
        if (!source->strings) goto invalid_source;
        memcpy(owned.strings, source->strings, source->strings_length);
    }
    if (source->runtime_check_payload_length != 0u) {
        if (!source->runtime_check_payload) goto invalid_source;
        memcpy(owned.runtime_check_payload, source->runtime_check_payload,
            source->runtime_check_payload_length);
    }

    owned.input.types = owned.types;
    owned.input.type_count = source->type_count;
    owned.input.functions = owned.functions;
    owned.input.function_count = source->function_count;
    owned.input.blocks = owned.blocks;
    owned.input.block_count = source->block_count;
    owned.input.values = owned.values;
    owned.input.value_count = source->value_count;
    owned.input.instructions = owned.instructions;
    owned.input.instruction_count = source->instruction_count;
    owned.input.operands = owned.operands;
    owned.input.operand_count = source->operand_count;
    owned.input.strings = owned.strings;
    owned.input.strings_length = source->strings_length;
    owned.input.schema_minor = source->schema_minor;
    owned.input.function_signatures = owned.function_signatures;
    owned.input.function_signature_count = source->function_signature_count;
    owned.input.parameter_type_ids = owned.parameter_type_ids;
    owned.input.parameter_type_count = source->parameter_type_count;
    owned.input.runtime_check_obligations = owned.runtime_check_obligations;
    owned.input.runtime_check_obligation_count =
        source->runtime_check_obligation_count;
    owned.input.runtime_check_payload = owned.runtime_check_payload;
    owned.input.runtime_check_payload_length =
        source->runtime_check_payload_length;
    owned.input.check_registry_major = source->check_registry_major;
    owned.input.check_registry_minor = source->check_registry_minor;
    owned.input.fault_registry_major = source->fault_registry_major;
    owned.input.fault_registry_minor = source->fault_registry_minor;
    owned.input.block_parameters = owned.block_parameters;
    owned.input.block_parameter_count = source->block_parameter_count;
    owned.input.edge_arguments = owned.edge_arguments;
    owned.input.edge_argument_count = source->edge_argument_count;
    owned.input.address_spaces = owned.address_spaces;
    owned.input.address_space_count = source->address_space_count;
    owned.input.pointer_descriptors = owned.pointer_descriptors;
    owned.input.pointer_descriptor_count = source->pointer_descriptor_count;
    owned.input.memory_accesses = owned.memory_accesses;
    owned.input.memory_access_count = source->memory_access_count;
    owned.input.function_effects = owned.function_effects;
    owned.input.function_effect_count = source->function_effect_count;

    *out_owned = owned;
    return OIR_STATUS_OK;

allocation_failure:
    oir_module_owned_destroy(&owned);
    return OIR_STATUS_OUT_OF_MEMORY;
invalid_source:
    oir_module_owned_destroy(&owned);
    return OIR_STATUS_INVALID_SECTION;
}

#undef OWNED_ALLOC
#undef OWNED_GET

/* Grow one owned table by exactly one record. realloc failure preserves the
 * old allocation and callers publish the new pointer only on success.
 */
static OirStatus owned_grow_one(const void* table, uint32_t count,
    size_t element_size, void** out_table, void** out_slot) {
    void* grown;
    if (!out_table || !out_slot || element_size == 0u ||
        count >= OIR_MODULE_TABLE_COUNT_MAX ||
        (size_t)(count + 1u) > SIZE_MAX / element_size)
        return OIR_STATUS_OVERFLOW;
    grown = realloc((void*)table, (size_t)(count + 1u) * element_size);
    if (!grown) return OIR_STATUS_OUT_OF_MEMORY;
    *out_table = grown;
    *out_slot = (uint8_t*)grown + (size_t)count * element_size;
    memset(*out_slot, 0, element_size);
    return OIR_STATUS_OK;
}

OirStatus oir_module_owned_append_value(
    OirModuleOwnedInput* owned, const OirModuleValue* value) {
    OirModuleValue* slot;
    void* raw_slot = NULL;
    OirStatus status;
    if (!owned || !value || value->id != owned->input.value_count + 1u ||
        value->type_id == 0u || value->type_id > owned->input.type_count ||
        value->defining_instruction_id > owned->input.instruction_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    {
        void* grown_table = NULL;
        status = owned_grow_one(owned->values, owned->input.value_count, sizeof(*owned->values),
            &grown_table, &raw_slot);
        if (status == OIR_STATUS_OK) owned->values = grown_table;
    }
    if (status != OIR_STATUS_OK) return status;
    slot = (OirModuleValue*)raw_slot;
    *slot = *value;
    owned->input.values = owned->values;
    owned->input.value_count++;
    return OIR_STATUS_OK;
}

OirStatus oir_module_owned_append_operand(
    OirModuleOwnedInput* owned, const OirModuleOperand* operand) {
    OirModuleOperand* slot;
    void* raw_slot = NULL;
    OirStatus status;
    if (!owned || !operand) return OIR_STATUS_INVALID_ARGUMENT;
    if ((operand->kind == OIR_OPERAND_VALUE &&
            (operand->reference_id == 0u ||
             operand->reference_id > owned->input.value_count)) ||
        (operand->kind == OIR_OPERAND_BLOCK &&
            (operand->reference_id == 0u ||
             operand->reference_id > owned->input.block_count)) ||
        (operand->kind == OIR_OPERAND_FUNCTION &&
            (operand->reference_id == 0u ||
             operand->reference_id > owned->input.function_count)) ||
        (operand->kind == OIR_OPERAND_TYPE &&
            (operand->reference_id == 0u ||
             operand->reference_id > owned->input.type_count)) ||
        (operand->kind != OIR_OPERAND_VALUE &&
         operand->kind != OIR_OPERAND_BLOCK &&
         operand->kind != OIR_OPERAND_FUNCTION &&
         operand->kind != OIR_OPERAND_TYPE &&
         operand->kind != OIR_OPERAND_INTEGER_IMMEDIATE &&
         operand->kind != OIR_OPERAND_FLOAT_IMMEDIATE))
        return OIR_STATUS_INVALID_ARGUMENT;
    {
        void* grown_table = NULL;
        status = owned_grow_one(owned->operands, owned->input.operand_count, sizeof(*owned->operands),
            &grown_table, &raw_slot);
        if (status == OIR_STATUS_OK) owned->operands = grown_table;
    }
    if (status != OIR_STATUS_OK) return status;
    slot = (OirModuleOperand*)raw_slot;
    *slot = *operand;
    owned->input.operands = owned->operands;
    owned->input.operand_count++;
    return OIR_STATUS_OK;
}

OirStatus oir_module_owned_append_instruction(
    OirModuleOwnedInput* owned, const OirModuleInstruction* instruction) {
    OirModuleInstruction* slot;
    void* raw_slot = NULL;
    OirStatus status;
    if (!owned || !instruction ||
        instruction->id != owned->input.instruction_count + 1u ||
        instruction->block_id == 0u ||
        instruction->block_id > owned->input.block_count ||
        instruction->reserved != 0u ||
        instruction->operand_count > 255u ||
        instruction->first_operand > owned->input.operand_count ||
        instruction->operand_count >
            owned->input.operand_count - instruction->first_operand ||
        instruction->result_value_id > owned->input.value_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    {
        void* grown_table = NULL;
        status = owned_grow_one(owned->instructions, owned->input.instruction_count, sizeof(*owned->instructions),
            &grown_table, &raw_slot);
        if (status == OIR_STATUS_OK) owned->instructions = grown_table;
    }
    if (status != OIR_STATUS_OK) return status;
    slot = (OirModuleInstruction*)raw_slot;
    *slot = *instruction;
    owned->input.instructions = owned->instructions;
    owned->input.instruction_count++;
    return OIR_STATUS_OK;
}

OirStatus oir_module_owned_append_block_parameter(
    OirModuleOwnedInput* owned, const OirModuleBlockParameter* parameter) {
    OirModuleBlockParameter* slot;
    void* raw_slot = NULL;
    OirStatus status;
    if (!owned || !parameter || owned->input.schema_minor < 5u ||
        parameter->block_id == 0u ||
        parameter->block_id > owned->input.block_count ||
        parameter->value_id == 0u ||
        parameter->value_id > owned->input.value_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    {
        void* grown_table = NULL;
        status = owned_grow_one(owned->block_parameters, owned->input.block_parameter_count, sizeof(*owned->block_parameters),
            &grown_table, &raw_slot);
        if (status == OIR_STATUS_OK) owned->block_parameters = grown_table;
    }
    if (status != OIR_STATUS_OK) return status;
    slot = (OirModuleBlockParameter*)raw_slot;
    *slot = *parameter;
    owned->input.block_parameters = owned->block_parameters;
    owned->input.block_parameter_count++;
    return OIR_STATUS_OK;
}

OirStatus oir_module_owned_append_edge_argument(
    OirModuleOwnedInput* owned, const OirModuleEdgeArgument* argument) {
    OirModuleEdgeArgument* slot;
    void* raw_slot = NULL;
    OirStatus status;
    if (!owned || !argument || owned->input.schema_minor < 5u ||
        argument->terminator_instruction_id == 0u ||
        argument->terminator_instruction_id > owned->input.instruction_count ||
        argument->value_id == 0u ||
        argument->value_id > owned->input.value_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    {
        void* grown_table = NULL;
        status = owned_grow_one(owned->edge_arguments, owned->input.edge_argument_count, sizeof(*owned->edge_arguments),
            &grown_table, &raw_slot);
        if (status == OIR_STATUS_OK) owned->edge_arguments = grown_table;
    }
    if (status != OIR_STATUS_OK) return status;
    slot = (OirModuleEdgeArgument*)raw_slot;
    *slot = *argument;
    owned->input.edge_arguments = owned->edge_arguments;
    owned->input.edge_argument_count++;
    return OIR_STATUS_OK;
}
