#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_optimizer_config.h"
#include "diagnostics.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put_u32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

int main(void) {
    uint8_t bytes[OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE];
    uint8_t expected[OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE];
    uint8_t artifact[OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE +
        OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE];
    size_t artifact_length = 0u;
    size_t valid_artifact_length = 0u;
    OirOptimizerConfigArtifactView artifact_view;
    OirOptimizerConfig config;
    OirOptimizerConfig decoded;
    size_t written = 0u;
    uint32_t level;

    memset(&config, 0, sizeof(config));
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 2u;
    config.pass_id = UINT32_C(0x12345678);
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_OK);
    assert(written == sizeof(bytes));

    memset(expected, 0, sizeof(expected));
    put_u32(expected, 1u);
    put_u32(expected + 4u, 2u);
    put_u32(expected + 8u, UINT32_C(0x12345678));
    assert(memcmp(bytes, expected, sizeof(bytes)) == 0);

    memset(&decoded, 0xA5, sizeof(decoded));
    assert(oir_optimizer_config_open(bytes, sizeof(bytes), &decoded) ==
        OIR_OPTIMIZER_CONFIG_OK);
    assert(decoded.request_version == config.request_version);
    assert(decoded.optimization_level == config.optimization_level);
    assert(decoded.pass_id == config.pass_id);
    assert(decoded.request_flags == 0u);

    /* Every supported level round-trips with the reserved identity pass. */
    for (level = OIR_OPTIMIZER_LEVEL_MIN;
         level <= OIR_OPTIMIZER_LEVEL_MAX; ++level) {
        config.optimization_level = level;
        config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
        assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
            &written) == OIR_OPTIMIZER_CONFIG_OK);
        assert(written == sizeof(bytes));
        assert(oir_optimizer_config_open(bytes, sizeof(bytes), &decoded) ==
            OIR_OPTIMIZER_CONFIG_OK);
        assert(decoded.optimization_level == level);
        assert(decoded.pass_id == OIR_OPTIMIZER_PASS_ID_NOOP);
    }

    assert(oir_optimizer_config_write(bytes, sizeof(bytes) - 1u, &config,
        &written) == OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL);
    assert(written == 0u);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes) - 1u, &decoded) ==
        OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes) + 1u, &decoded) ==
        OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD);

    config.request_version = 2u;
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION);
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 0u;
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_INVALID_LEVEL);
    config.optimization_level = 5u;
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_INVALID_LEVEL);
    config.optimization_level = 1u;
    config.request_flags = 1u;
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS);

    config.request_flags = 0u;
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_OK);
    put_u32(bytes, 99u);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes), &decoded) ==
        OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION);
    put_u32(bytes, 1u);
    put_u32(bytes + 4u, 5u);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes), &decoded) ==
        OIR_OPTIMIZER_CONFIG_INVALID_LEVEL);
    put_u32(bytes + 4u, 1u);
    put_u32(bytes + 12u, 1u);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes), &decoded) ==
        OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS);

    assert(oir_optimizer_config_write(NULL, sizeof(bytes), &config,
        &written) == OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);
    assert(oir_optimizer_config_write(bytes, sizeof(bytes), &config,
        NULL) == OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);
    assert(oir_optimizer_config_open(NULL, sizeof(bytes), &decoded) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);
    assert(oir_optimizer_config_open(bytes, sizeof(bytes), NULL) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);

    /* Complete request envelope is bound to the OCC host and job identity. */
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 3u;
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    config.request_flags = 0u;
    assert(oir_optimizer_config_artifact_write(artifact, sizeof(artifact),
        OCC_STAGE_OCC_HOST, 77u, &config, &artifact_length) ==
        OIR_OPTIMIZER_CONFIG_OK);
    assert(artifact_length == sizeof(artifact));
    valid_artifact_length = artifact_length;
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OCC_HOST, 77u, &artifact_view) == OIR_OPTIMIZER_CONFIG_OK);
    assert(artifact_view.header.artifact_kind == OIR_KIND_OPTIMIZER_CONFIG);
    assert(artifact_view.header.producer_stage_id == OCC_STAGE_OCC_HOST);
    assert(artifact_view.header.job_id == 77u);
    assert(artifact_view.config.optimization_level == 3u);
    assert(artifact_view.config.pass_id == OIR_OPTIMIZER_PASS_ID_NOOP);

    assert(oir_optimizer_config_artifact_write(artifact, sizeof(artifact),
        0u, 77u, &config, &artifact_length) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);
    assert(oir_optimizer_config_artifact_write(artifact, sizeof(artifact),
        OCC_STAGE_OCC_HOST, 0u, &config, &artifact_length) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT);
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OIR_LOWERING, 77u, &artifact_view) ==
        OIR_OPTIMIZER_CONFIG_PRODUCER_MISMATCH);
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OCC_HOST, 78u, &artifact_view) ==
        OIR_OPTIMIZER_CONFIG_JOB_MISMATCH);

    /* Envelope validity/schema and required payload section are strict. */
    artifact[24] = (uint8_t)OIR_VALIDITY_INVALID;
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OCC_HOST, 77u, &artifact_view) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT);
    artifact[24] = (uint8_t)OIR_VALIDITY_VALID;
    put_u32(artifact + 16u, 2u);
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OCC_HOST, 77u, &artifact_view) ==
        OIR_OPTIMIZER_CONFIG_INVALID_ARTIFACT);
    put_u32(artifact + 16u, OIR_OPTIMIZER_CONFIG_SCHEMA_MAJOR);
    put_u32(artifact + 48u, 0u);
    assert(oir_optimizer_config_artifact_open(artifact, valid_artifact_length,
        OCC_STAGE_OCC_HOST, 77u, &artifact_view) ==
        OIR_OPTIMIZER_CONFIG_INVALID_SECTION);

    puts("OIR optimizer configuration codec tests passed.");
    return 0;
}
