#include "oir_source_map.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s (line %d)\\n", message, __LINE__); \
        return 1; \
    } \
} while (0)

int main(void) {
    uint8_t bytes[256], damaged[256];
    OirSourceMapSource sources[] = {
        { 17u, 0u, UINT64_C(20), 2u }
    };
    OirSourceMapSpan spans[] = {
        { 17u, 1u, UINT64_C(0), UINT64_C(20), 1u, 1u, 2u, 1u },
        { 17u, 2u, UINT64_C(3), UINT64_C(5), 1u, 4u, 1u, 6u }
    };
    OirSourceMapEntity entities[] = {
        { OIR_SOURCE_MAP_ENTITY_INSTRUCTION, 0u, 1u, 17u, 1u },
        { OIR_SOURCE_MAP_ENTITY_INSTRUCTION,
          OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC, 2u, 17u, 2u }
    };
    OirSourceMapView view;
    OirSourceMapSource source;
    OirSourceMapSpan span;
    OirSourceMapEntity entity;
    size_t written = 0u;

    CHECK(oir_source_map_write(bytes, sizeof(bytes), sources, 1u,
        spans, 2u, entities, 2u, &written) == OIR_STATUS_OK,
        "writer should encode valid source and entity maps");
    CHECK(written == OIR_SOURCE_MAP_HEADER_SIZE +
        OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        2u * OIR_SOURCE_MAP_SPAN_RECORD_SIZE +
        2u * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE,
        "encoded length should match fixed record layout");
    CHECK(oir_source_map_open(bytes, written, &view) == OIR_STATUS_OK,
        "reader should accept writer output");
    CHECK(view.source_count == 1u && view.span_count == 2u &&
        view.entity_count == 2u, "all record counts should round-trip");

    CHECK(oir_source_map_get_source(&view, 0u, &source) == OIR_STATUS_OK &&
        source.source_id == 17u && source.source_length == 20u &&
        source.ast_node_count == 2u, "source identity and bounds should round-trip");
    CHECK(oir_source_map_get_span(&view, 1u, &span) == OIR_STATUS_OK &&
        span.source_id == 17u && span.ast_node_id == 2u &&
        span.start_offset == 3u && span.end_offset == 5u,
        "nested AST span should round-trip");
    CHECK(oir_source_map_get_entity(&view, 1u, &entity) == OIR_STATUS_OK &&
        entity.entity_id == 2u && entity.source_id == 17u &&
        entity.ast_node_id == 2u &&
        entity.flags == OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC,
        "synthetic instruction mapping should round-trip");


    {
        uint8_t remapped[256];
        uint32_t id_map[] = { 2u, 1u };
        OirSourceMapView remapped_view;
        OirSourceMapEntity first, second;
        size_t remapped_length = 0u;
        CHECK(oir_source_map_remap_instruction_ids(remapped, sizeof(remapped),
            bytes, written, id_map, 2u, &remapped_length) == OIR_STATUS_OK,
            "source map remapper should rewrite instruction IDs");
        CHECK(remapped_length == written &&
            oir_source_map_open(remapped, remapped_length, &remapped_view) == OIR_STATUS_OK,
            "remapped source map should remain valid");
        CHECK(oir_source_map_get_entity(&remapped_view, 0u, &first) == OIR_STATUS_OK &&
            oir_source_map_get_entity(&remapped_view, 1u, &second) == OIR_STATUS_OK &&
            first.entity_id == 1u && first.ast_node_id == 2u &&
            second.entity_id == 2u && second.ast_node_id == 1u,
            "source entities should be canonically reordered after ID remapping");
        CHECK(oir_source_map_remap_instruction_ids(remapped, sizeof(remapped),
            bytes, written, id_map, 1u, &remapped_length) == OIR_STATUS_INVALID_SECTION,
            "source map remapper should reject an incomplete ID map");
    }

    memcpy(damaged, bytes, written);
    damaged[OIR_SOURCE_MAP_HEADER_SIZE + OIR_SOURCE_MAP_SOURCE_RECORD_SIZE + 8u] = 21u;
    CHECK(oir_source_map_open(damaged, written, &view) == OIR_STATUS_INVALID_SECTION,
        "span beyond source length should be rejected");

    memcpy(damaged, bytes, written);
    damaged[OIR_SOURCE_MAP_HEADER_SIZE + OIR_SOURCE_MAP_SOURCE_RECORD_SIZE] = 99u;
    CHECK(oir_source_map_open(damaged, written, &view) == OIR_STATUS_INVALID_SECTION,
        "dangling source ID should be rejected");

    memcpy(damaged, bytes, written);
    damaged[OIR_SOURCE_MAP_HEADER_SIZE + OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        2u * OIR_SOURCE_MAP_SPAN_RECORD_SIZE + OIR_SOURCE_MAP_ENTITY_RECORD_SIZE + 4u] = 1u;
    CHECK(oir_source_map_open(damaged, written, &view) == OIR_STATUS_INVALID_SECTION,
        "duplicate entity ID should be rejected");

    CHECK(oir_source_map_open(bytes, written - 1u, &view) != OIR_STATUS_OK,
        "truncated source map should be rejected");
    CHECK(oir_source_map_write(bytes, 4u, sources, 1u,
        spans, 2u, entities, 2u, &written) == OIR_STATUS_BUFFER_TOO_SMALL,
        "writer should reject insufficient capacity");

    puts("OIR SOURCE_MAP tests passed.");
    return 0;
}
