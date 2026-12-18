#ifndef OCC_OIR_OPTIMIZER_CONFIG_H
#define OCC_OIR_OPTIMIZER_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_OPTIMIZER_CONFIG_SCHEMA_MAJOR 1u
#define OIR_OPTIMIZER_CONFIG_SCHEMA_MINOR 0u
#define OIR_OPTIMIZER_CONFIG_REQUEST_VERSION 1u
#define OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE 16u
#define OIR_OPTIMIZER_LEVEL_MIN 1u
#define OIR_OPTIMIZER_LEVEL_MAX 4u
#define OIR_OPTIMIZER_PASS_ID_NOOP 0u

typedef enum OirOptimizerConfigStatus {
    OIR_OPTIMIZER_CONFIG_OK = 0,
    OIR_OPTIMIZER_CONFIG_INVALID_ARGUMENT = 1,
    OIR_OPTIMIZER_CONFIG_BUFFER_TOO_SMALL = 2,
    OIR_OPTIMIZER_CONFIG_INVALID_PAYLOAD = 3,
    OIR_OPTIMIZER_CONFIG_UNSUPPORTED_REQUEST_VERSION = 4,
    OIR_OPTIMIZER_CONFIG_INVALID_LEVEL = 5,
    OIR_OPTIMIZER_CONFIG_RESERVED_FLAGS = 6
} OirOptimizerConfigStatus;

/* Host-owned request record. The wire payload is always 16 bytes and is
 * encoded field-by-field in little-endian order; this C struct is never dumped.
 */
typedef struct OirOptimizerConfig {
    uint32_t request_version;
    uint32_t optimization_level;
    uint32_t pass_id;
    uint32_t request_flags;
} OirOptimizerConfig;

OirOptimizerConfigStatus oir_optimizer_config_write(
    uint8_t* output,
    size_t output_capacity,
    const OirOptimizerConfig* config,
    size_t* out_written
);

OirOptimizerConfigStatus oir_optimizer_config_open(
    const uint8_t* bytes,
    size_t length,
    OirOptimizerConfig* out_config
);

const char* oir_optimizer_config_status_string(OirOptimizerConfigStatus status);

#ifdef __cplusplus
}
#endif

#endif
