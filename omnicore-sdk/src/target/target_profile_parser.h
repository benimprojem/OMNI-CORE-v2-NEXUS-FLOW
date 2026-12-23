#ifndef OCC_TARGET_PROFILE_PARSER_H
#define OCC_TARGET_PROFILE_PARSER_H

#include "target_profile.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Loads the bounded v2 text format: [target_info] and one [cpu] section.
 * Family and CPU-implementation roles are supported; exact-machine binding and
 * heterogeneous device/resource tables remain deferred. */
/* Parses the same bounded v2 grammar directly from immutable bytes.
 * The input is copied to a standard C temporary stream so the parser shares
 * one implementation with path-based loading on every supported platform. */
int occ_target_profile_parse_text(
    const uint8_t* text,
    size_t text_length,
    OccTargetProfile* profile,
    char* error_message,
    size_t error_message_size
);

int occ_target_profile_load(
    const char* path,
    OccTargetProfile* profile,
    char* error_message,
    size_t error_message_size
);

#ifdef __cplusplus
}
#endif

#endif
