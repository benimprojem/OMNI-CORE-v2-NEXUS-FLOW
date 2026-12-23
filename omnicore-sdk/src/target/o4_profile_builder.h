#ifndef OCC_O4_PROFILE_BUILDER_H
#define OCC_O4_PROFILE_BUILDER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_O4_PROFILE_MAX_RESOURCES 64u
#define OCC_O4_PROFILE_MAX_OPCODES 128u
#define OCC_O4_PROFILE_MAX_EVIDENCE 449u
#define OCC_O4_PROFILE_TEXT_LIMIT (1024u * 1024u)
#define OCC_O4_PROFILE_ID_SIZE 32u
#define OCC_O4_PROFILE_VALUE_SIZE 512u
#define OCC_O4_PROFILE_KEY_SIZE 96u

typedef struct OccO4ProfileResourceInput {
    char id[OCC_O4_PROFILE_ID_SIZE];
    uint32_t capacity_per_cycle;
} OccO4ProfileResourceInput;

typedef struct OccO4ProfileOpcodeInput {
    uint32_t opcode_id;
    uint32_t latency_cycles;
    uint32_t initiation_interval_cycles;
    /* Existing schema grammar: alternatives separated by '|', resources
       within an atomic alternative separated by '+'. */
    char alternatives[OCC_O4_PROFILE_VALUE_SIZE];
} OccO4ProfileOpcodeInput;

typedef struct OccO4ProfileEvidenceInput {
    char key[OCC_O4_PROFILE_KEY_SIZE];
    /* Eight pipe-separated provenance fields consumed by target_profile_parser. */
    char value[OCC_O4_PROFILE_VALUE_SIZE];
} OccO4ProfileEvidenceInput;

typedef struct OccO4ProfileBuildInput {
    uint32_t issue_width;
    const OccO4ProfileResourceInput* resources;
    size_t resource_count;
    const OccO4ProfileOpcodeInput* opcodes;
    size_t opcode_count;
    const OccO4ProfileEvidenceInput* evidence;
    size_t evidence_count;
} OccO4ProfileBuildInput;

/* Converts an existing schema 2.0 CPU identity descriptor into a schema 2.2
 * O4 descriptor. This is a deterministic emitter, not the final profile
 * validator: callers must run the canonical parser/validator before use. */
int occ_o4_profile_build_text(
    const char* identity_text,
    size_t identity_length,
    const OccO4ProfileBuildInput* input,
    char** output_text,
    size_t* output_length,
    char* error_message,
    size_t error_message_size
);

/* Writes the emitted descriptor using same-directory temporary + atomic replace. */
int occ_o4_profile_write(
    const char* identity_path,
    const char* output_path,
    const OccO4ProfileBuildInput* input,
    char* error_message,
    size_t error_message_size
);

void occ_o4_profile_free_text(char* text);

#ifdef __cplusplus
}
#endif

#endif
