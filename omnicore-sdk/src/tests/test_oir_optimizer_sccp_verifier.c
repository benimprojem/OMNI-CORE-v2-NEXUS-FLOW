#ifdef NDEBUG
#undef NDEBUG
#endif

#include "occ_module_loader.h"
#include "occ_stage_registry.h"
#include "diagnostics.h"
#include "oir_module.h"
#include "oir_optimizer_config.h"
#include "oir_optimizer_scalar.h"
#include "oir_optimizer_sccp.h"

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int build_source_artifact(uint8_t* output, size_t capacity,
    uint64_t job_id, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    static const uint8_t metadata[] = {
        's', 'c', 'c', 'p', '-', 's', 'i', 'd', 'e', 'c', 'a', 'r'
    };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 3u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 5u },
        { 2u, 1u, 5u, 1u },
        { 3u, 1u, 6u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 2u, 3u, 0u },
        { 4u, 2u, 4u, 0u },
        { 5u, 2u, 0u, 0u },
        { 6u, 2u, 0u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_BIT_AND, 0u, 4u, 3u, 2u },
        { 5u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 5u, 3u },
        { 6u, 2u, OIR_OP_RETURN, 0u, 0u, 8u, 1u },
        { 7u, 3u, OIR_OP_BRANCH, 0u, 0u, 9u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 7u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 3u },
        { OIR_OPERAND_VALUE, 2u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 5u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 2u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlockParameter block_parameters[] = {
        { 2u, 0u, 5u, 0u },
        { 3u, 0u, 6u, 0u }
    };
    const OirModuleEdgeArgument edge_arguments[] = {
        { 5u, 0u, 0u, 2u },
        { 5u, 1u, 0u, 4u },
        { 7u, 0u, 0u, 6u }
    };
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput sections[2];
    uint8_t payload[1024];
    size_t payload_length = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 6u;
    input.instructions = instructions; input.instruction_count = 7u;
    input.operands = operands; input.operand_count = 10u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature;
    input.function_signature_count = 1u;
    input.block_parameters = block_parameters;
    input.block_parameter_count = 2u;
    input.edge_arguments = edge_arguments;
    input.edge_argument_count = 3u;
    if (oir_module_write(payload, sizeof(payload), &input,
            &payload_length) != OIR_STATUS_OK)
        return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 5u;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(sections, 0, sizeof(sections));
    sections[0].type = OIR_SECTION_PAYLOAD;
    sections[0].version = 1u;
    sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[0].data = payload;
    sections[0].length = payload_length;
    sections[1].type = OIR_SECTION_METADATA;
    sections[1].version = 1u;
    sections[1].data = metadata;
    sections[1].length = sizeof(metadata);
    return oir_artifact_write(output, capacity, &header, sections, 2u,
        out_length) == OIR_STATUS_OK;
}


static int build_branch_source_artifact(uint8_t* output, size_t capacity,
    uint64_t job_id, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    static const uint8_t metadata[] = {
        'p', 'a', 's', 's', '9', '-', 's', 'i', 'd', 'e', 'c', 'a', 'r'
    };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 2u, OIR_MODULE_TYPE_INTEGER, 32u, 0u },
        { 3u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = { { 1u, 0u, 1u, 3u, 1u } };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 4u },
        { 2u, 1u, 4u, 1u },
        { 3u, 1u, 5u, 1u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 2u, 3u, 0u },
        { 4u, 2u, 0u, 0u },
        { 5u, 2u, 0u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_BOOL, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_INT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_CONST_INT, 0u, 3u, 2u, 1u },
        { 4u, 1u, OIR_OP_COND_BRANCH, 0u, 0u, 3u, 3u },
        { 5u, 2u, OIR_OP_RETURN, 0u, 0u, 6u, 1u },
        { 6u, 3u, OIR_OP_BRANCH, 0u, 0u, 7u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 42u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 99u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u },
        { OIR_OPERAND_BLOCK, 3u, 0u },
        { OIR_OPERAND_VALUE, 4u, 0u },
        { OIR_OPERAND_BLOCK, 2u, 0u }
    };
    const OirModuleFunctionSignature signature[] = {
        { 3u, 2u, 0u, 0u,
          OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleBlockParameter block_parameters[] = {
        { 2u, 0u, 4u, 0u },
        { 3u, 0u, 5u, 0u }
    };
    const OirModuleEdgeArgument edge_arguments[] = {
        { 4u, 0u, 0u, 2u },
        { 4u, 1u, 0u, 3u },
        { 6u, 0u, 0u, 5u }
    };
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput sections[2];
    uint8_t payload[1024];
    size_t payload_length = 0u;

    memset(&input, 0, sizeof(input));
    input.schema_minor = 5u;
    input.types = types; input.type_count = 3u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 3u;
    input.values = values; input.value_count = 5u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.function_signatures = signature; input.function_signature_count = 1u;
    input.block_parameters = block_parameters; input.block_parameter_count = 2u;
    input.edge_arguments = edge_arguments; input.edge_argument_count = 3u;
    if (oir_module_write(payload, sizeof(payload), &input,
            &payload_length) != OIR_STATUS_OK)
        return 0;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    header.payload_schema_minor = 5u;
    header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(sections, 0, sizeof(sections));
    sections[0].type = OIR_SECTION_PAYLOAD;
    sections[0].version = 1u;
    sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[0].data = payload;
    sections[0].length = payload_length;
    sections[1].type = OIR_SECTION_METADATA;
    sections[1].version = 1u;
    sections[1].data = metadata;
    sections[1].length = sizeof(metadata);
    return oir_artifact_write(output, capacity, &header, sections, 2u,
        out_length) == OIR_STATUS_OK;
}

int main(int argc, char** argv) {
    const uint64_t job_id = 8808u;
    OccLoadedStageModule optimizer, verifier;
    OccDiagnosticCollector diagnostics;
    OccModuleArtifactInputV1 source_input, verified_input, config_input;
    OccModuleArtifactInputV1 optimizer_inputs[2];
    OirOptimizerConfig config;
    uint8_t source_artifact[1024], config_artifact[256];
    uint8_t* verified_source = NULL;
    uint8_t* optimized_artifact = NULL;
    uint8_t* verified_output = NULL;
    size_t source_length = 0u, config_length = 0u;
    size_t verified_source_length = 0u, optimized_length = 0u;
    size_t verified_output_length = 0u;
    char error[256];

    assert(argc == 3);
    memset(&optimizer, 0, sizeof(optimizer));
    memset(&verifier, 0, sizeof(verifier));
    occ_diagnostics_init(&diagnostics);
    assert(occ_module_loader_open(&optimizer, argv[1], error,
        sizeof(error)) == OCC_MODULE_LOADER_OK);
    assert(optimizer.module->descriptor.stage_id == OCC_STAGE_OIR_OPTIMIZER);
    assert(occ_module_loader_open(&verifier, argv[2], error,
        sizeof(error)) == OCC_MODULE_LOADER_OK);
    assert(verifier.module->descriptor.stage_id == OCC_STAGE_OIR_VERIFY);

    assert(build_source_artifact(source_artifact, sizeof(source_artifact),
        job_id, &source_length));
    memset(&source_input, 0, sizeof(source_input));
    source_input.bytes = source_artifact;
    source_input.length = source_length;

    /* The independent Verifier accepts the source artifact before SCCP. */
    assert(occ_module_loader_invoke(&verifier, &source_input, 1u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &verified_source,
        &verified_source_length) == OCC_MODULE_LOADER_OK);
    assert(verified_source && verified_source_length != 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_FATAL) == 0u);

    memset(&config, 0, sizeof(config));
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 2u;
    config.pass_id = OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION;
    assert(oir_optimizer_config_artifact_write(config_artifact,
        sizeof(config_artifact), OCC_STAGE_OCC_HOST, job_id, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);

    memset(&verified_input, 0, sizeof(verified_input));
    verified_input.bytes = verified_source;
    verified_input.length = verified_source_length;
    memset(&config_input, 0, sizeof(config_input));
    config_input.bytes = config_artifact;
    config_input.length = config_length;
    optimizer_inputs[0] = verified_input;
    optimizer_inputs[1] = config_input;

    assert(occ_module_loader_invoke(&optimizer, optimizer_inputs, 2u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &optimized_artifact,
        &optimized_length) == OCC_MODULE_LOADER_OK);
    assert(optimized_artifact && optimized_length != 0u);
    {
        static const uint8_t expected_metadata[] = {
            's', 'c', 'c', 'p', '-', 's', 'i', 'd', 'e', 'c', 'a', 'r'
        };
        OirArtifactView optimized_view;
        OirSectionView preserved_metadata;
        assert(oir_artifact_open(optimized_artifact, optimized_length,
            &optimized_view) == OIR_STATUS_OK);
        assert(optimized_view.section_count == 2u);
        assert(oir_artifact_get_section(&optimized_view, 1u,
            &preserved_metadata) == OIR_STATUS_OK);
        assert(preserved_metadata.type == OIR_SECTION_METADATA);
        assert(preserved_metadata.length == sizeof(expected_metadata));
        assert(memcmp(preserved_metadata.data, expected_metadata,
            sizeof(expected_metadata)) == 0);
    }

    /* The optimizer's rewritten artifact is independently verified again. */
    memset(&verified_input, 0, sizeof(verified_input));
    verified_input.bytes = optimized_artifact;
    verified_input.length = optimized_length;
    assert(occ_module_loader_invoke(&verifier, &verified_input, 1u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &verified_output,
        &verified_output_length) == OCC_MODULE_LOADER_OK);
    assert(verified_output && verified_output_length != 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 0u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_FATAL) == 0u);
    {
        OirArtifactView artifact;
        OirSectionView payload_section;
        OirModuleView module;
        OirModuleInstruction folded;
        OirModuleOperand immediate;
        assert(oir_artifact_open(verified_output, verified_output_length,
            &artifact) == OIR_STATUS_OK);
        assert(artifact.header.producer_stage_id == OCC_STAGE_OIR_VERIFY);
        {
            static const uint8_t expected_metadata[] = {
                's', 'c', 'c', 'p', '-', 's', 'i', 'd', 'e', 'c', 'a', 'r'
            };
            OirSectionView preserved_metadata;
            assert(artifact.section_count == 2u);
            assert(oir_artifact_get_section(&artifact, 1u,
                &preserved_metadata) == OIR_STATUS_OK);
            assert(preserved_metadata.type == OIR_SECTION_METADATA);
            assert(preserved_metadata.length == sizeof(expected_metadata));
            assert(memcmp(preserved_metadata.data, expected_metadata,
                sizeof(expected_metadata)) == 0);
        }
        assert(oir_artifact_get_section(&artifact, 0u,
            &payload_section) == OIR_STATUS_OK);
        assert(oir_module_open(payload_section.data,
            (size_t)payload_section.length, &module) == OIR_STATUS_OK);
        assert(oir_module_get_instruction(&module, 2u, &folded) ==
            OIR_STATUS_OK);
        assert(folded.opcode_id == OIR_OP_CONST_INT &&
            folded.result_value_id == 3u && folded.operand_count == 1u);
        assert(oir_module_get_operand(&module, folded.first_operand,
            &immediate) == OIR_STATUS_OK);
        assert(immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE &&
            immediate.immediate == 3u);
    }


    /* Pass 9 consumes SCCP's exact boolean fact, rewrites the branch and
       retains the chosen target through the independent Verifier. */
    free(verified_source); verified_source = NULL;
    free(optimized_artifact); optimized_artifact = NULL;
    free(verified_output); verified_output = NULL;
    assert(build_branch_source_artifact(source_artifact,
        sizeof(source_artifact), job_id, &source_length));
    memset(&source_input, 0, sizeof(source_input));
    source_input.bytes = source_artifact;
    source_input.length = source_length;
    assert(occ_module_loader_invoke(&verifier, &source_input, 1u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &verified_source,
        &verified_source_length) == OCC_MODULE_LOADER_OK);

    config.optimization_level = 2u;
    config.pass_id = OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION;
    assert(oir_optimizer_config_artifact_write(config_artifact,
        sizeof(config_artifact), OCC_STAGE_OCC_HOST, job_id, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    memset(&verified_input, 0, sizeof(verified_input));
    verified_input.bytes = verified_source;
    verified_input.length = verified_source_length;
    memset(&config_input, 0, sizeof(config_input));
    config_input.bytes = config_artifact;
    config_input.length = config_length;
    optimizer_inputs[0] = verified_input;
    optimizer_inputs[1] = config_input;
    assert(occ_module_loader_invoke(&optimizer, optimizer_inputs, 2u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &optimized_artifact,
        &optimized_length) == OCC_MODULE_LOADER_OK);
    assert(optimized_artifact && optimized_length != 0u);
    memset(&verified_input, 0, sizeof(verified_input));
    verified_input.bytes = optimized_artifact;
    verified_input.length = optimized_length;
    assert(occ_module_loader_invoke(&verifier, &verified_input, 1u, job_id,
        &diagnostics, 256u, 1024u * 1024u, &verified_output,
        &verified_output_length) == OCC_MODULE_LOADER_OK);
    assert(verified_output && verified_output_length != 0u);
    {
        OirArtifactView artifact;
        OirSectionView payload_section, metadata_section;
        OirModuleView module;
        OirModuleInstruction branch;
        OirModuleOperand target;
        OirModuleEdgeArgument selected_argument, backedge_argument;
        OirOptimizerSccpResult repeated_analysis;
        uint8_t repeated_payload[2048], original_payload[2048];
        size_t repeated_length = 0u;
        uint32_t repeated_rewrites = 0u;
        static const uint8_t expected_metadata[] = {
            'p', 'a', 's', 's', '9', '-', 's', 'i', 'd', 'e', 'c', 'a', 'r'
        };
        assert(oir_artifact_open(verified_output, verified_output_length,
            &artifact) == OIR_STATUS_OK);
        assert(artifact.header.producer_stage_id == OCC_STAGE_OIR_VERIFY);
        assert(oir_artifact_get_section(&artifact, 0u, &payload_section) ==
            OIR_STATUS_OK);
        assert(oir_artifact_get_section(&artifact, 1u, &metadata_section) ==
            OIR_STATUS_OK);
        assert(metadata_section.type == OIR_SECTION_METADATA &&
            metadata_section.length == sizeof(expected_metadata));
        assert(memcmp(metadata_section.data, expected_metadata,
            sizeof(expected_metadata)) == 0);
        assert(oir_module_open(payload_section.data,
            (size_t)payload_section.length, &module) == OIR_STATUS_OK);
        assert(module.block_parameter_count == 2u);
        assert(module.edge_argument_count == 2u);
        assert(oir_module_get_instruction(&module, 3u, &branch) ==
            OIR_STATUS_OK);
        assert(branch.opcode_id == OIR_OP_BRANCH &&
            branch.id == 4u && branch.operand_count == 1u);
        assert(oir_module_get_operand(&module, branch.first_operand,
            &target) == OIR_STATUS_OK);
        assert(target.kind == OIR_OPERAND_BLOCK &&
            target.reference_id == 3u);
        assert(oir_module_get_edge_argument(&module, 0u,
            &selected_argument) == OIR_STATUS_OK);
        assert(selected_argument.terminator_instruction_id == 4u &&
            selected_argument.successor_index == 0u &&
            selected_argument.argument_index == 0u &&
            selected_argument.value_id == 3u);
        assert(oir_module_get_edge_argument(&module, 1u,
            &backedge_argument) == OIR_STATUS_OK);
        assert(backedge_argument.terminator_instruction_id == 6u &&
            backedge_argument.successor_index == 0u &&
            backedge_argument.argument_index == 0u &&
            backedge_argument.value_id == 5u);

        /* The already simplified artifact is immutable and Pass 9 is
           deterministic/idempotent on a second invocation. */
        assert(payload_section.length <= sizeof(original_payload));
        memcpy(original_payload, payload_section.data,
            (size_t)payload_section.length);
        memset(&repeated_analysis, 0, sizeof(repeated_analysis));
        assert(oir_optimizer_sccp_run(&module, &repeated_analysis) ==
            OIR_STATUS_OK);
        assert(oir_optimizer_sccp_simplify_branches(&module,
            &repeated_analysis, repeated_payload, sizeof(repeated_payload),
            &repeated_length, &repeated_rewrites) == OIR_STATUS_OK);
        assert(repeated_rewrites == 0u);
        assert(repeated_length == payload_section.length);
        assert(memcmp(repeated_payload, original_payload,
            repeated_length) == 0);
        assert(memcmp(payload_section.data, original_payload,
            (size_t)payload_section.length) == 0);
        oir_optimizer_sccp_result_destroy(&repeated_analysis);
    }

    free(verified_source);
    free(optimized_artifact);
    free(verified_output);
    occ_module_loader_close(&optimizer);
    occ_module_loader_close(&verifier);
    occ_diagnostics_destroy(&diagnostics);
    return 0;
}
