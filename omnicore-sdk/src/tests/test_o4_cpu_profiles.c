#include "target_profile_parser.h"
#include "target_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int validate_candidate(const char* path, const char* expected_id,
                              const char* expected_model) {
    static const uint32_t opcode_ids[] = {16u,17u,18u,21u,22u,23u,24u,25u};
    static const uint32_t latencies[] = {1u,1u,3u,1u,1u,1u,1u,1u};
    static const uint32_t intervals[] = {1u,1u,1u,1u,1u,1u,1u,1u};
    static const char* resource_ids[] = {"p0","p1","p5","p6"};
    OccTargetProfile* profile;
    OccTargetDevice* cpu;
    char error[256];
    uint32_t i, j;
    int ok = 0;

    profile = (OccTargetProfile*)calloc(1u, sizeof(*profile));
    if (!profile) return 0;
    if (!occ_target_profile_load(path, profile, error, sizeof(error))) {
        fprintf(stderr, "%s: parse failed: %s\n", path, error);
        goto cleanup;
    }
    if (occ_target_profile_validate(profile, error, sizeof(error)) !=
            OCC_TARGET_PROFILE_OK) {
        fprintf(stderr, "%s: validation failed: %s\n", path, error);
        goto cleanup;
    }
    if (profile->schema_major != 2u || profile->schema_minor != 2u ||
        profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        strcmp(profile->profile_id, expected_id) != 0 ||
        profile->device_count != 1u || profile->evidence_record_count != 29u ||
        profile->evidence_text_pool_size == 0u) {
        fprintf(stderr, "%s: unexpected schema/profile/evidence envelope.\n", path);
        goto cleanup;
    }
    cpu = &profile->devices[0];
    if (cpu->kind != OCC_TARGET_DEVICE_CPU ||
        strcmp(cpu->model, expected_model) != 0 ||
        cpu->issue_width != 8u || cpu->scheduling_complete != 1u ||
        cpu->execution_resource_count != 4u || cpu->opcode_cost_count != 8u) {
        fprintf(stderr, "%s: incomplete CPU scheduling descriptor.\n", path);
        goto cleanup;
    }
    for (i = 0u; i < 4u; ++i) {
        if (strcmp(cpu->execution_resources[i].id, resource_ids[i]) != 0 ||
            cpu->execution_resources[i].capacity_per_cycle != 1u) {
            fprintf(stderr, "%s: invalid shared ALU resource at index %u.\n",
                path, i);
            goto cleanup;
        }
    }
    for (i = 0u; i < 8u; ++i) {
        const OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        uint8_t expected_alternatives = opcode_ids[i] == 18u ? 1u : 4u;
        if (cost->opcode_id != opcode_ids[i] ||
            cost->latency_cycles != latencies[i] ||
            cost->initiation_interval_cycles != intervals[i] ||
            cost->alternative_count != expected_alternatives) {
            fprintf(stderr, "%s: invalid opcode scheduling fact at index %u.\n",
                path, i);
            goto cleanup;
        }
        if (opcode_ids[i] == 18u) {
            if (cost->alternatives[0].resource_count != 1u ||
                cost->alternatives[0].resource_indices[0] != 1u) {
                fprintf(stderr, "%s: IMUL must use p1 only.\n", path);
                goto cleanup;
            }
        } else {
            for (j = 0u; j < 4u; ++j) {
                if (cost->alternatives[j].resource_count != 1u ||
                    cost->alternatives[j].resource_indices[0] != j) {
                    fprintf(stderr, "%s: ALU opcode has invalid p0156 alternatives.\n",
                        path);
                    goto cleanup;
                }
            }
        }
    }
    for (i = 0u; i < profile->evidence_record_count; ++i) {
        if (profile->evidence_records[i].source_class !=
                OCC_TARGET_EVIDENCE_SOURCE_INDEPENDENTLY_MEASURED) {
            fprintf(stderr, "%s: unexpected evidence source class.\n", path);
            goto cleanup;
        }
    }
    ok = 1;
cleanup:
    free(profile);
    return ok;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: test_o4_cpu_profiles i7-7700.target i5-7300HQ.target\n");
        return 2;
    }
    if (!validate_candidate(argv[1], "Intel_Core_i7_7700",
            "Intel Core i7-7700")) return 1;
    if (!validate_candidate(argv[2], "Intel_Core_i5_7300HQ",
            "Intel Core i5-7300HQ")) return 1;
    puts("O4 Kaby Lake CPU candidate profiles are structurally valid.");
    return 0;
}
