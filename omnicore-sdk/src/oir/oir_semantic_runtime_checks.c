#include "oir_semantic_runtime_checks.h"

#include <string.h>

static uint16_t read_u16_le(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] |
        ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) |
        ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t* p, uint16_t value) {
    p[0] = (uint8_t)(value & 0xffu);
    p[1] = (uint8_t)((value >> 8) & 0xffu);
}

static void write_u32_le(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)(value & 0xffu);
    p[1] = (uint8_t)((value >> 8) & 0xffu);
    p[2] = (uint8_t)((value >> 16) & 0xffu);
    p[3] = (uint8_t)((value >> 24) & 0xffu);
}

static int runtime_check_kind_valid(uint16_t kind) {
    return kind == OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE ||
        kind == OIR_SEMANTIC_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS;
}

static int runtime_check_precedes(
    uint32_t node_id,
    uint32_t operand_ordinal,
    uint16_t kind,
    uint32_t previous_node_id,
    uint32_t previous_operand_ordinal,
    uint16_t previous_kind
) {
    if (node_id != previous_node_id) return node_id > previous_node_id;
    if (operand_ordinal != previous_operand_ordinal)
        return operand_ordinal > previous_operand_ordinal;
    return kind > previous_kind;
}

static OirStatus validate_runtime_check_records(
    const uint8_t* records,
    uint32_t count
) {
    uint32_t i;
    uint32_t previous_node_id = 0u;
    uint32_t previous_operand = 0u;
    uint16_t previous_kind = 0u;

    if ((!records && count != 0u) ||
        count > OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT) {
        return OIR_STATUS_INVALID_SECTION;
    }

    for (i = 0u; i < count; ++i) {
        const uint8_t* record = records +
            (size_t)i * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
        uint32_t node_id = read_u32_le(record);
        uint32_t operand_ordinal = read_u32_le(record + 4);
        uint32_t source_type_id = read_u32_le(record + 8);
        uint32_t constraint_type_id = read_u32_le(record + 12);
        uint16_t kind = read_u16_le(record + 16);
        uint16_t reserved = read_u16_le(record + 18);

        if (node_id == 0u || source_type_id == 0u ||
            constraint_type_id == 0u || !runtime_check_kind_valid(kind) ||
            reserved != 0u) {
            return OIR_STATUS_INVALID_SECTION;
        }
        if (i != 0u && !runtime_check_precedes(
                node_id, operand_ordinal, kind,
                previous_node_id, previous_operand, previous_kind)) {
            return OIR_STATUS_INVALID_SECTION;
        }
        previous_node_id = node_id;
        previous_operand = operand_ordinal;
        previous_kind = kind;
    }
    return OIR_STATUS_OK;
}

OirStatus oir_semantic_runtime_checks_open(
    const uint8_t* payload,
    size_t payload_length,
    OirSemanticRuntimeChecksView* out_view
) {
    uint32_t count;
    uint32_t record_size;
    uint64_t expected_length;
    OirStatus status;

    if (!out_view) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (!payload) return OIR_STATUS_INVALID_ARGUMENT;
    if (payload_length < OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE)
        return OIR_STATUS_INVALID_SECTION;

    count = read_u32_le(payload);
    record_size = read_u32_le(payload + 4);
    if (record_size != OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE ||
        count > OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT) {
        return OIR_STATUS_INVALID_SECTION;
    }

    expected_length = (uint64_t)OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE +
        (uint64_t)count * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
    if (expected_length > (uint64_t)SIZE_MAX) return OIR_STATUS_OVERFLOW;
    if (expected_length != (uint64_t)payload_length)
        return OIR_STATUS_LENGTH_MISMATCH;

    status = validate_runtime_check_records(
        payload + OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE, count);
    if (status != OIR_STATUS_OK) return status;

    out_view->bytes = payload;
    out_view->length = payload_length;
    out_view->record_count = count;
    out_view->records_offset = OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE;
    return OIR_STATUS_OK;
}

OirStatus oir_semantic_runtime_checks_get(
    const OirSemanticRuntimeChecksView* view,
    uint32_t index,
    OirSemanticRuntimeCheck* out_check
) {
    const uint8_t* record;
    uint64_t expected_length;

    if (!view || !view->bytes || !out_check)
        return OIR_STATUS_INVALID_ARGUMENT;
    memset(out_check, 0, sizeof(*out_check));
    if (view->records_offset != OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE ||
        view->record_count > OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT)
        return OIR_STATUS_INVALID_SECTION;

    expected_length = (uint64_t)OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE +
        (uint64_t)view->record_count * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
    if (expected_length > (uint64_t)SIZE_MAX ||
        expected_length != (uint64_t)view->length)
        return OIR_STATUS_INVALID_SECTION;
    if (index >= view->record_count) return OIR_STATUS_INVALID_ARGUMENT;

    record = view->bytes + view->records_offset +
        (size_t)index * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
    out_check->node_id = read_u32_le(record);
    out_check->operand_ordinal = read_u32_le(record + 4);
    out_check->source_type_id = read_u32_le(record + 8);
    out_check->constraint_type_id = read_u32_le(record + 12);
    out_check->kind = read_u16_le(record + 16);
    out_check->reserved = read_u16_le(record + 18);
    return OIR_STATUS_OK;
}

OirStatus oir_semantic_runtime_checks_write(
    uint8_t* output,
    size_t capacity,
    const OirSemanticRuntimeCheck* checks,
    uint32_t check_count,
    size_t* out_written
) {
    uint64_t total_length;
    uint32_t i;

    if (out_written) *out_written = 0u;
    if (!output || !out_written || (!checks && check_count != 0u))
        return OIR_STATUS_INVALID_ARGUMENT;
    if (check_count > OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT)
        return OIR_STATUS_INVALID_ARGUMENT;

    for (i = 0u; i < check_count; ++i) {
        const OirSemanticRuntimeCheck* check = &checks[i];
        if (check->node_id == 0u || check->source_type_id == 0u ||
            check->constraint_type_id == 0u ||
            !runtime_check_kind_valid(check->kind) || check->reserved != 0u)
            return OIR_STATUS_INVALID_SECTION;
        if (i != 0u && !runtime_check_precedes(
                check->node_id, check->operand_ordinal, check->kind,
                checks[i - 1u].node_id, checks[i - 1u].operand_ordinal,
                checks[i - 1u].kind)) {
            return OIR_STATUS_INVALID_SECTION;
        }
    }

    total_length = (uint64_t)OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE +
        (uint64_t)check_count * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
    if (total_length > (uint64_t)SIZE_MAX) return OIR_STATUS_OVERFLOW;
    if ((size_t)total_length > capacity) return OIR_STATUS_BUFFER_TOO_SMALL;

    write_u32_le(output, check_count);
    write_u32_le(output + 4, OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE);
    for (i = 0u; i < check_count; ++i) {
        uint8_t* record = output + OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE +
            (size_t)i * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE;
        write_u32_le(record, checks[i].node_id);
        write_u32_le(record + 4, checks[i].operand_ordinal);
        write_u32_le(record + 8, checks[i].source_type_id);
        write_u32_le(record + 12, checks[i].constraint_type_id);
        write_u16_le(record + 16, checks[i].kind);
        write_u16_le(record + 18, 0u);
    }

    *out_written = (size_t)total_length;
    return OIR_STATUS_OK;
}
