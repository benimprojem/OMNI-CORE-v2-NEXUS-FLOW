#ifndef OMNICORE_OIR_SOURCE_MAP_H
#define OMNICORE_OIR_SOURCE_MAP_H

#include "oir.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_SOURCE_MAP_VERSION 1u
#define OIR_SOURCE_MAP_HEADER_SIZE 20u
#define OIR_SOURCE_MAP_SOURCE_RECORD_SIZE 24u
#define OIR_SOURCE_MAP_SPAN_RECORD_SIZE 40u
#define OIR_SOURCE_MAP_ENTITY_RECORD_SIZE 16u
#define OIR_SOURCE_MAP_COUNT_MAX 1000000u

#define OIR_SOURCE_MAP_ENTITY_INSTRUCTION 1u
#define OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC 0x0001u
#define OIR_SOURCE_MAP_ENTITY_KNOWN_FLAGS OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC

typedef struct OirSourceMapSource {
    uint32_t source_id;
    uint32_t flags;
    uint64_t source_length;
    uint32_t ast_node_count;
} OirSourceMapSource;

typedef struct OirSourceMapSpan {
    uint32_t source_id;
    uint32_t ast_node_id;
    uint64_t start_offset;
    uint64_t end_offset;
    uint32_t start_line;
    uint32_t start_column;
    uint32_t end_line;
    uint32_t end_column;
} OirSourceMapSpan;

typedef struct OirSourceMapEntity {
    uint16_t entity_kind;
    uint16_t flags;
    uint32_t entity_id;
    uint32_t source_id;
    uint32_t ast_node_id;
} OirSourceMapEntity;

typedef struct OirSourceMapView {
    const uint8_t* bytes;
    size_t length;
    uint32_t source_count;
    uint32_t span_count;
    uint32_t entity_count;
    size_t sources_offset;
    size_t spans_offset;
    size_t entities_offset;
} OirSourceMapView;

/* Validate SOURCE_MAP v1 and expose a borrowed, read-only view. */
OirStatus oir_source_map_open(
    const uint8_t* payload,
    size_t payload_length,
    OirSourceMapView* out_view
);

OirStatus oir_source_map_get_source(
    const OirSourceMapView* view,
    uint32_t index,
    OirSourceMapSource* out_source
);

OirStatus oir_source_map_get_span(
    const OirSourceMapView* view,
    uint32_t index,
    OirSourceMapSpan* out_span
);

OirStatus oir_source_map_get_entity(
    const OirSourceMapView* view,
    uint32_t index,
    OirSourceMapEntity* out_entity
);

/*
 * Remap instruction entity IDs using old_id -> new_id entries indexed by
 * old_id - 1. The map must cover every referenced ID and contain no zero
 * destination. Output may alias the input payload. Records are re-sorted
 * canonically and the result is validated before success.
 */
OirStatus oir_source_map_remap_instruction_ids(
    uint8_t* output,
    size_t output_capacity,
    const uint8_t* input,
    size_t input_length,
    const uint32_t* old_to_new_ids,
    uint32_t id_map_count,
    size_t* out_written
);

/*
 * Encode canonical SOURCE_MAP v1 records. Input arrays and output storage
 * must be disjoint. The completed payload is validated before success.
 */
OirStatus oir_source_map_write(
    uint8_t* output,
    size_t capacity,
    const OirSourceMapSource* sources,
    uint32_t source_count,
    const OirSourceMapSpan* spans,
    uint32_t span_count,
    const OirSourceMapEntity* entities,
    uint32_t entity_count,
    size_t* out_written
);

#ifdef __cplusplus
}
#endif

#endif
