#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_target_profile_artifact.h"
#include "../module/occ_stage_registry.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static uint64_t test_hash_bytes(uint64_t hash, const uint8_t* bytes,
                                size_t length) {
    size_t i;
    for (i = 0u; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t test_composition_hash(const uint8_t* family, size_t family_length,
                                      const uint8_t* cpu, size_t cpu_length) {
    static const uint8_t version[] = "OCC-TARGET-COMPOSITION-v1";
    uint8_t lengths[16];
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0u; i < 8u; ++i) {
        lengths[i] = (uint8_t)((uint64_t)family_length >> (i * 8u));
        lengths[8u + i] = (uint8_t)((uint64_t)cpu_length >> (i * 8u));
    }
    hash = test_hash_bytes(hash, version, sizeof(version));
    hash = test_hash_bytes(hash, lengths, sizeof(lengths));
    hash = test_hash_bytes(hash, family, family_length);
    return test_hash_bytes(hash, cpu, cpu_length);
}

int main(void) {
    static const uint8_t profile_text[] =
        "[target_info]\n"
        "schema_major = 2\n"
        "schema_minor = 0\n"
        "profile_id = \"x86_64-test\"\n";
    uint8_t artifact[OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE +
        sizeof(profile_text)];
    size_t written = 0u;
    OirTargetProfileArtifactView view;

    assert(oir_target_profile_artifact_write(artifact, sizeof(artifact),
        OCC_STAGE_OCC_HOST, 41u, profile_text, sizeof(profile_text) - 1u,
        &written) == OIR_TARGET_PROFILE_ARTIFACT_OK);
    assert(written == sizeof(artifact) - 1u);
    assert(oir_target_profile_artifact_open(artifact, written,
        OCC_STAGE_OCC_HOST, 41u, &view) == OIR_TARGET_PROFILE_ARTIFACT_OK);
    assert(view.header.artifact_kind == OIR_KIND_TARGET_PROFILE);
    assert(view.header.payload_schema_major == 2u);
    assert(view.header.payload_schema_minor == 0u);
    assert(view.header.job_id == 41u);
    assert(view.text_length == sizeof(profile_text) - 1u);
    assert(memcmp(view.text, profile_text, view.text_length) == 0);

    assert(oir_target_profile_artifact_open(artifact, written,
        OCC_STAGE_OCC_HOST, 42u, &view) ==
        OIR_TARGET_PROFILE_ARTIFACT_JOB_MISMATCH);
    assert(oir_target_profile_artifact_open(artifact, written,
        OCC_STAGE_OIR_LOWERING, 41u, &view) ==
        OIR_TARGET_PROFILE_ARTIFACT_PRODUCER_MISMATCH);

    {
        uint8_t invalid[] = {'[', 0u, ']'};
        assert(oir_target_profile_artifact_write(artifact, sizeof(artifact),
            OCC_STAGE_OCC_HOST, 41u, invalid, sizeof(invalid), &written) ==
            OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT);
    }
    assert(oir_target_profile_artifact_write(artifact, sizeof(artifact),
        OCC_STAGE_OCC_HOST, 41u, profile_text,
        OIR_TARGET_PROFILE_ARTIFACT_MAX_TEXT_SIZE + 1u, &written) ==
        OIR_TARGET_PROFILE_ARTIFACT_INVALID_TEXT);


    {
        static const uint8_t family_text[] = "[family]\nprofile_id=Linux64\n";
        static const uint8_t cpu_text[] = "[cpu]\nprofile_id=TestCPU\n";
        size_t resolved_written = 0u;
        uint64_t hash = test_composition_hash(family_text,
            sizeof(family_text) - 1u, cpu_text, sizeof(cpu_text) - 1u);
        size_t resolved_capacity = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE + 1024u;
        uint8_t* resolved = (uint8_t*)malloc(resolved_capacity);
        assert(resolved != NULL);
        assert(oir_target_profile_artifact_write_resolved(resolved,
            resolved_capacity, OCC_STAGE_OCC_HOST, 77u,
            family_text, sizeof(family_text) - 1u,
            cpu_text, sizeof(cpu_text) - 1u, hash,
            &resolved_written) == OIR_TARGET_PROFILE_ARTIFACT_OK);
        assert(oir_target_profile_artifact_open(resolved, resolved_written,
            OCC_STAGE_OCC_HOST, 77u, &view) == OIR_TARGET_PROFILE_ARTIFACT_OK);
        assert(view.is_resolved == 1u);
        assert(view.compatibility_validated == 1u);
        assert(view.compatibility_version == 1u);
        assert(view.composition_hash == hash);
        assert(view.family_text_length == sizeof(family_text) - 1u);
        assert(view.cpu_text_length == sizeof(cpu_text) - 1u);
        assert(memcmp(view.family_text, family_text,
            view.family_text_length) == 0);
        assert(memcmp(view.cpu_text, cpu_text, view.cpu_text_length) == 0);

        assert(oir_target_profile_artifact_write_resolved(resolved,
            resolved_capacity, OCC_STAGE_OCC_HOST, 77u,
            family_text, sizeof(family_text) - 1u,
            cpu_text, sizeof(cpu_text) - 1u, hash + 1u,
            &resolved_written) == OIR_TARGET_PROFILE_ARTIFACT_OK);
        assert(oir_target_profile_artifact_open(resolved, resolved_written,
            OCC_STAGE_OCC_HOST, 77u, &view) ==
            OIR_TARGET_PROFILE_ARTIFACT_INVALID_SECTION);
        free(resolved);
    }

    puts("OIR target profile artifact codec tests authored.");
    return 0;
}
