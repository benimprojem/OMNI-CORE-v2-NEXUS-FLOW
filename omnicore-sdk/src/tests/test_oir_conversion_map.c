#include "oir_conversion_map.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s (line %d)\\n", message, __LINE__); \
        return 1; \
    } \
} while (0)

int main(void) {
    uint8_t bytes[128], damaged[128];
    OirConversionMapRecord records[] = {
        { 4u, 0u, 0u, 7u, 7u, 2u, 2u, 1u, 1u, 1u,
          OIR_CONVERSION_MAP_FLAG_IMPLICIT },
        { 4u, 1u, 9u, 8u, 10u, 1u, 2u, 1u, 2u, 2u,
          OIR_CONVERSION_MAP_FLAG_IMPLICIT }
    };
    OirConversionMapView view;
    OirConversionMapRecord record;
    size_t written = 0u;

    CHECK(oir_conversion_map_write(bytes, sizeof(bytes), records, 2u, 2u,
        &written) == OIR_STATUS_OK, "writer should encode identity and widening");
    CHECK(written == OIR_CONVERSION_MAP_HEADER_SIZE +
        2u * OIR_CONVERSION_MAP_RECORD_SIZE,
        "encoded length should match fixed conversion record layout");
    CHECK(oir_conversion_map_open(bytes, written, &view) == OIR_STATUS_OK,
        "reader should accept writer output");
    CHECK(view.record_count == 2u &&
        view.semantic_conversion_count == 2u,
        "semantic and sidecar conversion counts should match");
    CHECK(oir_conversion_map_get(&view, 1u, &record) == OIR_STATUS_OK &&
        record.node_id == 4u && record.operand_ordinal == 1u &&
        record.cast_instruction_id == 9u && record.source_value_id == 8u &&
        record.result_value_id == 10u && record.conversion_kind == 2u,
        "conversion provenance fields should round-trip");


    {
        uint8_t remapped[128];
        uint32_t id_map[9] = { 0u };
        OirConversionMapView remapped_view;
        OirConversionMapRecord remapped_record;
        size_t remapped_length = 0u;
        id_map[8] = 3u;
        CHECK(oir_conversion_map_remap_instruction_ids(remapped, sizeof(remapped),
            bytes, written, id_map, 9u, &remapped_length) == OIR_STATUS_OK,
            "conversion map remapper should rewrite CAST instruction IDs");
        CHECK(oir_conversion_map_open(remapped, remapped_length, &remapped_view) == OIR_STATUS_OK &&
            oir_conversion_map_get(&remapped_view, 1u, &remapped_record) == OIR_STATUS_OK &&
            remapped_record.cast_instruction_id == 3u &&
            remapped_record.source_value_id == 8u &&
            remapped_record.result_value_id == 10u,
            "conversion remap should preserve value provenance");
        CHECK(oir_conversion_map_remap_instruction_ids(remapped, sizeof(remapped),
            bytes, written, id_map, 8u, &remapped_length) == OIR_STATUS_INVALID_SECTION,
            "conversion map remapper should reject an incomplete ID map");
    }

    memcpy(damaged, bytes, written);
    damaged[OIR_CONVERSION_MAP_HEADER_SIZE + OIR_CONVERSION_MAP_RECORD_SIZE + 36u] = OIR_CONVERSION_MAP_FLAG_IMPLICIT;
    CHECK(oir_conversion_map_open(damaged, written, &view) == OIR_STATUS_INVALID_SECTION,
        "implicit narrowing should be rejected");

    memcpy(damaged, bytes, written);
    damaged[OIR_CONVERSION_MAP_HEADER_SIZE + OIR_CONVERSION_MAP_RECORD_SIZE + 4u] = 0u;
    CHECK(oir_conversion_map_open(damaged, written, &view) == OIR_STATUS_INVALID_SECTION,
        "duplicate node/operand key should be rejected");

    memcpy(damaged, bytes, written);
    damaged[8] = 1u;
    CHECK(oir_conversion_map_open(damaged, written, &view) == OIR_STATUS_INVALID_HEADER,
        "semantic conversion count mismatch should be rejected");

    CHECK(oir_conversion_map_open(bytes, written - 1u, &view) != OIR_STATUS_OK,
        "truncated conversion map should be rejected");
    CHECK(oir_conversion_map_write(bytes, 4u, records, 2u, 2u,
        &written) == OIR_STATUS_BUFFER_TOO_SMALL,
        "writer should reject insufficient capacity");

    puts("OIR CONVERSION_MAP tests passed.");
    return 0;
}
