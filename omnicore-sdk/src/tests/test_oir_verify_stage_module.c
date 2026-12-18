#include "occ_module_loader.h"
#include "occ_stage_registry.h"
#include "oir_module.h"
#include "oir_runtime_check_registry.h"
#include "oir_source_map.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_module_artifact(uint8_t** out, size_t* out_length, int test_variant) {
    static const uint8_t strings[] = "main";
    static const uint8_t metadata[] = "verifier-payload-preservation";
    OirModuleType types[6];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[3];
    OirModuleInstruction instructions[4];
    OirModuleOperand operands[6];
    OirModuleFunctionSignature signatures[1];
    uint32_t parameter_type_ids[1];
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput sections[3];
    OirSourceMapSource source_record;
    OirSourceMapSpan source_span;
    OirSourceMapEntity source_entities[4];
    uint8_t source_map_bytes[OIR_SOURCE_MAP_HEADER_SIZE + OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        OIR_SOURCE_MAP_SPAN_RECORD_SIZE + 4u * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE];
    size_t source_map_length = 0u;
    uint8_t module_bytes[2048];
    uint8_t* artifact;
    size_t module_length = 0u, artifact_capacity;

    memset(types, 0, sizeof(types));
    types[0].id = 1u; types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 32u; types[0].flags = OIR_MODULE_TYPE_FLAG_SIGNED;
    types[1].id = 2u; types[1].kind = OIR_MODULE_TYPE_FUNCTION;
    types[2].id = 3u; types[2].kind = OIR_MODULE_TYPE_BIT;
    types[2].bit_width = 1u;
    types[3].id = 4u; types[3].kind = OIR_MODULE_TYPE_BYTE;
    types[3].bit_width = 8u;
    types[4].id = 5u; types[4].kind = OIR_MODULE_TYPE_BIT_VECTOR;
    types[4].bit_width = 128u;
    types[5].id = 6u; types[5].kind = OIR_MODULE_TYPE_BYTE_BLOCK;
    types[5].bit_width = 128u;
    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u; functions[0].name_length = 4u;
    functions[0].function_type_id = 2u; functions[0].entry_block_id = 1u;
    memset(blocks, 0, sizeof(blocks));
    blocks[0].id = 1u; blocks[0].function_id = 1u;
    blocks[0].first_instruction = 0u; blocks[0].instruction_count = 4u;

    memset(values, 0, sizeof(values));
    values[0].id = 1u; values[0].type_id = 1u; values[0].defining_instruction_id = 1u;
    values[1].id = 2u; values[1].type_id = 1u; values[1].defining_instruction_id = 3u;
    values[2].id = 3u; values[2].type_id = 1u; values[2].defining_instruction_id = 2u;

    memset(instructions, 0, sizeof(instructions));
    instructions[0].id = 1u; instructions[0].block_id = 1u;
    instructions[0].opcode_id = OIR_OP_CONST_INT; instructions[0].result_value_id = 1u;
    instructions[0].first_operand = 0u; instructions[0].operand_count = 1u;
    instructions[1].id = 2u; instructions[1].block_id = 1u;
    instructions[1].opcode_id = OIR_OP_ADD; instructions[1].result_value_id = 3u;
    instructions[1].first_operand = 1u; instructions[1].operand_count = 2u;
    instructions[2].id = 3u; instructions[2].block_id = 1u;
    instructions[2].opcode_id = ((test_variant >= 3 && test_variant <= 8)) ?
        OIR_OP_CALL : OIR_OP_CONST_INT;
    instructions[2].result_value_id = 2u;
    instructions[2].first_operand = 3u;
    instructions[2].operand_count = test_variant == 5 ? 1u : (((test_variant >= 3 && test_variant <= 8)) ? 2u : 1u);
    instructions[3].id = 4u; instructions[3].block_id = 1u;
    instructions[3].opcode_id = OIR_OP_RETURN;
    instructions[3].first_operand = test_variant == 5 ? 4u :
        (((test_variant >= 3 && test_variant <= 8)) ? 5u : 4u);
    instructions[3].operand_count = 1u;

    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 7u;
    operands[1].kind = OIR_OPERAND_VALUE; operands[1].reference_id = 1u;
    operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = test_variant == 1 ? 2u : 1u;
    if ((test_variant >= 3 && test_variant <= 8)) {
        operands[3].kind = OIR_OPERAND_FUNCTION; operands[3].reference_id = 1u;
        operands[4].kind = OIR_OPERAND_VALUE; operands[4].reference_id = 1u;
        operands[5].kind = OIR_OPERAND_VALUE; operands[5].reference_id = 2u;
    } else {
        operands[3].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[3].immediate = 9u;
        operands[4].kind = OIR_OPERAND_VALUE; operands[4].reference_id = 3u;
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 6u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = test_variant == 8 ? 2u : 3u;
    input.instructions = instructions; input.instruction_count = 4u;
    input.operands = operands; input.operand_count = 5u;
    input.strings = strings; input.strings_length = 4u;
    if ((test_variant >= 3 && test_variant <= 8)) {
        memset(signatures, 0, sizeof(signatures));
        signatures[0].function_type_id = 2u;
        signatures[0].return_type_id = test_variant == 6 ? 3u : (test_variant == 7 ? 0u : 1u);
        signatures[0].first_parameter_type = 0u;
        signatures[0].parameter_count = 1u;
        signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
        parameter_type_ids[0] = test_variant == 4 ? 3u : 1u;
        if (test_variant == 8) {
            instructions[2].result_value_id = 0u;
            instructions[1].result_value_id = 2u;
            values[1].defining_instruction_id = 2u;
            operands[5].reference_id = 2u;
        }
        input.schema_minor = 3u;
        input.function_signatures = signatures; input.function_signature_count = 1u;
        input.parameter_type_ids = parameter_type_ids; input.parameter_type_count = 1u;
        input.operand_count = test_variant == 5 ? 5u : 6u;
    }
    assert(oir_module_write(module_bytes, sizeof(module_bytes), &input,
        &module_length) == OIR_STATUS_OK);

    if (test_variant == 9) {
        uint32_t i;
        memset(&source_record,0,sizeof(source_record));
        source_record.source_id=0u;
        source_record.source_length=1u;
        source_record.ast_node_count=1u;
        memset(&source_span,0,sizeof(source_span));
        source_span.source_id=0u; source_span.ast_node_id=1u;
        source_span.start_offset=0u; source_span.end_offset=1u;
        source_span.start_line=1u; source_span.start_column=1u;
        source_span.end_line=1u; source_span.end_column=2u;
        memset(source_entities,0,sizeof(source_entities));
        for(i=0u;i<4u;i++) {
            source_entities[i].entity_kind=OIR_SOURCE_MAP_ENTITY_INSTRUCTION;
            source_entities[i].entity_id=i+1u;
            source_entities[i].source_id=0u;
            source_entities[i].ast_node_id=1u;
        }
        assert(oir_source_map_write(source_map_bytes,sizeof(source_map_bytes),
            &source_record,1u,&source_span,1u,source_entities,4u,
            &source_map_length)==OIR_STATUS_OK);
    }
    artifact_capacity = OIR_HEADER_SIZE +
        (test_variant == 9 ? 3u : 2u) * OIR_SECTION_HEADER_SIZE +
        module_length + sizeof(metadata) - 1u + source_map_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = test_variant == 2 ? 1u :
        (((test_variant >= 3 && test_variant <= 8)) ? 3u : OIR_MODULE_SCHEMA_MINOR_LEGACY);
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 501u;
    memset(sections, 0, sizeof(sections));
    sections[0].type = OIR_SECTION_PAYLOAD; sections[0].version = 1u;
    sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[0].data = module_bytes; sections[0].length = module_length;
    sections[1].type = OIR_SECTION_METADATA; sections[1].version = 1u;
    sections[1].data = metadata; sections[1].length = sizeof(metadata) - 1u;
    if(test_variant==9) {
        sections[2].type=OIR_SECTION_SOURCE_MAP;
        sections[2].version=OIR_SOURCE_MAP_VERSION;
        sections[2].flags=OIR_SECTION_FLAG_REQUIRED;
        sections[2].data=source_map_bytes;
        sections[2].length=source_map_length;
    }
    assert(oir_artifact_write(artifact, artifact_capacity, &header,
        sections, test_variant == 9 ? 3u : 2u, out_length) == OIR_STATUS_OK);
    *out = artifact;
    return 1;
}

static int build_memory_effect_artifact(uint8_t** out, size_t* out_length,
    int variant) {
    static const uint8_t strings[] = "main";
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, OIR_MODULE_TYPE_FLAG_SIGNED },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u },
        { 3u, OIR_MODULE_TYPE_POINTER, 0u, 0u }
    };
    OirModuleFunction functions[] = { { 1u, 0u, 4u, 2u, 1u } };
    OirModuleBlock blocks[] = { { 1u, 1u, 0u, 3u } };
    OirModuleValue values[] = {
        { 1u, 3u, 0u, 0u },
        { 2u, 1u, 1u, 0u }
    };
    OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_LOAD, 0u, 2u, 0u, 1u },
        { 2u, 1u, OIR_OP_STORE, 0u, 0u, 1u, 2u },
        { 3u, 1u, OIR_OP_RETURN, 0u, 0u, 3u, 1u }
    };
    OirModuleOperand operands[] = {
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u }
    };
    OirModuleFunctionSignature signatures[] = {
        { 2u, 1u, 0u, 1u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    uint32_t parameter_types[] = { 3u };
    OirModuleBlockParameter block_parameters[] = { { 1u, 0u, 1u, 0u } };
    OirModuleAddressSpace spaces[] = {
        { OIR_MODULE_ADDRESS_SPACE_SHARED, 0u,
          OIR_MODULE_ADDRESS_CAP_READ | OIR_MODULE_ADDRESS_CAP_WRITE |
          OIR_MODULE_ADDRESS_CAP_ATOMIC, 0u }
    };
    OirModulePointerDescriptor pointers[] = { { 3u, 1u, 2u, 0u } };
    OirModuleMemoryAccess accesses[] = {
        { 1u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u },
        { 2u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u }
    };
    OirModuleFunctionEffect effects[] = {
        { 1u, OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY |
              OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY |
              OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP, 0u }
    };
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[2048];
    uint8_t* artifact;
    size_t module_length = 0u, artifact_capacity;
    if (variant == 1) effects[0].effect_flags = OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY;
    if (variant == 2) accesses[0].access_type_id = 3u;
    if (variant == 3) {
        spaces[0].id = OIR_MODULE_ADDRESS_SPACE_PRIVATE;
        spaces[0].capabilities = OIR_MODULE_ADDRESS_CAP_READ | OIR_MODULE_ADDRESS_CAP_WRITE;
        accesses[0].flags = OIR_MODULE_MEMORY_ACCESS_ATOMIC;
        accesses[0].atomic_order = OIR_MODULE_ATOMIC_ORDER_RELAXED;
        accesses[0].sync_scope_id = OIR_MODULE_SYNC_SCOPE_PROCESS;
    }
    if (variant == 4) operands[0].reference_id = 2u;
    memset(&input, 0, sizeof(input));
    input.schema_minor = 6u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 2u;
    input.instructions = instructions; input.instruction_count = 3u;
    input.operands = operands; input.operand_count = 4u;
    input.strings = strings; input.strings_length = 4u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.parameter_type_ids = parameter_types; input.parameter_type_count = 1u;
    input.block_parameters = block_parameters; input.block_parameter_count = 1u;
    input.address_spaces = spaces; input.address_space_count = 1u;
    input.pointer_descriptors = pointers; input.pointer_descriptor_count = 1u;
    input.memory_accesses = accesses; input.memory_access_count = 2u;
    input.function_effects = effects; input.function_effect_count = 1u;
    if (oir_module_write(module_bytes, sizeof(module_bytes), &input,
            &module_length) != OIR_STATUS_OK) return 0;
    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + module_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 6u;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 901u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = module_bytes;
    section.length = module_length;
    if (oir_artifact_write(artifact, artifact_capacity, &header, &section,
            1u, out_length) != OIR_STATUS_OK) {
        free(artifact); return 0;
    }
    *out = artifact;
    return 1;
}

static int build_recursive_memory_effect_artifact(uint8_t** out,
    size_t* out_length, int underdeclare_caller) {
    static const uint8_t strings[] = "mainsub";
    OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 32u, OIR_MODULE_TYPE_FLAG_SIGNED },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u },
        { 3u, OIR_MODULE_TYPE_POINTER, 0u, 0u }
    };
    OirModuleFunction functions[] = {
        { 1u, 0u, 4u, 2u, 1u },
        { 2u, 4u, 3u, 2u, 2u }
    };
    OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u },
        { 2u, 2u, 2u, 4u }
    };
    OirModuleValue values[] = {
        { 1u, 3u, 0u, 0u },
        { 2u, 1u, 1u, 0u },
        { 3u, 3u, 0u, 0u },
        { 4u, 1u, 3u, 0u },
        { 5u, 1u, 4u, 0u },
        { 6u, 1u, 5u, 0u }
    };
    OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CALL, 0u, 2u, 0u, 2u },
        { 2u, 1u, OIR_OP_RETURN, 0u, 0u, 2u, 1u },
        { 3u, 2u, OIR_OP_LOAD, 0u, 4u, 3u, 1u },
        { 4u, 2u, OIR_OP_CALL, 0u, 5u, 4u, 2u },
        { 5u, 2u, OIR_OP_ADD, 0u, 6u, 6u, 2u },
        { 6u, 2u, OIR_OP_RETURN, 0u, 0u, 8u, 1u }
    };
    OirModuleOperand operands[] = {
        { OIR_OPERAND_FUNCTION, 2u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_FUNCTION, 1u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_VALUE, 6u, 0u }
    };
    OirModuleFunctionSignature signatures[] = {
        { 2u, 1u, 0u, 1u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    uint32_t parameter_types[] = { 3u };
    OirModuleBlockParameter block_parameters[] = {
        { 1u, 0u, 1u, 0u }, { 2u, 0u, 3u, 0u }
    };
    OirModuleAddressSpace spaces[] = {
        { OIR_MODULE_ADDRESS_SPACE_SHARED, 0u,
          OIR_MODULE_ADDRESS_CAP_READ | OIR_MODULE_ADDRESS_CAP_WRITE |
          OIR_MODULE_ADDRESS_CAP_ATOMIC, 0u }
    };
    OirModulePointerDescriptor pointers[] = { { 3u, 1u, 2u, 0u } };
    OirModuleMemoryAccess accesses[] = {
        { 3u, 1u, 4u, 0u, OIR_MODULE_ATOMIC_ORDER_NONE, 0u }
    };
    OirModuleFunctionEffect effects[] = {
        { 1u, underdeclare_caller == 1 ? OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP :
              (OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY | OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP |
               (underdeclare_caller == 2 ? OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY : 0u)), 0u },
        { 2u, OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY |
              OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP, 0u }
    };
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[4096];
    uint8_t* artifact;
    size_t module_length = 0u, artifact_capacity;
    memset(&input, 0, sizeof(input));
    input.schema_minor = 6u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 2u;
    input.blocks = blocks; input.block_count = 2u;
    input.values = values; input.value_count = 6u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 9u;
    input.strings = strings; input.strings_length = 7u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.parameter_type_ids = parameter_types; input.parameter_type_count = 1u;
    input.block_parameters = block_parameters; input.block_parameter_count = 2u;
    input.address_spaces = spaces; input.address_space_count = 1u;
    input.pointer_descriptors = pointers; input.pointer_descriptor_count = 1u;
    input.memory_accesses = accesses; input.memory_access_count = 1u;
    input.function_effects = effects; input.function_effect_count = 2u;
    if (oir_module_write(module_bytes, sizeof(module_bytes), &input,
            &module_length) != OIR_STATUS_OK) return 0;
    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + module_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 6u;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 902u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = module_bytes;
    section.length = module_length;
    if (oir_artifact_write(artifact, artifact_capacity, &header, &section,
            1u, out_length) != OIR_STATUS_OK) {
        free(artifact); return 0;
    }
    *out = artifact;
    return 1;
}

static void test_put_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void test_put_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

static int build_cfg_module_artifact(uint8_t** out, size_t* out_length, int variant) {
    int diamond = variant == 1;
    static const uint8_t strings[] = "mainother";
    OirModuleType types[4];
    OirModuleFunction functions[2];
    OirModuleBlock blocks[4];
    OirModuleValue values[4];
    OirModuleInstruction instructions[8];
    OirModuleOperand operands[11];
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[4096];
    uint8_t* artifact;
    uint32_t block_count = variant == 5 ? 1u : (diamond ? 4u : 2u);
    uint32_t value_count = variant == 5 ? 2u : (variant == 23 ? 3u : (diamond ? 4u : 2u));
    uint32_t instruction_count = variant == 5 ? 2u : (variant == 23 ? 5u : (diamond ? 8u : 4u));
    uint32_t operand_count = variant == 5 ? 2u : (variant == 23 ? 6u : (diamond ? 11u : 5u));
    size_t module_length = 0u, artifact_capacity;

    memset(types, 0, sizeof(types));
    types[0].id = 1u; types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 32u; types[0].flags = OIR_MODULE_TYPE_FLAG_SIGNED;
    types[1].id = 2u; types[1].kind = OIR_MODULE_TYPE_BOOLEAN;
    types[1].bit_width = 1u;
    types[2].id = 3u; types[2].kind = OIR_MODULE_TYPE_FUNCTION;
    types[3].id = 4u; types[3].kind = OIR_MODULE_TYPE_INTEGER;
    types[3].bit_width = 64u;

    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u; functions[0].name_length = 4u;
    functions[0].function_type_id = 3u; functions[0].entry_block_id = 1u;
    if (variant == 2 || variant == 3) {
        functions[1].id = 2u; functions[1].name_offset = 4u;
        functions[1].name_length = 5u; functions[1].function_type_id = 3u;
        functions[1].entry_block_id = 2u;
    }

    memset(blocks, 0, sizeof(blocks));
    memset(values, 0, sizeof(values));
    memset(instructions, 0, sizeof(instructions));
    memset(operands, 0, sizeof(operands));

    if (!diamond) {
        blocks[0].id = 1u; blocks[0].function_id = 1u;
        blocks[0].first_instruction = 0u; blocks[0].instruction_count = 2u;
        blocks[1].id = 2u; blocks[1].function_id = 1u;
        blocks[1].first_instruction = 2u; blocks[1].instruction_count = 2u;

        values[0].id = 1u; values[0].type_id = 1u; values[0].defining_instruction_id = 1u;
        values[1].id = 2u; values[1].type_id = 1u; values[1].defining_instruction_id = 3u;

        instructions[0].id = 1u; instructions[0].block_id = 1u;
        instructions[0].opcode_id = OIR_OP_CONST_INT; instructions[0].result_value_id = 1u;
        instructions[0].first_operand = 0u; instructions[0].operand_count = 1u;
        instructions[1].id = 2u; instructions[1].block_id = 1u;
        instructions[1].opcode_id = OIR_OP_BRANCH;
        instructions[1].first_operand = 1u; instructions[1].operand_count = 1u;
        instructions[2].id = 3u; instructions[2].block_id = 2u;
        instructions[2].opcode_id = OIR_OP_ADD; instructions[2].result_value_id = 2u;
        instructions[2].first_operand = 2u; instructions[2].operand_count = 2u;
        instructions[3].id = 4u; instructions[3].block_id = 2u;
        instructions[3].opcode_id = OIR_OP_RETURN;
        instructions[3].first_operand = 4u; instructions[3].operand_count = 1u;

        operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 7u;
        operands[1].kind = OIR_OPERAND_BLOCK; operands[1].reference_id = 2u;
        operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = 1u;
        operands[3].kind = OIR_OPERAND_VALUE; operands[3].reference_id = 1u;
        operands[4].kind = OIR_OPERAND_VALUE; operands[4].reference_id = 2u;
    } else {
        uint32_t i;
        for (i = 0u; i < 4u; ++i) {
            blocks[i].id = i + 1u; blocks[i].function_id = 1u;
            blocks[i].first_instruction = i * 2u; blocks[i].instruction_count = 2u;
        }
        values[0].id = 1u; values[0].type_id = 2u; values[0].defining_instruction_id = 1u;
        values[1].id = 2u; values[1].type_id = 1u; values[1].defining_instruction_id = 3u;
        values[2].id = 3u; values[2].type_id = 1u; values[2].defining_instruction_id = 5u;
        values[3].id = 4u; values[3].type_id = 1u; values[3].defining_instruction_id = 7u;

        instructions[0].id = 1u; instructions[0].block_id = 1u;
        instructions[0].opcode_id = OIR_OP_CONST_BOOL; instructions[0].result_value_id = 1u;
        instructions[0].first_operand = 0u; instructions[0].operand_count = 1u;
        instructions[1].id = 2u; instructions[1].block_id = 1u;
        instructions[1].opcode_id = OIR_OP_COND_BRANCH;
        instructions[1].first_operand = 1u; instructions[1].operand_count = 3u;
        instructions[2].id = 3u; instructions[2].block_id = 2u;
        instructions[2].opcode_id = OIR_OP_CONST_INT; instructions[2].result_value_id = 2u;
        instructions[2].first_operand = 4u; instructions[2].operand_count = 1u;
        instructions[3].id = 4u; instructions[3].block_id = 2u;
        instructions[3].opcode_id = OIR_OP_BRANCH;
        instructions[3].first_operand = 5u; instructions[3].operand_count = 1u;
        instructions[4].id = 5u; instructions[4].block_id = 3u;
        instructions[4].opcode_id = OIR_OP_CONST_INT; instructions[4].result_value_id = 3u;
        instructions[4].first_operand = 6u; instructions[4].operand_count = 1u;
        instructions[5].id = 6u; instructions[5].block_id = 3u;
        instructions[5].opcode_id = OIR_OP_BRANCH;
        instructions[5].first_operand = 7u; instructions[5].operand_count = 1u;
        instructions[6].id = 7u; instructions[6].block_id = 4u;
        instructions[6].opcode_id = OIR_OP_ADD; instructions[6].result_value_id = 4u;
        instructions[6].first_operand = 8u; instructions[6].operand_count = 2u;
        instructions[7].id = 8u; instructions[7].block_id = 4u;
        instructions[7].opcode_id = OIR_OP_RETURN;
        instructions[7].first_operand = 10u; instructions[7].operand_count = 1u;

        operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 1u;
        operands[1].kind = OIR_OPERAND_VALUE; operands[1].reference_id = 1u;
        operands[2].kind = OIR_OPERAND_BLOCK; operands[2].reference_id = 2u;
        operands[3].kind = OIR_OPERAND_BLOCK; operands[3].reference_id = 3u;
        operands[4].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[4].immediate = 7u;
        operands[5].kind = OIR_OPERAND_BLOCK; operands[5].reference_id = 4u;
        operands[6].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[6].immediate = 9u;
        operands[7].kind = OIR_OPERAND_BLOCK; operands[7].reference_id = 4u;
        operands[8].kind = OIR_OPERAND_VALUE; operands[8].reference_id = 2u;
        operands[9].kind = OIR_OPERAND_VALUE; operands[9].reference_id = 3u;
        operands[10].kind = OIR_OPERAND_VALUE; operands[10].reference_id = 4u;
    }
    if (variant == 23) {
        /* SHR uses an i32 left/result and an independent u64 shift-count value. */
        blocks[0].instruction_count = 3u;
        blocks[1].first_instruction = 3u;
        values[1].type_id = 4u;
        values[1].defining_instruction_id = 2u;
        values[2].id = 3u;
        values[2].type_id = 1u;
        values[2].defining_instruction_id = 4u;
        instructions[1].id = 2u;
        instructions[1].opcode_id = OIR_OP_CONST_INT;
        instructions[1].result_value_id = 2u;
        instructions[1].first_operand = 1u;
        instructions[1].operand_count = 1u;
        instructions[2].id = 3u;
        instructions[2].block_id = 1u;
        instructions[2].opcode_id = OIR_OP_BRANCH;
        instructions[2].result_value_id = 0u;
        instructions[2].first_operand = 2u;
        instructions[2].operand_count = 1u;
        instructions[3].id = 4u;
        instructions[3].opcode_id = OIR_OP_BIT_SHR;
        instructions[3].result_value_id = 3u;
        instructions[3].first_operand = 3u;
        instructions[3].operand_count = 2u;
        instructions[4].id = 5u;
        instructions[4].block_id = 2u;
        instructions[4].opcode_id = OIR_OP_RETURN;
        instructions[4].first_operand = 5u;
        instructions[4].operand_count = 1u;
        operands[1].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
        operands[1].immediate = 2u;
        operands[2].kind = OIR_OPERAND_BLOCK;
        operands[2].reference_id = 2u;
        operands[3].kind = OIR_OPERAND_VALUE;
        operands[3].reference_id = 1u;
        operands[4].kind = OIR_OPERAND_VALUE;
        operands[4].reference_id = 2u;
        operands[5].kind = OIR_OPERAND_VALUE;
        operands[5].reference_id = 3u;
    }
    if (variant == 10) {
        /* Return value 1 instead of ADD result 2; value 2 is now unused. */
        operands[4].reference_id = 1u;
    }

    if (variant == 2) {
        /* The branch is structurally valid, but its target belongs to function 2. */
        blocks[1].function_id = 2u;
    } else if (variant == 3) {
        /* Function 2 names block 2 as its entry, but block 2 belongs to function 1. */
        blocks[1].function_id = 1u;
    } else if (variant == 5) {
        /* A structurally decodable block with no terminator must be rejected. */
        blocks[0].id = 1u; blocks[0].function_id = 1u;
        blocks[0].first_instruction = 0u; blocks[0].instruction_count = 2u;
        values[0].id = 1u; values[0].type_id = 1u; values[0].defining_instruction_id = 1u;
        values[1].id = 2u; values[1].type_id = 1u; values[1].defining_instruction_id = 2u;
        instructions[0].id = 1u; instructions[0].block_id = 1u;
        instructions[0].opcode_id = OIR_OP_CONST_INT; instructions[0].result_value_id = 1u;
        instructions[0].first_operand = 0u; instructions[0].operand_count = 1u;
        instructions[1].id = 2u; instructions[1].block_id = 1u;
        instructions[1].opcode_id = OIR_OP_CONST_INT; instructions[1].result_value_id = 2u;
        instructions[1].first_operand = 1u; instructions[1].operand_count = 1u;
        operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 7u;
        operands[1].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[1].immediate = 9u;
    }
    if (variant == 10) {
        /* Return value 1 instead of ADD result 2; value 2 is now unused. */
        operands[4].reference_id = 1u;
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = variant == 23 ? 4u : 3u;
    input.functions = functions; input.function_count =
        (variant == 2 || variant == 3) ? 2u : 1u;
    input.blocks = blocks; input.block_count = block_count;
    input.values = values; input.value_count = value_count;
    input.instructions = instructions; input.instruction_count = instruction_count;
    input.operands = operands; input.operand_count = operand_count;
    input.strings = strings; input.strings_length =
        (variant == 2 || variant == 3) ? 9u : 4u;
    if (variant == 19 || variant == 20 || variant == 22)
        instructions[2].opcode_id = variant == 19 ? OIR_OP_BIT_AND :
            (variant == 20 ? OIR_OP_BIT_SHL : OIR_OP_BIT_SHR);
    assert(oir_module_write(module_bytes, sizeof(module_bytes), &input,
        &module_length) == OIR_STATUS_OK);
    if (variant == 19 || variant == 20 || variant == 22 || variant == 23) {
        OirModuleView opcode_check;
        OirModuleInstruction opcode_instruction;
        uint32_t opcode_index = variant == 23 ? 3u : 2u;
        assert(oir_module_open(module_bytes, module_length, &opcode_check) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&opcode_check, opcode_index, &opcode_instruction) == OIR_STATUS_OK);
        assert(opcode_instruction.opcode_id == (variant == 19 ? OIR_OP_BIT_AND :
            (variant == 20 ? OIR_OP_BIT_SHL : OIR_OP_BIT_SHR)));
        if (variant == 22 || variant == 23) {
            OirModuleOperand shift_lhs, shift_rhs;
            OirModuleValue lhs_value, rhs_value, shift_result;
            uint32_t lhs_index = variant == 23 ? 3u : 2u;
            uint32_t rhs_index = variant == 23 ? 4u : 3u;
            assert(opcode_instruction.result_value_id == (variant == 23 ? 3u : 2u));
            assert(opcode_instruction.first_operand == lhs_index &&
                opcode_instruction.operand_count == 2u);
            assert(oir_module_get_operand(&opcode_check, lhs_index, &shift_lhs) == OIR_STATUS_OK);
            assert(oir_module_get_operand(&opcode_check, rhs_index, &shift_rhs) == OIR_STATUS_OK);
            assert(shift_lhs.kind == OIR_OPERAND_VALUE && shift_lhs.reference_id == 1u);
            assert(shift_rhs.kind == OIR_OPERAND_VALUE && shift_rhs.reference_id == (variant == 23 ? 2u : 1u));
            assert(oir_module_get_value(&opcode_check, 0u, &lhs_value) == OIR_STATUS_OK);
            assert(oir_module_get_value(&opcode_check, variant == 23 ? 2u : 1u, &shift_result) == OIR_STATUS_OK);
            assert(lhs_value.type_id == 1u && shift_result.type_id == 1u);
            assert(oir_module_get_value(&opcode_check, variant == 23 ? 1u : 0u, &rhs_value) == OIR_STATUS_OK);
            assert(rhs_value.type_id == (variant == 23 ? 4u : 1u));
        }
    }

    /* Patch only after the codec writer has emitted a valid wire payload.
       These malformed semantic relationships belong to the independent verifier. */
    if (variant == 19 || variant == 20 || variant == 21 || variant == 22) {
        size_t values_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u;
        /* Opcode variants are assigned to the in-memory record before serialization. */
        if (variant == 21) {
            /* Result type differs from the integer left operand. */
            test_put_u32(module_bytes + values_offset + 16u + 4u, 2u);
        }
    } else if (variant == 4) {
        size_t instructions_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u + (size_t)value_count * 16u;
        test_put_u32(module_bytes + instructions_offset + 2u * 24u + 12u, 1u);
    } else if (variant == 6) {
        size_t instructions_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u + (size_t)value_count * 16u;
        size_t operands_offset = instructions_offset +
            (size_t)instruction_count * 24u;
        /* The codec's shared opcode registry rejects this malformed wire shape. */
        test_put_u32(module_bytes + instructions_offset + 2u * 24u + 20u, 3u);
        test_put_u32(module_bytes + operands_offset + 4u * 16u,
            OIR_OPERAND_INTEGER_IMMEDIATE);
    } else if (variant == 7) {
        /* A nonzero but unsupported integer width passes the wire codec. */
        test_put_u32(module_bytes + 36u + 6u, 24u);
    } else if (variant == 8) {
        size_t blocks_offset = 36u + 3u * 12u + 20u;
        /* Block 2 overlaps block 1's final instruction range. */
        test_put_u32(module_bytes + blocks_offset + 16u + 8u, 1u);
    } else if (variant == 9) {
        size_t values_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u;
        /* ADD's result is boolean rather than a numeric type. */
        test_put_u32(module_bytes + values_offset + 16u + 4u, 2u);
    } else if (variant == 11) {
        /* Two independent type records are invalid in the same payload. */
        test_put_u32(module_bytes + 36u + 6u, 24u);
        test_put_u32(module_bytes + 36u + 12u + 6u, 8u);
    } else if (variant == 12) {
        size_t values_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u;
        /* Both values incorrectly use the function type as a runtime value type. */
        test_put_u32(module_bytes + values_offset + 4u, 3u);
        test_put_u32(module_bytes + values_offset + 16u + 4u, 3u);
    } else if (variant == 13) {
        size_t instructions_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u + (size_t)value_count * 16u;
        size_t operands_offset = instructions_offset +
            (size_t)instruction_count * 24u;
        /* Convert instruction 2's valid branch into a result-producing CALL.
           It reuses value 1, whose unique definition remains instruction 1. */
        module_bytes[instructions_offset + 1u * 24u + 8u] =
            (uint8_t)(OIR_OP_CALL & 0xffu);
        module_bytes[instructions_offset + 1u * 24u + 9u] =
            (uint8_t)(OIR_OP_CALL >> 8);
        test_put_u32(module_bytes + instructions_offset + 1u * 24u + 12u, 1u);
        test_put_u32(module_bytes + operands_offset + 1u * 16u,
            OIR_OPERAND_FUNCTION);
        test_put_u32(module_bytes + operands_offset + 1u * 16u + 4u, 1u);
    } else if (variant == 14) {
        size_t values_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u;
        /* Both type records remain valid, but two instructions violate their
           own opcode-local result/operand type contracts. */
        test_put_u32(module_bytes + values_offset + 4u, 2u);
        test_put_u32(module_bytes + values_offset + 16u + 4u, 2u);
    } else if (variant >= 15 && variant <= 17) {
        size_t values_offset = 36u + 3u * 12u + 20u +
            (size_t)block_count * 16u;
        size_t instructions_offset = values_offset +
            (size_t)value_count * 16u;
        size_t operands_offset = instructions_offset +
            (size_t)instruction_count * 24u;
        /* Convert instruction 3 into a record-local NEG/CMP/CAST contract case. */
        if (variant == 15) {
            module_bytes[instructions_offset + 2u * 24u + 8u] =
                (uint8_t)(OIR_OP_NEG & 0xffu);
            module_bytes[instructions_offset + 2u * 24u + 9u] =
                (uint8_t)(OIR_OP_NEG >> 8);
            test_put_u32(module_bytes + instructions_offset + 2u * 24u + 20u, 1u);
            test_put_u32(module_bytes + values_offset + 16u + 4u, 2u);
        } else if (variant == 16) {
            module_bytes[instructions_offset + 2u * 24u + 8u] =
                (uint8_t)(OIR_OP_CMP_EQ & 0xffu);
            module_bytes[instructions_offset + 2u * 24u + 9u] =
                (uint8_t)(OIR_OP_CMP_EQ >> 8);
            test_put_u32(module_bytes + values_offset + 16u + 4u, 1u);
        } else {
            module_bytes[instructions_offset + 2u * 24u + 8u] =
                (uint8_t)(OIR_OP_CAST & 0xffu);
            module_bytes[instructions_offset + 2u * 24u + 9u] =
                (uint8_t)(OIR_OP_CAST >> 8);
            test_put_u32(module_bytes + instructions_offset + 2u * 24u + 20u, 2u);
            test_put_u32(module_bytes + operands_offset + 3u * 16u,
                OIR_OPERAND_TYPE);
            test_put_u32(module_bytes + operands_offset + 3u * 16u + 4u, 2u);
        }
    }

    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + module_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR_LEGACY;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 502u + (uint32_t)variant;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD; section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = module_bytes; section.length = module_length;
    assert(oir_artifact_write(artifact, artifact_capacity, &header,
        &section, 1u, out_length) == OIR_STATUS_OK);
    *out = artifact;
    return 1;
}

static void assert_last_diagnostic_code(const OccDiagnosticCollector* diagnostics,
    uint32_t expected_code, const char* expected_context) {
    OccDiagnosticView view;
    size_t count = occ_diagnostics_count(diagnostics);
    assert(count > 0u);
    assert(occ_diagnostics_get(diagnostics, count - 1u, &view));
    if (view.record->code != expected_code) {
        fprintf(stderr, "diagnostic mismatch: actual=%u expected=%u message=%s\n",
            view.record->code, expected_code, view.message ? view.message : "(null)");
    }
    assert(view.record->code == expected_code);
    (void)expected_context; /* Diagnostic prose is not a stable verifier contract. */
}

static void assert_last_diagnostic_hint(const OccDiagnosticCollector* diagnostics,
    const char* expected_hint) {
    OccDiagnosticView view;
    size_t count = occ_diagnostics_count(diagnostics);
    assert(count > 0u);
    assert(occ_diagnostics_get(diagnostics, count - 1u, &view));
    assert(view.hint != NULL);
    assert(strstr(view.hint, expected_hint) != NULL);
}


static int build_block_parameter_artifact(uint8_t** out, size_t* out_length,
    int variant) {
    static const uint8_t strings[] = "main";
    OirModuleType types[3];
    OirModuleFunction function;
    OirModuleBlock blocks[2];
    OirModuleValue values[3];
    OirModuleInstruction instructions[3];
    OirModuleOperand operands[4];
    OirModuleFunctionSignature signature;
    uint32_t parameter_type = variant == 2 ? 2u : 1u;
    uint32_t merge_type = variant == 3 ? 2u : 1u;
    OirModuleBlockParameter block_parameters[2];
    OirModuleEdgeArgument edge_argument;
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[2048];
    uint8_t* artifact;
    size_t module_length = 0u, artifact_capacity;

    memset(types,0,sizeof(types));
    types[0].id=1u; types[0].kind=OIR_MODULE_TYPE_INTEGER; types[0].bit_width=32u; types[0].flags=OIR_MODULE_TYPE_FLAG_SIGNED;
    types[1].id=2u; types[1].kind=OIR_MODULE_TYPE_INTEGER; types[1].bit_width=64u;
    types[2].id=3u; types[2].kind=OIR_MODULE_TYPE_FUNCTION;
    memset(&function,0,sizeof(function));
    function.id=1u; function.name_length=4u; function.function_type_id=3u; function.entry_block_id=1u;
    memset(blocks,0,sizeof(blocks));
    blocks[0].id=1u; blocks[0].function_id=1u; blocks[0].first_instruction=0u; blocks[0].instruction_count=1u;
    blocks[1].id=2u; blocks[1].function_id=1u; blocks[1].first_instruction=1u; blocks[1].instruction_count=2u;
    memset(values,0,sizeof(values));
    values[0].id=1u; values[0].type_id=1u; values[0].defining_instruction_id=0u;
    values[1].id=2u; values[1].type_id=merge_type; values[1].defining_instruction_id=0u;
    values[2].id=3u; values[2].type_id=merge_type; values[2].defining_instruction_id=2u;
    memset(instructions,0,sizeof(instructions));
    instructions[0].id=1u; instructions[0].block_id=1u; instructions[0].opcode_id=OIR_OP_BRANCH; instructions[0].first_operand=0u; instructions[0].operand_count=1u;
    instructions[1].id=2u; instructions[1].block_id=2u; instructions[1].opcode_id=OIR_OP_ADD; instructions[1].result_value_id=3u; instructions[1].first_operand=1u; instructions[1].operand_count=2u;
    instructions[2].id=3u; instructions[2].block_id=2u; instructions[2].opcode_id=OIR_OP_RETURN; instructions[2].first_operand=3u; instructions[2].operand_count=1u;
    memset(operands,0,sizeof(operands));
    operands[0].kind=OIR_OPERAND_BLOCK; operands[0].reference_id=2u;
    operands[1].kind=OIR_OPERAND_VALUE; operands[1].reference_id=2u;
    operands[2].kind=OIR_OPERAND_VALUE; operands[2].reference_id=2u;
    operands[3].kind=OIR_OPERAND_VALUE; operands[3].reference_id=3u;
    memset(&signature,0,sizeof(signature));
    signature.function_type_id=3u; signature.return_type_id=merge_type;
    signature.first_parameter_type=0u; signature.parameter_count=1u;
    signature.calling_convention=OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    memset(block_parameters,0,sizeof(block_parameters));
    block_parameters[0].block_id=1u; block_parameters[0].parameter_index=0u; block_parameters[0].value_id=1u;
    block_parameters[1].block_id=2u; block_parameters[1].parameter_index=0u; block_parameters[1].value_id=2u;
    memset(&edge_argument,0,sizeof(edge_argument));
    edge_argument.terminator_instruction_id=variant==4 ? 2u : 1u; edge_argument.successor_index=variant==5 ? 1u : 0u;
    edge_argument.argument_index=0u; edge_argument.value_id=1u;
    memset(&input,0,sizeof(input));
    input.types=types; input.type_count=3u;
    input.functions=&function; input.function_count=1u;
    input.blocks=blocks; input.block_count=2u;
    input.values=values; input.value_count=3u;
    input.instructions=instructions; input.instruction_count=3u;
    input.operands=operands; input.operand_count=4u;
    input.strings=strings; input.strings_length=4u;
    input.schema_minor=5u;
    input.function_signatures=&signature; input.function_signature_count=1u;
    input.parameter_type_ids=&parameter_type; input.parameter_type_count=1u;
    input.block_parameters=block_parameters; input.block_parameter_count=2u;
    input.edge_arguments=variant==1 ? NULL : &edge_argument;
    input.edge_argument_count=variant==1 ? 0u : 1u;
    assert(oir_module_write(module_bytes,sizeof(module_bytes),&input,&module_length)==OIR_STATUS_OK);
    artifact_capacity=OIR_HEADER_SIZE+OIR_SECTION_HEADER_SIZE+module_length;
    artifact=(uint8_t*)malloc(artifact_capacity);
    if(!artifact)return 0;
    memset(&header,0,sizeof(header));
    header.container_major=OIR_CONTAINER_MAJOR; header.container_minor=OIR_CONTAINER_MINOR;
    header.artifact_kind=OIR_KIND_MODULE; header.payload_schema_major=OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor=5u; header.producer_stage_id=OCC_STAGE_OIR_LOWERING;
    header.validity=OIR_VALIDITY_VALID; header.job_id=750u+(uint32_t)variant;
    memset(&section,0,sizeof(section)); section.type=OIR_SECTION_PAYLOAD;
    section.version=1u; section.flags=OIR_SECTION_FLAG_REQUIRED;
    section.data=module_bytes; section.length=module_length;
    *out=artifact; *out_length=artifact_capacity;
    assert(oir_artifact_write(artifact,artifact_capacity,&header,&section,1u,out_length)==OIR_STATUS_OK);
    return 1;
}

static int build_block_parameter_cfg_artifact(uint8_t** out, size_t* out_length,
    int loop_case) {
    static const uint8_t strings[] = "main";
    OirModuleType types[3];
    OirModuleFunction function;
    OirModuleBlock blocks[4];
    OirModuleValue values[7];
    OirModuleInstruction instructions[9];
    OirModuleOperand operands[13];
    OirModuleFunctionSignature signature;
    uint32_t parameter_type=1u;
    OirModuleBlockParameter block_parameters[2];
    OirModuleEdgeArgument edge_arguments[2];
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[4096];
    uint8_t* artifact;
    uint32_t block_count=loop_case?4u:4u;
    uint32_t value_count=loop_case?5u:7u;
    uint32_t instruction_count=loop_case?7u:9u;
    uint32_t operand_count=loop_case?10u:13u;
    size_t module_length=0u,artifact_capacity;

    memset(types,0,sizeof(types));
    types[0].id=1u; types[0].kind=OIR_MODULE_TYPE_INTEGER; types[0].bit_width=32u; types[0].flags=OIR_MODULE_TYPE_FLAG_SIGNED;
    types[1].id=2u; types[1].kind=OIR_MODULE_TYPE_BOOLEAN; types[1].bit_width=1u;
    types[2].id=3u; types[2].kind=OIR_MODULE_TYPE_FUNCTION;
    memset(&function,0,sizeof(function));
    function.id=1u; function.name_length=4u; function.function_type_id=3u; function.entry_block_id=1u;
    memset(blocks,0,sizeof(blocks));
    memset(values,0,sizeof(values));
    memset(instructions,0,sizeof(instructions));
    memset(operands,0,sizeof(operands));
    memset(block_parameters,0,sizeof(block_parameters));
    memset(edge_arguments,0,sizeof(edge_arguments));
    memset(&signature,0,sizeof(signature));
    signature.function_type_id=3u; signature.return_type_id=1u;
    signature.first_parameter_type=0u; signature.parameter_count=1u;
    signature.calling_convention=OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    block_parameters[0].block_id=1u; block_parameters[0].parameter_index=0u; block_parameters[0].value_id=1u;

    if (!loop_case) {
        blocks[0].id=1u; blocks[0].function_id=1u; blocks[0].first_instruction=0u; blocks[0].instruction_count=2u;
        blocks[1].id=2u; blocks[1].function_id=1u; blocks[1].first_instruction=2u; blocks[1].instruction_count=3u;
        blocks[2].id=3u; blocks[2].function_id=1u; blocks[2].first_instruction=5u; blocks[2].instruction_count=3u;
        blocks[3].id=4u; blocks[3].function_id=1u; blocks[3].first_instruction=8u; blocks[3].instruction_count=1u;
        values[0].id=1u; values[0].type_id=1u;
        values[1].id=2u; values[1].type_id=2u; values[1].defining_instruction_id=1u;
        values[2].id=3u; values[2].type_id=1u; values[2].defining_instruction_id=3u;
        values[3].id=4u; values[3].type_id=1u; values[3].defining_instruction_id=4u;
        values[4].id=5u; values[4].type_id=1u; values[4].defining_instruction_id=6u;
        values[5].id=6u; values[5].type_id=1u; values[5].defining_instruction_id=7u;
        values[6].id=7u; values[6].type_id=1u;
        block_parameters[1].block_id=4u; block_parameters[1].parameter_index=0u; block_parameters[1].value_id=7u;
        instructions[0]=(OirModuleInstruction){1u,1u,OIR_OP_CONST_BOOL,0u,2u,0u,1u};
        instructions[1]=(OirModuleInstruction){2u,1u,OIR_OP_COND_BRANCH,0u,0u,1u,3u};
        instructions[2]=(OirModuleInstruction){3u,2u,OIR_OP_CONST_INT,0u,3u,4u,1u};
        instructions[3]=(OirModuleInstruction){4u,2u,OIR_OP_ADD,0u,4u,5u,2u};
        instructions[4]=(OirModuleInstruction){5u,2u,OIR_OP_BRANCH,0u,0u,7u,1u};
        instructions[5]=(OirModuleInstruction){6u,3u,OIR_OP_CONST_INT,0u,5u,8u,1u};
        instructions[6]=(OirModuleInstruction){7u,3u,OIR_OP_ADD,0u,6u,9u,2u};
        instructions[7]=(OirModuleInstruction){8u,3u,OIR_OP_BRANCH,0u,0u,11u,1u};
        instructions[8]=(OirModuleInstruction){9u,4u,OIR_OP_RETURN,0u,0u,12u,1u};
        operands[0]=(OirModuleOperand){OIR_OPERAND_INTEGER_IMMEDIATE,0u,1u};
        operands[1]=(OirModuleOperand){OIR_OPERAND_VALUE,2u,0u};
        operands[2]=(OirModuleOperand){OIR_OPERAND_BLOCK,2u,0u};
        operands[3]=(OirModuleOperand){OIR_OPERAND_BLOCK,3u,0u};
        operands[4]=(OirModuleOperand){OIR_OPERAND_INTEGER_IMMEDIATE,0u,10u};
        operands[5]=(OirModuleOperand){OIR_OPERAND_VALUE,1u,0u};
        operands[6]=(OirModuleOperand){OIR_OPERAND_VALUE,3u,0u};
        operands[7]=(OirModuleOperand){OIR_OPERAND_BLOCK,4u,0u};
        operands[8]=(OirModuleOperand){OIR_OPERAND_INTEGER_IMMEDIATE,0u,20u};
        operands[9]=(OirModuleOperand){OIR_OPERAND_VALUE,1u,0u};
        operands[10]=(OirModuleOperand){OIR_OPERAND_VALUE,5u,0u};
        operands[11]=(OirModuleOperand){OIR_OPERAND_BLOCK,4u,0u};
        operands[12]=(OirModuleOperand){OIR_OPERAND_VALUE,7u,0u};
        edge_arguments[0]=(OirModuleEdgeArgument){5u,0u,0u,4u};
        edge_arguments[1]=(OirModuleEdgeArgument){8u,0u,0u,6u};
    } else {
        blocks[0].id=1u; blocks[0].function_id=1u; blocks[0].first_instruction=0u; blocks[0].instruction_count=1u;
        blocks[1].id=2u; blocks[1].function_id=1u; blocks[1].first_instruction=1u; blocks[1].instruction_count=2u;
        blocks[2].id=3u; blocks[2].function_id=1u; blocks[2].first_instruction=3u; blocks[2].instruction_count=3u;
        blocks[3].id=4u; blocks[3].function_id=1u; blocks[3].first_instruction=6u; blocks[3].instruction_count=1u;
        values[0].id=1u; values[0].type_id=1u;
        values[1].id=2u; values[1].type_id=2u; values[1].defining_instruction_id=2u;
        values[2].id=3u; values[2].type_id=1u;
        values[3].id=4u; values[3].type_id=1u; values[3].defining_instruction_id=4u;
        values[4].id=5u; values[4].type_id=1u; values[4].defining_instruction_id=5u;
        block_parameters[1].block_id=2u; block_parameters[1].parameter_index=0u; block_parameters[1].value_id=3u;
        instructions[0]=(OirModuleInstruction){1u,1u,OIR_OP_BRANCH,0u,0u,0u,1u};
        instructions[1]=(OirModuleInstruction){2u,2u,OIR_OP_CONST_BOOL,0u,2u,1u,1u};
        instructions[2]=(OirModuleInstruction){3u,2u,OIR_OP_COND_BRANCH,0u,0u,2u,3u};
        instructions[3]=(OirModuleInstruction){4u,3u,OIR_OP_CONST_INT,0u,4u,5u,1u};
        instructions[4]=(OirModuleInstruction){5u,3u,OIR_OP_ADD,0u,5u,6u,2u};
        instructions[5]=(OirModuleInstruction){6u,3u,OIR_OP_BRANCH,0u,0u,8u,1u};
        instructions[6]=(OirModuleInstruction){7u,4u,OIR_OP_RETURN,0u,0u,9u,1u};
        operands[0]=(OirModuleOperand){OIR_OPERAND_BLOCK,2u,0u};
        operands[1]=(OirModuleOperand){OIR_OPERAND_INTEGER_IMMEDIATE,0u,0u};
        operands[2]=(OirModuleOperand){OIR_OPERAND_VALUE,2u,0u};
        operands[3]=(OirModuleOperand){OIR_OPERAND_BLOCK,3u,0u};
        operands[4]=(OirModuleOperand){OIR_OPERAND_BLOCK,4u,0u};
        operands[5]=(OirModuleOperand){OIR_OPERAND_INTEGER_IMMEDIATE,0u,1u};
        operands[6]=(OirModuleOperand){OIR_OPERAND_VALUE,3u,0u};
        operands[7]=(OirModuleOperand){OIR_OPERAND_VALUE,4u,0u};
        operands[8]=(OirModuleOperand){OIR_OPERAND_BLOCK,2u,0u};
        operands[9]=(OirModuleOperand){OIR_OPERAND_VALUE,3u,0u};
        edge_arguments[0]=(OirModuleEdgeArgument){1u,0u,0u,1u};
        edge_arguments[1]=(OirModuleEdgeArgument){6u,0u,0u,5u};
    }

    memset(&input,0,sizeof(input));
    input.types=types; input.type_count=3u;
    input.functions=&function; input.function_count=1u;
    input.blocks=blocks; input.block_count=block_count;
    input.values=values; input.value_count=value_count;
    input.instructions=instructions; input.instruction_count=instruction_count;
    input.operands=operands; input.operand_count=operand_count;
    input.strings=strings; input.strings_length=4u;
    input.schema_minor=5u;
    input.function_signatures=&signature; input.function_signature_count=1u;
    input.parameter_type_ids=&parameter_type; input.parameter_type_count=1u;
    input.block_parameters=block_parameters; input.block_parameter_count=2u;
    input.edge_arguments=edge_arguments; input.edge_argument_count=2u;
    assert(oir_module_write(module_bytes,sizeof(module_bytes),&input,&module_length)==OIR_STATUS_OK);
    artifact_capacity=OIR_HEADER_SIZE+OIR_SECTION_HEADER_SIZE+module_length;
    artifact=(uint8_t*)malloc(artifact_capacity);
    if(!artifact)return 0;
    memset(&header,0,sizeof(header));
    header.container_major=OIR_CONTAINER_MAJOR; header.container_minor=OIR_CONTAINER_MINOR;
    header.artifact_kind=OIR_KIND_MODULE; header.payload_schema_major=OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor=5u; header.producer_stage_id=OCC_STAGE_OIR_LOWERING;
    header.validity=OIR_VALIDITY_VALID; header.job_id=760u+(uint32_t)loop_case;
    memset(&section,0,sizeof(section)); section.type=OIR_SECTION_PAYLOAD;
    section.version=1u; section.flags=OIR_SECTION_FLAG_REQUIRED;
    section.data=module_bytes; section.length=module_length;
    *out=artifact; *out_length=artifact_capacity;
    assert(oir_artifact_write(artifact,artifact_capacity,&header,&section,1u,out_length)==OIR_STATUS_OK);
    return 1;
}

static int build_runtime_check_artifact(uint8_t** out, size_t* out_length,
    int variant) {
    static const uint8_t strings[] = "main";
    OirModuleType types[4];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[3];
    OirModuleValue values[3];
    OirModuleInstruction instructions[6];
    OirModuleOperand operands[13];
    OirModuleFunctionSignature signatures[1];
    OirModuleRuntimeCheckObligation obligation;
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t module_bytes[2048];
    uint8_t* artifact;
    size_t module_length = 0u, artifact_capacity;

    memset(types, 0, sizeof(types));
    types[0].id = 1u; types[0].kind = OIR_MODULE_TYPE_INTEGER;
    types[0].bit_width = 32u; types[0].flags = OIR_MODULE_TYPE_FLAG_SIGNED;
    types[1].id = 2u; types[1].kind = OIR_MODULE_TYPE_BOOLEAN;
    types[1].bit_width = 1u;
    types[2].id = 3u; types[2].kind = OIR_MODULE_TYPE_FUNCTION;
    types[3].id = 4u; types[3].kind = OIR_MODULE_TYPE_BYTE;
    types[3].bit_width = 8u;

    memset(functions, 0, sizeof(functions));
    functions[0].id = 1u; functions[0].name_length = 4u;
    functions[0].function_type_id = 3u; functions[0].entry_block_id = 1u;

    memset(blocks, 0, sizeof(blocks));
    blocks[0].id = 1u; blocks[0].function_id = 1u;
    blocks[0].first_instruction = 0u; blocks[0].instruction_count = 3u;
    blocks[1].id = 2u; blocks[1].function_id = 1u;
    blocks[1].first_instruction = 3u; blocks[1].instruction_count = 2u;
    blocks[2].id = 3u; blocks[2].function_id = 1u;
    blocks[2].first_instruction = 5u; blocks[2].instruction_count = 1u;

    memset(values, 0, sizeof(values));
    values[0].id = 1u; values[0].type_id = 1u; values[0].defining_instruction_id = 1u;
    values[1].id = 2u; values[1].type_id = 2u; values[1].defining_instruction_id = 2u;
    values[2].id = 3u; values[2].type_id = 4u; values[2].defining_instruction_id = 4u;

    memset(instructions, 0, sizeof(instructions));
    instructions[0].id = 1u; instructions[0].block_id = 1u;
    instructions[0].opcode_id = OIR_OP_CONST_INT; instructions[0].result_value_id = 1u;
    instructions[0].first_operand = 0u; instructions[0].operand_count = 1u;
    instructions[1].id = 2u; instructions[1].block_id = 1u;
    instructions[1].opcode_id = OIR_OP_CHECK; instructions[1].result_value_id = 2u;
    instructions[1].first_operand = 1u; instructions[1].operand_count = 3u;
    instructions[2].id = 3u; instructions[2].block_id = 1u;
    instructions[2].opcode_id = OIR_OP_COND_BRANCH;
    instructions[2].first_operand = 4u; instructions[2].operand_count = 3u;
    instructions[3].id = 4u; instructions[3].block_id = 2u;
    instructions[3].opcode_id = OIR_OP_CAST; instructions[3].result_value_id = 3u;
    instructions[3].first_operand = 7u; instructions[3].operand_count = 2u;
    instructions[4].id = 5u; instructions[4].block_id = 2u;
    instructions[4].opcode_id = OIR_OP_RETURN;
    instructions[4].first_operand = 9u; instructions[4].operand_count = 1u;
    instructions[5].id = 6u; instructions[5].block_id = 3u;
    instructions[5].opcode_id = OIR_OP_TRAP;
    instructions[5].first_operand = 10u; instructions[5].operand_count = 3u;

    memset(operands, 0, sizeof(operands));
    operands[0].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[0].immediate = 42u;
    operands[1].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[1].immediate = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
    operands[2].kind = OIR_OPERAND_VALUE; operands[2].reference_id = 1u;
    operands[3].kind = OIR_OPERAND_TYPE; operands[3].reference_id = 4u;
    operands[4].kind = OIR_OPERAND_VALUE; operands[4].reference_id = 2u;
    operands[5].kind = OIR_OPERAND_BLOCK; operands[5].reference_id = 2u;
    operands[6].kind = OIR_OPERAND_BLOCK; operands[6].reference_id = 3u;
    operands[7].kind = OIR_OPERAND_VALUE; operands[7].reference_id = 1u;
    operands[8].kind = OIR_OPERAND_TYPE; operands[8].reference_id = 4u;
    operands[9].kind = OIR_OPERAND_VALUE; operands[9].reference_id = 3u;
    operands[10].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[10].immediate = OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE;
    operands[11].kind = OIR_OPERAND_INTEGER_IMMEDIATE; operands[11].immediate = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
    operands[12].kind = OIR_OPERAND_VALUE; operands[12].reference_id = 1u;

    memset(signatures, 0, sizeof(signatures));
    signatures[0].function_type_id = 3u;
    signatures[0].return_type_id = 4u;
    signatures[0].calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;

    memset(&obligation, 0, sizeof(obligation));
    obligation.obligation_id = 1u;
    obligation.check_kind_id = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
    obligation.flags = OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED;
    obligation.source_node_id = 17u;
    obligation.subject_instruction_id = 4u;
    obligation.subject_operand_ordinal = 0u;
    obligation.checked_value_id = 1u;
    obligation.constraint_type_id = 4u;
    obligation.check_instruction_id = 2u;
    obligation.branch_instruction_id = 3u;
    obligation.trap_instruction_id = 6u;

    if (variant == 1) obligation.checked_value_id = 2u;
    if (variant == 2) obligation.branch_instruction_id = 4u;
    if (variant == 3) {
        operands[5].reference_id = 3u;
        operands[6].reference_id = 2u;
    }
    if (variant == 4) operands[10].immediate = OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS;
    if (variant == 6) operands[12].reference_id = 2u;
    if (variant == 7) {
        operands[1].immediate = 999u;
        operands[11].immediate = 999u;
        obligation.check_kind_id = 999u;
    }
    if (variant == 9) obligation.subject_operand_ordinal = 1u;
    if (variant == 10) {
        instructions[5].opcode_id = OIR_OP_UNREACHABLE;
        instructions[5].first_operand = 0u;
        instructions[5].operand_count = 0u;
    }
    if (variant == 11) {
        /* CHECK's constraint type must match the protected CAST target type. */
        operands[3].reference_id = 1u;
        obligation.constraint_type_id = 1u;
    }
    if (variant == 12) {
        /* A second predecessor must not bypass the checked success edge. */
        instructions[4].opcode_id = OIR_OP_BRANCH;
        instructions[4].operand_count = 1u;
        operands[9].kind = OIR_OPERAND_BLOCK;
        operands[9].reference_id = 3u;
    }

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 4u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 3u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 13u;
    input.strings = strings; input.strings_length = 4u;
    input.schema_minor = 4u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.runtime_check_obligations = variant == 5 ? NULL : &obligation;
    input.runtime_check_obligation_count = variant == 5 ? 0u : 1u;
    input.check_registry_major = variant == 5 ? 0u : (variant == 8 ? 2u : 1u);
    input.check_registry_minor = variant == 5 ? 0u : 0u;
    input.fault_registry_major = variant == 5 ? 0u : 1u;
    input.fault_registry_minor = variant == 5 ? 0u : 0u;

    assert(oir_module_write(module_bytes, sizeof(module_bytes), &input,
        &module_length) == OIR_STATUS_OK);
    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + module_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 4u;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 700u + (uint32_t)variant;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = module_bytes;
    section.length = module_length;
    *out = artifact;
    *out_length = artifact_capacity;
    assert(oir_artifact_write(artifact, artifact_capacity, &header,
        &section, 1u, out_length) == OIR_STATUS_OK);
    return 1;
}

int main(int argc, char** argv) {
    OccLoadedStageModule loaded;
    OccDiagnosticCollector diagnostics;
    uint8_t *input = NULL, *output = NULL;
    size_t input_length = 0u, output_length = 0u;
    OirArtifactView artifact, input_artifact;
    OirSectionView input_section, output_section;
    uint8_t* input_snapshot = NULL;
    char error[256];

    assert(argc == 2);
    occ_diagnostics_init(&diagnostics);
    assert(occ_module_loader_open(&loaded, argv[1], error, sizeof(error)) ==
        OCC_MODULE_LOADER_OK);
    assert(loaded.module->descriptor.module_id == 0x00010006u);
    assert(loaded.module->descriptor.stage_id == OCC_STAGE_OIR_VERIFY);
    assert(loaded.module->descriptor.output_artifact_kind == OIR_KIND_MODULE);

    assert(build_module_artifact(&input, &input_length, 0));
    input_snapshot = (uint8_t*)malloc(input_length);
    assert(input_snapshot != NULL);
    memcpy(input_snapshot, input, input_length);
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
    }
    assert(oir_artifact_open(input, input_length, &input_artifact) == OIR_STATUS_OK);
    assert(oir_artifact_open(output, output_length, &artifact) == OIR_STATUS_OK);
    assert(input_artifact.section_count == artifact.section_count);
    for (uint32_t section_index = 0u; section_index < input_artifact.section_count; ++section_index) {
        assert(oir_artifact_get_section(&input_artifact, section_index, &input_section) == OIR_STATUS_OK);
        assert(oir_artifact_get_section(&artifact, section_index, &output_section) == OIR_STATUS_OK);
        assert(input_section.type == output_section.type);
        assert(input_section.version == output_section.version);
        assert(input_section.flags == output_section.flags);
        assert(input_section.length == output_section.length);
        assert(memcmp(input_section.data, output_section.data,
            (size_t)input_section.length) == 0);
    }
    assert(memcmp(input, input_snapshot, input_length) == 0);
    free(input_snapshot); input_snapshot = NULL;
    assert(artifact.header.artifact_kind == OIR_KIND_MODULE);
    assert(artifact.header.payload_schema_major == OIR_MODULE_SCHEMA_MAJOR);
    assert(artifact.header.payload_schema_minor == OIR_MODULE_SCHEMA_MINOR_LEGACY);
    assert(artifact.header.producer_stage_id == OCC_STAGE_OIR_VERIFY);
    assert(artifact.header.validity == OIR_VALIDITY_VALID);
    assert(artifact.header.job_id == 501u);
    free(output); output = NULL; output_length = 0u;
    free(input); input = NULL; input_length = 0u;

    /* A module carrying SOURCE_MAP cannot be verified without its Semantic AST. */
    assert(build_module_artifact(&input,&input_length,9));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input,0,sizeof(stage_input));
        stage_input.bytes=input; stage_input.length=input_length;
        assert(occ_module_loader_invoke(&loaded,&stage_input,1u,501u,
            &diagnostics,256u,1024u*1024u,&output,&output_length)==
            OCC_MODULE_LOADER_INVOKE_FAILED);
    }
    assert(output==NULL&&output_length==0u);
    assert_last_diagnostic_code(&diagnostics,8628u,NULL);
    free(input); input=NULL; input_length=0u;

    /* Schema 1.3 CALL accepts matching argument/result types. */
    assert(build_module_artifact(&input, &input_length, 3));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
    }
    free(input); input = NULL; input_length = 0u;
    free(output); output = NULL; output_length = 0u;

    /* Schema 1.3 CALL rejects an argument whose type differs from the signature. */
    assert(build_module_artifact(&input, &input_length, 4));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
    }
    assert(output == NULL && output_length == 0u);
    assert_last_diagnostic_code(&diagnostics, 8616u, "instruction=3");
    free(input); input = NULL; input_length = 0u;

    /* CALL rejects argument-count, return-type/result-presence and bad-callee cases. */
    {
        const int variants[] = {5, 6, 7, 8};
        size_t k;
        for (k = 0u; k < 4u; ++k) {
            OccModuleArtifactInputV1 stage_input;
            assert(build_module_artifact(&input, &input_length, variants[k]));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = input; stage_input.length = input_length;
            assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
                &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
                OCC_MODULE_LOADER_INVOKE_FAILED);
            assert(output == NULL && output_length == 0u);
            assert_last_diagnostic_code(&diagnostics, 8616u, "instruction=3");
            free(input); input = NULL; input_length = 0u;
        }
    }

    /* Reject the previous payload schema with an explicit active-schema diagnostic. */
    assert(build_module_artifact(&input, &input_length, 2));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
    }
    assert(output == NULL && output_length == 0u);
    assert_last_diagnostic_code(&diagnostics, 8601u, "OIR_MODULE 1.2, 1.3 or 1.4");
    free(input); input = NULL; input_length = 0u;

    /* The wire codec accepts the record shape, but the SSA use precedes its
       definition. The independent verifier must reject it. */
    assert(build_module_artifact(&input, &input_length, 1));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
    }
    assert(output == NULL);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) >= 1u);
    assert_last_diagnostic_code(&diagnostics, 8620u, "value=2");
    assert_last_diagnostic_hint(&diagnostics, "Suggested fix:");
    assert_last_diagnostic_hint(&diagnostics, "Define the value before its use");
    free(input); input = NULL; input_length = 0u; output = NULL; output_length = 0u;

    /* A definition in a predecessor block must dominate its downstream use. */
    assert(build_cfg_module_artifact(&input, &input_length, 0));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 502u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
    }
    assert(oir_artifact_open(output, output_length, &artifact) == OIR_STATUS_OK);
    assert(artifact.header.producer_stage_id == OCC_STAGE_OIR_VERIFY);
    free(input); input = NULL; input_length = 0u;
    free(output); output = NULL; output_length = 0u;

    /* Neither branch-local value dominates the join block. */
    assert(build_cfg_module_artifact(&input, &input_length, 1));
    {
        OccModuleArtifactInputV1 stage_input;
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 503u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
    }
    assert(output == NULL);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) >= 2u);
    assert_last_diagnostic_code(&diagnostics, 8620u, "value=2");
    free(input); input = NULL; input_length = 0u;

    /* Reject malformed CFG ownership, function entries, SSA definitions, terminators,
       opcode wire shapes, type records, overlapping block ranges and opcode types. */
    {
        static const uint32_t expected_codes[] = {
            0u, 0u, 8617u, 8613u, 8614u, 8618u, 8609u, 8610u, 8612u, 8616u
        };
        int variant;
        for (variant = 2; variant <= 9; ++variant) {
            OccModuleArtifactInputV1 stage_input;
            assert(build_cfg_module_artifact(&input, &input_length, variant));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = input; stage_input.length = input_length;
            assert(occ_module_loader_invoke(&loaded, &stage_input, 1u,
                502u + (uint32_t)variant, &diagnostics, 256u,
                1024u * 1024u, &output, &output_length) ==
                OCC_MODULE_LOADER_INVOKE_FAILED);
            assert(output == NULL && output_length == 0u);
            assert_last_diagnostic_code(&diagnostics, expected_codes[variant], NULL);
            if (variant == 3) {
                assert_last_diagnostic_hint(&diagnostics, "passes were skipped");
                assert_last_diagnostic_hint(&diagnostics, "entry_block_id");
            }
            if (variant == 6)
                assert_last_diagnostic_hint(&diagnostics, "canonical OIR writer");
            if (variant == 9) {
                assert_last_diagnostic_hint(&diagnostics, "dominance and SSA-use passes were skipped");
                assert_last_diagnostic_hint(&diagnostics, "matching numeric types");
            }
            free(input); input = NULL; input_length = 0u;
        }
    }

    /* Independent invalid type records are aggregated; dependent passes stop. */
    {
        OccModuleArtifactInputV1 stage_input;
        OccDiagnosticView first_type_error, second_type_error;
        size_t errors_before = occ_diagnostics_count_severity(&diagnostics,
            OCC_DIAG_ERROR);
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_cfg_module_artifact(&input, &input_length, 11));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 513u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) ==
            errors_before + 2u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 2u);
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before,
            &first_type_error));
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before + 1u,
            &second_type_error));
        assert(first_type_error.record->code == 8610u);
        assert(second_type_error.record->code == 8610u);
        assert(strstr(first_type_error.message, "type=1") != NULL);
        assert(strstr(second_type_error.message, "type=2") != NULL);
        assert(first_type_error.hint != NULL &&
            strstr(first_type_error.hint, "passes were skipped") != NULL);
        free(input); input = NULL; input_length = 0u;
    }

    /* Independent malformed SSA value records are reported together. */
    {
        OccModuleArtifactInputV1 stage_input;
        OccDiagnosticView first_ssa_error, second_ssa_error;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_cfg_module_artifact(&input, &input_length, 12));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 514u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 2u);
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before,
            &first_ssa_error));
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before + 1u,
            &second_ssa_error));
        assert(first_ssa_error.record->code == 8614u);
        assert(second_ssa_error.record->code == 8614u);
        assert(strstr(first_ssa_error.message, "value=1") != NULL);
        assert(strstr(second_ssa_error.message, "value=2") != NULL);
        assert(first_ssa_error.hint != NULL &&
            strstr(first_ssa_error.hint, "Opcode, CFG") != NULL);
        free(input); input = NULL; input_length = 0u;
    }

    /* Instruction result links are checked independently after the SSA table. */
    {
        OccModuleArtifactInputV1 stage_input;
        OccDiagnosticView duplicate_result;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_cfg_module_artifact(&input, &input_length, 13));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 515u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before,
            &duplicate_result));
        assert(duplicate_result.record->code == 8614u);
        assert(strstr(duplicate_result.message, "instruction=2") != NULL);
        assert(strstr(duplicate_result.message, "value=1") != NULL);
        assert(duplicate_result.hint != NULL &&
            strstr(duplicate_result.hint, "Opcode, CFG") != NULL);
        free(input); input = NULL; input_length = 0u;
    }

    /* Record-local constant/arithmetic type failures aggregate independently. */
    {
        OccModuleArtifactInputV1 stage_input;
        OccDiagnosticView first_type_error, second_type_error;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_cfg_module_artifact(&input, &input_length, 14));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 516u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 2u);
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before,
            &first_type_error));
        assert(occ_diagnostics_get(&diagnostics, diagnostics_before + 1u,
            &second_type_error));
        assert(first_type_error.record->code == 8616u);
        assert(second_type_error.record->code == 8616u);
        assert(strstr(first_type_error.message, "instruction=1") != NULL);
        assert(strstr(second_type_error.message, "instruction=3") != NULL);
        assert(first_type_error.hint != NULL &&
            strstr(first_type_error.hint, "passes were skipped") != NULL);
        free(input); input = NULL; input_length = 0u;
    }

    /* NEG, CMP and CAST local type contracts are covered by the same
       preflight helper used by the full instruction pass. */
    {
        const int variants[] = {15, 16, 17};
        const uint32_t instruction_ids[] = {3u, 3u, 3u};
        size_t k;
        for (k = 0u; k < 3u; ++k) {
            OccModuleArtifactInputV1 stage_input;
            OccDiagnosticView type_error;
            size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
            assert(build_cfg_module_artifact(&input, &input_length, variants[k]));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = input; stage_input.length = input_length;
            assert(occ_module_loader_invoke(&loaded, &stage_input, 1u,
                517u + (uint32_t)k, &diagnostics, 256u, 1024u * 1024u,
                &output, &output_length) == OCC_MODULE_LOADER_INVOKE_FAILED);
            assert(output == NULL && output_length == 0u);
            assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
            assert(occ_diagnostics_get(&diagnostics, diagnostics_before,
                &type_error));
            assert(type_error.record->code == 8616u);
            assert(strstr(type_error.message, "instruction=3") != NULL);
            assert(instruction_ids[k] == 3u);
            free(input); input = NULL; input_length = 0u;
        }
    }

    /* The verifier accepts well-typed bitwise and integer shift instructions. */
    {
        const int variants[] = {19, 20, 22, 23};
        size_t k;
        for (k = 0u; k < 4u; ++k) {
            OccModuleArtifactInputV1 stage_input;
            size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
            assert(build_cfg_module_artifact(&input, &input_length, variants[k]));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = input; stage_input.length = input_length;
            {
                uint32_t verify_status = occ_module_loader_invoke(&loaded, &stage_input, 1u,
                    502u + (uint32_t)variants[k], &diagnostics, 256u, 1024u * 1024u,
                    &output, &output_length);
                assert(verify_status == OCC_MODULE_LOADER_OK);
            }
            assert(output != NULL && output_length != 0u);
            assert(occ_diagnostics_count(&diagnostics) == diagnostics_before);
            free(input); input = NULL; input_length = 0u;
            free(output); output = NULL; output_length = 0u;
        }
    }

    /* The verifier rejects a shift whose result/left operand types disagree. */
    {
        OccModuleArtifactInputV1 stage_input;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_cfg_module_artifact(&input, &input_length, 21));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 523u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
        assert_last_diagnostic_code(&diagnostics, 8616u, "instruction=3");
        free(input); input = NULL; input_length = 0u;
    }

    /* Schema 1.5 treats function inputs and CFG merge values as block
       parameters, with ordered arguments attached to every incoming edge. */
    {
        OccModuleArtifactInputV1 stage_input;
        size_t diagnostics_before;
        const int invalid_variants[] = {1, 2, 3, 4, 5};
        const uint32_t expected_codes[] = {8617u, 8614u, 8617u, 8617u, 8617u};
        size_t k;
        assert(build_block_parameter_artifact(&input, &input_length, 0));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes=input; stage_input.length=input_length;
        diagnostics_before=occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded,&stage_input,1u,750u,&diagnostics,
            256u,1024u*1024u,&output,&output_length)==OCC_MODULE_LOADER_OK);
        assert(output!=NULL && output_length!=0u);
        assert(occ_diagnostics_count(&diagnostics)==diagnostics_before);
        free(input); input=NULL; input_length=0u;
        free(output); output=NULL; output_length=0u;
        {
            int cfg_cases[] = {0, 1};
            size_t cfg_index;
            for(cfg_index=0u;cfg_index<sizeof(cfg_cases)/sizeof(cfg_cases[0]);++cfg_index){
                assert(build_block_parameter_cfg_artifact(&input,&input_length,cfg_cases[cfg_index]));
                memset(&stage_input,0,sizeof(stage_input));
                stage_input.bytes=input; stage_input.length=input_length;
                diagnostics_before=occ_diagnostics_count(&diagnostics);
                assert(occ_module_loader_invoke(&loaded,&stage_input,1u,
                    760u+(uint32_t)cfg_cases[cfg_index],&diagnostics,256u,1024u*1024u,
                    &output,&output_length)==OCC_MODULE_LOADER_OK);
                assert(output!=NULL && output_length!=0u);
                assert(occ_diagnostics_count(&diagnostics)==diagnostics_before);
                free(input); input=NULL; input_length=0u;
                free(output); output=NULL; output_length=0u;
            }
        }
        for(k=0u;k<sizeof(invalid_variants)/sizeof(invalid_variants[0]);++k){
            assert(build_block_parameter_artifact(&input,&input_length,invalid_variants[k]));
            memset(&stage_input,0,sizeof(stage_input));
            stage_input.bytes=input; stage_input.length=input_length;
            diagnostics_before=occ_diagnostics_count(&diagnostics);
            assert(occ_module_loader_invoke(&loaded,&stage_input,1u,
                750u+(uint32_t)invalid_variants[k],&diagnostics,256u,1024u*1024u,
                &output,&output_length)==OCC_MODULE_LOADER_INVOKE_FAILED);
            assert(output==NULL && output_length==0u);
            assert(occ_diagnostics_count(&diagnostics)==diagnostics_before+1u);
            assert_last_diagnostic_code(&diagnostics,expected_codes[k],NULL);
            free(input); input=NULL; input_length=0u;
        }
    }

    /* Schema 1.4 runtime-check obligations bind CHECK, branch polarity,
       the protected operand and the matching terminal TRAP. */
    {
        const int variants[] = {1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12};
        size_t k;
        OccModuleArtifactInputV1 stage_input;
        size_t diagnostics_before;
        assert(build_runtime_check_artifact(&input, &input_length, 0));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 700u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before);
        assert(oir_artifact_open(output, output_length, &artifact) == OIR_STATUS_OK);
        assert(artifact.header.payload_schema_minor == 4u);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
        for (k = 0u; k < sizeof(variants) / sizeof(variants[0]); ++k) {
            assert(build_runtime_check_artifact(&input, &input_length, variants[k]));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = input; stage_input.length = input_length;
            diagnostics_before = occ_diagnostics_count(&diagnostics);
            assert(occ_module_loader_invoke(&loaded, &stage_input, 1u,
                700u + (uint32_t)variants[k], &diagnostics, 256u,
                1024u * 1024u, &output, &output_length) ==
                OCC_MODULE_LOADER_INVOKE_FAILED);
            assert(output == NULL && output_length == 0u);
            assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
            assert_last_diagnostic_code(&diagnostics, 8626u, NULL);
            free(input); input = NULL; input_length = 0u;
            free(output); output = NULL; output_length = 0u;
        }
    }

    /* Schema 1.6 verifies typed LOAD/STORE metadata, address-space
       capabilities and conservative direct/transitive function effects. */
    {
        OccModuleArtifactInputV1 stage_input;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_memory_effect_artifact(&input, &input_length, 0));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 901u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before);
        assert(oir_artifact_open(output, output_length, &artifact) == OIR_STATUS_OK);
        assert(artifact.header.payload_schema_minor == 6u);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
        {
            /* Variant 3 is rejected by the codec: PRIVATE has no ATOMIC capability. */
            const int variants[] = {1, 2};
            size_t k;
            for (k = 0u; k < sizeof(variants) / sizeof(variants[0]); ++k) {
                assert(build_memory_effect_artifact(&input, &input_length, variants[k]));
                memset(&stage_input, 0, sizeof(stage_input));
                stage_input.bytes = input; stage_input.length = input_length;
                diagnostics_before = occ_diagnostics_count(&diagnostics);
                assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 901u,
                    &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
                    OCC_MODULE_LOADER_INVOKE_FAILED);
                assert(output == NULL && output_length == 0u);
                assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
                assert_last_diagnostic_code(&diagnostics, 8627u, NULL);
                free(input); input = NULL; input_length = 0u;
                free(output); output = NULL; output_length = 0u;
            }
        }
    }

    /* Recursive CALL components propagate memory effects to a fixed point. */
    {
        OccModuleArtifactInputV1 stage_input;
        size_t diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(build_recursive_memory_effect_artifact(&input, &input_length, 0));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 902u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
        assert(build_recursive_memory_effect_artifact(&input, &input_length, 2));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 902u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
        assert(build_recursive_memory_effect_artifact(&input, &input_length, 1));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 902u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
        assert_last_diagnostic_code(&diagnostics, 8627u, NULL);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
    }

    /* An unused SSA result is advisory: warn, but still emit valid OIR. */
    {
        OccModuleArtifactInputV1 stage_input;
        OccDiagnosticView warning_view;
        size_t before_warnings = occ_diagnostics_count_severity(
            &diagnostics, OCC_DIAG_WARNING);
        OirModuleView warning_module;
        OirArtifactView warning_artifact;
        OirSectionView warning_section;
        OirModuleInstruction return_instruction;
        OirModuleOperand return_operand;
        assert(build_cfg_module_artifact(&input, &input_length, 10));
        assert(oir_artifact_open(input, input_length, &warning_artifact) == OIR_STATUS_OK);
        assert(oir_artifact_get_section(&warning_artifact, 0u, &warning_section) == OIR_STATUS_OK);
        assert(oir_module_open(warning_section.data, (size_t)warning_section.length,
            &warning_module) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&warning_module, 3u,
            &return_instruction) == OIR_STATUS_OK);
        assert(oir_module_get_operand(&warning_module,
            return_instruction.first_operand, &return_operand) == OIR_STATUS_OK);
        assert(return_operand.kind == OIR_OPERAND_VALUE &&
            return_operand.reference_id == 1u);
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input; stage_input.length = input_length;
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 512u,
            &diagnostics, 256u, 1024u * 1024u, &output, &output_length) ==
            OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_WARNING) ==
            before_warnings + 1u);
        assert(occ_diagnostics_get(&diagnostics,
            occ_diagnostics_count(&diagnostics) - 1u, &warning_view));
        assert(warning_view.record->code == 8621u);
        assert(warning_view.record->severity == OCC_DIAG_WARNING);
        assert(strstr(warning_view.message, "value=2") != NULL);
        assert(warning_view.hint != NULL);
        assert(strstr(warning_view.hint, "remove its declaration") != NULL);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;
    }

    /* Only registered OIR producers may cross the independent Verifier
       boundary. Optimizer output is registered; verifier output and arbitrary
       stages are not producer inputs. */
    {
        OccModuleArtifactInputV1 stage_input;
        OirArtifactView verified_view;
        size_t diagnostics_before;
        assert(occ_stage_is_registered_oir_module_producer(
            OCC_STAGE_OIR_LOWERING));
        assert(occ_stage_is_registered_oir_module_producer(
            OCC_STAGE_OIR_OPTIMIZER));
        assert(!occ_stage_is_registered_oir_module_producer(
            OCC_STAGE_OIR_VERIFY));
        assert(!occ_stage_is_registered_oir_module_producer(
            OCC_STAGE_CODEGEN));
        assert(occ_stage_is_verified_oir_producer(OCC_STAGE_OIR_VERIFY));
        assert(!occ_stage_is_verified_oir_producer(OCC_STAGE_OIR_OPTIMIZER));

        assert(build_module_artifact(&input, &input_length, 0));
        /* producer_stage_id is the little-endian u32 at byte offset 20. */
        test_put_u32(input + 20u, (uint32_t)OCC_STAGE_OIR_OPTIMIZER);
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input;
        stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count_severity(
            &diagnostics, OCC_DIAG_ERROR);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u,
            &output, &output_length) == OCC_MODULE_LOADER_OK);
        assert(output != NULL && output_length != 0u);
        assert(occ_diagnostics_count_severity(
            &diagnostics, OCC_DIAG_ERROR) == diagnostics_before);
        assert(oir_artifact_open(output, output_length, &verified_view) ==
            OIR_STATUS_OK);
        assert(verified_view.header.producer_stage_id == OCC_STAGE_OIR_VERIFY);
        free(input); input = NULL; input_length = 0u;
        free(output); output = NULL; output_length = 0u;

        assert(build_module_artifact(&input, &input_length, 0));
        test_put_u32(input + 20u, (uint32_t)OCC_STAGE_OIR_VERIFY);
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input;
        stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u,
            &output, &output_length) == OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
        assert_last_diagnostic_code(&diagnostics, 8601u, NULL);
        free(input); input = NULL; input_length = 0u;

        assert(build_module_artifact(&input, &input_length, 0));
        test_put_u32(input + 20u, UINT32_C(0x7ffffffe));
        memset(&stage_input, 0, sizeof(stage_input));
        stage_input.bytes = input;
        stage_input.length = input_length;
        diagnostics_before = occ_diagnostics_count(&diagnostics);
        assert(occ_module_loader_invoke(&loaded, &stage_input, 1u, 501u,
            &diagnostics, 256u, 1024u * 1024u,
            &output, &output_length) == OCC_MODULE_LOADER_INVOKE_FAILED);
        assert(output == NULL && output_length == 0u);
        assert(occ_diagnostics_count(&diagnostics) == diagnostics_before + 1u);
        assert_last_diagnostic_code(&diagnostics, 8601u, NULL);
        free(input); input = NULL; input_length = 0u;
    }

    free(input_snapshot);
    free(input);
    occ_module_loader_close(&loaded);
    occ_diagnostics_destroy(&diagnostics);
    return 0;
}
