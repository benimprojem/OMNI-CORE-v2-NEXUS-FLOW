#ifdef NDEBUG
#undef NDEBUG
#endif

#include "occ_module_loader.h"
#include "occ_stage_registry.h"
#include "diagnostics.h"
#include "oir_module.h"
#include "oir_optimizer_scalar.h"

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int build_optimized_cfg_artifact(uint64_t condition_value, int same_target,
    uint8_t** out, size_t* out_length) {
    static const uint8_t name[] = { 'm' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 2u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 2u },
        { 2u, 1u, 2u, 1u },
        { 3u, 1u, 3u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 1u, 3u },
        { 3u, 2u, OIR_OP_RETURN, 0u, 0u, 4u, 0u },
        { 4u, 3u, OIR_OP_RETURN, 0u, 0u, 4u, 0u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, condition_value },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, same_target ? 2u : 3u, 0u }
    };
    OirModuleInput module_input;
    OirModuleFunctionSignature signature;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t payload[512];
    uint8_t* optimized = NULL;
    uint8_t* artifact;
    size_t payload_length = 0u, optimized_length = 0u, capacity;
    uint32_t collapsed = 0u;

    memset(&module_input, 0, sizeof(module_input));
    module_input.types = types; module_input.type_count = 2u;
    module_input.functions = functions; module_input.function_count = 1u;
    module_input.blocks = blocks; module_input.block_count = 3u;
    module_input.values = values; module_input.value_count = 1u;
    module_input.instructions = instructions; module_input.instruction_count = 4u;
    module_input.operands = operands; module_input.operand_count = 4u;
    module_input.strings = name; module_input.strings_length = sizeof(name);
    memset(&signature, 0, sizeof(signature));
    signature.function_type_id = 2u;
    signature.return_type_id = 0u;
    signature.first_parameter_type = 0u;
    signature.parameter_count = 0u;
    signature.calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    module_input.schema_minor = 3u;
    module_input.function_signatures = &signature;
    module_input.function_signature_count = 1u;
    if (oir_module_write(payload, sizeof(payload), &module_input,
            &payload_length) != OIR_STATUS_OK) return 0;

    if (oir_optimizer_cleanup_local_cfg(payload, payload_length, &optimized,
            &optimized_length, &collapsed) != OIR_OPTIMIZER_PASS_CHANGED ||
        !optimized || collapsed != 1u) {
        free(optimized);
        return 0;
    }
    {
        OirModuleView optimized_view;
        OirModuleInstruction branch;
        OirModuleOperand selected;
        uint32_t expected_target = same_target ? 2u :
            (condition_value != 0u ? 2u : 3u);
        if (oir_module_open(optimized, optimized_length, &optimized_view) !=
                OIR_STATUS_OK ||
            oir_module_get_instruction(&optimized_view, 1u, &branch) !=
                OIR_STATUS_OK ||
            branch.opcode_id != OIR_OP_BRANCH ||
            branch.operand_count != 1u ||
            oir_module_get_operand(&optimized_view, branch.first_operand,
                &selected) != OIR_STATUS_OK ||
            selected.kind != OIR_OPERAND_BLOCK ||
            selected.reference_id != expected_target) {
            free(optimized);
            return 0;
        }
    }

    capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + optimized_length;
    artifact = (uint8_t*)malloc(capacity);
    if (!artifact) {
        free(optimized);
        return 0;
    }
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 3u;
    header.producer_stage_id = OCC_STAGE_OIR_OPTIMIZER;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 4404u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = optimized;
    section.length = optimized_length;
    if (oir_artifact_write(artifact, capacity, &header, &section, 1u,
            out_length) != OIR_STATUS_OK) {
        free(optimized);
        free(artifact);
        return 0;
    }
    free(optimized);
    *out = artifact;
    return 1;
}


static int build_optimized_cse_artifact(uint8_t** out, size_t* out_length) {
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
        { 1u, 1u, 1u, 0u }, { 2u, 1u, 2u, 0u },
        { 3u, 1u, 3u, 0u }, { 4u, 1u, 4u, 0u }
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
    OirModuleInput input;
    OirModuleFunctionSignature signature;
    OirArtifactHeader header;
    OirSectionInput section;
    uint8_t payload[512];
    uint8_t* optimized = NULL;
    uint8_t* artifact = NULL;
    size_t payload_length = 0u, optimized_length = 0u, capacity;
    uint32_t rewritten = 0u;

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 2u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 4u;
    input.instructions = instructions; input.instruction_count = 5u;
    input.operands = operands; input.operand_count = 7u;
    input.strings = name; input.strings_length = sizeof(name);
    memset(&signature, 0, sizeof(signature));
    signature.function_type_id = 2u;
    signature.return_type_id = 1u;
    signature.first_parameter_type = 0u;
    signature.parameter_count = 0u;
    signature.calling_convention = OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    input.schema_minor = 3u;
    input.function_signatures = &signature;
    input.function_signature_count = 1u;
    if (oir_module_write(payload, sizeof(payload), &input,
        &payload_length) != OIR_STATUS_OK) return 0;
    if (oir_optimizer_eliminate_local_common_subexpressions(payload,
        payload_length, &optimized, &optimized_length, &rewritten) !=
        OIR_OPTIMIZER_PASS_CHANGED || rewritten != 1u) {
        free(optimized);
        return 0;
    }
    capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + optimized_length;
    artifact = (uint8_t*)malloc(capacity);
    if (!artifact) { free(optimized); return 0; }
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 3u;
    header.producer_stage_id = OCC_STAGE_OIR_OPTIMIZER;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 4404u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = optimized;
    section.length = optimized_length;
    if (oir_artifact_write(artifact, capacity, &header, &section, 1u,
        out_length) != OIR_STATUS_OK) {
        free(optimized); free(artifact); return 0;
    }
    free(optimized);
    *out = artifact;
    return 1;
}

static int build_optimized_block_parameter_artifact(
    uint8_t** out, size_t* out_length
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
    uint8_t* optimized = NULL;
    uint8_t* artifact = NULL;
    size_t payload_length = 0u, optimized_length = 0u, capacity;
    uint32_t forwarded = 0u;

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
    if (oir_optimizer_forward_block_parameter_aliases(payload, payload_length,
            &optimized, &optimized_length, &forwarded) !=
            OIR_OPTIMIZER_PASS_CHANGED || forwarded != 1u) {
        free(optimized);
        return 0;
    }
    capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + optimized_length;
    artifact = (uint8_t*)malloc(capacity);
    if (!artifact) { free(optimized); return 0; }
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 5u;
    header.producer_stage_id = OCC_STAGE_OIR_OPTIMIZER;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 4404u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = optimized;
    section.length = optimized_length;
    if (oir_artifact_write(artifact, capacity, &header, &section, 1u,
            out_length) != OIR_STATUS_OK) {
        free(optimized);
        free(artifact);
        return 0;
    }
    free(optimized);
    *out = artifact;
    return 1;
}

int main(int argc, char** argv) {
    OccLoadedStageModule verifier;
    OccDiagnosticCollector diagnostics;
    OccModuleArtifactInputV1 stage_input;
    uint8_t* artifact = NULL;
    uint8_t* verified = NULL;
    size_t artifact_length = 0u, verified_length = 0u;
    char error[256];

    assert(argc == 2);
    occ_diagnostics_init(&diagnostics);
    assert(occ_module_loader_open(&verifier, argv[1], error, sizeof(error)) ==
        OCC_MODULE_LOADER_OK);
    assert(verifier.module->descriptor.stage_id == OCC_STAGE_OIR_VERIFY);
    {
        const uint64_t conditions[] = { 1u, 0u, 1u };
        const int same_targets[] = { 0, 0, 1 };
        size_t case_index;
        for (case_index = 0u; case_index < 3u; ++case_index) {
            assert(build_optimized_cfg_artifact(conditions[case_index],
                same_targets[case_index], &artifact, &artifact_length));
            memset(&stage_input, 0, sizeof(stage_input));
            stage_input.bytes = artifact;
            stage_input.length = artifact_length;
            assert(occ_module_loader_invoke(&verifier, &stage_input, 1u, 4404u,
                &diagnostics, 256u, 1024u * 1024u, &verified, &verified_length) ==
                OCC_MODULE_LOADER_OK);
            assert(verified != NULL && verified_length != 0u);
            assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 0u);
            assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_FATAL) == 0u);
            /* Each rewritten branch leaves its condition constant unused. */
            assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_WARNING) == 1u);
            free(verified);
            free(artifact);
            verified = NULL;
            artifact = NULL;
            occ_diagnostics_destroy(&diagnostics);
            occ_diagnostics_init(&diagnostics);
        }
    }
    /* The independently verified output of Pass 6 must remain valid OIR. */
    assert(build_optimized_cse_artifact(&artifact, &artifact_length));
    memset(&stage_input, 0, sizeof(stage_input));
    stage_input.bytes = artifact;
    stage_input.length = artifact_length;
    assert(occ_module_loader_invoke(&verifier, &stage_input, 1u, 4404u,
        &diagnostics, 256u, 1024u * 1024u, &verified, &verified_length) ==
        OCC_MODULE_LOADER_OK);
    assert(verified != NULL && verified_length != 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_FATAL) == 0u);
    free(verified); verified = NULL;
    free(artifact); artifact = NULL;

    /* Pass 7 output must be accepted by the independent OIR Verifier. */
    assert(build_optimized_block_parameter_artifact(&artifact,
        &artifact_length));
    memset(&stage_input, 0, sizeof(stage_input));
    stage_input.bytes = artifact;
    stage_input.length = artifact_length;
    assert(occ_module_loader_invoke(&verifier, &stage_input, 1u, 4404u,
        &diagnostics, 256u, 1024u * 1024u, &verified, &verified_length) ==
        OCC_MODULE_LOADER_OK);
    assert(verified != NULL && verified_length != 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_FATAL) == 0u);
    free(verified); verified = NULL;
    free(artifact); artifact = NULL;

    occ_module_loader_close(&verifier);
    occ_diagnostics_destroy(&diagnostics);
    return 0;
}
