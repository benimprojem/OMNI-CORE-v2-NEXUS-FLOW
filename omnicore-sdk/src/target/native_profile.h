#ifndef OCC_NATIVE_PROFILE_H
#define OCC_NATIVE_PROFILE_H

#include <stddef.h>
#include "cpu_detect.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Creates or validates targets/native.target from a host-family template.
 * Automatic generation never promotes unknown runtime capabilities beyond the
 * architecture baseline. Manual edits require explicit interactive user assertion.
 * Returns 1 on success and 0 on failure; message receives a bounded explanation.
 */
int occ_native_profile_prepare(
    const char* target_directory,
    const char* host_family_profile,
    const OccCpuInfo* cpu_info,
    OccCpuStatus detection_status,
    int interactive,
    char* message,
    size_t message_size
);

#ifdef __cplusplus
}
#endif

#endif