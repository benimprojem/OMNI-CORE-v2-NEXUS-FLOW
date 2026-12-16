#ifndef OMNICORE_OIR_SEMANTIC_RUNTIME_CHECKS_H
#define OMNICORE_OIR_SEMANTIC_RUNTIME_CHECKS_H

#include "oir.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE 8u
#define OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE 20u
#define OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT 1000000u

typedef enum OirSemanticRuntimeCheckKind {
    OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE = 1,
    OIR_SEMANTIC_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS = 2
} OirSemanticRuntimeCheckKind;

/* Logical API record; fields are encoded individually, never via sizeof/memcpy. */
typedef struct OirSemanticRuntimeCheck {
    uint32_t node_id;
    uint32_t operand_ordinal;
    uint32_t source_type_id;
    uint32_t constraint_type_id;
    uint16_t kind;
    uint16_t reserved;
} OirSemanticRuntimeCheck;

typedef struct OirSemanticRuntimeChecksView {
    const uint8_t* bytes;
    size_t length;
    uint32_t record_count;
    size_t records_offset;
} OirSemanticRuntimeChecksView;

OirStatus oir_semantic_runtime_checks_open(
    const uint8_t* payload,
    size_t payload_length,
    OirSemanticRuntimeChecksView* out_view
);

OirStatus oir_semantic_runtime_checks_get(
    const OirSemanticRuntimeChecksView* view,
    uint32_t index,
    OirSemanticRuntimeCheck* out_check
);

/* Input records and output buffer must be disjoint. */
OirStatus oir_semantic_runtime_checks_write(
    uint8_t* output,
    size_t capacity,
    const OirSemanticRuntimeCheck* checks,
    uint32_t check_count,
    size_t* out_written
);

#ifdef __cplusplus
}
#endif

#endif
