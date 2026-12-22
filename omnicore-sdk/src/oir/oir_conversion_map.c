#include "oir_conversion_map.h"

#include <string.h>

static uint16_t read_u16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void write_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static void write_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static OirStatus validate_record(const OirConversionMapRecord* r) {
    uint16_t expected_flags;
    if (!r || r->node_id == 0u || r->source_value_id == 0u ||
        r->result_value_id == 0u || r->source_semantic_type_id == 0u ||
        r->destination_semantic_type_id == 0u ||
        r->source_module_type_id == 0u ||
        r->destination_module_type_id == 0u ||
        r->conversion_kind < 1u || r->conversion_kind > 6u)
        return OIR_STATUS_INVALID_SECTION;
    expected_flags = r->flags & OIR_CONVERSION_MAP_KNOWN_FLAGS;
    if ((r->flags & ~OIR_CONVERSION_MAP_KNOWN_FLAGS) != 0u ||
        (expected_flags != OIR_CONVERSION_MAP_FLAG_IMPLICIT &&
         expected_flags != OIR_CONVERSION_MAP_FLAG_EXPLICIT))
        return OIR_STATUS_INVALID_SECTION;
    if (r->conversion_kind == 3u &&
        expected_flags == OIR_CONVERSION_MAP_FLAG_IMPLICIT)
        return OIR_STATUS_INVALID_SECTION;
    if (r->conversion_kind == 1u) {
        if (r->cast_instruction_id != 0u ||
            r->source_value_id != r->result_value_id ||
            r->source_semantic_type_id != r->destination_semantic_type_id ||
            r->source_module_type_id != r->destination_module_type_id)
            return OIR_STATUS_INVALID_SECTION;
    } else if (r->cast_instruction_id == 0u ||
        r->source_value_id == r->result_value_id) {
        return OIR_STATUS_INVALID_SECTION;
    }
    return OIR_STATUS_OK;
}

OirStatus oir_conversion_map_open(const uint8_t* payload,
    size_t payload_length, OirConversionMapView* out_view) {
    uint32_t count, semantic_count, i;
    size_t records_bytes, expected;
    OirConversionMapView view;
    if (!payload || !out_view) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (payload_length < OIR_CONVERSION_MAP_HEADER_SIZE)
        return OIR_STATUS_INVALID_HEADER;
    count = read_u32(payload);
    semantic_count = read_u32(payload + 8);
    if (read_u16(payload + 4) != OIR_CONVERSION_MAP_RECORD_SIZE ||
        read_u16(payload + 6) != 0u || read_u32(payload + 12) != 0u ||
        count > OIR_CONVERSION_MAP_COUNT_MAX || count != semantic_count)
        return OIR_STATUS_INVALID_HEADER;
    if ((size_t)count > (SIZE_MAX - OIR_CONVERSION_MAP_HEADER_SIZE) /
            OIR_CONVERSION_MAP_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    records_bytes = (size_t)count * OIR_CONVERSION_MAP_RECORD_SIZE;
    expected = OIR_CONVERSION_MAP_HEADER_SIZE + records_bytes;
    if (expected != payload_length) return OIR_STATUS_LENGTH_MISMATCH;
    memset(&view, 0, sizeof(view));
    view.bytes = payload;
    view.length = payload_length;
    view.record_count = count;
    view.semantic_conversion_count = semantic_count;
    view.records_offset = OIR_CONVERSION_MAP_HEADER_SIZE;
    for (i = 0u; i < count; ++i) {
        OirConversionMapRecord r;
        const uint8_t* p = payload + view.records_offset +
            (size_t)i * OIR_CONVERSION_MAP_RECORD_SIZE;
        r.node_id = read_u32(p);
        r.operand_ordinal = read_u32(p + 4);
        r.cast_instruction_id = read_u32(p + 8);
        r.source_value_id = read_u32(p + 12);
        r.result_value_id = read_u32(p + 16);
        r.source_semantic_type_id = read_u32(p + 20);
        r.destination_semantic_type_id = read_u32(p + 24);
        r.source_module_type_id = read_u32(p + 28);
        r.destination_module_type_id = read_u32(p + 32);
        r.conversion_kind = read_u16(p + 36);
        r.flags = read_u16(p + 38);
        if (validate_record(&r) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (i != 0u) {
            const uint8_t* prev = p - OIR_CONVERSION_MAP_RECORD_SIZE;
            uint32_t prev_node = read_u32(prev);
            uint32_t prev_operand = read_u32(prev + 4);
            if (r.node_id < prev_node ||
                (r.node_id == prev_node && r.operand_ordinal <= prev_operand))
                return OIR_STATUS_INVALID_SECTION;
        }
    }
    *out_view = view;
    return OIR_STATUS_OK;
}

OirStatus oir_conversion_map_get(const OirConversionMapView* view,
    uint32_t index, OirConversionMapRecord* out_record) {
    const uint8_t* p;
    if (!view || !view->bytes || !out_record || index >= view->record_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    p = view->bytes + view->records_offset +
        (size_t)index * OIR_CONVERSION_MAP_RECORD_SIZE;
    out_record->node_id = read_u32(p);
    out_record->operand_ordinal = read_u32(p + 4);
    out_record->cast_instruction_id = read_u32(p + 8);
    out_record->source_value_id = read_u32(p + 12);
    out_record->result_value_id = read_u32(p + 16);
    out_record->source_semantic_type_id = read_u32(p + 20);
    out_record->destination_semantic_type_id = read_u32(p + 24);
    out_record->source_module_type_id = read_u32(p + 28);
    out_record->destination_module_type_id = read_u32(p + 32);
    out_record->conversion_kind = read_u16(p + 36);
    out_record->flags = read_u16(p + 38);
    return OIR_STATUS_OK;
}

OirStatus oir_conversion_map_write(uint8_t* output, size_t capacity,
    const OirConversionMapRecord* records, uint32_t record_count,
    uint32_t semantic_conversion_count, size_t* out_written) {
    size_t total, offset;
    uint32_t i;
    OirConversionMapView validated;
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !out_written || (record_count && !records) ||
        record_count > OIR_CONVERSION_MAP_COUNT_MAX ||
        record_count != semantic_conversion_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    if ((size_t)record_count > (SIZE_MAX - OIR_CONVERSION_MAP_HEADER_SIZE) /
            OIR_CONVERSION_MAP_RECORD_SIZE)
        return OIR_STATUS_OVERFLOW;
    total = OIR_CONVERSION_MAP_HEADER_SIZE +
        (size_t)record_count * OIR_CONVERSION_MAP_RECORD_SIZE;
    if (capacity < total) return OIR_STATUS_BUFFER_TOO_SMALL;
    write_u32(output, record_count);
    write_u16(output + 4, OIR_CONVERSION_MAP_RECORD_SIZE);
    write_u16(output + 6, 0u);
    write_u32(output + 8, semantic_conversion_count);
    write_u32(output + 12, 0u);
    offset = OIR_CONVERSION_MAP_HEADER_SIZE;
    for (i = 0u; i < record_count; ++i) {
        const OirConversionMapRecord* r = &records[i];
        if (validate_record(r) != OIR_STATUS_OK) return OIR_STATUS_INVALID_SECTION;
        if (i != 0u && (r->node_id < records[i - 1u].node_id ||
            (r->node_id == records[i - 1u].node_id &&
             r->operand_ordinal <= records[i - 1u].operand_ordinal)))
            return OIR_STATUS_INVALID_SECTION;
        write_u32(output + offset, r->node_id);
        write_u32(output + offset + 4, r->operand_ordinal);
        write_u32(output + offset + 8, r->cast_instruction_id);
        write_u32(output + offset + 12, r->source_value_id);
        write_u32(output + offset + 16, r->result_value_id);
        write_u32(output + offset + 20, r->source_semantic_type_id);
        write_u32(output + offset + 24, r->destination_semantic_type_id);
        write_u32(output + offset + 28, r->source_module_type_id);
        write_u32(output + offset + 32, r->destination_module_type_id);
        write_u16(output + offset + 36, r->conversion_kind);
        write_u16(output + offset + 38, r->flags);
        offset += OIR_CONVERSION_MAP_RECORD_SIZE;
    }
    status = oir_conversion_map_open(output, total, &validated);
    if (status != OIR_STATUS_OK) return status;
    *out_written = total;
    return OIR_STATUS_OK;
}


OirStatus oir_conversion_map_remap_instruction_ids(
    uint8_t* output, size_t output_capacity,
    const uint8_t* input, size_t input_length,
    const uint32_t* old_to_new_ids, uint32_t id_map_count,
    size_t* out_written) {
    OirConversionMapView view, validated;
    uint32_t i;
    OirStatus status;
    if (out_written) *out_written = 0u;
    if (!output || !input || !out_written ||
        (id_map_count != 0u && !old_to_new_ids))
        return OIR_STATUS_INVALID_ARGUMENT;
    status = oir_conversion_map_open(input, input_length, &view);
    if (status != OIR_STATUS_OK) return status;
    if (output_capacity < input_length) return OIR_STATUS_BUFFER_TOO_SMALL;
    memmove(output, input, input_length);
    for (i = 0u; i < view.record_count; ++i) {
        uint8_t* record = output + view.records_offset +
            (size_t)i * OIR_CONVERSION_MAP_RECORD_SIZE;
        uint32_t old_id = read_u32(record + 8u);
        if (old_id == 0u) continue; /* identity conversion has no CAST */
        if (old_id > id_map_count || old_to_new_ids[old_id - 1u] == 0u)
            return OIR_STATUS_INVALID_SECTION;
        write_u32(record + 8u, old_to_new_ids[old_id - 1u]);
    }
    status = oir_conversion_map_open(output, input_length, &validated);
    if (status != OIR_STATUS_OK) return status;
    *out_written = input_length;
    return OIR_STATUS_OK;
}

