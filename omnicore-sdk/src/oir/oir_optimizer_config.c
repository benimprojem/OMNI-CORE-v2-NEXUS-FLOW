#include "oir_optimizer_config.h"

#include <string.h>

static void optimizer_config_write_u32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint32_t optimizer_config_read_u32(const uint8_t* p) {
    return (uint32_t)p[0] |
        ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) |
        ((uint32_t)p[3] << 24);
}

static OirOptimizerConfigStatus optimizer_config_validate(
    const OirOptimizerConfig* config
) {
    if (!config) return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    if (config->request_version != OIR_OPTIMIZER_CONFIG_REQUEST_VERSION)
        return OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION;
    if (config->optimization_level < OIR_OPTIMIZER_LEVEL_MIN ||
        config->optimization_level > OIR_OPTIMIZER_LEVEL_MAX)
        return OIR_OPTIMIZER_CONFIG_INVALID_LEVEL;
    if (config->request_flags != 0u)
        return OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS;
    return OIR_OPTIMIZER_CONFIG_OK;
}

OirOptimizerConfigStatus oir_optimizer_config_write(
    uint8_t* output,
    size_t output_capacity,
    const OirOptimizerConfig* config,
    size_t* out_written
) {
    OirOptimizerConfigStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !config || !out_written)
        return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    status = optimizer_config_validate(config);
    if (status != OIR_OPTIMIZER_CONFIG_OK) return status;
    if (output_capacity < OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE)
        return OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL;

    optimizer_config_write_u32(output, config->request_version);
    optimizer_config_write_u32(output + 4u, config->optimization_level);
    optimizer_config_write_u32(output + 8u, config->pass_id);
    optimizer_config_write_u32(output + 12u, config->request_flags);
    *out_written = OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE;
    return OIR_OPTIMIZER_CONFIG_OK;
}

OirOptimizerConfigStatus oir_optimizer_config_open(
    const uint8_t* bytes,
    size_t length,
    OirOptimizerConfig* out_config
) {
    OirOptimizerConfig config;
    OirOptimizerConfigStatus status;
    if (out_config) memset(out_config, 0, sizeof(*out_config));
    if (!bytes || !out_config)
        return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    if (length != OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE)
        return OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD;

    config.request_version = optimizer_config_read_u32(bytes);
    config.optimization_level = optimizer_config_read_u32(bytes + 4u);
    config.pass_id = optimizer_config_read_u32(bytes + 8u);
    config.request_flags = optimizer_config_read_u32(bytes + 12u);
    status = optimizer_config_validate(&config);
    if (status != OIR_OPTIMIZER_CONFIG_OK) return status;
    *out_config = config;
    return OIR_OPTIMIZER_CONFIG_OK;
}

OirOptimizerConfigStatus oir_optimizer_config_artifact_write(
    uint8_t* output,
    size_t output_capacity,
    uint32_t producer_stage_id,
    uint64_t job_id,
    const OirOptimizerConfig* config,
    size_t* out_written
) {
    uint8_t payload[OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE];
    size_t payload_length = 0u;
    OirArtifactHeader header;
    OirSectionInput section;
    OirStatus artifact_status;
    OirOptimizerConfigStatus status;

    if (out_written) *out_written = 0u;
    if (!output || !config || !out_written ||
        producer_stage_id == 0u || job_id == 0u) {
        return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    }
    status = oir_optimizer_config_write(payload, sizeof(payload), config,
        &payload_length);
    if (status != OIR_OPTIMIZER_CONFIG_OK) return status;
    if (payload_length != sizeof(payload))
        return OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_OPTIMIZER_CONFIG;
    header.payload_schema_major = OIR_OPTIMIZER_CONFIG_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_OPTIMIZER_CONFIG_SCHEMA_MINOR;
    header.producer_stage_id = producer_stage_id;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;

    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;

    artifact_status = oir_artifact_write(output, output_capacity, &header,
        &section, 1u, out_written);
    if (artifact_status == OIR_STATUS_OK)
        return OIR_OPTIMIZER_CONFIG_OK;
    if (artifact_status == OIR_STATUS_BUFFER_TOO_SMALL)
        return OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL;
    if (artifact_status == OIR_STATUS_INVALID_ARGUMENT)
        return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    return OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT;
}

OirOptimizerConfigStatus oir_optimizer_config_artifact_open(
    const uint8_t* bytes,
    size_t length,
    uint32_t expected_producer_stage_id,
    uint64_t expected_job_id,
    OirOptimizerConfigArtifactView* out_view
) {
    OirArtifactView artifact;
    OirSectionView section;
    OirOptimizerConfigArtifactView view;
    OirStatus artifact_status;
    OirOptimizerConfigStatus status;

    if (out_view) memset(out_view, 0, sizeof(*out_view));
    if (!bytes || !out_view || expected_producer_stage_id == 0u ||
        expected_job_id == 0u) {
        return OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT;
    }
    artifact_status = oir_artifact_open(bytes, length, &artifact);
    if (artifact_status != OIR_STATUS_OK)
        return OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT;
    if (artifact.header.artifact_kind != OIR_KIND_OPTIMIZER_CONFIG ||
        artifact.header.payload_schema_major != OIR_OPTIMIZER_CONFIG_SCHEMA_MAJOR ||
        artifact.header.payload_schema_minor != OIR_OPTIMIZER_CONFIG_SCHEMA_MINOR ||
        artifact.header.validity != OIR_VALIDITY_VALID) {
        return OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT;
    }
    if (artifact.header.producer_stage_id != expected_producer_stage_id)
        return OIR_OPTIMIZER_CONFIG_PRODUCER_MISMATCH;
    if (artifact.header.job_id != expected_job_id)
        return OIR_OPTIMIZER_CONFIG_JOB_MISMATCH;
    if (artifact.section_count != 1u ||
        oir_artifact_get_section(&artifact, 0u, &section) != OIR_STATUS_OK ||
        section.type != OIR_SECTION_PAYLOAD || section.version != 1u ||
        section.flags != OIR_SECTION_FLAG_REQUIRED) {
        return OIR_OPTIMIZER_CONFIG_INVALID_SECTION;
    }
#if SIZE_MAX < UINT64_MAX
    if (section.length > (uint64_t)SIZE_MAX)
        return OIR_OPTIMIZER_CONFIG_INVALID_SECTION;
#endif

    memset(&view, 0, sizeof(view));
    view.header = artifact.header;
    status = oir_optimizer_config_open(section.data, (size_t)section.length,
        &view.config);
    if (status != OIR_OPTIMIZER_CONFIG_OK) return status;
    *out_view = view;
    return OIR_OPTIMIZER_CONFIG_OK;
}

const char* oir_optimizer_config_status_string(OirOptimizerConfigStatus status) {
    switch (status) {
        case OIR_OPTIMIZER_CONFIG_OK: return "ok";
        case OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT: return "invalid argument";
        case OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL: return "buffer too small";
        case OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD: return "invalid payload";
        case OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION: return "unsupported request version";
        case OIR_OPTIMIZER_CONFIG_INVALID_LEVEL: return "invalid optimization level";
        case OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS: return "reserved flags must be zero";
        case OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT: return "invalid optimizer config artifact";
        case OIR_OPTIMIZER_CONFIG_PRODUCER_MISMATCH: return "optimizer config producer mismatch";
        case OIR_OPTIMIZER_CONFIG_JOB_MISMATCH: return "optimizer config job mismatch";
        case OIR_OPTIMIZER_CONFIG_INVALID_SECTION: return "invalid optimizer config section";
        default: return "unknown optimizer config status";
    }
}
