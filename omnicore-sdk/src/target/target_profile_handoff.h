#ifndef OCC_TARGET_PROFILE_HANDOFF_H
#define OCC_TARGET_PROFILE_HANDOFF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reads, parses and validates one Target Profile v2 file, then emits a
 * job-bound OIR_KIND_TARGET_PROFILE artifact. Caller owns the output bytes. */
int occ_target_profile_artifact_load_file(
    const char* path,
    uint64_t job_id,
    uint8_t** out_artifact,
    size_t* out_artifact_length,
    char* error_message,
    size_t error_message_size
);


/* Loads and validates a platform family plus a compatible CPU implementation
 * profile, then emits an immutable resolved job artifact. Set require_o4_schedule
 * to 1 for CPU schema 2.1 and complete Pass 13 opcode/evidence coverage; set it
 * to 0 for optional O1-O3 CPU identity/compatibility selection. */
/* Named form also binds the descriptor IDs to the profile names selected
 * by the CLI/registry. Both expected IDs must be supplied together or omitted. */
int occ_target_profile_artifact_load_pair_named(
    const char* family_path,
    const char* cpu_path,
    const char* expected_family_id,
    const char* expected_cpu_id,
    int require_o4_schedule,
    uint64_t job_id,
    uint8_t** out_artifact,
    size_t* out_artifact_length,
    char* error_message,
    size_t error_message_size
);

int occ_target_profile_artifact_load_pair(
    const char* family_path,
    const char* cpu_path,
    int require_o4_schedule,
    uint64_t job_id,
    uint8_t** out_artifact,
    size_t* out_artifact_length,
    char* error_message,
    size_t error_message_size
);

#ifdef __cplusplus
}
#endif
#endif
