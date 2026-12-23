#include "target_profile.h"

#include <stdio.h>
#include <string.h>

static void set_error(char* out, size_t size, const char* message) {
    if (out && size) {
        (void)snprintf(out, size, "%s", message);
    }
}

static int valid_id(const char* id, size_t capacity) {
    return id && capacity > 1u && id[0] != '\0' &&
        memchr(id, '\0', capacity) != NULL &&
        strcmp(id, "TODO") != 0;
}

static int device_index(const OccTargetProfile* profile, const char* id) {
    uint32_t i;
    for (i = 0u; i < profile->device_count; ++i) {
        if (strcmp(profile->devices[i].id, id) == 0) return (int)i;
    }
    return -1;
}

static int memory_index(const OccTargetProfile* profile, const char* id) {
    uint32_t i;
    for (i = 0u; i < profile->memory_count; ++i) {
        if (strcmp(profile->memories[i].id, id) == 0) return (int)i;
    }
    return -1;
}

static int duplicate_device_id(const OccTargetProfile* profile, uint32_t at) {
    uint32_t i;
    for (i = 0u; i < at; ++i) {
        if (strcmp(profile->devices[i].id, profile->devices[at].id) == 0) return 1;
    }
    return 0;
}

static int duplicate_memory_id(const OccTargetProfile* profile, uint32_t at) {
    uint32_t i;
    for (i = 0u; i < at; ++i) {
        if (strcmp(profile->memories[i].id, profile->memories[at].id) == 0) return 1;
    }
    return 0;
}

static int execution_resource_index(const OccTargetDevice* device, const char* id) {
    uint32_t i;
    for (i = 0u; i < device->execution_resource_count; ++i)
        if (strcmp(device->execution_resources[i].id, id) == 0) return (int)i;
    return -1;
}

static int compare_resource_alternatives(const OccTargetDevice* device,
                                        const OccTargetResourceAlternative* a,
                                        const OccTargetResourceAlternative* b) {
    uint32_t i, common = a->resource_count < b->resource_count ?
        a->resource_count : b->resource_count;
    for (i = 0u; i < common; ++i) {
        int cmp = strcmp(device->execution_resources[a->resource_indices[i]].id,
            device->execution_resources[b->resource_indices[i]].id);
        if (cmp != 0) return cmp;
    }
    if (a->resource_count == b->resource_count) return 0;
    return a->resource_count < b->resource_count ? -1 : 1;
}

static int duplicate_opcode_cost(const OccTargetDevice* device, uint32_t at) {
    uint32_t i;
    for (i = 0u; i < at; ++i)
        if (device->opcode_costs[i].opcode_id == device->opcode_costs[at].opcode_id) return 1;
    return 0;
}

static int duplicate_link_id(const OccTargetProfile* profile, uint32_t at) {
    uint32_t i;
    for (i = 0u; i < at; ++i) {
        if (strcmp(profile->interconnects[i].id, profile->interconnects[at].id) == 0) return 1;
    }
    return 0;
}


static const char* evidence_text_at(const OccTargetProfile* profile, uint32_t offset) {
    const char* value;
    if (!profile || offset >= profile->evidence_text_pool_size ||
        profile->evidence_text_pool_size > OCC_TARGET_EVIDENCE_POOL_SIZE)
        return NULL;
    value = profile->evidence_text_pool + offset;
    if (!memchr(value, '\0', profile->evidence_text_pool_size - offset) || !value[0])
        return NULL;
    return value;
}

static int evidence_text_valid(const OccTargetProfile* profile, uint32_t offset,
                               size_t max_length) {
    const char* value = evidence_text_at(profile, offset);
    size_t i, n;
    if (!value || !(n = strlen(value)) || n > max_length) return 0;
    for (i = 0u; i < n; ++i) {
        unsigned char ch = (unsigned char)value[i];
        if (ch < 0x20u || ch > 0x7eu || ch == '|') return 0;
    }
    return 1;
}

static int evidence_reference_text_valid(const OccTargetProfile* profile,
                                              uint32_t offset,
                                              size_t max_length) {
    const char* value = evidence_text_at(profile, offset);
    return evidence_text_valid(profile, offset, max_length) &&
        strcmp(value, "-") != 0 && strcmp(value, "TODO") != 0 &&
        strcmp(value, "unknown") != 0;
}

static int evidence_key_count(const OccTargetProfile* profile,
                              const char* key,
                              OccTargetEvidenceFactKind kind) {
    uint32_t i;
    int count = 0;
    for (i = 0u; i < profile->evidence_record_count; ++i) {
        const OccTargetEvidenceRecord* record = &profile->evidence_records[i];
        const char* actual = evidence_text_at(profile, record->fact_key_offset);
        if (actual && strcmp(actual, key) == 0 && record->fact_kind == kind)
            ++count;
    }
    return count;
}

static int evidence_records_validate(const OccTargetProfile* profile,
                                     char* error, size_t error_size) {
    const OccTargetDevice* cpu;
    uint32_t i;
    char key[OCC_TARGET_OPERATION_ID_SIZE + 48u];
    int written;
    if (!profile || profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        profile->device_count != 1u) {
        set_error(error, error_size, "Scheduling evidence is only valid for one-CPU implementation profiles.");
        return 0;
    }
    cpu = &profile->devices[0];
    if (profile->evidence_text_pool_size > OCC_TARGET_EVIDENCE_POOL_SIZE ||
        profile->evidence_record_count > OCC_TARGET_MAX_EVIDENCE_RECORDS ||
        profile->evidence_record_count != 1u + cpu->execution_resource_count +
            (3u * cpu->opcode_cost_count)) {
        set_error(error, error_size, "Schema 2.2 evidence count or text-pool bounds are invalid.");
        return 0;
    }
    for (i = 0u; i < profile->evidence_record_count; ++i) {
        const OccTargetEvidenceRecord* record = &profile->evidence_records[i];
        uint32_t j;
        if (record->source_class != OCC_TARGET_EVIDENCE_SOURCE_VENDOR_PUBLISHED &&
            record->source_class != OCC_TARGET_EVIDENCE_SOURCE_INDEPENDENTLY_MEASURED) {
            set_error(error, error_size, "Scheduling evidence has an unknown source class.");
            return 0;
        }
        if (!evidence_text_valid(profile, record->fact_key_offset, 95u) ||
            !evidence_reference_text_valid(profile, record->document_offset, 96u) ||
            !evidence_reference_text_valid(profile, record->revision_offset, 32u) ||
            !evidence_reference_text_valid(profile, record->locator_offset, 96u) ||
            !evidence_reference_text_valid(profile, record->metric_definition_offset, 128u) ||
            !evidence_reference_text_valid(profile, record->units_offset, 32u) ||
            !evidence_reference_text_valid(profile, record->execution_domain_offset, 64u) ||
            !evidence_text_valid(profile, record->caveats_offset, 96u)) {
            set_error(error, error_size, "Scheduling evidence provenance is incomplete or invalid.");
            return 0;
        }
        for (j = 0u; j < i; ++j) {
            const char* a = evidence_text_at(profile, record->fact_key_offset);
            const char* b = evidence_text_at(profile, profile->evidence_records[j].fact_key_offset);
            if (a && b && strcmp(a, b) == 0) {
                set_error(error, error_size, "Scheduling evidence contains duplicate fact keys.");
                return 0;
            }
        }
    }
    if (evidence_key_count(profile, "issue_width", OCC_TARGET_EVIDENCE_ISSUE_WIDTH) != 1) {
        set_error(error, error_size, "Issue width requires exactly one evidence record.");
        return 0;
    }
    for (i = 0u; i < cpu->execution_resource_count; ++i) {
        written = snprintf(key, sizeof(key), "resource_%s_capacity",
            cpu->execution_resources[i].id);
        if (written <= 0 || (size_t)written >= sizeof(key) ||
            evidence_key_count(profile, key, OCC_TARGET_EVIDENCE_EXECUTION_RESOURCE_CAPACITY) != 1) {
            set_error(error, error_size, "Every execution-resource capacity requires exactly one evidence record.");
            return 0;
        }
    }
    for (i = 0u; i < cpu->opcode_cost_count; ++i) {
        const OccTargetOpcodeCost* cost = &cpu->opcode_costs[i];
        written = snprintf(key, sizeof(key), "opcode_%u_latency", cost->opcode_id);
        if (written <= 0 || (size_t)written >= sizeof(key) ||
            evidence_key_count(profile, key, OCC_TARGET_EVIDENCE_OPCODE_LATENCY) != 1) {
            set_error(error, error_size, "Every opcode latency requires exactly one evidence record.");
            return 0;
        }
        written = snprintf(key, sizeof(key), "opcode_%u_initiation_interval", cost->opcode_id);
        if (written <= 0 || (size_t)written >= sizeof(key) ||
            evidence_key_count(profile, key, OCC_TARGET_EVIDENCE_OPCODE_INITIATION_INTERVAL) != 1) {
            set_error(error, error_size, "Every opcode initiation interval requires exactly one evidence record.");
            return 0;
        }
        written = snprintf(key, sizeof(key), "opcode_%u_eligibility", cost->opcode_id);
        if (written <= 0 || (size_t)written >= sizeof(key) ||
            evidence_key_count(profile, key, OCC_TARGET_EVIDENCE_OPCODE_ELIGIBILITY) != 1) {
            set_error(error, error_size, "Every opcode resource-eligibility mapping requires exactly one evidence record.");
            return 0;
        }
    }
    return 1;
}

OccTargetProfileStatus occ_target_profile_validate(
    const OccTargetProfile* profile,
    char* error_message,
    size_t error_message_size
) {
    uint32_t i, j;

    if (error_message && error_message_size) error_message[0] = '\0';
    if (!profile) {
        set_error(error_message, error_message_size, "Target profile is null.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (profile->schema_major != OCC_TARGET_PROFILE_SCHEMA_MAJOR ||
        profile->schema_minor > OCC_TARGET_PROFILE_SCHEMA_MINOR ||
        (profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
         profile->schema_minor != 0u && profile->schema_minor != 2u) ||
        (profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
         profile->schema_minor != 0u)) {
        set_error(error_message, error_message_size, "Unsupported target profile schema version.");
        return OCC_TARGET_PROFILE_UNSUPPORTED_SCHEMA;
    }
    if (!valid_id(profile->profile_id, sizeof(profile->profile_id)) ||
        (profile->profile_kind == OCC_TARGET_PROFILE_FAMILY &&
         (!valid_id(profile->os, sizeof(profile->os)) ||
          !valid_id(profile->abi, sizeof(profile->abi)) ||
          !valid_id(profile->binary_format, sizeof(profile->binary_format)) ||
          !valid_id(profile->entry_point, sizeof(profile->entry_point)))) ||
        (profile->profile_kind != OCC_TARGET_PROFILE_FAMILY &&
         profile->profile_kind != OCC_TARGET_PROFILE_EXACT_MACHINE &&
         profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION)) {
        set_error(error_message, error_message_size, "Target profile identity or profile kind is invalid.");
        return OCC_TARGET_PROFILE_INVALID_ID;
    }
    if ((profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
         profile->stack_alignment_bytes == 0u) ||
        (profile->page_size_bytes != 0u &&
         (profile->page_size_bytes & (profile->page_size_bytes - 1u)) != 0u)) {
        set_error(error_message, error_message_size,
            "Target platform stack alignment or page size is invalid.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
        (profile->device_count != 1u || profile->devices[0].kind != OCC_TARGET_DEVICE_CPU ||
         profile->os[0] || profile->runtime[0] || profile->package_format[0] ||
         profile->abi[0] || profile->binary_format[0] || profile->entry_point[0] ||
         profile->page_size_bytes != 0u ||
         profile->machine_binding.mode != OCC_TARGET_BINDING_NONE)) {
        set_error(error_message, error_message_size,
            "CPU implementation profile must contain one CPU and no platform or physical-machine binding fields.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (profile->schema_minor != 2u &&
        (profile->evidence_record_count != 0u ||
         profile->evidence_text_pool_size != 0u)) {
        set_error(error_message, error_message_size,
            "Schema 2.0 profiles cannot carry scheduling evidence.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (profile->device_count == 0u ||
        profile->device_count > OCC_TARGET_MAX_DEVICES ||
        profile->memory_count > OCC_TARGET_MAX_MEMORIES ||
        profile->interconnect_count > OCC_TARGET_MAX_INTERCONNECTS) {
        set_error(error_message, error_message_size, "Target profile table count exceeds its configured limit.");
        return OCC_TARGET_PROFILE_INVALID_COUNT;
    }

    for (i = 0u; i < profile->device_count; ++i) {
        const OccTargetDevice* device = &profile->devices[i];
        if (profile->schema_minor != 2u &&
            (device->issue_width != 0u || device->scheduling_complete != 0u ||
             device->execution_resource_count != 0u ||
             device->opcode_cost_count != 0u)) {
            set_error(error_message, error_message_size,
                "Schema 2.0 profiles cannot carry scheduling fields.");
            return OCC_TARGET_PROFILE_INVALID_DEVICE;
        }
        if (!valid_id(device->id, sizeof(device->id)) ||
            device->kind < OCC_TARGET_DEVICE_CPU ||
            (device->kind > OCC_TARGET_DEVICE_STORAGE_CONTROLLER &&
             device->kind != OCC_TARGET_DEVICE_OTHER) ||
            !valid_id(device->architecture, sizeof(device->architecture)) ||
            device->capability_count > OCC_TARGET_MAX_DEVICE_CAPABILITIES ||
            device->isa_extension_count > OCC_TARGET_MAX_ISA_EXTENSIONS ||
            device->execution_resource_count > OCC_TARGET_MAX_EXECUTION_RESOURCES ||
            device->opcode_cost_count > OCC_TARGET_MAX_OPCODE_COSTS ||
            device->scheduling_complete > 1u) {
            set_error(error_message, error_message_size, "Target device record is invalid.");
            return OCC_TARGET_PROFILE_INVALID_DEVICE;
        }
        if (duplicate_device_id(profile, i)) {
            set_error(error_message, error_message_size, "Target profile contains duplicate device IDs.");
            return OCC_TARGET_PROFILE_DUPLICATE_ID;
        }
        if (device->kind == OCC_TARGET_DEVICE_CPU) {
            if (profile->profile_kind == OCC_TARGET_PROFILE_CPU_IMPLEMENTATION &&
                (!valid_id(device->vendor, sizeof(device->vendor)) ||
                 !valid_id(device->model, sizeof(device->model)))) {
                set_error(error_message, error_message_size,
                    "CPU implementation profile requires vendor and concrete model identity.");
                return OCC_TARGET_PROFILE_INVALID_DEVICE;
            }
            if ((device->word_size_bits != 16u && device->word_size_bits != 32u &&
                 device->word_size_bits != 64u && device->word_size_bits != 128u) ||
                (device->address_size_bits != 16u && device->address_size_bits != 32u &&
                 device->address_size_bits != 64u && device->address_size_bits != 128u) ||
                device->endian < OCC_TARGET_ENDIAN_LITTLE ||
                device->endian > OCC_TARGET_ENDIAN_BIG ||
                device->general_register_count == 0u ||
                (device->vector_register_count > 0u && device->vector_width_bits == 0u)) {
                set_error(error_message, error_message_size,
                    "CPU device is missing valid word/address width, endianness or register capabilities.");
                return OCC_TARGET_PROFILE_INVALID_DEVICE;
            }
        }
        for (j = 0u; j < device->isa_extension_count; ++j) {
            if (!valid_id(device->isa_extensions[j], sizeof(device->isa_extensions[j]))) {
                set_error(error_message, error_message_size, "CPU device contains an invalid ISA extension name.");
                return OCC_TARGET_PROFILE_INVALID_DEVICE;
            }
        }
        for (j = 0u; j < device->capability_count; ++j) {
            if (!valid_id(device->capabilities[j], sizeof(device->capabilities[j]))) {
                set_error(error_message, error_message_size, "Target device contains an invalid capability name.");
                return OCC_TARGET_PROFILE_INVALID_DEVICE;
            }
        }
        if (profile->schema_minor == 2u && device->kind == OCC_TARGET_DEVICE_CPU) {
            if (device->issue_width == 0u || device->issue_width > OCC_TARGET_MAX_ISSUE_WIDTH ||
                device->scheduling_complete != 1u ||
                device->execution_resource_count == 0u || device->opcode_cost_count == 0u) {
                set_error(error_message, error_message_size, "Target Profile 2.2 scheduling metadata is incomplete.");
                return OCC_TARGET_PROFILE_INVALID_DEVICE;
            }
            for (j = 0u; j < device->execution_resource_count; ++j) {
                const OccTargetExecutionResource* resource = &device->execution_resources[j];
                uint32_t k;
                if (!valid_id(resource->id, sizeof(resource->id)) ||
                    resource->capacity_per_cycle == 0u ||
                    resource->capacity_per_cycle > OCC_TARGET_MAX_RESOURCE_CAPACITY) {
                    set_error(error_message, error_message_size, "Target execution-resource record is invalid.");
                    return OCC_TARGET_PROFILE_INVALID_DEVICE;
                }
                for (k = 0u; k < j; ++k) {
                    if (strcmp(resource->id, device->execution_resources[k].id) == 0) {
                        set_error(error_message, error_message_size, "Target execution-resource ID is duplicated.");
                        return OCC_TARGET_PROFILE_DUPLICATE_ID;
                    }
                }
            }
            for (j = 0u; j < device->opcode_cost_count; ++j) {
                const OccTargetOpcodeCost* cost = &device->opcode_costs[j];
                uint32_t a, b;
                if (cost->opcode_id == 0u || cost->latency_cycles == 0u ||
                    cost->latency_cycles > OCC_TARGET_MAX_OPCODE_CYCLES ||
                    cost->initiation_interval_cycles == 0u ||
                    cost->initiation_interval_cycles > OCC_TARGET_MAX_OPCODE_CYCLES ||
                    cost->alternative_count == 0u ||
                    cost->alternative_count > OCC_TARGET_MAX_OPCODE_ALTERNATIVES ||
                    duplicate_opcode_cost(device, j)) {
                    set_error(error_message, error_message_size, "Target opcode scheduling record is invalid or duplicated.");
                    return OCC_TARGET_PROFILE_INVALID_DEVICE;
                }
                for (a = 0u; a < cost->alternative_count; ++a) {
                    const OccTargetResourceAlternative* alt = &cost->alternatives[a];
                    if (alt->resource_count == 0u ||
                        alt->resource_count > OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE) {
                        set_error(error_message, error_message_size, "Opcode resource alternative has an invalid resource count.");
                        return OCC_TARGET_PROFILE_INVALID_DEVICE;
                    }
                    for (b = 0u; b < alt->resource_count; ++b) {
                        if (alt->resource_indices[b] >= device->execution_resource_count) {
                            set_error(error_message, error_message_size, "Opcode resource alternative references an unknown resource.");
                            return OCC_TARGET_PROFILE_DANGLING_REFERENCE;
                        }
                        if (b > 0u && strcmp(
                                device->execution_resources[alt->resource_indices[b - 1u]].id,
                                device->execution_resources[alt->resource_indices[b]].id) >= 0) {
                            set_error(error_message, error_message_size, "Resources within an opcode alternative are not in canonical ID order.");
                            return OCC_TARGET_PROFILE_INVALID_DEVICE;
                        }
                    }
                    if (a > 0u && compare_resource_alternatives(device,
                            &cost->alternatives[a - 1u], alt) >= 0) {
                        set_error(error_message, error_message_size, "Opcode alternatives are duplicated or not in canonical order.");
                        return OCC_TARGET_PROFILE_INVALID_DEVICE;
                    }
                }
            }
        }
    }

    for (i = 0u; i < profile->memory_count; ++i) {
        const OccTargetMemory* memory = &profile->memories[i];
        if (!valid_id(memory->id, sizeof(memory->id)) ||
            memory->kind < OCC_TARGET_MEMORY_RAM ||
            memory->kind > OCC_TARGET_MEMORY_PERSISTENT ||
            memory->capacity_bytes == 0u) {
            set_error(error_message, error_message_size, "Target memory record is invalid.");
            return OCC_TARGET_PROFILE_INVALID_MEMORY;
        }
        if (duplicate_memory_id(profile, i) || device_index(profile, memory->id) >= 0) {
            set_error(error_message, error_message_size, "Target profile contains duplicate resource IDs.");
            return OCC_TARGET_PROFILE_DUPLICATE_ID;
        }
        if (memory->owner_device_id[0] &&
            (!valid_id(memory->owner_device_id, sizeof(memory->owner_device_id)) ||
             device_index(profile, memory->owner_device_id) < 0)) {
            set_error(error_message, error_message_size, "Target memory references an unknown owner device.");
            return OCC_TARGET_PROFILE_DANGLING_REFERENCE;
        }
    }

    for (i = 0u; i < profile->interconnect_count; ++i) {
        const OccTargetInterconnect* link = &profile->interconnects[i];
        if (!valid_id(link->id, sizeof(link->id)) ||
            !valid_id(link->from_device_id, sizeof(link->from_device_id)) ||
            !valid_id(link->to_device_id, sizeof(link->to_device_id)) ||
            !valid_id(link->protocol, sizeof(link->protocol)) ||
            strcmp(link->from_device_id, link->to_device_id) == 0 ||
            link->width_bits == 0u || link->lane_count == 0u ||
            link->bidirectional > 1u || link->coherent > 1u ||
            link->dma_capable > 1u) {
            set_error(error_message, error_message_size, "Target interconnect record is invalid.");
            return OCC_TARGET_PROFILE_INVALID_INTERCONNECT;
        }
        if (duplicate_link_id(profile, i) ||
            device_index(profile, link->id) >= 0 ||
            memory_index(profile, link->id) >= 0 ||
            device_index(profile, link->from_device_id) < 0 ||
            device_index(profile, link->to_device_id) < 0) {
            set_error(error_message, error_message_size, "Target interconnect has a duplicate ID or dangling device reference.");
            return OCC_TARGET_PROFILE_DANGLING_REFERENCE;
        }
    }

    if (profile->schema_minor == 2u &&
        !evidence_records_validate(profile, error_message, error_message_size)) {
        return OCC_TARGET_PROFILE_INVALID_DEVICE;
    }
    if (profile->profile_kind == OCC_TARGET_PROFILE_EXACT_MACHINE &&
        profile->machine_binding.mode == OCC_TARGET_BINDING_NONE) {
        set_error(error_message, error_message_size,
            "Exact-machine profile requires an explicit machine-binding policy.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (profile->machine_binding.mode > OCC_TARGET_BINDING_TPM_KEY) {
        set_error(error_message, error_message_size, "Target machine-binding mode is invalid.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    return OCC_TARGET_PROFILE_OK;
}


static int target_has_isa_extension(const OccTargetDevice* cpu, const char* extension) {
    uint32_t i;
    for (i = 0u; i < cpu->isa_extension_count; ++i) {
        if (strcmp(cpu->isa_extensions[i], extension) == 0) return 1;
    }
    return 0;
}

static int target_family_abi_matches_cpu(const OccTargetProfile* family,
                                         const OccTargetDevice* cpu) {
    const char* abi = family->abi;
    if (strcmp(abi, "sysv_amd64") == 0 || strcmp(abi, "ms_x64") == 0) {
        return strcmp(cpu->architecture, "x86_64") == 0 &&
            cpu->word_size_bits == 64u && cpu->address_size_bits == 64u &&
            cpu->endian == OCC_TARGET_ENDIAN_LITTLE;
    }
    if (strcmp(abi, "aapcs64") == 0) {
        return strcmp(cpu->architecture, "aarch64") == 0 &&
            cpu->word_size_bits == 64u && cpu->address_size_bits == 64u &&
            cpu->endian == OCC_TARGET_ENDIAN_LITTLE;
    }
    if (strcmp(abi, "ilp32") == 0) {
        return cpu->word_size_bits == 32u && cpu->address_size_bits == 32u &&
            cpu->endian == OCC_TARGET_ENDIAN_LITTLE;
    }
    /* Bare-metal ABI has no OS calling convention; family width/endian
       and architecture are still compared directly by the caller. */
    return strcmp(abi, "baremetal") == 0;
}

static int target_family_isa_base_matches(const OccTargetDevice* family_cpu,
                                          const OccTargetDevice* cpu) {
    char required_base[OCC_TARGET_NAME_SIZE];
    const char* plus;
    size_t length;
    plus = strchr(family_cpu->isa_profile, '+');
    if (plus) {
        length = (size_t)(plus - family_cpu->isa_profile);
    } else if (strcmp(family_cpu->architecture, "riscv32") == 0 &&
               strcmp(family_cpu->isa_profile, "rv32imc") == 0) {
        /* RV32IMC is decomposed into the rv32i base plus M and C extensions. */
        length = strlen("rv32i");
    } else {
        length = strlen(family_cpu->isa_profile);
    }
    if (length == 0u || length >= sizeof(required_base)) return 0;
    memcpy(required_base, family_cpu->isa_profile, length);
    required_base[length] = '\0';
    return strcmp(required_base, cpu->isa_profile) == 0;
}

OccTargetProfileStatus occ_target_profile_validate_compatibility(
    const OccTargetProfile* family_profile,
    const OccTargetProfile* cpu_profile,
    char* error_message,
    size_t error_message_size) {
    const OccTargetDevice* family_cpu;
    const OccTargetDevice* implementation_cpu;
    uint32_t i;
    char validation_error[256];

    if (error_message && error_message_size) error_message[0] = '\0';
    if (!family_profile || !cpu_profile) {
        set_error(error_message, error_message_size,
            "Family and CPU implementation profiles are both required.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (occ_target_profile_validate(family_profile, validation_error,
            sizeof(validation_error)) != OCC_TARGET_PROFILE_OK ||
        family_profile->profile_kind != OCC_TARGET_PROFILE_FAMILY) {
        set_error(error_message, error_message_size,
            "The first profile must be a structurally valid platform family.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (occ_target_profile_validate(cpu_profile, validation_error,
            sizeof(validation_error)) != OCC_TARGET_PROFILE_OK ||
        cpu_profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION) {
        set_error(error_message, error_message_size,
            "The second profile must be a structurally valid CPU implementation.");
        return OCC_TARGET_PROFILE_INVALID_ARGUMENT;
    }
    if (family_profile->device_count != 1u || cpu_profile->device_count != 1u) {
        set_error(error_message, error_message_size,
            "Initial family/CPU compatibility supports exactly one CPU record in each profile.");
        return OCC_TARGET_PROFILE_INCOMPATIBLE;
    }
    family_cpu = &family_profile->devices[0];
    implementation_cpu = &cpu_profile->devices[0];

    if (strcmp(family_cpu->architecture, implementation_cpu->architecture) != 0 ||
        family_cpu->word_size_bits != implementation_cpu->word_size_bits ||
        family_cpu->address_size_bits != implementation_cpu->address_size_bits ||
        family_cpu->endian != implementation_cpu->endian) {
        set_error(error_message, error_message_size,
            "CPU architecture, word/address width or endianness is incompatible with the selected family.");
        return OCC_TARGET_PROFILE_INCOMPATIBLE;
    }
    if (!target_family_abi_matches_cpu(family_profile, implementation_cpu)) {
        set_error(error_message, error_message_size,
            "The CPU implementation does not satisfy the selected family's ABI architecture contract.");
        return OCC_TARGET_PROFILE_INCOMPATIBLE;
    }
    if (!target_family_isa_base_matches(family_cpu, implementation_cpu)) {
        set_error(error_message, error_message_size,
            "The CPU implementation ISA base does not satisfy the selected family's ISA baseline.");
        return OCC_TARGET_PROFILE_INCOMPATIBLE;
    }
    for (i = 0u; i < family_cpu->isa_extension_count; ++i) {
        if (!target_has_isa_extension(implementation_cpu,
                family_cpu->isa_extensions[i])) {
            set_error(error_message, error_message_size,
                "The CPU implementation is missing an ISA extension required by the selected family.");
            return OCC_TARGET_PROFILE_INCOMPATIBLE;
        }
    }
    return OCC_TARGET_PROFILE_OK;
}
