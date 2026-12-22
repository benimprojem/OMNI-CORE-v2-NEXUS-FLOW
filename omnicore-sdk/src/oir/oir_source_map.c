#include "oir_source_map.h"

#include <string.h>

static uint16_t read_u16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t read_u64(const uint8_t* p) {
    return (uint64_t)read_u32(p) | ((uint64_t)read_u32(p + 4) << 32);
}
static void write_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static void write_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void write_u64(uint8_t* p, uint64_t v) {
    write_u32(p, (uint32_t)v); write_u32(p + 4, (uint32_t)(v >> 32));
}

static int source_index(const OirSourceMapView* view, uint32_t source_id,
    uint32_t* out_index) {
    uint32_t lo = 0u, hi = view->source_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t id = read_u32(view->bytes + view->sources_offset +
            (size_t)mid * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE);
        if (id < source_id) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= view->source_count ||
        read_u32(view->bytes + view->sources_offset +
            (size_t)lo * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE) != source_id)
        return 0;
    if (out_index) *out_index = lo;
    return 1;
}

static int span_index(const OirSourceMapView* view, uint32_t source_id,
    uint32_t node_id, uint32_t* out_index) {
    uint32_t lo = 0u, hi = view->span_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const uint8_t* p = view->bytes + view->spans_offset +
            (size_t)mid * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
        uint32_t sid = read_u32(p), nid = read_u32(p + 4);
        if (sid < source_id || (sid == source_id && nid < node_id)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= view->span_count) return 0;
    {
        const uint8_t* p = view->bytes + view->spans_offset +
            (size_t)lo * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
        if (read_u32(p) != source_id || read_u32(p + 4) != node_id) return 0;
    }
    if (out_index) *out_index = lo;
    return 1;
}

static int position_not_after(uint32_t line_a, uint32_t col_a,
    uint32_t line_b, uint32_t col_b) {
    return line_a < line_b || (line_a == line_b && col_a <= col_b);
}

OirStatus oir_source_map_open(const uint8_t* payload, size_t payload_length,
    OirSourceMapView* out_view) {
    uint32_t source_count, span_count, entity_count, i;
    size_t source_bytes, span_bytes, entity_bytes, expected;
    OirSourceMapView view;

    if (!payload || !out_view) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (payload_length < OIR_SOURCE_MAP_HEADER_SIZE) return OIR_STATUS_INVALID_HEADER;

    source_count = read_u32(payload);
    span_count = read_u32(payload + 4);
    entity_count = read_u32(payload + 8);
    if (read_u16(payload + 12) != OIR_SOURCE_MAP_SOURCE_RECORD_SIZE ||
        read_u16(payload + 14) != OIR_SOURCE_MAP_SPAN_RECORD_SIZE ||
        read_u16(payload + 16) != OIR_SOURCE_MAP_ENTITY_RECORD_SIZE ||
        read_u16(payload + 18) != 0u ||
        source_count == 0u || source_count > OIR_SOURCE_MAP_COUNT_MAX ||
        span_count > OIR_SOURCE_MAP_COUNT_MAX ||
        entity_count > OIR_SOURCE_MAP_COUNT_MAX)
        return OIR_STATUS_INVALID_HEADER;

    if ((size_t)source_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE) /
            OIR_SOURCE_MAP_SOURCE_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    source_bytes = (size_t)source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE;
    if ((size_t)span_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE - source_bytes) /
            OIR_SOURCE_MAP_SPAN_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    span_bytes = (size_t)span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    if ((size_t)entity_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE -
            source_bytes - span_bytes) / OIR_SOURCE_MAP_ENTITY_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    entity_bytes = (size_t)entity_count * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    expected = OIR_SOURCE_MAP_HEADER_SIZE + source_bytes + span_bytes + entity_bytes;
    if (expected != payload_length) return OIR_STATUS_LENGTH_MISMATCH;

    memset(&view, 0, sizeof(view));
    view.bytes = payload;
    view.length = payload_length;
    view.source_count = source_count;
    view.span_count = span_count;
    view.entity_count = entity_count;
    view.sources_offset = OIR_SOURCE_MAP_HEADER_SIZE;
    view.spans_offset = view.sources_offset + source_bytes;
    view.entities_offset = view.spans_offset + span_bytes;

    for (i = 0u; i < source_count; ++i) {
        OirSourceMapSource source;
        const uint8_t* p = payload + view.sources_offset +
            (size_t)i * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE;
        source.source_id = read_u32(p);
        source.flags = read_u32(p + 4);
        source.source_length = read_u64(p + 8);
        source.ast_node_count = read_u32(p + 16);
        if (source.flags != 0u ||
            read_u32(p + 20) != 0u ||
            (i != 0u && source.source_id <= read_u32(p -
                OIR_SOURCE_MAP_SOURCE_RECORD_SIZE)))
            return OIR_STATUS_INVALID_SECTION;
    }

    for (i = 0u; i < span_count; ++i) {
        OirSourceMapSpan span;
        uint32_t source_slot;
        const uint8_t* p = payload + view.spans_offset +
            (size_t)i * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
        span.source_id = read_u32(p);
        span.ast_node_id = read_u32(p + 4);
        span.start_offset = read_u64(p + 8);
        span.end_offset = read_u64(p + 16);
        span.start_line = read_u32(p + 24);
        span.start_column = read_u32(p + 28);
        span.end_line = read_u32(p + 32);
        span.end_column = read_u32(p + 36);
        if (span.ast_node_id == 0u ||
            !source_index(&view, span.source_id, &source_slot) ||
            span.ast_node_id > read_u32(payload + view.sources_offset +
                (size_t)source_slot * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE + 16) ||
            span.start_offset > span.end_offset ||
            span.end_offset > read_u64(payload + view.sources_offset +
                (size_t)source_slot * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE + 8) ||
            span.start_line == 0u || span.start_column == 0u ||
            span.end_line == 0u || span.end_column == 0u ||
            !position_not_after(span.start_line, span.start_column,
                span.end_line, span.end_column))
            return OIR_STATUS_INVALID_SECTION;
        if (i != 0u) {
            const uint8_t* prev = p - OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
            uint32_t prev_source = read_u32(prev), prev_node = read_u32(prev + 4);
            if (span.source_id < prev_source ||
                (span.source_id == prev_source && span.ast_node_id <= prev_node))
                return OIR_STATUS_INVALID_SECTION;
        }
    }

    for (i = 0u; i < entity_count; ++i) {
        OirSourceMapEntity entity;
        const uint8_t* p = payload + view.entities_offset +
            (size_t)i * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
        entity.entity_kind = read_u16(p);
        entity.flags = read_u16(p + 2);
        entity.entity_id = read_u32(p + 4);
        entity.source_id = read_u32(p + 8);
        entity.ast_node_id = read_u32(p + 12);
        if (entity.entity_kind != OIR_SOURCE_MAP_ENTITY_INSTRUCTION ||
            (entity.flags & ~OIR_SOURCE_MAP_ENTITY_KNOWN_FLAGS) != 0u ||
            entity.entity_id == 0u || entity.ast_node_id == 0u)
            return OIR_STATUS_INVALID_SECTION;
        if (i != 0u) {
            const uint8_t* prev = p - OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
            if (entity.entity_kind < read_u16(prev) ||
                (entity.entity_kind == read_u16(prev) &&
                 entity.entity_id <= read_u32(prev + 4)))
                return OIR_STATUS_INVALID_SECTION;
        }
        if (!source_index(&view, entity.source_id, NULL) ||
            !span_index(&view, entity.source_id, entity.ast_node_id, NULL))
            return OIR_STATUS_INVALID_SECTION;
    }

    *out_view = view;
    return OIR_STATUS_OK;
}

OirStatus oir_source_map_get_source(const OirSourceMapView* view,
    uint32_t index, OirSourceMapSource* out_source) {
    const uint8_t* p;
    if (!view || !view->bytes || !out_source || index >= view->source_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    p = view->bytes + view->sources_offset +
        (size_t)index * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE;
    out_source->source_id = read_u32(p);
    out_source->flags = read_u32(p + 4);
    out_source->source_length = read_u64(p + 8);
    out_source->ast_node_count = read_u32(p + 16);
    return OIR_STATUS_OK;
}

OirStatus oir_source_map_get_span(const OirSourceMapView* view,
    uint32_t index, OirSourceMapSpan* out_span) {
    const uint8_t* p;
    if (!view || !view->bytes || !out_span || index >= view->span_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    p = view->bytes + view->spans_offset +
        (size_t)index * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    out_span->source_id = read_u32(p);
    out_span->ast_node_id = read_u32(p + 4);
    out_span->start_offset = read_u64(p + 8);
    out_span->end_offset = read_u64(p + 16);
    out_span->start_line = read_u32(p + 24);
    out_span->start_column = read_u32(p + 28);
    out_span->end_line = read_u32(p + 32);
    out_span->end_column = read_u32(p + 36);
    return OIR_STATUS_OK;
}

OirStatus oir_source_map_get_entity(const OirSourceMapView* view,
    uint32_t index, OirSourceMapEntity* out_entity) {
    const uint8_t* p;
    if (!view || !view->bytes || !out_entity || index >= view->entity_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    p = view->bytes + view->entities_offset +
        (size_t)index * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    out_entity->entity_kind = read_u16(p);
    out_entity->flags = read_u16(p + 2);
    out_entity->entity_id = read_u32(p + 4);
    out_entity->source_id = read_u32(p + 8);
    out_entity->ast_node_id = read_u32(p + 12);
    return OIR_STATUS_OK;
}

OirStatus oir_source_map_write(uint8_t* output, size_t capacity,
    const OirSourceMapSource* sources, uint32_t source_count,
    const OirSourceMapSpan* spans, uint32_t span_count,
    const OirSourceMapEntity* entities, uint32_t entity_count,
    size_t* out_written) {
    size_t total, source_bytes, span_bytes, entity_bytes, offset;
    uint32_t i;
    OirSourceMapView validated;
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !out_written || !sources || source_count == 0u ||
        (span_count && !spans) || (entity_count && !entities) ||
        source_count > OIR_SOURCE_MAP_COUNT_MAX ||
        span_count > OIR_SOURCE_MAP_COUNT_MAX ||
        entity_count > OIR_SOURCE_MAP_COUNT_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    if ((size_t)source_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE) /
            OIR_SOURCE_MAP_SOURCE_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    source_bytes = (size_t)source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE;
    if ((size_t)span_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE - source_bytes) /
            OIR_SOURCE_MAP_SPAN_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    span_bytes = (size_t)span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    if ((size_t)entity_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE -
            source_bytes - span_bytes) / OIR_SOURCE_MAP_ENTITY_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    entity_bytes = (size_t)entity_count * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    total = OIR_SOURCE_MAP_HEADER_SIZE + source_bytes + span_bytes + entity_bytes;
    if (capacity < total) return OIR_STATUS_BUFFER_TOO_SMALL;

    write_u32(output, source_count);
    write_u32(output + 4, span_count);
    write_u32(output + 8, entity_count);
    write_u16(output + 12, OIR_SOURCE_MAP_SOURCE_RECORD_SIZE);
    write_u16(output + 14, OIR_SOURCE_MAP_SPAN_RECORD_SIZE);
    write_u16(output + 16, OIR_SOURCE_MAP_ENTITY_RECORD_SIZE);
    write_u16(output + 18, 0u);
    offset = OIR_SOURCE_MAP_HEADER_SIZE;
    for (i = 0u; i < source_count; ++i) {
        write_u32(output + offset, sources[i].source_id);
        write_u32(output + offset + 4, sources[i].flags);
        write_u64(output + offset + 8, sources[i].source_length);
        write_u32(output + offset + 16, sources[i].ast_node_count);
        write_u32(output + offset + 20, 0u);
        offset += OIR_SOURCE_MAP_SOURCE_RECORD_SIZE;
    }
    for (i = 0u; i < span_count; ++i) {
        write_u32(output + offset, spans[i].source_id);
        write_u32(output + offset + 4, spans[i].ast_node_id);
        write_u64(output + offset + 8, spans[i].start_offset);
        write_u64(output + offset + 16, spans[i].end_offset);
        write_u32(output + offset + 24, spans[i].start_line);
        write_u32(output + offset + 28, spans[i].start_column);
        write_u32(output + offset + 32, spans[i].end_line);
        write_u32(output + offset + 36, spans[i].end_column);
        offset += OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    }
    for (i = 0u; i < entity_count; ++i) {
        write_u16(output + offset, entities[i].entity_kind);
        write_u16(output + offset + 2, entities[i].flags);
        write_u32(output + offset + 4, entities[i].entity_id);
        write_u32(output + offset + 8, entities[i].source_id);
        write_u32(output + offset + 12, entities[i].ast_node_id);
        offset += OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    }
    status = oir_source_map_open(output, total, &validated);
    if (status != OIR_STATUS_OK) return status;
    *out_written = total;
    return OIR_STATUS_OK;
}


OirStatus oir_source_map_remap_instruction_ids(
    uint8_t* output, size_t output_capacity,
    const uint8_t* input, size_t input_length,
    const uint32_t* old_to_new_ids, uint32_t id_map_count,
    size_t* out_written) {
    OirSourceMapView view, validated;
    size_t i, j;
    uint8_t temporary[OIR_SOURCE_MAP_ENTITY_RECORD_SIZE];
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !input || !out_written ||
        (id_map_count != 0u && !old_to_new_ids))
        return OIR_STATUS_INVALID_ARGUMENT;
    status = oir_source_map_open(input, input_length, &view);
    if (status != OIR_STATUS_OK) return status;
    if (output_capacity < input_length) return OIR_STATUS_BUFFER_TOO_SMALL;
    memmove(output, input, input_length);
    for (i = 0u; i < view.entity_count; ++i) {
        uint8_t* record = output + view.entities_offset +
            i * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
        uint32_t old_id = read_u32(record + 4u);
        if (old_id == 0u || old_id > id_map_count ||
            old_to_new_ids[old_id - 1u] == 0u)
            return OIR_STATUS_INVALID_SECTION;
        write_u32(record + 4u, old_to_new_ids[old_id - 1u]);
    }
    /* Canonical order is (entity kind, remapped entity ID). */
    for (i = 1u; i < view.entity_count; ++i) {
        j = i;
        while (j > 0u) {
            uint8_t* current = output + view.entities_offset +
                j * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
            uint8_t* previous = current - OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
            uint16_t ck = read_u16(current), pk = read_u16(previous);
            uint32_t ci = read_u32(current + 4u), pi = read_u32(previous + 4u);
            if (pk < ck || (pk == ck && pi < ci)) break;
            memcpy(temporary, previous, sizeof(temporary));
            memcpy(previous, current, sizeof(temporary));
            memcpy(current, temporary, sizeof(temporary));
            --j;
        }
    }
    status = oir_source_map_open(output, input_length, &validated);
    if (status != OIR_STATUS_OK) return status;
    *out_written = input_length;
    return OIR_STATUS_OK;
}

