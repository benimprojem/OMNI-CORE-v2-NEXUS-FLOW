#ifdef NDEBUG
#undef NDEBUG
#endif
#include "target_profile_handoff.h"
#include "../oir/oir_target_profile_artifact.h"
#include "../core/diagnostics.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv) {
    uint8_t* artifact = NULL;
    size_t artifact_length = 0u;
    char error[512] = {0};
    OirTargetProfileArtifactView view;
    assert(argc == 2);
    assert(occ_target_profile_artifact_load_file(argv[1], 91u,
        &artifact, &artifact_length, error, sizeof(error)));
    assert(artifact != NULL && artifact_length > OIR_HEADER_SIZE);
    assert(oir_target_profile_artifact_open(artifact, artifact_length,
        OCC_STAGE_OCC_HOST, 91u, &view) == OIR_TARGET_PROFILE_ARTIFACT_OK);
    assert(view.text_length != 0u);
    free(artifact);
    puts("Target Profile host handoff fixture authored.");
    return 0;
}
