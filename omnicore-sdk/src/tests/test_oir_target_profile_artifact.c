#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_target_profile_artifact.h"
#include "../module/occ_stage_registry.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

    puts("OIR target profile artifact codec tests authored.");
    return 0;
}
