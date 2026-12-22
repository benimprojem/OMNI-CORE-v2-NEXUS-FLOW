#ifndef OMNICORE_OIR_CONVERSION_MAP_H
#define OMNICORE_OIR_CONVERSION_MAP_H

#include "oir.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_CONVERSION_MAP_VERSION 1u
#define OIR_CONVERSION_MAP_HEADER_SIZE 16u
#define OIR_CONVERSION_MAP_RECORD_SIZE 40u
#define OIR_CONVERSION_MAP_COUNT_MAX 1000000u

#define OIR_CONVERSION_MAP_FLAG_IMPLICIT 0x0001u
#define OIR_CONVERSION_MAP_FLAG_EXPLICIT 0x0002u
#define OIR_CONVERSION_MAP_KNOWN_FLAGS (OIR_CONVERSION_MAP_FLAG_IMPLICIT | OIR_CONVERSION_MAP_FLAG_EXPLICIT)

typedef struct OirConversionMapRecord {
    uint32_t node_id;
    uint32_t operand_ordinal;
    uint32_t cast_instruction_id;
    uint32_t source_value_id;
    uint32_t result_value_id;
    uint32_t source_semantic_type_id;
    uint32_t destination_semantic_type_id;
    uint32_t source_module_type_id;
    uint32_t destination_module_type_id;
    uint16_t conversion_kind;
    uint16_t flags;
} OirConversionMapRecord;

typedef struct OirConversionMapView {
    const uint8_t* bytes;
    size_t length;
    uint32_t record_count;
    uint32_t semantic_conversion_count;
    size_t records_offset;
} OirConversionMapView;

/* Validate CONVERSION_MAP v1 and expose a borrowed, read-only view. */
OirStatus oir_conversion_map_open(
    const uint8_t* payload,
    size_t payload_length,
    OirConversionMapView* out_view
);

OirStatus oir_conversion_map_get(
    const OirConversionMapView* view,
    uint32_t index,
    OirConversionMapRecord* out_record
);

/* Remap non-identity CAST instruction IDs. Value and type IDs are unchanged.
 * The map is indexed by old instruction ID minus one; every referenced ID
 * must have a nonzero destination. Output may alias the input payload.
 */
OirStatus oir_conversion_map_remap_instruction_ids(
    uint8_t* output,
    size_t output_capacity,
    const uint8_t* input,
    size_t input_length,
    const uint32_t* old_to_new_ids,
    uint32_t id_map_count,
    size_t* out_written
);

/* Encode canonical conversion provenance records into caller-owned storage. */
OirStatus oir_conversion_map_write(
    uint8_t* output,
    size_t capacity,
    const OirConversionMapRecord* records,
    uint32_t record_count,
    uint32_t semantic_conversion_count,
    size_t* out_written
);

#ifdef __cplusplus
}
#endif

#endif
