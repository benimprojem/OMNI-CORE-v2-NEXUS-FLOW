#ifndef OCC_PROJECT_CONFIG_H
#define OCC_PROJECT_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_PROJECT_CONFIG_MAX_INCLUDE_PATHS 64u
#define OCC_PROJECT_CONFIG_MAX_DEPENDENCIES 128u
#define OCC_PROJECT_CONFIG_MAX_PATH_BYTES 4096u
#define OCC_PROJECT_CONFIG_MAX_VALUE_BYTES 256u
#define OCC_PROJECT_CONFIG_MAX_FILE_BYTES (1024u * 1024u)

/* Public presence bits: distinguish an omitted setting from its default value. */
#define OCC_PROJECT_CONFIG_PRESENT_SCHEMA          (1u << 1)
#define OCC_PROJECT_CONFIG_PRESENT_TARGET          (1u << 19)
#define OCC_PROJECT_CONFIG_PRESENT_OPTIMIZATION    (1u << 20)
#define OCC_PROJECT_CONFIG_PRESENT_STOP_AFTER_VERIFY (1u << 21)
#define OCC_PROJECT_CONFIG_PRESENT_HEADER_TARGET   (1u << 22)

typedef enum OccProjectConfigStatus {
    OCC_PROJECT_CONFIG_OK = 0,
    OCC_PROJECT_CONFIG_INVALID_ARGUMENT = 1,
    OCC_PROJECT_CONFIG_IO_ERROR = 2,
    OCC_PROJECT_CONFIG_SYNTAX_ERROR = 3,
    OCC_PROJECT_CONFIG_LIMIT_EXCEEDED = 4,
    OCC_PROJECT_CONFIG_OUT_OF_MEMORY = 5,
    OCC_PROJECT_CONFIG_INVALID_VALUE = 6
} OccProjectConfigStatus;

typedef struct OccProjectConfig {
    char* project_root;
    char name[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char version[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char edition[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char language[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];

    char* include_paths[OCC_PROJECT_CONFIG_MAX_INCLUDE_PATHS];
    size_t include_count;
    char* dependencies[OCC_PROJECT_CONFIG_MAX_DEPENDENCIES];
    size_t dependency_count;

    char target[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char optimization[16];
    uint8_t stop_after_verify;

    char output_kind[32];
    char output_format[32];
    char output_file[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];

    uint32_t header_schema;
    char header_title[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char header_version[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char header_abi[64];
    char header_entry_point[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];
    char header_target[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES];

    uint32_t present_fields;
} OccProjectConfig;

/* Initialize with {0}; output remains empty on every failure. */
OccProjectConfigStatus occ_project_config_load(
    const char* config_path,
    OccProjectConfig* out_config
);
void occ_project_config_destroy(OccProjectConfig* config);
const char* occ_project_config_status_string(OccProjectConfigStatus status);

#ifdef __cplusplus
}
#endif

#endif
