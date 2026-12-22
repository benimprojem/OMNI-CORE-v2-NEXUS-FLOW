#include "oir_target_profile_artifact.h"

#include <string.h>

static int target_profile_text_valid(const uint8_t* text, size_t length) {
    size_t i;
    if (!text || length == 0u ||
        length > OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE) return 0;
    for (i = 0u; i < length; ++i) {
        uint8_t ch = text[i];
        if (ch == 0u || (ch < 0x20u && ch != '\n' && ch != '\r' && ch != '\t') ||
            ch > 0x7eu) return 0;
    }
    return 1;
}

OirTargetProfileArtifactStatus oir_target_profile_artifact_write(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    const uint8_t* text, size_t text_length, size_t* out_written) {
    OirArtifactHeader header;
    OirSectionInput section;
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !out_written || producer_stage_id == 0u || job_id == 0u)
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ARGUMENT;
    if (!target_profile_text_valid(text, text_length))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_TARGET_PROFILE;
    header.payload_schema_major = OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MINOR;
    header.producer_stage_id = producer_stage_id;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;

    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = text;
    section.length = (uint64_t)text_length;
    status = oir_artifact_write(output, output_capacity, &header,
        &section, 1u, out_written);
    if (status == OIR_STATUS_OK) return OIR_TARGET_PROFILE_ARTIFACT_OK;
    if (status == OIR_STATUS_BUFFER_TOO_SMALL)
        return OIR_TARGET_PROFILE_ARTIFACT_BUFFER_TOO_SMALL;
    return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ENVELOPE;
}

OirTargetProfileArtifactStatus oir_target_profile_artifact_open(
    const uint8_t* bytes, size_t length,
    uint32_t expected_producer_stage_id, uint64_t expected_job_id,
    OirTargetProfileArtifactView* out_view) {
    OirArtifactView artifact;
    OirSectionView section;
    OirTargetProfileArtifactView view;
    if (out_view) memset(out_view, 0, sizeof(*out_view));
    if (!bytes || !out_view || expected_producer_stage_id == 0u ||
        expected_job_id == 0u)
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ARGUMENT;
    if (oir_artifact_open(bytes, length, &artifact) != OIR_STATUS_OK ||
        artifact.header.artifact_kind != OIR_KIND_TARGET_PROFILE ||
        artifact.header.payload_schema_major != OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MAJOR ||
        artifact.header.payload_schema_minor != OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MINOR ||
        artifact.header.validity != OIR_VALIDITY_VALID)
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ENVELOPE;
    if (artifact.header.producer_stage_id != expected_producer_stage_id)
        return OIR_TARGET_PROFILE_ARTIFACT_PRODUCER_MISMATCH;
    if (artifact.header.job_id != expected_job_id)
        return OIR_TARGET_PROFILE_ARTIFACT_JOB_MISMATCH;
    if (artifact.section_count != 1u ||
        oir_artifact_get_section(&artifact, 0u, &section) != OIR_STATUS_OK ||
        section.type != OIR_SECTION_PAYLOAD || section.version != 1u ||
        section.flags != OIR_SECTION_FLAG_REQUIRED ||
        section.length > (uint64_t)SIZE_MAX ||
        !target_profile_text_valid(section.data, (size_t)section.length))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_SECTION;
    memset(&view, 0, sizeof(view));
    view.header = artifact.header;
    view.text = section.data;
    view.text_length = (size_t)section.length;
    *out_view = view;
    return OIR_TARGET_PROFILE_ARTIFACT_OK;
}
