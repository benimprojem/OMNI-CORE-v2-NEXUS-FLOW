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

const char* oir_optimizer_config_status_string(OirOptimizerConfigStatus status) {
    switch (status) {
        case OIR_OPTIMIZER_CONFIG_OK: return "ok";
        case OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT: return "invalid argument";
        case OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL: return "buffer too small";
        case OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD: return "invalid payload";
        case OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION: return "unsupported request version";
        case OIR_OPTIMIZER_CONFIG_INVALID_LEVEL: return "invalid optimization level";
        case OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS: return "reserved flags must be zero";
        default: return "unknown optimizer config status";
    }
}
