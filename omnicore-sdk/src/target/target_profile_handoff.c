#include "target_profile_handoff.h"

#include "target_profile_parser.h"
#include "../oir/oir_target_profile_artifact.h"
#include "../core/diagnostics.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int occ_target_profile_artifact_load_file(
    const char* path, uint64_t job_id,
    uint8_t** out_artifact, size_t* out_artifact_length,
    char* error, size_t error_size) {
    FILE* file = NULL;
    uint8_t* text = NULL;
    uint8_t* artifact = NULL;
    size_t capacity = OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE + 1u;
    size_t text_length;
    size_t artifact_capacity;
    size_t artifact_length = 0u;
    OccTargetProfile profile;
    int ok = 0;

    if (out_artifact) *out_artifact = NULL;
    if (out_artifact_length) *out_artifact_length = 0u;
    if (error && error_size) error[0] = '\0';
    if (!path || !out_artifact || !out_artifact_length || job_id == 0u)
        return 0;

    file = fopen(path, "rb");
    if (!file) {
        if (error && error_size)
            (void)snprintf(error, error_size, "Could not open Target Profile file.");
        return 0;
    }
    text = (uint8_t*)malloc(capacity);
    if (!text) goto cleanup;
    text_length = fread(text, 1u, capacity, file);
    if (ferror(file) || text_length == capacity) {
        if (error && error_size)
            (void)snprintf(error, error_size, "Target Profile exceeds the 1 MiB limit or could not be read.");
        goto cleanup;
    }
    if (fclose(file) != 0) {
        file = NULL;
        if (error && error_size)
            (void)snprintf(error, error_size, "Could not close Target Profile file.");
        goto cleanup;
    }
    file = NULL;

    if (!occ_target_profile_parse_text(text, text_length, &profile,
            error, error_size)) goto cleanup;
    if (text_length > SIZE_MAX - OIR_HEADER_SIZE - OIR_SECTION_HEADER_SIZE)
        goto cleanup;
    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + text_length;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) goto cleanup;
    if (oir_target_profile_artifact_write(artifact, artifact_capacity,
            OCC_STAGE_OCC_HOST, job_id, text, text_length,
            &artifact_length) != OIR_TARGET_PROFILE_ARTIFACT_OK) {
        if (error && error_size)
            (void)snprintf(error, error_size, "Could not create Target Profile artifact.");
        goto cleanup;
    }

    *out_artifact = artifact;
    *out_artifact_length = artifact_length;
    artifact = NULL;
    ok = 1;

cleanup:
    if (file) fclose(file);
    free(text);
    free(artifact);
    return ok;
}
