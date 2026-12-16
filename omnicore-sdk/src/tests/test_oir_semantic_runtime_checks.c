#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_semantic_runtime_checks.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write_u32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)(value & 0xffu);
    p[1] = (uint8_t)((value >> 8) & 0xffu);
    p[2] = (uint8_t)((value >> 16) & 0xffu);
    p[3] = (uint8_t)((value >> 24) & 0xffu);
}

int main(void) {
    const OirSemanticRuntimeCheck checks[] = {
        { 4u, 0u, 2u, 5u,
            OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u },
        { 4u, 1u, 3u, 6u,
            OIR_SEMANTIC_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS, 0u },
        { 9u, 0u, 7u, 8u,
            OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u }
    };
    uint8_t bytes[OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE +
        3u * OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE];
    uint8_t second[sizeof(bytes)];
    uint8_t damaged[sizeof(bytes)];
    size_t written = 0u, second_written = 0u;
    OirSemanticRuntimeChecksView view;
    OirSemanticRuntimeCheck decoded;

    memset(bytes, 0xa5, sizeof(bytes));
    assert(oir_semantic_runtime_checks_write(bytes, sizeof(bytes),
        checks, 3u, &written) == OIR_STATUS_OK);
    assert(written == sizeof(bytes));
    assert(oir_semantic_runtime_checks_open(bytes, written, &view) ==
        OIR_STATUS_OK);
    assert(view.record_count == 3u);

    assert(oir_semantic_runtime_checks_get(&view, 0u, &decoded) ==
        OIR_STATUS_OK);
    assert(decoded.node_id == checks[0].node_id &&
        decoded.operand_ordinal == checks[0].operand_ordinal &&
        decoded.source_type_id == checks[0].source_type_id &&
        decoded.constraint_type_id == checks[0].constraint_type_id &&
        decoded.kind == checks[0].kind && decoded.reserved == 0u);
    assert(oir_semantic_runtime_checks_get(&view, 1u, &decoded) ==
        OIR_STATUS_OK);
    assert(decoded.kind == OIR_SEMANTIC_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS);
    assert(oir_semantic_runtime_checks_get(&view, 3u, &decoded) ==
        OIR_STATUS_INVALID_ARGUMENT);

    assert(oir_semantic_runtime_checks_write(second, sizeof(second),
        checks, 3u, &second_written) == OIR_STATUS_OK);
    assert(second_written == written && memcmp(bytes, second, written) == 0);

    assert(oir_semantic_runtime_checks_open(bytes, written - 1u, &view) ==
        OIR_STATUS_LENGTH_MISMATCH);

    memcpy(damaged, bytes, written);
    write_u32(damaged + 4u, 24u);
    assert(oir_semantic_runtime_checks_open(damaged, written, &view) ==
        OIR_STATUS_INVALID_SECTION);

    memcpy(damaged, bytes, written);
    write_u32(damaged, UINT32_MAX);
    assert(oir_semantic_runtime_checks_open(damaged, written, &view) ==
        OIR_STATUS_INVALID_SECTION);

    memcpy(damaged, bytes, written);
    damaged[OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE + 18u] = 1u;
    assert(oir_semantic_runtime_checks_open(damaged, written, &view) ==
        OIR_STATUS_INVALID_SECTION);

    memcpy(damaged, bytes, written);
    write_u32(damaged + OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE, 0u);
    assert(oir_semantic_runtime_checks_open(damaged, written, &view) ==
        OIR_STATUS_INVALID_SECTION);

    {
        OirSemanticRuntimeCheck unsorted[] = {
            { 5u, 0u, 1u, 2u, OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u },
            { 4u, 0u, 1u, 2u, OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u }
        };
        assert(oir_semantic_runtime_checks_write(damaged, sizeof(damaged),
            unsorted, 2u, &written) == OIR_STATUS_INVALID_SECTION);
    }
    {
        OirSemanticRuntimeCheck duplicate[] = {
            { 4u, 0u, 1u, 2u, OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u },
            { 4u, 0u, 3u, 4u, OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 0u }
        };
        assert(oir_semantic_runtime_checks_write(damaged, sizeof(damaged),
            duplicate, 2u, &written) == OIR_STATUS_INVALID_SECTION);
    }
    assert(oir_semantic_runtime_checks_write(damaged,
        OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE, checks, 3u, &written) ==
        OIR_STATUS_BUFFER_TOO_SMALL);
    assert(oir_semantic_runtime_checks_write(damaged, sizeof(damaged),
        NULL, 1u, &written) == OIR_STATUS_INVALID_ARGUMENT);
    assert(oir_semantic_runtime_checks_open(NULL, 0u, &view) ==
        OIR_STATUS_INVALID_ARGUMENT);
    assert(oir_semantic_runtime_checks_open(bytes, written, NULL) ==
        OIR_STATUS_INVALID_ARGUMENT);

    puts("SEMANTIC_AST runtime-check codec tests passed.");
    return 0;
}
