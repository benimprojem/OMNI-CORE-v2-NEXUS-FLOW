#ifdef NDEBUG
#undef NDEBUG
#endif
#include "occ_module_api.h"
#include "oir_optimizer_config.h"
#include "diagnostics.h"
#include "oir_module.h"
#include "oir_optimizer_scalar.h"
#include "oir_source_map.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_test_module_artifact(
    uint8_t* output,
    size_t capacity,
    uint32_t producer_stage_id,
    uint64_t job_id,
    size_t* out_length
) {
    static const uint8_t payload[] = {0x4fu, 0x49u, 0x52u, 0x21u};
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 2u;
    header.producer_stage_id = producer_stage_id;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = sizeof(payload);
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}

static int write_constant_fold_module_artifact(
    uint8_t* output,
    size_t capacity,
    uint64_t job_id,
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
        { 3u, 1u, OIR_OP_ADD, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 2u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    uint8_t payload[512];
    size_t payload_length = 0u;
    OirModuleInput module_input;
    OirArtifactHeader header;
    OirSectionInput section;

    memset(&module_input, 0, sizeof(module_input));
    module_input.types = types;
    module_input.type_count = 2u;
    module_input.functions = functions;
    module_input.function_count = 1u;
    module_input.blocks = blocks;
    module_input.block_count = 1u;
    module_input.values = values;
    module_input.value_count = 3u;
    module_input.instructions = instructions;
    module_input.instruction_count = 4u;
    module_input.operands = operands;
    module_input.operand_count = 4u;
    module_input.strings = name;
    module_input.strings_length = sizeof(name);
    module_input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    if (oir_module_write(payload, sizeof(payload), &module_input,
        &payload_length) != OIR_STATUS_OK) return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 7u;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}


static int write_absorbing_identity_module_artifact(
    uint8_t* output,
    size_t capacity,
    uint64_t job_id,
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
        { 4u, 1u, OIR_OP_MUL, 0u, 4u, 4u, 2u },
        { 5u, 1u, OIR_OP_RETURN, 0u, 0u, 6u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 2u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_TYPE, 1u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    uint8_t payload[512];
    size_t payload_length = 0u;
    OirModuleInput module_input;
    OirArtifactHeader header;
    OirSectionInput section;

    memset(&module_input, 0, sizeof(module_input));
    module_input.types = types;
    module_input.type_count = 2u;
    module_input.functions = functions;
    module_input.function_count = 1u;
    module_input.blocks = blocks;
    module_input.block_count = 1u;
    module_input.values = values;
    module_input.value_count = 4u;
    module_input.instructions = instructions;
    module_input.instruction_count = 5u;
    module_input.operands = operands;
    module_input.operand_count = 6u;
    module_input.strings = name;
    module_input.strings_length = sizeof(name);
    module_input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    if (oir_module_write(payload, sizeof(payload), &module_input,
        &payload_length) != OIR_STATUS_OK) return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 7u;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}


static int write_dce_module_artifact(uint8_t* output, size_t capacity,
    uint64_t job_id, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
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
        { 3u, 1u, OIR_OP_BIT_XOR, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 2u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    uint8_t payload[512];
    size_t payload_length = 0u;
    OirModuleInput module_input;
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&module_input, 0, sizeof(module_input));
    module_input.types = types; module_input.type_count = 2u;
    module_input.functions = functions; module_input.function_count = 1u;
    module_input.blocks = blocks; module_input.block_count = 1u;
    module_input.values = values; module_input.value_count = 3u;
    module_input.instructions = instructions; module_input.instruction_count = 4u;
    module_input.operands = operands; module_input.operand_count = 4u;
    module_input.strings = name; module_input.strings_length = sizeof(name);
    module_input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    if (oir_module_write(payload, sizeof(payload), &module_input,
        &payload_length) != OIR_STATUS_OK) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}

static int write_forwarding_module_artifact(
    uint8_t* output, size_t capacity, uint64_t job_id, size_t* out_length
) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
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
        { 3u, 1u, OIR_OP_ADD, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_RETURN, 0u, 0u, 4u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 9u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    OirModuleInput module_input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t payload[512];
    size_t payload_length = 0u;
    memset(&module_input, 0, sizeof(module_input));
    module_input.types = types; module_input.type_count = 2u;
    module_input.functions = functions; module_input.function_count = 1u;
    module_input.blocks = blocks; module_input.block_count = 1u;
    module_input.values = values; module_input.value_count = 3u;
    module_input.instructions = instructions; module_input.instruction_count = 4u;
    module_input.operands = operands; module_input.operand_count = 5u;
    module_input.strings = name; module_input.strings_length = sizeof(name);
    module_input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    if (oir_module_write(payload, sizeof(payload), &module_input,
        &payload_length) != OIR_STATUS_OK) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}


static int write_cse_module_artifact(
    uint8_t* output, size_t capacity, uint64_t job_id, size_t* out_length
) {
    static const uint8_t name[] = { 'c', 's', 'e' };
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
        { 3u, 1u, OIR_OP_BIT_AND, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_BIT_AND, 0u, 4u, 4u, 2u },
        { 5u, 1u, OIR_OP_RETURN, 0u, 0u, 6u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u }
    };
    uint8_t payload[512];
    size_t payload_length = 0u;
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 7u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    if (oir_module_write(payload, sizeof(payload), &input,
        &payload_length) != OIR_STATUS_OK) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}

static int write_block_parameter_module_artifact(
    uint8_t* output, size_t capacity, uint64_t job_id, size_t* out_length
) {
    static const uint8_t name[] = { 'm', 'a', 'i', 'n' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 4u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 3u },
        { 2u, 1u, 3u, 1u },
        { 3u, 1u, 4u, 1u },
        { 4u, 1u, 5u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 1u, 0u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_BOOL, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 2u, 3u },
        { 4u, 2u, OIR_OP_BRANCH, 0u, 0u, 5u, 1u },
        { 5u, 3u, OIR_OP_BRANCH, 0u, 0u, 6u, 1u },
        { 6u, 4u, OIR_OP_RETURN, 0u, 0u, 7u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_BLOCK, 4u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleBlockParameter parameters[] = {
        { 4u, 0u, 3u, 0u }
    };
    const OirModuleEdgeArgument edges[] = {
        { 4u, 0u, 0u, 1u },
        { 5u, 0u, 0u, 1u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t payload[1024];
    size_t payload_length = 0u;
    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 4u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.block_parameters = parameters; input.block_parameter_count = 1u;
    input.edge_arguments = edges; input.edge_argument_count = 2u;
    if (oir_module_write(payload, sizeof(payload), &input,
            &payload_length) != OIR_STATUS_OK) return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 5u;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}


static int write_o3_loop_artifact(uint8_t* output, size_t capacity,
    uint64_t job_id, uint32_t unroll_form, size_t* out_length) {
    static const uint8_t name[] = { 'o', '3' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 2u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 1u, 3u, 1u } };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 1u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    OirModuleBlock blocks[3];
    OirModuleValue values[9];
    OirModuleInstruction instructions[11];
    OirModuleOperand operands[17];
    OirModuleBlockParameter parameters[] = { { 2u, 0u, 4u, 0u } };
    OirModuleEdgeArgument edges[2];
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput sections[2];
    OirSourceMapSource source = { 1u, 0u, 2u, 1u };
    OirSourceMapSpan span = { 1u, 1u, 0u, 2u, 1u, 1u, 1u, 3u };
    OirSourceMapEntity entities[11];
    uint8_t payload[2048], source_map[1024];
    size_t payload_length = 0u, source_map_length = 0u;
    uint32_t i;

    memset(blocks, 0, sizeof(blocks));
    memset(values, 0, sizeof(values));
    memset(instructions, 0, sizeof(instructions));
    memset(operands, 0, sizeof(operands));
    memset(edges, 0, sizeof(edges));
    if (unroll_form) {
        const OirModuleBlock block_data[] = {
            { 1u, 1u, 0u, 4u }, { 2u, 1u, 4u, 3u }, { 3u, 1u, 7u, 1u }
        };
        const OirModuleValue value_data[] = {
            { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
            { 3u, 1u, 3u, 0u }, { 4u, 1u, 0u, 0u },
            { 5u, 1u, 5u, 0u }, { 6u, 2u, 6u, 0u }
        };
        const OirModuleInstruction instruction_data[] = {
            { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
            { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
            { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
            { 4u, 1u, OIR_OP_BRANCH, 0u, 0u, 3u, 1u },
            { 5u, 2u, OIR_OP_ADD, 0u, 5u, 4u, 2u },
            { 6u, 2u, OIR_OP_CMP_LT, 0u, 6u, 6u, 2u },
            { 7u, 2u, OIR_OP_COND_BRANCH, 0u, 0u, 8u, 3u },
            { 8u, 3u, OIR_OP_RETURN, 0u, 0u, 11u, 1u }
        };
        const OirModuleOperand operand_data[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 8u },
            { OIR_OPERAND_BLOCK, 2u, 0u },
            { OIR_OPERAND_VALUE, 4u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 5u, 0u },
            { OIR_OPERAND_VALUE, 3u, 0u },
            { OIR_OPERAND_VALUE, 6u, 0u },
            { OIR_OPERAND_BLOCK, 2u, 0u },
            { OIR_OPERAND_BLOCK, 3u, 0u },
            { OIR_OPERAND_VALUE, 1u, 0u }
        };
        const OirModuleEdgeArgument edge_data[] = {
            { 4u, 0u, 0u, 1u }, { 7u, 0u, 0u, 5u }
        };
        memcpy(blocks, block_data, sizeof(block_data));
        memcpy(values, value_data, sizeof(value_data));
        memcpy(instructions, instruction_data, sizeof(instruction_data));
        memcpy(operands, operand_data, sizeof(operand_data));
        memcpy(edges, edge_data, sizeof(edge_data));
        input.block_count = 3u; input.value_count = 6u;
        input.instruction_count = 8u; input.operand_count = 12u;
        input.edge_argument_count = 2u;
    } else {
        const OirModuleBlock block_data[] = {
            { 1u, 1u, 0u, 5u }, { 2u, 1u, 5u, 5u }, { 3u, 1u, 10u, 1u }
        };
        const OirModuleValue value_data[] = {
            { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
            { 3u, 1u, 3u, 0u }, { 4u, 1u, 0u, 0u },
            { 5u, 1u, 8u, 0u }, { 6u, 2u, 9u, 0u },
            { 7u, 1u, 4u, 0u }, { 8u, 1u, 6u, 0u },
            { 9u, 1u, 7u, 0u }
        };
        const OirModuleInstruction instruction_data[] = {
            { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
            { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
            { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
            { 4u, 1u, OIR_OP_CONST_INT, 0u, 7u, 3u, 1u },
            { 5u, 1u, OIR_OP_BRANCH, 0u, 0u, 4u, 1u },
            { 6u, 2u, OIR_OP_MUL, 0u, 8u, 5u, 2u },
            { 7u, 2u, OIR_OP_ADD, 0u, 9u, 15u, 2u },
            { 8u, 2u, OIR_OP_ADD, 0u, 5u, 7u, 2u },
            { 9u, 2u, OIR_OP_CMP_LT, 0u, 6u, 9u, 2u },
            { 10u, 2u, OIR_OP_COND_BRANCH, 0u, 0u, 11u, 3u },
            { 11u, 3u, OIR_OP_RETURN, 0u, 0u, 17u, 1u }
        };
        const OirModuleOperand operand_data[] = {
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 10u },
            { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
            { OIR_OPERAND_BLOCK, 2u, 0u },
            { OIR_OPERAND_VALUE, 4u, 0u },
            { OIR_OPERAND_VALUE, 7u, 0u },
            { OIR_OPERAND_VALUE, 4u, 0u },
            { OIR_OPERAND_VALUE, 2u, 0u },
            { OIR_OPERAND_VALUE, 5u, 0u },
            { OIR_OPERAND_VALUE, 3u, 0u },
            { OIR_OPERAND_VALUE, 6u, 0u },
            { OIR_OPERAND_BLOCK, 2u, 0u },
            { OIR_OPERAND_BLOCK, 3u, 0u },
            { OIR_OPERAND_VALUE, 1u, 0u },
            { OIR_OPERAND_VALUE, 8u, 0u },
            { OIR_OPERAND_VALUE, 4u, 0u }
        };
        const OirModuleEdgeArgument edge_data[] = {
            { 5u, 0u, 0u, 1u }, { 10u, 0u, 0u, 5u }
        };
        memcpy(blocks, block_data, sizeof(block_data));
        memcpy(values, value_data, sizeof(value_data));
        memcpy(instructions, instruction_data, sizeof(instruction_data));
        memcpy(operands, operand_data, sizeof(operand_data));
        memcpy(edges, edge_data, sizeof(edge_data));
        input.block_count = 3u; input.value_count = 9u;
        input.instruction_count = 11u; input.operand_count = 17u;
        input.edge_argument_count = 2u;
    }
    memset(&input, 0, sizeof(input));
    /* Reapply the selected table counts after clearing the input record. */
    if (unroll_form) {
        input.block_count = 3u; input.value_count = 6u;
        input.instruction_count = 8u; input.operand_count = 12u;
        input.edge_argument_count = 2u;
    } else {
        input.block_count = 3u; input.value_count = 9u;
        input.instruction_count = 11u; input.operand_count = 17u;
        input.edge_argument_count = 2u;
    }
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks;
    input.values = values;
    input.instructions = instructions;
    input.operands = operands;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.block_parameters = parameters; input.block_parameter_count = 1u;
    input.edge_arguments = edges;

    if (oir_module_write(payload, sizeof(payload), &input,
            &payload_length) != OIR_STATUS_OK)
        return 0;
    for (i = 0u; i < input.instruction_count; ++i) {
        entities[i].entity_kind = OIR_SOURCE_MAP_ENTITY_INSTRUCTION;
        entities[i].flags = 0u;
        entities[i].entity_id = i + 1u;
        entities[i].source_id = 1u;
        entities[i].ast_node_id = 1u;
    }
    if (oir_source_map_write(source_map, sizeof(source_map), &source, 1u,
            &span, 1u, entities, input.instruction_count,
            &source_map_length) != OIR_STATUS_OK)
        return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(sections, 0, sizeof(sections));
    sections[0].type = OIR_SECTION_PAYLOAD;
    sections[0].version = 1u;
    sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[0].data = payload;
    sections[0].length = payload_length;
    sections[1].type = OIR_SECTION_SOURCE_MAP;
    sections[1].version = OIR_SOURCE_MAP_VERSION;
    sections[1].flags = 0u;
    sections[1].data = source_map;
    sections[1].length = source_map_length;
    return oir_artifact_write(output, capacity, &header, sections, 2u,
        out_length) == OIR_STATUS_OK;
}

int main(void) {
    const OccStageModuleV1* module = occ_get_stage_module_v1();
    uint8_t module_bytes[4096];
    uint8_t config_bytes[128];
    uint8_t output_bytes[8192];
    size_t module_length = 0u;
    size_t config_length = 0u;
    OirOptimizerConfig config;
    OccModuleArtifactInputV1 inputs[2];
    OccModuleInvocationV1 invocation;
    OccModuleResultV1 result;
    OccDiagnosticCollector diagnostics;
    OccModuleDiagnosticHostContextV1 diagnostic_context;
    OccModuleDiagnosticSinkV1 diagnostic_sink;
    OirArtifactView output_view;
    OirSectionView output_payload;

    assert(module != NULL);
    assert(occ_module_validate_descriptor_v1(module) == OCC_MODULE_STATUS_OK);
    assert(module->descriptor.module_id == 0x00010007u);
    assert(module->descriptor.stage_id == OCC_STAGE_OIR_OPTIMIZER);
    assert(module->descriptor.output_artifact_kind == OIR_KIND_MODULE);
    assert(module->descriptor.min_input_count == 2u);
    assert(module->descriptor.max_input_count == 2u);

    assert(write_test_module_artifact(module_bytes, sizeof(module_bytes),
        OCC_STAGE_OIR_VERIFY, 55u, &module_length));
    memset(&config, 0, sizeof(config));
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 1u;
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);

    /* Input order is deliberately config-first; lookup is by artifact kind. */
    inputs[0].bytes = config_bytes;
    inputs[0].length = config_length;
    inputs[0].flags = 0u;
    inputs[0].reserved = 0u;
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    inputs[1].flags = 0u;
    inputs[1].reserved = 0u;

    occ_diagnostics_init(&diagnostics);
    assert(occ_module_diagnostic_sink_init_v1(&diagnostic_sink,
        &diagnostic_context, &diagnostics, OCC_STAGE_OIR_OPTIMIZER) ==
        OCC_MODULE_STATUS_OK);
    memset(&invocation, 0, sizeof(invocation));
    invocation.struct_size = (uint32_t)sizeof(invocation);
    invocation.input_count = 2u;
    invocation.inputs = inputs;
    invocation.output_buffer = output_bytes;
    invocation.output_capacity = sizeof(output_bytes);
    invocation.job_id = 55u;
    invocation.diagnostic_sink = diagnostic_sink;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);

    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.bytes_written == module_length);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(result.failure_code == 0u);
    assert(result.diagnostics_count == 0u);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(output_view.header.artifact_kind == OIR_KIND_MODULE);
    assert(output_view.header.producer_stage_id == OCC_STAGE_OIR_OPTIMIZER);
    assert(output_view.header.validity == OIR_VALIDITY_VALID);
    assert(output_view.header.job_id == 55u);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    assert(output_payload.length == 4u);
    assert(memcmp(output_payload.data, "OIR!", 4u) == 0);

    /* Output buffer retry is side-effect free and reports the exact capacity. */
    invocation.output_capacity = 1u;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) ==
        OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER);
    assert(result.bytes_written == 0u);
    assert(result.required_output_capacity == module_length);
    assert(result.output_validity == OIR_VALIDITY_NONE);

    /* The registered O1 pass folds a real OIR_MODULE payload end-to-end. */
    assert(write_constant_fold_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].length = module_length;
    config.pass_id = OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(result.failure_code == 0u);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized_module;
        OirModuleInstruction folded_instruction;
        OirModuleOperand folded_operand;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized_module) == OIR_STATUS_OK);
        assert(optimized_module.operand_count == 3u);
        assert(oir_module_get_instruction(&optimized_module, 2u,
            &folded_instruction) == OIR_STATUS_OK);
        assert(folded_instruction.opcode_id == OIR_OP_CONST_INT);
        assert(folded_instruction.operand_count == 1u);
        assert(oir_module_get_operand(&optimized_module,
            folded_instruction.first_operand, &folded_operand) == OIR_STATUS_OK);
        assert(folded_operand.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
        assert(folded_operand.immediate == 5u);
    }

    /* Pass 2 is dispatched independently and folds only its local identity. */
    assert(write_absorbing_identity_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].length = module_length;
    config.pass_id = OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized_module;
        OirModuleInstruction preserved_cast, simplified_instruction;
        OirModuleOperand simplified_operand;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized_module) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&optimized_module, 1u,
            &preserved_cast) == OIR_STATUS_OK);
        assert(preserved_cast.opcode_id == OIR_OP_CAST);
        assert(oir_module_get_instruction(&optimized_module, 3u,
            &simplified_instruction) == OIR_STATUS_OK);
        assert(simplified_instruction.opcode_id == OIR_OP_CONST_INT);
        assert(oir_module_get_operand(&optimized_module,
            simplified_instruction.first_operand, &simplified_operand) == OIR_STATUS_OK);
        assert(simplified_operand.kind == OIR_OPERAND_INTEGER_IMMEDIATE);
        assert(simplified_operand.immediate == 0u);
    }

    /* Pass 5 compacts dead pure values and remaps instruction/value IDs. */
    /* Each Optimizer output must be independently verified before it can
       become the next pass input. Use a fresh Verifier-produced fixture here. */
    assert(write_dce_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.pass_id = OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView compacted;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &compacted) == OIR_STATUS_OK);
        assert(compacted.instruction_count == 1u);
        assert(compacted.value_count == 0u);
    }


    /* Pass 4 is registered and accepts a verified CFG with no eligible
       rewrite; a no-change result remains a valid stage output. */
    assert(write_dce_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.pass_id = OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);

    /* Pass 3 must rewrite a real later SSA use through the stage DLL. */
    assert(write_forwarding_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.pass_id = OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(result.failure_code == 0u);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView forwarded_module;
        OirModuleInstruction ret;
        OirModuleOperand returned_value;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &forwarded_module) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&forwarded_module, 3u, &ret) ==
            OIR_STATUS_OK);
        assert(ret.opcode_id == OIR_OP_RETURN);
        assert(oir_module_get_operand(&forwarded_module, ret.first_operand,
            &returned_value) == OIR_STATUS_OK);
        assert(returned_value.kind == OIR_OPERAND_VALUE);
        assert(returned_value.reference_id == 1u);
    }


    /* Pass 6 CSE redirects a later duplicate's return use to the first result. */
    assert(write_cse_module_artifact(module_bytes, sizeof(module_bytes),
        55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 2u;
    config.pass_id = OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized;
        OirModuleInstruction ret;
        OirModuleOperand returned;
        uint8_t* direct_output = NULL;
        size_t direct_length = 0u;
        uint32_t direct_rewrites = 0u;
        uint8_t original_copy[512];
        OirModuleView original;
        OirSectionView original_payload;
        assert(oir_artifact_open(module_bytes, module_length,
            &output_view) == OIR_STATUS_OK);
        assert(oir_artifact_get_section(&output_view, 0u,
            &original_payload) == OIR_STATUS_OK);
        assert(oir_module_open(original_payload.data,
            (size_t)original_payload.length, &original) == OIR_STATUS_OK);
        assert(original_payload.length <= sizeof(original_copy));
        memcpy(original_copy, original_payload.data,
            (size_t)original_payload.length);
        assert(oir_optimizer_eliminate_local_common_subexpressions(
            original_payload.data, (size_t)original_payload.length,
            &direct_output, &direct_length, &direct_rewrites) ==
            OIR_OPTIMIZER_PASS_CHANGED);
        assert(direct_rewrites == 1u);
        assert(direct_length == original_payload.length);
        assert(memcmp(original_payload.data, original_copy,
            (size_t)original_payload.length) == 0);
        {
            uint8_t* second_output = NULL;
            size_t second_length = 0u;
            uint32_t second_rewrites = 0u;
            assert(oir_optimizer_eliminate_local_common_subexpressions(
                direct_output, direct_length, &second_output, &second_length,
                &second_rewrites) == OIR_OPTIMIZER_PASS_NO_CHANGE);
            assert(second_output == NULL);
            assert(second_rewrites == 0u);
        }
        assert(oir_module_open(direct_output, direct_length, &optimized) ==
            OIR_STATUS_OK);
        assert(oir_module_get_instruction(&optimized, 4u, &ret) ==
            OIR_STATUS_OK);
        assert(oir_module_get_operand(&optimized, ret.first_operand,
            &returned) == OIR_STATUS_OK);
        assert(returned.reference_id == 3u);
        free(direct_output);
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&optimized, 4u, &ret) ==
            OIR_STATUS_OK);
        assert(oir_module_get_operand(&optimized, ret.first_operand,
            &returned) == OIR_STATUS_OK);
        assert(returned.reference_id == 3u);
    }

    /* Pass 7 forwards a block parameter with identical incoming values. */
    assert(write_block_parameter_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 2u;
    config.pass_id = OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized;
        OirModuleInstruction ret;
        OirModuleOperand returned;
        OirModuleEdgeArgument edge;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&optimized, 5u, &ret) == OIR_STATUS_OK);
        assert(oir_module_get_operand(&optimized, ret.first_operand,
            &returned) == OIR_STATUS_OK);
        assert(returned.kind == OIR_OPERAND_VALUE &&
            returned.reference_id == 1u);
        assert(oir_module_get_edge_argument(&optimized, 0u, &edge) ==
            OIR_STATUS_OK && edge.value_id == 1u);
        assert(oir_module_get_edge_argument(&optimized, 1u, &edge) ==
            OIR_STATUS_OK && edge.value_id == 1u);
    }

    /* Pass 8 runs SCCP at O2 and rewrites proven scalar constants while
       preserving stable IDs and the surrounding OIR module. */
    assert(write_cse_module_artifact(module_bytes, sizeof(module_bytes),
        55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 2u;
    config.pass_id = OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(result.failure_code == 0u);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized;
        OirModuleInstruction first_fold, second_fold;
        OirModuleOperand first_constant, second_constant;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized) == OIR_STATUS_OK);
        assert(optimized.instruction_count == 5u);
        assert(optimized.operand_count == 5u);
        assert(oir_module_get_instruction(&optimized, 2u,
            &first_fold) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&optimized, 3u,
            &second_fold) == OIR_STATUS_OK);
        assert(first_fold.opcode_id == OIR_OP_CONST_INT &&
            first_fold.result_value_id == 3u && first_fold.operand_count == 1u);
        assert(second_fold.opcode_id == OIR_OP_CONST_INT &&
            second_fold.result_value_id == 4u && second_fold.operand_count == 1u);
        assert(oir_module_get_operand(&optimized, first_fold.first_operand,
            &first_constant) == OIR_STATUS_OK);
        assert(oir_module_get_operand(&optimized, second_fold.first_operand,
            &second_constant) == OIR_STATUS_OK);
        assert(first_constant.immediate == 3u && second_constant.immediate == 3u);
    }

    /* Pass 10 is registered only at O3; a verified loop-free module is
       returned unchanged through the independent optimizer stage. */
    assert(write_constant_fold_module_artifact(module_bytes,
        sizeof(module_bytes), 55u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 3u;
    config.pass_id = OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(output_view.header.producer_stage_id == OCC_STAGE_OIR_OPTIMIZER);


    /* Pass 11 rewrites a proven induction multiplication and adds synthetic
       SOURCE_MAP entities for its two constants and recurrence ADD. */
    assert(write_o3_loop_artifact(module_bytes, sizeof(module_bytes),
        55u, 0u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 3u;
    config.pass_id = OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].bytes = config_bytes;
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized;
        OirSourceMapView source_view;
        OirSectionView source_section;
        uint32_t synthetic_count = 0u, i;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized) == OIR_STATUS_OK);
        assert(optimized.instruction_count == 14u &&
            optimized.value_count == 13u && optimized.edge_argument_count == 4u);
        assert(oir_artifact_get_section(&output_view, 1u,
            &source_section) == OIR_STATUS_OK);
        assert(source_section.type == OIR_SECTION_SOURCE_MAP);
        assert(oir_source_map_open(source_section.data,
            (size_t)source_section.length, &source_view) == OIR_STATUS_OK);
        assert(source_view.entity_count == 14u);
        for (i = 0u; i < source_view.entity_count; ++i) {
            OirSourceMapEntity entity;
            assert(oir_source_map_get_entity(&source_view, i, &entity) ==
                OIR_STATUS_OK);
            if ((entity.flags & OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC) != 0u)
                ++synthetic_count;
        }
        assert(synthetic_count == 3u);
    }

    /* Pass 12 unrolls eight exact iterations, removes the backedge, and
       clones source provenance for each of the seven added body instructions. */
    assert(write_o3_loop_artifact(module_bytes, sizeof(module_bytes),
        55u, 1u, &module_length));
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    config.optimization_level = 3u;
    config.pass_id = OIR_OPTIMIZER_PASS_LOOP_UNROLLING;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].bytes = config_bytes;
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    {
        OirModuleView optimized;
        OirSourceMapView source_view;
        OirSectionView source_section;
        uint32_t synthetic_count = 0u, i;
        assert(oir_module_open(output_payload.data,
            (size_t)output_payload.length, &optimized) == OIR_STATUS_OK);
        assert(optimized.instruction_count == 15u &&
            optimized.value_count == 13u && optimized.edge_argument_count == 1u);
        assert(oir_artifact_get_section(&output_view, 1u,
            &source_section) == OIR_STATUS_OK);
        assert(source_section.type == OIR_SECTION_SOURCE_MAP);
        assert(oir_source_map_open(source_section.data,
            (size_t)source_section.length, &source_view) == OIR_STATUS_OK);
        assert(source_view.entity_count == 15u);
        for (i = 0u; i < source_view.entity_count; ++i) {
            OirSourceMapEntity entity;
            assert(oir_source_map_get_entity(&source_view, i, &entity) ==
                OIR_STATUS_OK);
            if ((entity.flags & OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC) != 0u)
                ++synthetic_count;
        }
        assert(synthetic_count == 7u);
    }

    /* Pass ID 9 is O2-gated and must be rejected at O1. */
    config.optimization_level = 1u;
    config.pass_id = 9u;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_FAILED);
    assert(result.failure_code == 9701u);
    assert(result.diagnostics_count == 1u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 1u);

    /* A module artifact not stamped by the independent Verifier is rejected. */
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    module_bytes[20] = (uint8_t)OCC_STAGE_OIR_LOWERING;
    module_bytes[21] = 0u;
    module_bytes[22] = 0u;
    module_bytes[23] = 0u;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) ==
        OCC_MODULE_STATUS_INVALID_INVOCATION);

    occ_diagnostics_destroy(&diagnostics);
    puts("OIR optimizer stage module tests passed.");
    return 0;
}
