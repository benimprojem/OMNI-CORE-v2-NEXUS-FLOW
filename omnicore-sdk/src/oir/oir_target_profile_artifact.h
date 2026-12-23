#ifndef OCC_TARGET_PROFILE_ARTIFACT_H
#define OCC_TARGET_PROFILE_ARTIFACT_H

#include <stddef.h>
#include <stdint.h>
#include "oir.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MAJOR 2u
#define OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MINOR 0u
#define OIR_TARGET_PROFILE_RESOLVED_SCHEMA_MINOR 1u
#define OIR_TARGET_PROFILE_RESOLVED_HEADER_MAX 256u
#define OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE (1024u * 1024u)

typedef enum OirTargetProfileArtifactStatus {
    OIR_TARGET_PROFILE_ARTIFACT_OK = 0,
    OIR_TARGET_PROFILE_ARTIFACT_INVALID_ARGUMENT,
    OIR_TARGET_PROFILE_ARTIFACT_BUFFER_TOO_SMALL,
    OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT,
    OIR_TARGET_PROFILE_ARTIFACT_INVALID_ENVELOPE,
    OIR_TARGET_PROFILE_ARTIFACT_PRODUCER_MISMATCH,
    OIR_TARGET_PROFILE_ARTIFACT_JOB_MISMATCH,
    OIR_TARGET_PROFILE_ARTIFACT_INVALID_SECTION,
    OIR_TARGET_PROFILE_ARTIFACT_OUT_OF_MEMORY
} OirTargetProfileArtifactStatus;

/* The payload is the exact bounded Target Profile v2 descriptor text.
 * It is never a dumped C struct; parsing/normalization remains target-module
 * owned and the artifact envelope binds it to one compilation job. */
typedef struct OirTargetProfileArtifactView {
    OirArtifactHeader header;
    const uint8_t* text;
    size_t text_length;
    const uint8_t* family_text;
    size_t family_text_length;
    const uint8_t* cpu_text;
    size_t cpu_text_length;
    uint64_t composition_hash;
    uint32_t compatibility_version;
    uint8_t compatibility_validated;
    uint8_t is_resolved;
} OirTargetProfileArtifactView;

OirTargetProfileArtifactStatus oir_target_profile_artifact_write(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    const uint8_t* text, size_t text_length,
    size_t* out_written
);


/* Schema 2.1 payload: bounded ASCII envelope containing the exact family
 * and CPU descriptor bytes plus a deterministic composition hash. */
OirTargetProfileArtifactStatus oir_target_profile_artifact_write_resolved(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    const uint8_t* family_text, size_t family_text_length,
    const uint8_t* cpu_text, size_t cpu_text_length,
    uint64_t composition_hash,
    size_t* out_written
);

OirTargetProfileArtifactStatus oir_target_profile_artifact_open(
    const uint8_t* bytes, size_t length,
    uint32_t expected_producer_stage_id, uint64_t expected_job_id,
    OirTargetProfileArtifactView* out_view
);

#ifdef __cplusplus
}
#endif
#endif
