#ifndef OMNICORE_DIAGNOSTICS_H
#define OMNICORE_DIAGNOSTICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum OccDiagnosticStage {
    OCC_STAGE_LEXER = 1,
    OCC_STAGE_PARSER = 2,
    OCC_STAGE_SEMANTIC = 3,
    OCC_STAGE_OIR = 4,
    OCC_STAGE_CODEGEN = 5,
    OCC_STAGE_OCC_HOST = 6,
    OCC_STAGE_OIR_LOWERING = 7,
    OCC_STAGE_OIR_VERIFY = 8,
    OCC_STAGE_OIR_OPTIMIZER = 9
} OccDiagnosticStage;

typedef enum OccDiagnosticSeverity {
    OCC_DIAG_NOTE = 1,
    OCC_DIAG_WARNING = 2,
    OCC_DIAG_ERROR = 3,
    OCC_DIAG_FATAL = 4
} OccDiagnosticSeverity;

typedef struct OccSourceSpan {
    uint32_t source_id;
    uint64_t start_offset;
    uint64_t end_offset;
    uint32_t start_line;
    uint32_t start_column;
    uint32_t end_line;
    uint32_t end_column;
    uint8_t has_location;
} OccSourceSpan;

/* Job-owned source path registry. IDs are stable insertion-order indexes. */
typedef struct OccSourceFileTable {
    char** paths;
    size_t count;
    size_t capacity;
} OccSourceFileTable;

void occ_source_files_init(OccSourceFileTable* table);
void occ_source_files_destroy(OccSourceFileTable* table);
/* Re-registering the same path returns its existing ID. */
int occ_source_files_register(OccSourceFileTable* table, const char* path, uint32_t* out_source_id);
/* Returned path is borrowed and remains valid until table destruction. */
const char* occ_source_files_get(const OccSourceFileTable* table, uint32_t source_id);

typedef struct OccDiagnosticRecord {
    uint32_t code;
    uint32_t stage_id;
    uint32_t message_id;
    OccSourceSpan span;
    uint8_t severity;
    uint32_t message_offset;
    uint32_t message_length;
    uint32_t hint_offset;
    uint32_t hint_length;
} OccDiagnosticRecord;

typedef struct OccDiagnosticInput {
    uint32_t code;
    uint32_t stage_id;
    uint32_t message_id;
    uint8_t severity;
    OccSourceSpan span;
    const char* message;
    size_t message_length;
    const char* hint;
    size_t hint_length;
} OccDiagnosticInput;

typedef struct OccDiagnosticView {
    const OccDiagnosticRecord* record;
    const char* message;
    const char* hint;
} OccDiagnosticView;

/* Includes NUL terminators in text-byte accounting. */
#define OCC_DIAGNOSTICS_MAX_COUNT 65536u
#define OCC_DIAGNOSTICS_MAX_TEXT_BYTES (16u * 1024u * 1024u)
#define OCC_DIAGNOSTICS_MAX_MESSAGE_BYTES (1024u * 1024u)

typedef struct OccDiagnosticCollector {
    OccDiagnosticRecord* records;
    size_t count;
    size_t capacity;
    char* text_arena;
    size_t text_length;
    size_t text_capacity;
    size_t severity_counts[5];
    int allocation_failed;
    int limit_exceeded;
    int invalid_input;
} OccDiagnosticCollector;

void occ_diagnostics_init(OccDiagnosticCollector* collector);
void occ_diagnostics_destroy(OccDiagnosticCollector* collector);
int occ_diagnostics_add(OccDiagnosticCollector* collector, const OccDiagnosticInput* input);
int occ_diagnostics_limit_exceeded(const OccDiagnosticCollector* collector);
size_t occ_diagnostics_count(const OccDiagnosticCollector* collector);
size_t occ_diagnostics_count_severity(const OccDiagnosticCollector* collector, OccDiagnosticSeverity severity);
int occ_diagnostics_get(const OccDiagnosticCollector* collector, size_t index, OccDiagnosticView* out_view);
int occ_diagnostics_blocks_output(const OccDiagnosticCollector* collector);

#ifdef __cplusplus
}
#endif
#endif
