#include "o4_profile_builder.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define O4_BUILDER_LINE_LIMIT 2048u

static void set_error(char* out, size_t cap, const char* message) {
    if (out && cap) (void)snprintf(out, cap, "%s", message ? message : "");
}

static int append(char* out, size_t cap, size_t* used, const char* text, size_t n) {
    if (!out || !used || !text || *used >= cap || n > cap - *used - 1u) return 0;
    memcpy(out + *used, text, n);
    *used += n;
    out[*used] = '\0';
    return 1;
}

static int append_cstr(char* out, size_t cap, size_t* used, const char* text) {
    return text && append(out, cap, used, text, strlen(text));
}

static int safe_atom(const char* text, size_t max_length, int allow_pipe) {
    size_t i, n;
    if (!text || !(n = strlen(text)) || n >= max_length) return 0;
    for (i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 0x20u || ch > 0x7eu || ch == '"' || ch == '\\' ||
            (!allow_pipe && (ch == '|' || ch == '+'))) return 0;
    }
    return 1;
}

static int valid_key(const char* key) {
    size_t i, n;
    if (!key || !(n = strlen(key)) || n >= OCC_O4_PROFILE_KEY_SIZE) return 0;
    for (i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)key[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}

static int append_number(char* out, size_t cap, size_t* used, const char* key, uint32_t value) {
    char line[96];
    int n = snprintf(line, sizeof(line), "%s = %u\n", key, value);
    return n > 0 && (size_t)n < sizeof(line) && append(out, cap, used, line, (size_t)n);
}

int occ_o4_profile_build_text(const char* identity_text, size_t identity_length,
    const OccO4ProfileBuildInput* input, char** output_text, size_t* output_length,
    char* error_message, size_t error_message_size) {
    char* output;
    size_t cap, used = 0u, offset = 0u, i;
    int in_cpu = 0, in_target_info = 0, saw_target_info = 0, saw_cpu = 0;
    int schema_minor_replaced = 0, cpu_fields_inserted = 0;

    if (error_message && error_message_size) error_message[0] = '\0';
    if (!identity_text || !identity_length || identity_length > OCC_O4_PROFILE_TEXT_LIMIT ||
        !input || !output_text || !output_length ||
        input->issue_width == 0u || input->issue_width > 64u ||
        !input->resources || input->resource_count == 0u ||
        input->resource_count > OCC_O4_PROFILE_MAX_RESOURCES ||
        !input->opcodes || input->opcode_count == 0u ||
        input->opcode_count > OCC_O4_PROFILE_MAX_OPCODES ||
        !input->evidence || input->evidence_count == 0u ||
        input->evidence_count > OCC_O4_PROFILE_MAX_EVIDENCE ||
        input->evidence_count != 1u + input->resource_count + (3u * input->opcode_count)) {
        set_error(error_message, error_message_size, "Invalid O4 profile builder input.");
        return 0;
    }
    cap = OCC_O4_PROFILE_TEXT_LIMIT + 1u;
    output = (char*)malloc(cap);
    if (!output) { set_error(error_message, error_message_size, "Out of memory."); return 0; }
    output[0] = '\0';

    while (offset < identity_length) {
        size_t end = offset, n;
        char line[O4_BUILDER_LINE_LIMIT + 1u];
        while (end < identity_length && identity_text[end] != '\n') ++end;
        n = end - offset;
        if (n >= O4_BUILDER_LINE_LIMIT) {
            set_error(error_message, error_message_size, "Identity profile line exceeds builder limit.");
            free(output); return 0;
        }
        memcpy(line, identity_text + offset, n);
        line[n] = '\0';
        if (end < identity_length) ++end;

        {
            char* p = line;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p == '[') {
                if (in_cpu && !cpu_fields_inserted) {
                    if (!append_number(output, cap, &used, "issue_width", input->issue_width) ||
                        !append_cstr(output, cap, &used, "scheduling_complete = true\n")) {
                        set_error(error_message, error_message_size, "Output capacity exceeded.");
                        free(output); return 0;
                    }
                    cpu_fields_inserted = 1;
                }
                in_cpu = strcmp(p, "[cpu]") == 0;
                in_target_info = strcmp(p, "[target_info]") == 0;
                if (in_target_info) saw_target_info = 1;
                if (in_cpu) saw_cpu = 1;
            }
            if (in_target_info && !strncmp(p, "schema_minor", 12u) &&
                (p[12] == '=' || p[12] == ' ' || p[12] == '\\t')) {
                char* eq = strchr(p, '=');
                if (eq && !schema_minor_replaced) {
                    char replacement[64];
                    int count = snprintf(replacement, sizeof(replacement), "schema_minor = 2");
                    if (count < 0 || (size_t)count >= sizeof(replacement) ||
                        !append(output, cap, &used, replacement, (size_t)count) ||
                        (end > offset + n && !append_cstr(output, cap, &used, "\n"))) {
                        set_error(error_message, error_message_size, "Could not rewrite schema version.");
                        free(output); return 0;
                    }
                    schema_minor_replaced = 1;
                    offset = end;
                    continue;
                }
            }
        }
        if (!append(output, cap, &used, line, n) ||
            (end > offset + n && !append_cstr(output, cap, &used, "\n"))) {
            set_error(error_message, error_message_size, "Output capacity exceeded.");
            free(output); return 0;
        }
        offset = end;
    }
    if (in_cpu && !cpu_fields_inserted) {
        if (!append_number(output, cap, &used, "issue_width", input->issue_width) ||
            !append_cstr(output, cap, &used, "scheduling_complete = true\n")) {
            set_error(error_message, error_message_size, "Output capacity exceeded.");
            free(output); return 0;
        }
        cpu_fields_inserted = 1;
    }
    if (!saw_target_info || !saw_cpu || !schema_minor_replaced || !cpu_fields_inserted) {
        set_error(error_message, error_message_size, "Input must be a schema 2.0 CPU identity descriptor.");
        free(output); return 0;
    }

    if (!append_cstr(output, cap, &used, "\n[resources]\n")) goto output_failure;
    for (i = 0; i < input->resource_count; ++i) {
        char line[128]; int n;
        if (!safe_atom(input->resources[i].id, OCC_O4_PROFILE_ID_SIZE, 0) ||
            input->resources[i].capacity_per_cycle == 0u ||
            input->resources[i].capacity_per_cycle > 64u) goto input_failure;
        n = snprintf(line, sizeof(line), "resource_%s = %u\n",
            input->resources[i].id, input->resources[i].capacity_per_cycle);
        if (n < 0 || (size_t)n >= sizeof(line) ||
            !append(output, cap, &used, line, (size_t)n)) goto output_failure;
    }

    if (!append_cstr(output, cap, &used, "\n[scheduling]\n")) goto output_failure;
    for (i = 0; i < input->opcode_count; ++i) {
        char line[OCC_O4_PROFILE_VALUE_SIZE + 96u]; int n;
        const OccO4ProfileOpcodeInput* op = &input->opcodes[i];
        if (!op->opcode_id || !op->latency_cycles || !op->initiation_interval_cycles ||
            op->latency_cycles > 1000000u || op->initiation_interval_cycles > 1000000u ||
            !safe_atom(op->alternatives, sizeof(op->alternatives), 1)) goto input_failure;
        n = snprintf(line, sizeof(line), "opcode_%u = %u,%u,%s\n",
            op->opcode_id, op->latency_cycles, op->initiation_interval_cycles, op->alternatives);
        if (n < 0 || (size_t)n >= sizeof(line) ||
            !append(output, cap, &used, line, (size_t)n)) goto output_failure;
    }

    if (!append_cstr(output, cap, &used, "\n[scheduling_evidence]\n")) goto output_failure;
    for (i = 0; i < input->evidence_count; ++i) {
        char line[OCC_O4_PROFILE_KEY_SIZE + OCC_O4_PROFILE_VALUE_SIZE + 8u]; int n;
        const OccO4ProfileEvidenceInput* ev = &input->evidence[i];
        if (!valid_key(ev->key) || !safe_atom(ev->value, sizeof(ev->value), 1)) goto input_failure;
        n = snprintf(line, sizeof(line), "%s = \"%s\"\n", ev->key, ev->value);
        if (n < 0 || (size_t)n >= sizeof(line) ||
            !append(output, cap, &used, line, (size_t)n)) goto output_failure;
    }

    *output_text = output;
    *output_length = used;
    return 1;

input_failure:
    set_error(error_message, error_message_size, "Input contains an unsafe or out-of-range profile field.");
    free(output);
    return 0;
output_failure:
    set_error(error_message, error_message_size, "Generated profile exceeds the 1 MiB output limit.");
    free(output);
    return 0;
}

static int atomic_write(const char* path, const char* bytes, size_t length) {
    char temporary[4096];
    FILE* file;
    int n, ok;
    n = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof(temporary)) return 0;
    file = fopen(temporary, "wb");
    if (!file) return 0;
    ok = fwrite(bytes, 1u, length, file) == length && fflush(file) == 0;
    if (fclose(file) != 0) ok = 0;
    if (!ok) { remove(temporary); return 0; }
#ifdef _WIN32
    if (!MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        remove(temporary); return 0;
    }
#else
    if (rename(temporary, path) != 0) { remove(temporary); return 0; }
#endif
    return 1;
}

int occ_o4_profile_write(const char* identity_path, const char* output_path,
    const OccO4ProfileBuildInput* input, char* error_message, size_t error_message_size) {
    FILE* file;
    long length;
    char* identity;
    char* generated = NULL;
    size_t generated_length = 0u;
    int ok;
    if (error_message && error_message_size) error_message[0] = '\0';
    if (!identity_path || !output_path || !input || strcmp(identity_path, output_path) == 0) {
        set_error(error_message, error_message_size, "Profile paths or input are null.");
        return 0;
    }
    file = fopen(identity_path, "rb");
    if (!file) { set_error(error_message, error_message_size, "Could not open identity profile."); return 0; }
    if (fseek(file, 0L, SEEK_END) != 0 || (length = ftell(file)) <= 0 ||
        (unsigned long)length > OCC_O4_PROFILE_TEXT_LIMIT || fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file); set_error(error_message, error_message_size, "Identity profile size is invalid."); return 0;
    }
    identity = (char*)malloc((size_t)length);
    if (!identity) { fclose(file); set_error(error_message, error_message_size, "Out of memory."); return 0; }
    ok = fread(identity, 1u, (size_t)length, file) == (size_t)length;
    if (fclose(file) != 0) ok = 0;
    if (!ok) { free(identity); set_error(error_message, error_message_size, "Could not read identity profile."); return 0; }
    ok = occ_o4_profile_build_text(identity, (size_t)length, input, &generated,
        &generated_length, error_message, error_message_size);
    free(identity);
    if (!ok) return 0;
    ok = atomic_write(output_path, generated, generated_length);
    free(generated);
    if (!ok) set_error(error_message, error_message_size, "Atomic profile write failed.");
    return ok;
}

void occ_o4_profile_free_text(char* text) { free(text); }
