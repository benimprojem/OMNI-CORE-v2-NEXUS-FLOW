#include "o4_profile_builder.h"
#include "target_profile_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* read_file(const char* path, size_t* out_length) {
    FILE* file;
    long length;
    char* text;
    if (!path || !out_length) return NULL;
    file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0L, SEEK_END) != 0 || (length = ftell(file)) <= 0 ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    text = (char*)malloc((size_t)length + 1u);
    if (!text) { fclose(file); return NULL; }
    {
        size_t bytes_read = fread(text, 1u, (size_t)length, file);
        int close_status = fclose(file);
        if (bytes_read != (size_t)length || close_status != 0) {
            free(text);
            return NULL;
        }
    }
    text[length] = '\0';
    *out_length = (size_t)length;
    return text;
}

static char* make_identity_text(const char* full, size_t full_length,
                                size_t* out_length) {
    const char* section = strstr(full, "[resources]");
    size_t prefix_length, offset = 0u, used = 0u;
    char* output;
    if (!section || !out_length) return NULL;
    prefix_length = (size_t)(section - full);
    output = (char*)malloc(prefix_length + 64u);
    if (!output) return NULL;
    while (offset < prefix_length && offset < full_length) {
        size_t end = offset, length;
        const char* line = full + offset;
        while (end < prefix_length && full[end] != '\n') ++end;
        length = end - offset;
        if (!((length >= 13u && memcmp(line, "issue_width =", 13u) == 0) ||
              (length >= 21u && memcmp(line, "scheduling_complete =", 21u) == 0))) {
            if (length >= 13u && memcmp(line, "schema_minor =", 13u) == 0) {
                memcpy(output + used, "schema_minor = 0", 16u);
                used += 16u;
            } else {
                memcpy(output + used, line, length);
                used += length;
            }
            if (end < prefix_length) output[used++] = '\n';
        }
        offset = end < prefix_length ? end + 1u : end;
    }
    output[used] = '\0';
    *out_length = used;
    return output;
}

static int set_evidence(OccO4ProfileEvidenceInput* item, const char* key,
                        const char* metric, const char* units) {
    int n;
    if (!item || !key || !metric || !units) return 0;
    if (snprintf(item->key, sizeof(item->key), "%s", key) < 0) return 0;
    n = snprintf(item->value, sizeof(item->value),
        "independently_measured|builder test fixture|test-v1|generated profile input|%s|%s|Pass13 scalar ALU|synthetic unit-test evidence only",
        metric, units);
    return n > 0 && (size_t)n < sizeof(item->value);
}

int main(int argc, char** argv) {
    static const OccO4ProfileResourceInput resources[4] = {
        {"p0",1u},{"p1",1u},{"p5",1u},{"p6",1u}
    };
    static const OccO4ProfileOpcodeInput opcodes[8] = {
        {16u,1u,1u,"p0|p1|p5|p6"},
        {17u,1u,1u,"p0|p1|p5|p6"},
        {18u,3u,1u,"p1"},
        {21u,1u,1u,"p0|p1|p5|p6"},
        {22u,1u,1u,"p0|p1|p5|p6"},
        {23u,1u,1u,"p0|p1|p5|p6"},
        {24u,1u,1u,"p0|p1|p5|p6"},
        {25u,1u,1u,"p0|p1|p5|p6"}
    };
    OccO4ProfileEvidenceInput evidence[29];
    OccO4ProfileBuildInput input;
    char* candidate = NULL;
    char* identity = NULL;
    char* generated = NULL;
    size_t candidate_length = 0u, identity_length = 0u, generated_length = 0u;
    OccTargetProfile* parsed = NULL;
    char error[256];
    size_t i, cursor = 0u;
    int ok = 0;

    if (argc != 2) {
        fprintf(stderr, "usage: test_o4_profile_builder i7-7700.target\n");
        return 2;
    }
    candidate = read_file(argv[1], &candidate_length);
    if (!candidate) goto cleanup;
    identity = make_identity_text(candidate, candidate_length, &identity_length);
    if (!identity) goto cleanup;

    memset(evidence, 0, sizeof(evidence));
    if (!set_evidence(&evidence[cursor++], "issue_width",
            "Pass13 single-uop issue width", "instructions/cycle")) goto cleanup;
    for (i = 0u; i < 4u; ++i) {
        char key[64];
        (void)snprintf(key, sizeof(key), "resource_%s_capacity", resources[i].id);
        if (!set_evidence(&evidence[cursor++], key, "physical port capacity", "micro-ops/cycle")) goto cleanup;
    }
    for (i = 0u; i < 8u; ++i) {
        char key[64], metric[96];
        (void)snprintf(key, sizeof(key), "opcode_%u_latency", opcodes[i].opcode_id);
        (void)snprintf(metric, sizeof(metric), "latency for opcode %u", opcodes[i].opcode_id);
        if (!set_evidence(&evidence[cursor++], key, metric, "cycles")) goto cleanup;
        (void)snprintf(key, sizeof(key), "opcode_%u_initiation_interval", opcodes[i].opcode_id);
        (void)snprintf(metric, sizeof(metric), "initiation interval for opcode %u", opcodes[i].opcode_id);
        if (!set_evidence(&evidence[cursor++], key, metric, "cycles")) goto cleanup;
        (void)snprintf(key, sizeof(key), "opcode_%u_eligibility", opcodes[i].opcode_id);
        (void)snprintf(metric, sizeof(metric), "port eligibility for opcode %u", opcodes[i].opcode_id);
        if (!set_evidence(&evidence[cursor++], key, metric, "port IDs")) goto cleanup;
    }
    if (cursor != 29u) goto cleanup;

    memset(&input, 0, sizeof(input));
    input.issue_width = 4u;
    input.resources = resources;
    input.resource_count = 4u;
    input.opcodes = opcodes;
    input.opcode_count = 8u;
    input.evidence = evidence;
    input.evidence_count = 29u;
    if (!occ_o4_profile_build_text(identity, identity_length, &input,
            &generated, &generated_length, error, sizeof(error))) {
        fprintf(stderr, "builder failed: %s\n", error);
        goto cleanup;
    }
    parsed = (OccTargetProfile*)calloc(1u, sizeof(*parsed));
    if (!parsed) goto cleanup;
    if (!occ_target_profile_parse_text((const uint8_t*)generated,
            generated_length, parsed, error, sizeof(error)) ||
        occ_target_profile_validate(parsed, error, sizeof(error)) !=
            OCC_TARGET_PROFILE_OK) {
        fprintf(stderr, "generated profile rejected: %s\n", error);
        goto cleanup;
    }
    if (parsed->schema_minor != 2u || parsed->device_count != 1u ||
        parsed->devices[0].issue_width != 4u ||
        parsed->devices[0].scheduling_complete != 1u ||
        parsed->devices[0].execution_resource_count != 4u ||
        parsed->devices[0].opcode_cost_count != 8u ||
        parsed->evidence_record_count != 29u) goto cleanup;

    input.evidence_count = 28u;
    if (occ_o4_profile_build_text(identity, identity_length, &input,
            &generated, &generated_length, error, sizeof(error))) {
        fprintf(stderr, "builder accepted incomplete evidence count.\n");
        goto cleanup;
    }
    ok = 1;
cleanup:
    free(candidate);
    free(identity);
    occ_o4_profile_free_text(generated);
    free(parsed);
    if (!ok) {
        fprintf(stderr, "O4 profile builder round-trip failed.\n");
        return 1;
    }
    puts("O4 profile builder schema 2.2 round-trip passed.");
    return 0;
}
