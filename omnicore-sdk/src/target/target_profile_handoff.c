#include "target_profile_handoff.h"
#include "../oir/oir_optimizer_schedule.h"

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


static int read_target_text(const char* path, uint8_t** out_text,
                            size_t* out_length, char* error, size_t error_size) {
    FILE* file;
    uint8_t* text;
    size_t capacity = OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE + 1u;
    size_t length;
    if (out_text) *out_text = NULL;
    if (out_length) *out_length = 0u;
    if (!path || !out_text || !out_length) return 0;
    file = fopen(path, "rb");
    if (!file) {
        if (error && error_size)
            (void)snprintf(error, error_size, "Could not open Target Profile file.");
        return 0;
    }
    text = (uint8_t*)malloc(capacity);
    if (!text) {
        fclose(file);
        if (error && error_size)
            (void)snprintf(error, error_size, "Out of memory while reading Target Profile.");
        return 0;
    }
    length = fread(text, 1u, capacity, file);
    {
        int read_failed = ferror(file) != 0 || length == capacity;
        int close_failed = fclose(file) != 0;
        if (read_failed || close_failed) {
            free(text);
            if (error && error_size)
                (void)snprintf(error, error_size, "Target Profile exceeds the 1 MiB limit or could not be read.");
            return 0;
        }
    }
    *out_text = text;
    *out_length = length;
    return 1;
}

static uint64_t target_hash_bytes(uint64_t hash, const uint8_t* bytes,
                                  size_t length) {
    size_t i;
    for (i = 0u; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t target_composition_hash(const uint8_t* family, size_t family_length,
                                        const uint8_t* cpu, size_t cpu_length) {
    static const uint8_t version[] = "OCC-TARGET-COMPOSITION-v1";
    uint64_t hash = UINT64_C(14695981039346656037);
    uint8_t length_bytes[16];
    unsigned i;
    for (i = 0u; i < 8u; ++i) {
        length_bytes[i] = (uint8_t)((uint64_t)family_length >> (i * 8u));
        length_bytes[8u + i] = (uint8_t)((uint64_t)cpu_length >> (i * 8u));
    }
    hash = target_hash_bytes(hash, version, sizeof(version));
    hash = target_hash_bytes(hash, length_bytes, sizeof(length_bytes));
    hash = target_hash_bytes(hash, family, family_length);
    hash = target_hash_bytes(hash, cpu, cpu_length);
    return hash;
}

int occ_target_profile_artifact_load_pair_named(
    const char* family_path, const char* cpu_path,
    const char* expected_family_id, const char* expected_cpu_id,
    int require_o4_schedule, uint64_t job_id,
    uint8_t** out_artifact, size_t* out_artifact_length,
    char* error, size_t error_size) {
    uint8_t *family_text = NULL, *cpu_text = NULL, *artifact = NULL;
    size_t family_length = 0u, cpu_length = 0u;
    size_t artifact_capacity, artifact_length = 0u;
    OccTargetProfile *family_profile = NULL, *cpu_profile = NULL;
    uint64_t composition_hash;
    int ok = 0;
    if (out_artifact) *out_artifact = NULL;
    if (out_artifact_length) *out_artifact_length = 0u;
    if (error && error_size) error[0] = '\0';
    if (!family_path || !cpu_path || !out_artifact ||
        !out_artifact_length || job_id == 0u ||
        ((expected_family_id == NULL) != (expected_cpu_id == NULL)) ||
        (require_o4_schedule != 0 && require_o4_schedule != 1)) return 0;
    if (!read_target_text(family_path, &family_text, &family_length,
            error, error_size) ||
        !read_target_text(cpu_path, &cpu_text, &cpu_length,
            error, error_size)) goto cleanup;
    family_profile = (OccTargetProfile*)malloc(sizeof(*family_profile));
    cpu_profile = (OccTargetProfile*)malloc(sizeof(*cpu_profile));
    if (!family_profile || !cpu_profile) {
        if (error && error_size)
            (void)snprintf(error, error_size,
                "Out of memory while validating resolved Target Profile.");
        goto cleanup;
    }
    if (!occ_target_profile_parse_text(family_text, family_length,
            family_profile, error, error_size) ||
        !occ_target_profile_parse_text(cpu_text, cpu_length,
            cpu_profile, error, error_size)) goto cleanup;
    if (expected_family_id &&
        strcmp(family_profile->profile_id, expected_family_id) != 0) {
        if (error && error_size)
            (void)snprintf(error, error_size,
                "Selected family profile ID does not match its descriptor identity.");
        goto cleanup;
    }
    if (expected_cpu_id &&
        strcmp(cpu_profile->profile_id, expected_cpu_id) != 0) {
        if (error && error_size)
            (void)snprintf(error, error_size,
                "Selected CPU profile ID does not match its descriptor identity.");
        goto cleanup;
    }
    if (family_profile->profile_kind != OCC_TARGET_PROFILE_FAMILY ||
        cpu_profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        (require_o4_schedule && cpu_profile->schema_minor != 1u) ||
        strcmp(family_profile->profile_id, cpu_profile->profile_id) == 0 ||
        occ_target_profile_validate_compatibility(family_profile,
            cpu_profile, error, error_size) != OCC_TARGET_PROFILE_OK ||
        (require_o4_schedule &&
            !oir_optimizer_schedule_validate_cpu_profile(&cpu_profile->devices[0]))) {
        if (error && error_size && !error[0])
            (void)snprintf(error, error_size,
                require_o4_schedule ?
                    "O4 requires a compatible CPU schema 2.1 profile with complete, evidence-backed Pass 13 opcode coverage." :
                    "The optional CPU profile is not compatible with the selected platform family.");
        goto cleanup;
    }
    if (family_length > SIZE_MAX - cpu_length ||
        family_length + cpu_length >
            OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE - OIR_TARGET_PROFILE_RESOLVED_HEADER_MAX) {
        if (error && error_size)
            (void)snprintf(error, error_size,
                "Resolved Target Profile exceeds the artifact size limit.");
        goto cleanup;
    }
    artifact_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE +
        OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE;
    artifact = (uint8_t*)malloc(artifact_capacity);
    if (!artifact) {
        if (error && error_size)
            (void)snprintf(error, error_size, "Out of memory while creating resolved Target Profile.");
        goto cleanup;
    }
    composition_hash = target_composition_hash(family_text, family_length,
        cpu_text, cpu_length);
    if (oir_target_profile_artifact_write_resolved(artifact, artifact_capacity,
            OCC_STAGE_OCC_HOST, job_id, family_text, family_length,
            cpu_text, cpu_length, composition_hash,
            &artifact_length) != OIR_TARGET_PROFILE_ARTIFACT_OK) {
        if (error && error_size)
            (void)snprintf(error, error_size,
                "Could not create the resolved Target Profile artifact.");
        goto cleanup;
    }
    *out_artifact = artifact;
    *out_artifact_length = artifact_length;
    artifact = NULL;
    ok = 1;
cleanup:
    free(family_text);
    free(cpu_text);
    free(family_profile);
    free(cpu_profile);
    free(artifact);
    return ok;
}

int occ_target_profile_artifact_load_pair(
    const char* family_path, const char* cpu_path,
    int require_o4_schedule, uint64_t job_id,
    uint8_t** out_artifact, size_t* out_artifact_length,
    char* error, size_t error_size) {
    return occ_target_profile_artifact_load_pair_named(
        family_path, cpu_path, NULL, NULL, require_o4_schedule, job_id,
        out_artifact, out_artifact_length, error, error_size);
}
