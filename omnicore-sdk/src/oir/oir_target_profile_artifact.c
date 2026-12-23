#include "oir_target_profile_artifact.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OIR_TARGET_RESOLVED_MAGIC "OCC-RESOLVED-TARGET 1"
#define OIR_TARGET_RESOLVED_HEADER_MAX 256u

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

static OirTargetProfileArtifactStatus write_payload(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    uint32_t payload_schema_minor,
    const uint8_t* payload, size_t payload_length,
    size_t* out_written) {
    OirArtifactHeader header;
    OirSectionInput section;
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !out_written || producer_stage_id == 0u || job_id == 0u ||
        !target_profile_text_valid(payload, payload_length))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ARGUMENT;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_TARGET_PROFILE;
    header.payload_schema_major = OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MAJOR;
    header.payload_schema_minor = payload_schema_minor;
    header.producer_stage_id = producer_stage_id;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = (uint64_t)payload_length;
    status = oir_artifact_write(output, output_capacity, &header,
        &section, 1u, out_written);
    if (status == OIR_STATUS_OK) return OIR_TARGET_PROFILE_ARTIFACT_OK;
    if (status == OIR_STATUS_BUFFER_TOO_SMALL)
        return OIR_TARGET_PROFILE_ARTIFACT_BUFFER_TOO_SMALL;
    return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ENVELOPE;
}

OirTargetProfileArtifactStatus oir_target_profile_artifact_write(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    const uint8_t* text, size_t text_length, size_t* out_written) {
    if (!target_profile_text_valid(text, text_length))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT;
    return write_payload(output, output_capacity, producer_stage_id, job_id,
        OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MINOR, text, text_length, out_written);
}

OirTargetProfileArtifactStatus oir_target_profile_artifact_write_resolved(
    uint8_t* output, size_t output_capacity,
    uint32_t producer_stage_id, uint64_t job_id,
    const uint8_t* family_text, size_t family_text_length,
    const uint8_t* cpu_text, size_t cpu_text_length,
    uint64_t composition_hash, size_t* out_written) {
    char header[OIR_TARGET_RESOLVED_HEADER_MAX];
    uint8_t* payload = NULL;
    size_t header_length, payload_length, capacity;
    int written;
    OirTargetProfileArtifactStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !out_written || producer_stage_id == 0u || job_id == 0u ||
        !target_profile_text_valid(family_text, family_text_length) ||
        !target_profile_text_valid(cpu_text, cpu_text_length))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_ARGUMENT;
    written = snprintf(header, sizeof(header),
        OIR_TARGET_RESOLVED_MAGIC "\nfamily_length=%zu\ncpu_length=%zu\ncompatibility_version=1\ncompatibility_facts=architecture,word_width,address_width,endianness,abi,isa_base,isa_extensions\ncompatibility_result=compatible\ncomposition_hash=%016llx\n",
        family_text_length, cpu_text_length,
        (unsigned long long)composition_hash);
    if (written <= 0 || (size_t)written >= sizeof(header))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT;
    header_length = (size_t)written;
    if (family_text_length > SIZE_MAX - cpu_text_length ||
        header_length > SIZE_MAX - family_text_length - cpu_text_length)
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT;
    payload_length = header_length + family_text_length + cpu_text_length;
    if (payload_length > OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE)
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT;
    capacity = payload_length;
    payload = (uint8_t*)malloc(capacity);
    if (!payload) return OIR_TARGET_PROFILE_ARTIFACT_OUT_OF_MEMORY;
    memcpy(payload, header, header_length);
    memcpy(payload + header_length, family_text, family_text_length);
    memcpy(payload + header_length + family_text_length,
        cpu_text, cpu_text_length);
    status = write_payload(output, output_capacity, producer_stage_id, job_id,
        OIR_TARGET_PROFILE_RESOLVED_SCHEMA_MINOR, payload, payload_length,
        out_written);
    free(payload);
    return status;
}

static int read_header_line(const uint8_t* data, size_t length,
                            size_t* cursor, char* out, size_t out_capacity) {
    size_t start, end, n;
    if (!data || !cursor || !out || out_capacity == 0u || *cursor >= length)
        return 0;
    start = *cursor;
    end = start;
    while (end < length && data[end] != '\n') ++end;
    if (end >= length) return 0;
    n = end - start;
    if (n == 0u || n >= out_capacity ||
        (n > 0u && data[start + n - 1u] == '\r')) return 0;
    memcpy(out, data + start, n);
    out[n] = '\0';
    *cursor = end + 1u;
    return 1;
}

static int parse_decimal_field(const char* line, const char* prefix,
                               size_t* out_value) {
    const char* value;
    char* end;
    unsigned long long parsed;
    if (!line || !prefix || !out_value ||
        strncmp(line, prefix, strlen(prefix)) != 0) return 0;
    value = line + strlen(prefix);
    if (!*value || *value == '-' || *value == '+') return 0;
    errno = 0;
    parsed = strtoull(value, &end, 10);
    if (errno || end == value || *end || parsed > SIZE_MAX) return 0;
    *out_value = (size_t)parsed;
    return 1;
}

static int parse_hash_field(const char* line, uint64_t* out_hash) {
    const char* value;
    char* end;
    unsigned long long parsed;
    size_t i;
    if (!line || !out_hash ||
        strncmp(line, "composition_hash=", 17u) != 0) return 0;
    value = line + 17u;
    if (strlen(value) != 16u) return 0;
    for (i = 0u; i < 16u; ++i) {
        char ch = value[i];
        if (!((ch >= '0' && ch <= '9') ||
              (ch >= 'a' && ch <= 'f'))) return 0;
    }
    errno = 0;
    parsed = strtoull(value, &end, 16);
    if (errno || end == value || *end) return 0;
    *out_hash = (uint64_t)parsed;
    return 1;
}


static uint64_t resolved_hash_bytes(uint64_t hash, const uint8_t* bytes,
                                    size_t length) {
    size_t i;
    for (i = 0u; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t resolved_composition_hash(const uint8_t* family,
    size_t family_length, const uint8_t* cpu, size_t cpu_length) {
    static const uint8_t version[] = "OCC-TARGET-COMPOSITION-v1";
    uint8_t lengths[16];
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0u; i < 8u; ++i) {
        lengths[i] = (uint8_t)((uint64_t)family_length >> (i * 8u));
        lengths[8u + i] = (uint8_t)((uint64_t)cpu_length >> (i * 8u));
    }
    hash = resolved_hash_bytes(hash, version, sizeof(version));
    hash = resolved_hash_bytes(hash, lengths, sizeof(lengths));
    hash = resolved_hash_bytes(hash, family, family_length);
    return resolved_hash_bytes(hash, cpu, cpu_length);
}

static int open_resolved_payload(const uint8_t* text, size_t length,
                                 OirTargetProfileArtifactView* view) {
    char line[OIR_TARGET_RESOLVED_HEADER_MAX];
    size_t cursor = 0u, family_length, cpu_length, compatibility_version;
    uint64_t composition_hash;
    size_t remaining;
    if (!read_header_line(text, length, &cursor, line, sizeof(line)) ||
        strcmp(line, OIR_TARGET_RESOLVED_MAGIC) != 0 ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        !parse_decimal_field(line, "family_length=", &family_length) ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        !parse_decimal_field(line, "cpu_length=", &cpu_length) ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        !parse_decimal_field(line, "compatibility_version=", &compatibility_version) ||
        compatibility_version != 1u ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        strcmp(line, "compatibility_facts=architecture,word_width,address_width,endianness,abi,isa_base,isa_extensions") != 0 ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        strcmp(line, "compatibility_result=compatible") != 0 ||
        !read_header_line(text, length, &cursor, line, sizeof(line)) ||
        !parse_hash_field(line, &composition_hash) ||
        family_length == 0u || cpu_length == 0u ||
        family_length > SIZE_MAX - cpu_length) return 0;
    remaining = length - cursor;
    if (remaining != family_length + cpu_length) return 0;
    if (!target_profile_text_valid(text + cursor, family_length) ||
        !target_profile_text_valid(text + cursor + family_length, cpu_length) ||
        resolved_composition_hash(text + cursor, family_length,
            text + cursor + family_length, cpu_length) != composition_hash)
        return 0;
    view->family_text = text + cursor;
    view->family_text_length = family_length;
    view->cpu_text = text + cursor + family_length;
    view->cpu_text_length = cpu_length;
    view->composition_hash = composition_hash;
    view->compatibility_version = (uint32_t)compatibility_version;
    view->compatibility_validated = 1u;
    view->is_resolved = 1u;
    return 1;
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
        (artifact.header.payload_schema_minor != OIR_TARGET_PROFILE_ARTIFACT_SCHEMA_MINOR &&
         artifact.header.payload_schema_minor != OIR_TARGET_PROFILE_RESOLVED_SCHEMA_MINOR) ||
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
    if (artifact.header.payload_schema_minor ==
            OIR_TARGET_PROFILE_RESOLVED_SCHEMA_MINOR &&
        !open_resolved_payload(section.data, (size_t)section.length, &view))
        return OIR_TARGET_PROFILE_ARTIFACT_INVALID_SECTION;
    *out_view = view;
    return OIR_TARGET_PROFILE_ARTIFACT_OK;
}
