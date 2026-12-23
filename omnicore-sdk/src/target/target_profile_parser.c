#include "target_profile_parser.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TARGET_V2_LINE_SIZE 1024u
#define TARGET_V2_TEXT_MAX_SIZE (1024u * 1024u)
#define TARGET_V2_SEEN_MAX 1024u
#define TARGET_V2_SEEN_SIZE 96u

static void fail(char* out, size_t size, const char* format, ...) {
    va_list args;
    if (!out || size == 0u) return;
    va_start(args, format);
    (void)vsnprintf(out, size, format, args);
    va_end(args);
}

static char* trim_ws(char* s) {
    char* end;
    while (*s && isspace((unsigned char)*s)) ++s;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) *--end = '\0';
    return s;
}

static void remove_comment(char* s) {
    int quoted = 0;
    char* p;
    for (p = s; *p; ++p) {
        if (*p == '"') quoted = !quoted;
        else if (*p == '#' && !quoted) { *p = '\0'; break; }
    }
}

static int read_string(const char* src, char* dst, size_t cap) {
    size_t n;
    const char* end;
    const char* tail;
    if (!src || !dst || cap == 0u || src[0] != '"') return 0;
    end = strchr(src + 1, '"');
    if (!end) return 0;
    tail = end + 1;
    while (*tail && isspace((unsigned char)*tail)) ++tail;
    if (*tail != '\0') return 0;
    n = (size_t)(end - src - 1);
    if (n == 0u || n >= cap || (n == 4u && memcmp(src + 1, "TODO", 4u) == 0)) return 0;
    memcpy(dst, src + 1, n);
    dst[n] = '\0';
    return 1;
}

/* Strict CSV reader: rejects empty fields and duplicate tokens. */
static int next_csv_token(char** cursor, char** token) {
    char* start;
    char* comma;
    if (!cursor || !*cursor || !token || **cursor == '\0') return 0;
    start = *cursor;
    comma = strchr(start, ',');
    if (comma) {
        *comma = '\0';
        *cursor = comma + 1;
    } else {
        *cursor = NULL;
    }
    *token = trim_ws(start);
    return **token != '\0';
}

static int read_u32(const char* src, uint32_t* out) {
    unsigned long value;
    char* end;
    if (!src || !*src || *src == '-') return 0;
    errno = 0;
    value = strtoul(src, &end, 10);
    while (*end && isspace((unsigned char)*end)) ++end;
    if (errno || end == src || *end || value > UINT32_MAX) return 0;
    *out = (uint32_t)value;
    return 1;
}

static int read_list(const char* src, char items[][OCC_TARGET_ISA_EXTENSION_SIZE],
                     uint32_t* count, uint32_t max_items) {
    char buffer[TARGET_V2_LINE_SIZE];
    char* cursor;
    if (!src || strlen(src) >= sizeof(buffer)) return 0;
    strcpy(buffer, src);
    cursor = buffer;
    *count = 0u;
    while (cursor) {
        char* item;
        size_t n;
        uint32_t i;
        if (!next_csv_token(&cursor, &item)) return 0;
        n = strlen(item);
        if (n >= OCC_TARGET_ISA_EXTENSION_SIZE || *count >= max_items) return 0;
        for (i = 0u; i < *count; ++i) if (!strcmp(items[i], item)) return 0;
        strcpy(items[*count], item);
        ++*count;
    }
    return *count != 0u;
}

static int parse_device_kind(const char* s, OccTargetDeviceKind* kind) {
    if (!strcmp(s,"cpu")) *kind=OCC_TARGET_DEVICE_CPU;
    else if (!strcmp(s,"gpu")) *kind=OCC_TARGET_DEVICE_GPU;
    else if (!strcmp(s,"npu")) *kind=OCC_TARGET_DEVICE_NPU;
    else if (!strcmp(s,"fapu")) *kind=OCC_TARGET_DEVICE_FAPU;
    else if (!strcmp(s,"dsp")) *kind=OCC_TARGET_DEVICE_DSP;
    else if (!strcmp(s,"fpga")) *kind=OCC_TARGET_DEVICE_FPGA;
    else return 0;
    return 1;
}

static int add_atomic_widths(const char* s, uint32_t* mask) {
    char copy[TARGET_V2_LINE_SIZE], *cursor;
    if (!s || strlen(s) >= sizeof(copy)) return 0;
    strcpy(copy, s); *mask = 0u; cursor = copy;
    while (cursor) {
        char* p;
        uint32_t bit;
        if (!next_csv_token(&cursor, &p)) return 0;
        if (!strcmp(p, "8")) bit = OCC_TARGET_ATOMIC_WIDTH_8;
        else if (!strcmp(p, "16")) bit = OCC_TARGET_ATOMIC_WIDTH_16;
        else if (!strcmp(p, "32")) bit = OCC_TARGET_ATOMIC_WIDTH_32;
        else if (!strcmp(p, "64")) bit = OCC_TARGET_ATOMIC_WIDTH_64;
        else if (!strcmp(p, "128")) bit = OCC_TARGET_ATOMIC_WIDTH_128;
        else return 0;
        if (*mask & bit) return 0;
        *mask |= bit;
    }
    return *mask != 0u;
}

static int add_fp_formats(const char* s, uint32_t* mask) {
    char copy[TARGET_V2_LINE_SIZE], *cursor;
    if (!s || strlen(s) >= sizeof(copy)) return 0;
    strcpy(copy, s); *mask = 0u; cursor = copy;
    while (cursor) {
        char* p;
        uint32_t bit;
        if (!next_csv_token(&cursor, &p)) return 0;
        if (!strcmp(p, "fp16")) bit = OCC_TARGET_FP_FORMAT_FP16;
        else if (!strcmp(p, "bf16")) bit = OCC_TARGET_FP_FORMAT_BF16;
        else if (!strcmp(p, "fp32")) bit = OCC_TARGET_FP_FORMAT_FP32;
        else if (!strcmp(p, "fp64")) bit = OCC_TARGET_FP_FORMAT_FP64;
        else if (!strcmp(p, "fp128")) bit = OCC_TARGET_FP_FORMAT_FP128;
        else return 0;
        if (*mask & bit) return 0;
        *mask |= bit;
    }
    return *mask != 0u;
}

static int add_cpu_flags(const char* s, uint32_t* flags) {
    char copy[TARGET_V2_LINE_SIZE], *cursor;
    if (!s || strlen(s) >= sizeof(copy)) return 0;
    strcpy(copy, s); *flags = 0u; cursor = copy;
    while (cursor) {
        char* p;
        uint32_t bit;
        if (!next_csv_token(&cursor, &p)) return 0;
        if (!strcmp(p, "atomics")) bit = OCC_TARGET_CPU_FEATURE_ATOMICS;
        else if (!strcmp(p, "unaligned_access")) bit = OCC_TARGET_CPU_FEATURE_UNALIGNED_ACCESS;
        else if (!strcmp(p, "hardware_float")) bit = OCC_TARGET_CPU_FEATURE_HARDWARE_FLOAT;
        else if (!strcmp(p, "hardware_divide")) bit = OCC_TARGET_CPU_FEATURE_HARDWARE_DIVIDE;
        else if (!strcmp(p, "privilege_levels")) bit = OCC_TARGET_CPU_FEATURE_PRIVILEGE_LEVELS;
        else if (!strcmp(p, "vector")) bit = OCC_TARGET_CPU_FEATURE_VECTOR;
        else return 0;
        if (*flags & bit) return 0;
        *flags |= bit;
    }
    return *flags != 0u;
}

static int parse_bool(const char* src, uint8_t* out) {
    if (!src || !out) return 0;
    if (!strcmp(src, "true")) { *out = 1u; return 1; }
    if (!strcmp(src, "false")) { *out = 0u; return 1; }
    return 0;
}

static int valid_profile_key_id(const char* id) {
    size_t i, n;
    if (!id || !(n = strlen(id)) || n >= OCC_TARGET_OPERATION_ID_SIZE) return 0;
    for (i = 0u; i < n; ++i) {
        unsigned char ch = (unsigned char)id[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return 0;
    }
    return 1;
}

static int execution_resource_index(const OccTargetDevice* cpu, const char* id) {
    uint32_t i;
    for (i = 0u; i < cpu->execution_resource_count; ++i)
        if (strcmp(cpu->execution_resources[i].id, id) == 0) return (int)i;
    return -1;
}

static int add_execution_resource(OccTargetDevice* cpu, const char* key,
                                  const char* value) {
    const char* id = key + 9u;
    uint32_t capacity;
    if (!cpu || strncmp(key, "resource_", 9u) != 0 ||
        !valid_profile_key_id(id) || !read_u32(value, &capacity) ||
        capacity == 0u || capacity > OCC_TARGET_MAX_RESOURCE_CAPACITY ||
        cpu->execution_resource_count >= OCC_TARGET_MAX_EXECUTION_RESOURCES ||
        execution_resource_index(cpu, id) >= 0) return 0;
    strcpy(cpu->execution_resources[cpu->execution_resource_count].id, id);
    cpu->execution_resources[cpu->execution_resource_count].capacity_per_cycle = capacity;
    ++cpu->execution_resource_count;
    return 1;
}

static int add_opcode_cost(OccTargetDevice* cpu, const char* key, const char* value) {
    char copy[TARGET_V2_LINE_SIZE], *cursor, *latency_text, *ii_text, *alternatives_text;
    uint32_t opcode_id, latency, ii, i;
    size_t n;
    OccTargetOpcodeCost cost;
    if (!cpu || strncmp(key, "opcode_", 7u) != 0 ||
        !read_u32(key + 7u, &opcode_id) || opcode_id == 0u ||
        cpu->opcode_cost_count >= OCC_TARGET_MAX_OPCODE_COSTS ||
        !value || (n = strlen(value)) >= sizeof(copy)) return 0;
    for (i = 0u; i < cpu->opcode_cost_count; ++i)
        if (cpu->opcode_costs[i].opcode_id == opcode_id) return 0;
    memcpy(copy, value, n + 1u);
    cursor = copy;
    if (!next_csv_token(&cursor, &latency_text) || !cursor ||
        !next_csv_token(&cursor, &ii_text) || !cursor ||
        !next_csv_token(&cursor, &alternatives_text) || cursor ||
        !read_u32(latency_text, &latency) || latency == 0u ||
        latency > OCC_TARGET_MAX_OPCODE_CYCLES ||
        !read_u32(ii_text, &ii) || ii == 0u ||
        ii > OCC_TARGET_MAX_OPCODE_CYCLES) return 0;
    memset(&cost, 0, sizeof(cost));
    cost.opcode_id = opcode_id;
    cost.latency_cycles = latency;
    cost.initiation_interval_cycles = ii;
    cursor = alternatives_text;
    while (cursor) {
        char* group = cursor;
        char* bar = strchr(group, '|');
        char* plus;
        OccTargetResourceAlternative* alt;
        if (bar) { *bar = '\0'; cursor = bar + 1u; }
        else cursor = NULL;
        if (!*group || cost.alternative_count >= OCC_TARGET_MAX_OPCODE_ALTERNATIVES)
            return 0;
        alt = &cost.alternatives[cost.alternative_count];
        plus = group;
        while (plus) {
            char* item = plus;
            char* next = strchr(item, '+');
            int index;
            uint32_t j;
            if (next) { *next = '\0'; plus = next + 1u; }
            else plus = NULL;
            item = trim_ws(item);
            if (!valid_profile_key_id(item) ||
                alt->resource_count >= OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE ||
                (index = execution_resource_index(cpu, item)) < 0) return 0;
            for (j = 0u; j < alt->resource_count; ++j)
                if (alt->resource_indices[j] == (uint32_t)index) return 0;
            alt->resource_indices[alt->resource_count++] = (uint8_t)index;
        }
        if (alt->resource_count == 0u) return 0;
        /* Canonicalize resources within an atomic alternative by resource ID. */
        for (i = 1u; i < alt->resource_count; ++i) {
            uint32_t value_index = alt->resource_indices[i], j = i;
            while (j > 0u && strcmp(cpu->execution_resources[
                    alt->resource_indices[j - 1u]].id,
                    cpu->execution_resources[value_index].id) > 0) {
                alt->resource_indices[j] = alt->resource_indices[j - 1u];
                --j;
            }
            alt->resource_indices[j] = value_index;
        }
        ++cost.alternative_count;
    }
    if (cost.alternative_count == 0u) return 0;
    /* Canonicalize alternatives by their serialized resource-ID tuple. */
    for (i = 1u; i < cost.alternative_count; ++i) {
        OccTargetResourceAlternative value = cost.alternatives[i];
        uint32_t j = i;
        while (j > 0u) {
            const OccTargetResourceAlternative* prior = &cost.alternatives[j - 1u];
            uint32_t k, common = prior->resource_count < value.resource_count ?
                prior->resource_count : value.resource_count;
            int cmp = 0;
            for (k = 0u; k < common; ++k) {
                cmp = strcmp(cpu->execution_resources[prior->resource_indices[k]].id,
                    cpu->execution_resources[value.resource_indices[k]].id);
                if (cmp != 0) break;
            }
            if (cmp == 0 && prior->resource_count != value.resource_count)
                cmp = prior->resource_count < value.resource_count ? -1 : 1;
            if (cmp <= 0) break;
            cost.alternatives[j] = cost.alternatives[j - 1u];
            --j;
        }
        cost.alternatives[j] = value;
    }
    cpu->opcode_costs[cpu->opcode_cost_count++] = cost;
    return 1;
}

static int evidence_append_text(OccTargetProfile* profile, const char* value,
                                uint32_t max_length, uint32_t* out_offset) {
    size_t n;
    uint32_t next;
    if (!profile || !value || !out_offset || !(n = strlen(value)) ||
        n > max_length || n + 1u > UINT32_MAX ||
        profile->evidence_text_pool_size > OCC_TARGET_EVIDENCE_POOL_SIZE ||
        (uint32_t)(n + 1u) > OCC_TARGET_EVIDENCE_POOL_SIZE -
            profile->evidence_text_pool_size) return 0;
    next = profile->evidence_text_pool_size;
    memcpy(profile->evidence_text_pool + next, value, n + 1u);
    profile->evidence_text_pool_size = next + (uint32_t)n + 1u;
    *out_offset = next;
    return 1;
}

static int add_evidence_record(OccTargetProfile* profile,
                               const char* key, const char* value) {
    char copy[TARGET_V2_LINE_SIZE];
    char* fields[8];
    char* cursor;
    size_t n;
    uint32_t i, old_pool_size, opcode_id;
    OccTargetEvidenceRecord record;
    OccTargetEvidenceFactKind kind;
    if (!profile || !key || !value ||
        profile->evidence_record_count >= OCC_TARGET_MAX_EVIDENCE_RECORDS ||
        (n = strlen(value)) >= sizeof(copy) ||
        !read_string(value, copy, sizeof(copy))) return 0;

    memset(&record, 0, sizeof(record));
    if (!strcmp(key, "issue_width")) {
        kind = OCC_TARGET_EVIDENCE_ISSUE_WIDTH;
    } else if (!strncmp(key, "resource_", 9u)) {
        const char* suffix = strstr(key + 9u, "_capacity");
        char resource_id[OCC_TARGET_OPERATION_ID_SIZE];
        size_t id_length;
        if (!suffix || suffix[9] != '\0') return 0;
        id_length = (size_t)(suffix - (key + 9u));
        if (id_length == 0u || id_length >= sizeof(resource_id)) return 0;
        memcpy(resource_id, key + 9u, id_length);
        resource_id[id_length] = '\0';
        if (!valid_profile_key_id(resource_id)) return 0;
        kind = OCC_TARGET_EVIDENCE_EXECUTION_RESOURCE_CAPACITY;
    } else if (!strncmp(key, "opcode_", 7u)) {
        const char* id_start = key + 7u;
        const char* p = id_start;
        char id_text[16];
        size_t id_length;
        while (*p >= '0' && *p <= '9') ++p;
        id_length = (size_t)(p - id_start);
        if (id_length == 0u || id_length >= sizeof(id_text)) return 0;
        memcpy(id_text, id_start, id_length);
        id_text[id_length] = '\0';
        if (!read_u32(id_text, &opcode_id) || opcode_id == 0u) return 0;
        if (!strcmp(p, "_latency"))
            kind = OCC_TARGET_EVIDENCE_OPCODE_LATENCY;
        else if (!strcmp(p, "_initiation_interval"))
            kind = OCC_TARGET_EVIDENCE_OPCODE_INITIATION_INTERVAL;
        else if (!strcmp(p, "_eligibility"))
            kind = OCC_TARGET_EVIDENCE_OPCODE_ELIGIBILITY;
        else return 0;
        {
            char canonical[32];
            int written = snprintf(canonical, sizeof(canonical), "%u", opcode_id);
            if (written <= 0 || (size_t)written != id_length ||
                memcmp(canonical, id_start, id_length) != 0) return 0;
        }
    } else {
        return 0;
    }
    cursor = copy;
    for (i = 0u; i < 8u; ++i) {
        char* separator;
        if (!cursor || !*cursor) return 0;
        fields[i] = cursor;
        separator = strchr(cursor, '|');
        if (i < 7u) {
            if (!separator) return 0;
            *separator = '\0';
            cursor = separator + 1u;
        } else if (separator) {
            return 0;
        }
        if (!*fields[i]) return 0;
    }
    if (strcmp(fields[0], "vendor_published") == 0)
        record.source_class = OCC_TARGET_EVIDENCE_SOURCE_VENDOR_PUBLISHED;
    else if (strcmp(fields[0], "independently_measured") == 0)
        record.source_class = OCC_TARGET_EVIDENCE_SOURCE_INDEPENDENTLY_MEASURED;
    else return 0;
    if (!strcmp(fields[1], "-") || !strcmp(fields[2], "-") ||
        !strcmp(fields[3], "-") || !strcmp(fields[4], "-") ||
        !strcmp(fields[5], "-") || !strcmp(fields[6], "-") ||
        strchr(fields[1], '|') || strchr(fields[2], '|') ||
        strchr(fields[3], '|') || strchr(fields[4], '|') ||
        strchr(fields[5], '|') || strchr(fields[6], '|') ||
        strchr(fields[7], '|')) return 0;

    old_pool_size = profile->evidence_text_pool_size;
    record.fact_kind = kind;
    if (!evidence_append_text(profile, key, 95u, &record.fact_key_offset) ||
        !evidence_append_text(profile, fields[1], 96u, &record.document_offset) ||
        !evidence_append_text(profile, fields[2], 32u, &record.revision_offset) ||
        !evidence_append_text(profile, fields[3], 96u, &record.locator_offset) ||
        !evidence_append_text(profile, fields[4], 128u, &record.metric_definition_offset) ||
        !evidence_append_text(profile, fields[5], 32u, &record.units_offset) ||
        !evidence_append_text(profile, fields[6], 64u, &record.execution_domain_offset) ||
        !evidence_append_text(profile, fields[7], 96u, &record.caveats_offset)) {
        profile->evidence_text_pool_size = old_pool_size;
        return 0;
    }
    profile->evidence_records[profile->evidence_record_count++] = record;
    return 1;
}

static int occ_target_profile_parse_stream(FILE* file, OccTargetProfile* profile,
                            char* error, size_t error_size) {
    char line[TARGET_V2_LINE_SIZE], section[32]="";
    char seen[TARGET_V2_SEEN_MAX][TARGET_V2_SEEN_SIZE];
    size_t seen_count=0u;
    unsigned long line_no=0u;
    uint32_t required_target=0u, required_cpu=0u, sections_seen=0u;
    uint8_t scheduling_fields_seen=0u;
    int ok=1;

    enum { T_SCHEMA=1u<<0,T_ID=1u<<1,T_KIND=1u<<2,T_OS=1u<<3,T_RUNTIME=1u<<4,
           T_PACKAGE=1u<<5,T_ABI=1u<<6,T_BINARY=1u<<7,T_ENTRY=1u<<8,T_STACK=1u<<9,T_SCHEMA_MINOR=1u<<10,
           C_ID=1u<<0,C_KIND=1u<<1,C_ARCH=1u<<2,C_ISA=1u<<3,C_WORD=1u<<4,
           C_ADDR=1u<<5,C_ENDIAN=1u<<6,C_GPR=1u<<7,C_ATOMIC=1u<<8,C_FP=1u<<9,
           C_FLAGS=1u<<10,C_EXT=1u<<11 };

    if (error && error_size) error[0]='\0';
    if (!file || !profile) { fail(error,error_size,"Target stream or profile is null."); return 0; }
    memset(profile,0,sizeof(*profile));
    profile->schema_major=OCC_TARGET_PROFILE_SCHEMA_MAJOR;
    profile->schema_minor=0u; /* Omitted minor preserves the original 2.0 descriptor contract. */
    profile->profile_kind=OCC_TARGET_PROFILE_FAMILY;
    profile->stack_alignment_bytes=16u;
    profile->device_count=1u;
    profile->devices[0].kind=OCC_TARGET_DEVICE_CPU;
    profile->devices[0].endian=OCC_TARGET_ENDIAN_UNSPECIFIED;

    while (fgets(line,sizeof(line),file)) {
        char* text;
        char* eq;
        char path_key[TARGET_V2_SEEN_SIZE];
        line_no++;
        if (!strchr(line,'\n') && !feof(file)) { fail(error,error_size,"Line %lu exceeds %u bytes.",line_no,TARGET_V2_LINE_SIZE-1u); ok=0; break; }
        remove_comment(line);
        text=trim_ws(line);
        if (!*text) continue;
        if (*text=='[') {
            char* close=strchr(text,']');
            if (!close || close[1]!='\0') { fail(error,error_size,"Invalid section at line %lu.",line_no); ok=0; break; }
            *close='\0';
            uint32_t section_bit;
            if (!strcmp(text+1,"target_info")) section_bit=1u;
            else if (!strcmp(text+1,"cpu")) section_bit=2u;
            else if (!strcmp(text+1,"scheduling_evidence")) section_bit=4u;
            else if (!strcmp(text+1,"resources")) section_bit=8u;
            else if (!strcmp(text+1,"scheduling")) section_bit=16u;
            else { fail(error,error_size,"Unknown section at line %lu.",line_no); ok=0; break; }
            if (sections_seen & section_bit) {
                fail(error,error_size,"Duplicate section at line %lu.",line_no); ok=0; break;
            }
            sections_seen |= section_bit;
            strcpy(section,text+1);
            continue;
        }
        eq=strchr(text,'=');
        if (!eq || !*section) { fail(error,error_size,"Expected key = value at line %lu.",line_no); ok=0; break; }
        *eq='\0';
        {
            char* key=trim_ws(text);
            char* value=trim_ws(eq+1);
            size_t i;
            {
                int key_len;
                if (!*key || !*value) { fail(error,error_size,"Empty key/value at line %lu.",line_no); ok=0; break; }
                key_len = snprintf(path_key,sizeof(path_key),"%s.%s",section,key);
                if (key_len < 0 || (size_t)key_len >= sizeof(path_key)) {
                    fail(error,error_size,"Target key is too long at line %lu.",line_no); ok=0; break;
                }
            }
            for(i=0;i<seen_count;i++) if(!strcmp(seen[i],path_key)) { fail(error,error_size,"Duplicate key %s at line %lu.",path_key,line_no); ok=0; break; }
            if(!ok) break;
            if(seen_count>=TARGET_V2_SEEN_MAX) { fail(error,error_size,"Too many Target keys."); ok=0; break; }
            strcpy(seen[seen_count++],path_key);

            if(!strcmp(section,"target_info")) {
                char value_string[OCC_TARGET_NAME_SIZE];
                uint32_t number;
                if(!strcmp(key,"schema_major")) { if(!read_u32(value,&profile->schema_major)) ok=0; else required_target|=T_SCHEMA; }
                else if(!strcmp(key,"schema_minor")) { if(!read_u32(value,&profile->schema_minor)) ok=0; else required_target|=T_SCHEMA_MINOR; }
                else if(!strcmp(key,"profile_id")) { if(!read_string(value,profile->profile_id,sizeof(profile->profile_id))) ok=0; else required_target|=T_ID; }
                else if(!strcmp(key,"profile_kind")) { if(!read_string(value,value_string,sizeof(value_string))) ok=0; else if(!strcmp(value_string,"family")) profile->profile_kind=OCC_TARGET_PROFILE_FAMILY; else if(!strcmp(value_string,"exact_machine")) profile->profile_kind=OCC_TARGET_PROFILE_EXACT_MACHINE; else if(!strcmp(value_string,"cpu_implementation")) profile->profile_kind=OCC_TARGET_PROFILE_CPU_IMPLEMENTATION; else ok=0; required_target|=T_KIND; }
                else if(!strcmp(key,"os")) { if(!read_string(value,profile->os,sizeof(profile->os))) ok=0; else required_target|=T_OS; }
                else if(!strcmp(key,"runtime")) { if(!read_string(value,profile->runtime,sizeof(profile->runtime))) ok=0; else required_target|=T_RUNTIME; }
                else if(!strcmp(key,"package_format")) { if(!read_string(value,profile->package_format,sizeof(profile->package_format))) ok=0; else required_target|=T_PACKAGE; }
                else if(!strcmp(key,"abi")) { if(!read_string(value,profile->abi,sizeof(profile->abi))) ok=0; else required_target|=T_ABI; }
                else if(!strcmp(key,"binary_format")) { if(!read_string(value,profile->binary_format,sizeof(profile->binary_format))) ok=0; else required_target|=T_BINARY; }
                else if(!strcmp(key,"entry_point")) { if(!read_string(value,profile->entry_point,sizeof(profile->entry_point))) ok=0; else required_target|=T_ENTRY; }
                else if(!strcmp(key,"stack_alignment_bytes")) { if(!read_u32(value,&number)) ok=0; else { profile->stack_alignment_bytes=number; required_target|=T_STACK; } }
                else if(!strcmp(key,"page_size_bytes")) { if(!read_u32(value,&profile->page_size_bytes)) ok=0; }
                else ok=0;
            } else if (!strcmp(section,"scheduling_evidence")) {
                if (!add_evidence_record(profile, key, value)) ok = 0;
            } else if (!strcmp(section,"resources")) {
                if (strncmp(key, "resource_", 9u) != 0 ||
                    !add_execution_resource(&profile->devices[0], key, value)) ok = 0;
            } else if (!strcmp(section,"scheduling")) {
                if (strncmp(key, "opcode_", 7u) != 0 ||
                    !add_opcode_cost(&profile->devices[0], key, value)) ok = 0;
            } else {
                OccTargetDevice* cpu=&profile->devices[0];
                char str[OCC_TARGET_NAME_SIZE];
                if(!strcmp(key,"id")) { if(!read_string(value,cpu->id,sizeof(cpu->id))) ok=0; else required_cpu|=C_ID; }
                else if(!strcmp(key,"kind")) { if(!read_string(value,str,sizeof(str)) || !parse_device_kind(str,&cpu->kind) || cpu->kind!=OCC_TARGET_DEVICE_CPU) ok=0; else required_cpu|=C_KIND; }
                else if(!strcmp(key,"vendor")) { if(!read_string(value,cpu->vendor,sizeof(cpu->vendor))) ok=0; }
                else if(!strcmp(key,"model")) { if(!read_string(value,cpu->model,sizeof(cpu->model))) ok=0; }
                else if(!strcmp(key,"architecture")) { if(!read_string(value,cpu->architecture,sizeof(cpu->architecture))) ok=0; else required_cpu|=C_ARCH; }
                else if(!strcmp(key,"revision")) { if(!read_string(value,cpu->revision,sizeof(cpu->revision))) ok=0; }
                else if(!strcmp(key,"isa_profile")) { if(!read_string(value,cpu->isa_profile,sizeof(cpu->isa_profile))) ok=0; else required_cpu|=C_ISA; }
                else if(!strcmp(key,"core_count")) { if(!read_u32(value,&cpu->core_count)) ok=0; }
                else if(!strcmp(key,"execution_unit_count")) { if(!read_u32(value,&cpu->execution_unit_count)) ok=0; }
                else if(!strcmp(key,"issue_width")) { if(!read_u32(value,&cpu->issue_width) || cpu->issue_width == 0u || cpu->issue_width > OCC_TARGET_MAX_ISSUE_WIDTH) ok=0; else scheduling_fields_seen=1u; }
                else if(!strcmp(key,"scheduling_complete")) { if(!parse_bool(value,&cpu->scheduling_complete)) ok=0; else scheduling_fields_seen=1u; }
                else if(!strcmp(key,"word_size_bits")) { if(!read_u32(value,&cpu->word_size_bits)) ok=0; else required_cpu|=C_WORD; }
                else if(!strcmp(key,"address_size_bits")) { if(!read_u32(value,&cpu->address_size_bits)) ok=0; else required_cpu|=C_ADDR; }
                else if(!strcmp(key,"endian")) { if(!read_string(value,str,sizeof(str))) ok=0; else if(!strcmp(str,"little")) cpu->endian=OCC_TARGET_ENDIAN_LITTLE; else if(!strcmp(str,"big")) cpu->endian=OCC_TARGET_ENDIAN_BIG; else ok=0; if(ok) required_cpu|=C_ENDIAN; }
                else if(!strcmp(key,"general_register_count")) { if(!read_u32(value,&cpu->general_register_count)) ok=0; else required_cpu|=C_GPR; }
                else if(!strcmp(key,"vector_register_count")) { if(!read_u32(value,&cpu->vector_register_count)) ok=0; }
                else if(!strcmp(key,"predicate_register_count")) { if(!read_u32(value,&cpu->predicate_register_count)) ok=0; }
                else if(!strcmp(key,"vector_width_bits")) { if(!read_u32(value,&cpu->vector_width_bits)) ok=0; }
                else if(!strcmp(key,"atomic_widths")) { if(!add_atomic_widths(value,&cpu->atomic_width_mask)) ok=0; else required_cpu|=C_ATOMIC; }
                else if(!strcmp(key,"fp_formats")) { if(!add_fp_formats(value,&cpu->fp_format_mask)) ok=0; else required_cpu|=C_FP; }
                else if(!strcmp(key,"features")) { if(!add_cpu_flags(value,&cpu->cpu_feature_flags)) ok=0; else required_cpu|=C_FLAGS; }
                else if(!strcmp(key,"isa_extensions")) { if(!read_list(value,cpu->isa_extensions,&cpu->isa_extension_count,OCC_TARGET_MAX_ISA_EXTENSIONS)) ok=0; else required_cpu|=C_EXT; }
                else ok=0;
            }
            if(!ok) { fail(error,error_size,"Invalid or unknown key/value '%s' at line %lu.",key,line_no); break; }
        }
    }
    if(ferror(file)) { fail(error,error_size,"Error reading Target v2 file."); ok=0; }
    if (ok && profile->profile_kind == OCC_TARGET_PROFILE_FAMILY &&
        (required_target & (T_SCHEMA|T_ID|T_KIND|T_OS|T_RUNTIME|T_PACKAGE|T_ABI|T_BINARY|T_ENTRY|T_STACK)) !=
        (T_SCHEMA|T_ID|T_KIND|T_OS|T_RUNTIME|T_PACKAGE|T_ABI|T_BINARY|T_ENTRY|T_STACK)) {
        fail(error,error_size,"Family Target Profile is missing required platform fields."); ok=0;
    }
    if (ok && profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
        ((required_target & (T_SCHEMA|T_ID|T_KIND)) != (T_SCHEMA|T_ID|T_KIND) ||
         ((required_target & (T_OS|T_RUNTIME|T_PACKAGE|T_ABI|T_BINARY|T_ENTRY|T_STACK)) != 0u ||
         profile->page_size_bytes != 0u)) {
        fail(error,error_size,"CPU implementation profile requires only schema, identity and profile kind; platform fields belong to a family profile."); ok=0;
    }
    if (ok && profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
        (required_target & (T_SCHEMA|T_ID|T_KIND)) != (T_SCHEMA|T_ID|T_KIND)) {
        fail(error,error_size,"Target Profile is missing schema or identity fields."); ok=0;
    }
    if(ok && required_cpu != (C_ID|C_KIND|C_ARCH|C_ISA|C_WORD|C_ADDR|C_ENDIAN|C_GPR|C_ATOMIC|C_FP|C_FLAGS|C_EXT)) {
        fail(error,error_size,"Target Profile is missing required CPU capability fields."); ok=0;
    }
    if (ok && profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
        (!profile->devices[0].vendor[0] || !profile->devices[0].model[0])) {
        fail(error,error_size,"CPU implementation profile requires explicit CPU vendor and model identity."); ok=0;
    }
    if (ok && profile->schema_minor == 2u) {
        if (profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
            !(sections_seen & 4u) || !(sections_seen & 8u) ||
            !(sections_seen & 16u) ||
            profile->devices[0].issue_width == 0u ||
            profile->devices[0].scheduling_complete != 1u ||
            profile->devices[0].execution_resource_count == 0u ||
            profile->devices[0].opcode_cost_count == 0u) {
            fail(error,error_size,"Target Profile 2.2 requires a CPU implementation profile with [resources], [scheduling], and [scheduling_evidence].");
            ok=0;
        }
    } else if (ok && ((sections_seen & (4u | 8u | 16u)) || scheduling_fields_seen)) {
        fail(error,error_size,"[resources], [scheduling] and [scheduling_evidence] are only valid for CPU implementation schema 2.2.");
        ok=0;
    }
    if(ok && profile->profile_kind == OCC_TARGET_PROFILE_EXACT_MACHINE) {
        fail(error,error_size,"The initial Target v2 parser does not load physically bound exact_machine profiles.");
        ok=0;
    }
    if(ok) {
        if(profile->schema_major != OCC_TARGET_PROFILE_SCHEMA_MAJOR ||
           profile->schema_minor > OCC_TARGET_PROFILE_SCHEMA_MINOR ||
           (profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION && profile->schema_minor != 0u && profile->schema_minor != 2u) ||
           (profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION && profile->schema_minor != 0u)) {
            fail(error,error_size,"Unsupported Target schema version."); ok=0;
        }
        else if(occ_target_profile_validate(profile,error,error_size)!=OCC_TARGET_PROFILE_OK) ok=0;
    }
    return ok;
}

int occ_target_profile_load(const char* path, OccTargetProfile* profile,
                            char* error, size_t error_size) {
    FILE* file;
    int ok;
    if (error && error_size) error[0] = '\0';
    if (!path || !profile) {
        fail(error, error_size, "Target path or profile is null.");
        return 0;
    }
    file = fopen(path, "r");
    if (!file) {
        fail(error, error_size, "Could not open Target v2 file.");
        return 0;
    }
    ok = occ_target_profile_parse_stream(file, profile, error, error_size);
    if (fclose(file) != 0 && ok) {
        fail(error, error_size, "Error closing Target v2 file.");
        ok = 0;
    }
    return ok;
}

int occ_target_profile_parse_text(const uint8_t* text, size_t text_length,
                                  OccTargetProfile* profile,
                                  char* error, size_t error_size) {
    FILE* file;
    size_t i;
    int ok;
    if (error && error_size) error[0] = '\0';
    if (!text || !profile || text_length == 0u ||
        text_length > TARGET_V2_TEXT_MAX_SIZE) {
        fail(error, error_size, "Target v2 text is null, empty or exceeds 1 MiB.");
        return 0;
    }
    for (i = 0u; i < text_length; ++i) {
        uint8_t ch = text[i];
        if (ch == 0u || (ch < 0x20u && ch != '\n' && ch != '\r' && ch != '\t') ||
            ch > 0x7eu) {
            fail(error, error_size, "Target v2 text contains unsupported bytes.");
            return 0;
        }
    }
    file = tmpfile();
    if (!file) {
        fail(error, error_size, "Could not create a temporary stream for Target v2 parsing.");
        return 0;
    }
    if (fwrite(text, 1u, text_length, file) != text_length ||
        fflush(file) != 0 || fseek(file, 0L, SEEK_SET) != 0) {
        fail(error, error_size, "Could not stage Target v2 text for parsing.");
        fclose(file);
        return 0;
    }
    ok = occ_target_profile_parse_stream(file, profile, error, error_size);
    if (fclose(file) != 0 && ok) {
        fail(error, error_size, "Could not close Target v2 temporary stream.");
        ok = 0;
    }
    return ok;
}
