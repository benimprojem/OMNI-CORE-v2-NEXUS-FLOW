/*
 * Omni Core v2 Compiler (OCC)
 * Codename: Nexus Flow
 * Phase: DLL Integration
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parser/parser.h"
#include "semantic/semantic.h"
#include "module/occ_module_loader.h"
#include "oir/oir_payload.h"
#include "oir/oir_ast_artifact.h"
#include "oir/oir_ast_node_table.h"
#include "oir/oir_ast_graph.h"
#include "oir/oir_module.h"
#include "oir/oir_optimizer_config.h"
#include "oir/oir_optimizer_scalar.h"
#include "target_parser.h"
#include "cpu/cpu_detect.h"
#include "native_profile.h"
#include "../target/target_profile_handoff.h"
#include "core/compilation.h"
#include "core/failure_store.h"
#include "module/occ_project_config.h"

#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/utsname.h>
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <stdint.h>
#endif

#define OCC_PATH_BUFFER 4096

static int occ_execute_nxrun(const char* manifest_path, const char* executable_name);

typedef int (*CodegenRunFn)(const char*, const char*, const char*);

#define OCC_TOKEN_OUTPUT_MAX (64u * 1024u * 1024u)
#define OCC_AST_OUTPUT_MAX (256u * 1024u * 1024u)
#define OCC_SEMANTIC_OUTPUT_MAX (256u * 1024u * 1024u)
#define OCC_MODULE_OUTPUT_MAX (256u * 1024u * 1024u)
#define OCC_VERIFIER_OUTPUT_MAX (256u * 1024u * 1024u)
#define OCC_ASSEMBLY_OUTPUT_MAX (64u * 1024u * 1024u)

static int path_join(char* out, size_t out_size, const char* base, const char* relative);
static void occ_add_host_diagnostic(
    OccCompilationContext* job,
    uint32_t stage_id,
    uint32_t code,
    const char* message
);


static void occ_print_job_diagnostics(const OccDiagnosticCollector* diagnostics) {
    size_t i;
    if (!diagnostics) return;
    for (i = 0u; i < occ_diagnostics_count(diagnostics); ++i) {
        OccDiagnosticView view;
        if (!occ_diagnostics_get(diagnostics, i, &view) || !view.record) continue;
        fprintf(stderr, "[OCC stage=%u code=%u] %s",
            view.record->stage_id, view.record->code,
            view.message ? view.message : "Diagnostic");
        if (view.record->span.has_location) {
            fprintf(stderr, " (line %u, column %u; bytes %llu-%llu)",
                view.record->span.start_line,
                view.record->span.start_column,
                (unsigned long long)view.record->span.start_offset,
                (unsigned long long)view.record->span.end_offset);
        }
        fputc('\n', stderr);
        if (view.hint && view.hint[0]) fprintf(stderr, "  hint: %s\n", view.hint);
    }
}

static int occ_validate_module_artifact(
    const uint8_t* bytes,
    size_t length,
    uint64_t job_id,
    uint32_t producer_stage_id
) {
    OirArtifactView artifact;
    OirSectionView payload;
    OirModuleView module;
    uint32_t i;
    int found_payload = 0;

    if (!bytes || length == 0u ||
        oir_artifact_open(bytes, length, &artifact) != OIR_STATUS_OK ||
        artifact.header.artifact_kind != OIR_KIND_MODULE ||
        artifact.header.payload_schema_major != OIR_MODULE_SCHEMA_MAJOR ||
        artifact.header.payload_schema_minor < OIR_MODULE_SCHEMA_MINOR_LEGACY ||
        artifact.header.payload_schema_minor > OIR_MODULE_SCHEMA_MINOR ||
        artifact.header.producer_stage_id != producer_stage_id ||
        artifact.header.validity != OIR_VALIDITY_VALID ||
        artifact.header.job_id != job_id) {
        return 0;
    }

    memset(&payload, 0, sizeof(payload));
    for (i = 0u; i < artifact.section_count; ++i) {
        OirSectionView section;
        if (oir_artifact_get_section(&artifact, i, &section) != OIR_STATUS_OK)
            return 0;
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (found_payload || section.version != 1u ||
                section.length > (uint64_t)SIZE_MAX) {
                return 0;
            }
            payload = section;
            found_payload = 1;
        }
    }

    if (!found_payload || !payload.data || payload.length == 0u)
        return 0;
    return oir_module_open(payload.data, (size_t)payload.length, &module) ==
        OIR_STATUS_OK &&
        module.schema_minor == artifact.header.payload_schema_minor;
}

/* Persist a fully validated stage artifact through a same-directory temporary
 * file. The final path is never exposed with partially written contents. */
static int occ_write_artifact_file(
    const char* path,
    const uint8_t* bytes,
    size_t length,
    uint64_t job_id
) {
    char temporary_path[OCC_PATH_BUFFER + 64u];
    FILE* file;
    int written;
    int failed = 0;

    if (!path || !bytes || length == 0u) return 0;
    written = snprintf(temporary_path, sizeof(temporary_path),
        "%s.tmp.%llu", path, (unsigned long long)job_id);
    if (written < 0 || (size_t)written >= sizeof(temporary_path)) return 0;

    file = fopen(temporary_path, "wb");
    if (!file) return 0;
    if (fwrite(bytes, 1u, length, file) != length) failed = 1;
    if (!failed && fflush(file) != 0) failed = 1;
    if (fclose(file) != 0) failed = 1;
    if (failed) {
        (void)remove(temporary_path);
        return 0;
    }

#if defined(_WIN32)
    if (!MoveFileExA(temporary_path, path,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        (void)remove(temporary_path);
        return 0;
    }
#else
    if (rename(temporary_path, path) != 0) {
        (void)remove(temporary_path);
        return 0;
    }
#endif
    return 1;
}

static int occ_validate_assembly_artifact(
    const uint8_t* bytes,
    size_t length,
    uint64_t job_id,
    OirSectionView* out_payload
) {
    OirArtifactView artifact;
    OirSectionView payload;
    uint32_t i;
    int found_payload = 0;
    if (!bytes || length == 0u || !out_payload ||
        oir_artifact_open(bytes, length, &artifact) != OIR_STATUS_OK ||
        artifact.header.artifact_kind != OIR_KIND_ASSEMBLY ||
        artifact.header.payload_schema_major != 1u ||
        artifact.header.payload_schema_minor != 0u ||
        artifact.header.producer_stage_id != OCC_STAGE_CODEGEN ||
        artifact.header.validity != OIR_VALIDITY_VALID ||
        artifact.header.job_id != job_id) return 0;

    memset(&payload, 0, sizeof(payload));
    for (i = 0u; i < artifact.section_count; ++i) {
        OirSectionView section;
        uint64_t j;
        if (oir_artifact_get_section(&artifact, i, &section) != OIR_STATUS_OK)
            return 0;
        if (section.type != OIR_SECTION_PAYLOAD) continue;
        if (found_payload || section.version != 1u ||
            section.length == 0u || section.length > (uint64_t)SIZE_MAX ||
            !section.data) return 0;
        for (j = 0u; j < section.length; ++j) {
            uint8_t ch = section.data[j];
            if (ch == 0u || (ch < 0x20u && ch != '\n' && ch != '\r' && ch != '\t') ||
                ch > 0x7eu) return 0;
        }
        payload = section;
        found_payload = 1;
    }
    if (!found_payload) return 0;
    *out_payload = payload;
    return 1;
}

static int occ_run_codegen_stage(
    const char* executable_dir,
    const char* target_path,
    const char* base_name,
    const uint8_t* module_artifact,
    size_t module_artifact_length,
    OccCompilationContext* job
) {
    OccLoadedStageModule loaded;
    OccModuleArtifactInputV1 input;
    OirSectionView assembly_payload;
    TargetConfig target_config;
    uint8_t* assembly_artifact = NULL;
    size_t assembly_artifact_length = 0u;
    char module_path[OCC_PATH_BUFFER], module_error[512];
    char target_error[512];
    char artifact_path[640], assembly_path[640];
    const char* filename;
    int artifact_path_length, assembly_path_length;
    int ok = 0;

    memset(&loaded, 0, sizeof(loaded));
    if (!executable_dir || !target_path || !base_name || !module_artifact ||
        module_artifact_length == 0u || !job) return 0;

    if (!target_config_load(target_path, &target_config,
        target_error, sizeof(target_error)) ||
        !target_backend_check(&target_config, target_error, sizeof(target_error))) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5020u,
            target_error[0] ? target_error : "The selected target is not supported by the current backend.");
        return 0;
    }

#if defined(_WIN32)
    filename = "occ_codegen_stage.dll";
#elif defined(__APPLE__)
    filename = "libocc_codegen_stage.dylib";
#else
    filename = "libocc_codegen_stage.so";
#endif
    if (!path_join(module_path, sizeof(module_path), executable_dir, filename)) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5021u,
            "The Codegen stage module path could not be constructed.");
        return 0;
    }
    if (occ_module_loader_open(&loaded, module_path,
        module_error, sizeof(module_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5022u,
            module_error[0] ? module_error : "The Codegen stage module could not be loaded.");
        goto cleanup;
    }
    if (!loaded.module ||
        loaded.module->descriptor.stage_id != OCC_STAGE_CODEGEN ||
        loaded.module->descriptor.output_artifact_kind != OIR_KIND_ASSEMBLY) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5023u,
            "The loaded Codegen module does not match the OIR_ASSEMBLY 1.0 stage contract.");
        goto cleanup;
    }

    memset(&input, 0, sizeof(input));
    input.bytes = module_artifact;
    input.length = (uint64_t)module_artifact_length;
    if (occ_module_loader_invoke(&loaded, &input, 1u, job->job_id,
        &job->diagnostics, 4096u, OCC_ASSEMBLY_OUTPUT_MAX,
        &assembly_artifact, &assembly_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5024u,
                "The Codegen stage failed to produce OIR_ASSEMBLY.");
        }
        goto cleanup;
    }
    if (!occ_validate_assembly_artifact(assembly_artifact,
        assembly_artifact_length, job->job_id, &assembly_payload)) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5025u,
            "The Codegen output failed OIR_ASSEMBLY envelope or text validation.");
        goto cleanup;
    }

    artifact_path_length = snprintf(artifact_path, sizeof(artifact_path),
        "%s.assembly.oir", base_name);
    assembly_path_length = snprintf(assembly_path, sizeof(assembly_path),
        "%s.stage.s", base_name);
    if (artifact_path_length < 0 ||
        (size_t)artifact_path_length >= sizeof(artifact_path) ||
        assembly_path_length < 0 ||
        (size_t)assembly_path_length >= sizeof(assembly_path)) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5026u,
            "The Codegen output path exceeds the supported path buffer.");
        goto cleanup;
    }
    if (!occ_write_artifact_file(artifact_path, assembly_artifact,
            assembly_artifact_length, job->job_id) ||
        !occ_write_artifact_file(assembly_path, assembly_payload.data,
            (size_t)assembly_payload.length, job->job_id)) {
        occ_add_host_diagnostic(job, OCC_STAGE_CODEGEN, 5027u,
            "The validated OIR_ASSEMBLY artifact or assembly text could not be persisted.");
        goto cleanup;
    }

    printf("OIR_ASSEMBLY kaydedildi: %s\n", artifact_path);
    printf("Codegen stage assembly kaydedildi: %s\n", assembly_path);
    ok = 1;

cleanup:
    free(assembly_artifact);
    occ_module_loader_close(&loaded);
    return ok;
}

static int occ_run_optimizer_pipeline(
    const char* executable_dir,
    const uint8_t* verified_module,
    size_t verified_module_length,
    const uint8_t* semantic_artifact,
    size_t semantic_artifact_length,
    const uint8_t* target_profile_artifact,
    size_t target_profile_artifact_length,
    OccCompilationContext* job,
    uint8_t** out_verified_module,
    size_t* out_verified_module_length
) {
    OccLoadedStageModule optimizer_loaded, verifier_loaded;
    OccModuleArtifactInputV1 optimizer_inputs[3], verifier_inputs[2];
    OirOptimizerConfig config;
    uint8_t config_artifact[OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE +
        OIR_OPTIMIZER_CONFIG_PAYLOAD_SIZE];
    size_t config_artifact_length = 0u;
    uint8_t* optimizer_output = NULL;
    size_t optimizer_output_length = 0u;
    uint8_t* verifier_output = NULL;
    size_t verifier_output_length = 0u;
    char optimizer_path[OCC_PATH_BUFFER], verifier_path[OCC_PATH_BUFFER];
    char optimizer_error[512] = {0}, verifier_error[512] = {0};
    const char* optimizer_filename;
    const char* verifier_filename;
    int success = 0;
    size_t diagnostics_before;
    const uint8_t* current_verified_module;
    size_t current_verified_module_length;
    uint8_t* owned_verified_module = NULL;
    size_t owned_verified_module_length = 0u;
    const uint32_t pass_ids_o1[] = {
        OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING,
        OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP,
        OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION
    };
    const uint32_t pass_ids_o2[] = {
        OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING,
        OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP,
        OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION,
        OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION,
        OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION,
        OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION,
        OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION
    };
    const uint32_t pass_ids_o3[] = {
        OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING,
        OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP,
        OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION,
        OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION,
        OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION,
        OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION,
        OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION,
        OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION,
        OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION,
        OIR_OPTIMIZER_PASS_LOOP_UNROLLING
    };
    const uint32_t pass_ids_o4[] = {
        OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER,
        OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING,
        OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP,
        OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION,
        OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION,
        OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION,
        OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION,
        OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION,
        OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION,
        OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION,
        OIR_OPTIMIZER_PASS_LOOP_UNROLLING,
        OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING
    };
    const uint32_t* pass_ids = NULL;
    size_t pass_count = 0u;
    size_t pass_index;

    memset(&optimizer_loaded, 0, sizeof(optimizer_loaded));
    memset(&verifier_loaded, 0, sizeof(verifier_loaded));
    if (out_verified_module) *out_verified_module = NULL;
    if (out_verified_module_length) *out_verified_module_length = 0u;
    if (!executable_dir || !verified_module || verified_module_length == 0u ||
        !semantic_artifact || semantic_artifact_length == 0u || !job ||
        !out_verified_module || !out_verified_module_length ||
        (job->optimization_level != 1u && job->optimization_level != 2u &&
         job->optimization_level != 3u &&
         job->optimization_level != 4u)) {
        if (job) occ_add_host_diagnostic(job, OCC_STAGE_OCC_HOST, 6030u,
            "The requested optimizer profile or its input evidence is invalid.");
        return 0;
    }

#if defined(_WIN32)
    optimizer_filename = "occ_oir_optimizer_stage.dll";
    verifier_filename = "occ_oir_verify_stage.dll";
#elif defined(__APPLE__)
    optimizer_filename = "libocc_oir_optimizer_stage.dylib";
    verifier_filename = "libocc_oir_verify_stage.dylib";
#else
    optimizer_filename = "libocc_oir_optimizer_stage.so";
    verifier_filename = "libocc_oir_verify_stage.so";
#endif
    if (!path_join(optimizer_path, sizeof(optimizer_path),
            executable_dir, optimizer_filename) ||
        !path_join(verifier_path, sizeof(verifier_path),
            executable_dir, verifier_filename)) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6031u,
            "An Optimizer or Verifier module path could not be constructed.");
        goto cleanup;
    }
    if (occ_module_loader_open(&optimizer_loaded, optimizer_path,
            optimizer_error, sizeof(optimizer_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6032u,
            optimizer_error[0] ? optimizer_error : "The OIR Optimizer module could not be loaded.");
        goto cleanup;
    }
    if (optimizer_loaded.module->descriptor.stage_id != OCC_STAGE_OIR_OPTIMIZER ||
        optimizer_loaded.module->descriptor.output_artifact_kind != OIR_KIND_MODULE) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6033u,
            "The loaded Optimizer DLL does not match the registered OIR stage contract.");
        goto cleanup;
    }
    if (occ_module_loader_open(&verifier_loaded, verifier_path,
            verifier_error, sizeof(verifier_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6034u,
            verifier_error[0] ? verifier_error : "The OIR Verifier module could not be loaded for post-pass validation.");
        goto cleanup;
    }
    if (verifier_loaded.module->descriptor.stage_id != OCC_STAGE_OIR_VERIFY ||
        verifier_loaded.module->descriptor.output_artifact_kind != OIR_KIND_MODULE) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6035u,
            "The loaded Verifier DLL does not match the registered OIR stage contract.");
        goto cleanup;
    }

    current_verified_module = verified_module;
    current_verified_module_length = verified_module_length;
    if (job->optimization_level == 1u) {
        pass_ids = pass_ids_o1;
        pass_count = sizeof(pass_ids_o1) / sizeof(pass_ids_o1[0]);
    } else if (job->optimization_level == 2u) {
        pass_ids = pass_ids_o2;
        pass_count = sizeof(pass_ids_o2) / sizeof(pass_ids_o2[0]);
    } else if (job->optimization_level == 3u) {
        pass_ids = pass_ids_o3;
        pass_count = sizeof(pass_ids_o3) / sizeof(pass_ids_o3[0]);
    } else {
        if (!target_profile_artifact || target_profile_artifact_length == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6030u,
                "O4 requires a resolved family/CPU Target Profile artifact.");
            goto cleanup;
        }
        pass_ids = pass_ids_o4;
        pass_count = sizeof(pass_ids_o4) / sizeof(pass_ids_o4[0]);
    }

    /* Profiles are cumulative host-owned ordered sequences:
       O2 runs Pass 1-9; O3 runs Pass 1-12; O4 runs Pass 1-13 with explicit
       family/CPU evidence. Every pass consumes only the previous independently
       verified output. */
    for (pass_index = 0u;
         pass_index < pass_count;
         ++pass_index) {
        memset(&config, 0, sizeof(config));
        config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
        config.optimization_level = job->optimization_level;
        config.pass_id = pass_ids[pass_index];
        config.request_flags = 0u;
        if (oir_optimizer_config_artifact_write(config_artifact,
                sizeof(config_artifact), OCC_STAGE_OCC_HOST, job->job_id,
                &config, &config_artifact_length) != OIR_OPTIMIZER_CONFIG_OK) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6036u,
                "The OCC host could not create the versioned Optimizer pass request.");
            goto cleanup;
        }

        memset(optimizer_inputs, 0, sizeof(optimizer_inputs));
        optimizer_inputs[0].bytes = current_verified_module;
        optimizer_inputs[0].length = (uint64_t)current_verified_module_length;
        optimizer_inputs[1].bytes = config_artifact;
        optimizer_inputs[1].length = (uint64_t)config_artifact_length;
        if (target_profile_artifact && target_profile_artifact_length) {
            optimizer_inputs[2].bytes = target_profile_artifact;
            optimizer_inputs[2].length = (uint64_t)target_profile_artifact_length;
        }
        diagnostics_before = occ_diagnostics_count(&job->diagnostics);
        if (occ_module_loader_invoke(&optimizer_loaded, optimizer_inputs,
                (target_profile_artifact && target_profile_artifact_length) ? 3u : 2u,
                job->job_id, &job->diagnostics, 4096u, OCC_MODULE_OUTPUT_MAX,
                &optimizer_output, &optimizer_output_length) != OCC_MODULE_LOADER_OK) {
            if (occ_diagnostics_count(&job->diagnostics) == diagnostics_before) {
                occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6037u,
                    "The OIR Optimizer failed to produce a transformed OIR_MODULE.");
            }
            goto cleanup;
        }
        if (!occ_validate_module_artifact(optimizer_output,
                optimizer_output_length, job->job_id, OCC_STAGE_OIR_OPTIMIZER)) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_OPTIMIZER, 6038u,
                "The Optimizer output failed host-side OIR_MODULE validation.");
            goto cleanup;
        }

        /* Verify after each pass, including a pass that returns unchanged
           payload bytes in a fresh Optimizer-produced artifact envelope. */
        memset(verifier_inputs, 0, sizeof(verifier_inputs));
        verifier_inputs[0].bytes = optimizer_output;
        verifier_inputs[0].length = (uint64_t)optimizer_output_length;
        verifier_inputs[1].bytes = semantic_artifact;
        verifier_inputs[1].length = (uint64_t)semantic_artifact_length;
        diagnostics_before = occ_diagnostics_count(&job->diagnostics);
        if (occ_module_loader_invoke(&verifier_loaded, verifier_inputs, 2u,
                job->job_id, &job->diagnostics, 4096u, OCC_VERIFIER_OUTPUT_MAX,
                &verifier_output, &verifier_output_length) != OCC_MODULE_LOADER_OK) {
            if (occ_diagnostics_count(&job->diagnostics) == diagnostics_before) {
                occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6039u,
                    "The independent OIR Verifier rejected an Optimizer pass output.");
            }
            goto cleanup;
        }
        if (!occ_validate_module_artifact(verifier_output,
                verifier_output_length, job->job_id, OCC_STAGE_OIR_VERIFY)) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6040u,
                "The post-pass Verifier output failed host-side OIR_MODULE validation.");
            goto cleanup;
        }

        free(owned_verified_module);
        owned_verified_module = verifier_output;
        owned_verified_module_length = verifier_output_length;
        verifier_output = NULL;
        verifier_output_length = 0u;
        free(optimizer_output);
        optimizer_output = NULL;
        optimizer_output_length = 0u;
        current_verified_module = owned_verified_module;
        current_verified_module_length = owned_verified_module_length;
        printf("[OCC optimizer] O%u pass=%u verified\n",
            (unsigned)job->optimization_level, pass_ids[pass_index]);
    }

    *out_verified_module = owned_verified_module;
    *out_verified_module_length = owned_verified_module_length;
    owned_verified_module = NULL;
    success = 1;

cleanup:
    free(optimizer_output);
    free(verifier_output);
    free(owned_verified_module);
    occ_module_loader_close(&optimizer_loaded);
    occ_module_loader_close(&verifier_loaded);
    return success;
}

static int occ_build_and_run_parser_module(
    const char* source_path,
    const char* executable_dir,
    OccCompilationContext* job,
    ParserContext** out_context,
    uint8_t** out_module_artifact,
    size_t* out_module_artifact_length,
    uint8_t** out_semantic_artifact,
    size_t* out_semantic_artifact_length
) {
    ParserContext* source_context = NULL;
    uint8_t *source_payload = NULL, *source_artifact = NULL;
    uint8_t *token_artifact = NULL, *ast_artifact = NULL, *semantic_artifact = NULL;
    uint8_t *lowered_artifact = NULL, *verified_artifact = NULL;
    size_t source_payload_length = 0u, source_artifact_length = 0u;
    size_t token_artifact_length = 0u, ast_artifact_length = 0u, semantic_artifact_length = 0u;
    size_t lowered_artifact_length = 0u, verified_artifact_length = 0u;
    size_t source_payload_capacity = 0u, path_length;
    OirArtifactHeader header;
    OirSectionInput section;
    OccModuleArtifactInputV1 module_inputs[2];
    OccLoadedStageModule lexer_loaded, parser_loaded, semantic_loaded, lowering_loaded, verifier_loaded;
    char lexer_module_path[OCC_PATH_BUFFER], parser_module_path[OCC_PATH_BUFFER];
    char semantic_module_path[OCC_PATH_BUFFER], lowering_module_path[OCC_PATH_BUFFER];
    char verifier_module_path[OCC_PATH_BUFFER];
    char lexer_error[512], parser_error[512], semantic_error[512], lowering_error[512];
    char verifier_error[512];
    const char *lexer_filename, *parser_filename, *semantic_filename, *lowering_filename;
    const char *verifier_filename;
    OirArtifactView ast_view;
    OirSectionView ast_payload_section;
    OirAstNodeTableView ast_table;
    ASTNode** node_storage = NULL;
    uint32_t* incoming_counts = NULL;
    uint8_t* visited = NULL;
    OirAstGraphStackEntry* graph_stack = NULL;
    ASTNode* ast_root = NULL;
    OirStatus oir_status;
    size_t i;
    int success = 0;

    if (out_context) *out_context = NULL;
    memset(&lexer_loaded, 0, sizeof(lexer_loaded));
    memset(&parser_loaded, 0, sizeof(parser_loaded));
    memset(&semantic_loaded, 0, sizeof(semantic_loaded));
    memset(&lowering_loaded, 0, sizeof(lowering_loaded));
    memset(&verifier_loaded, 0, sizeof(verifier_loaded));
    if (out_module_artifact) *out_module_artifact = NULL;
    if (out_module_artifact_length) *out_module_artifact_length = 0u;
    if (out_semantic_artifact) *out_semantic_artifact = NULL;
    if (out_semantic_artifact_length) *out_semantic_artifact_length = 0u;
    if (!source_path || !executable_dir || !job || !out_context ||
        !out_module_artifact || !out_module_artifact_length ||
        !out_semantic_artifact || !out_semantic_artifact_length) return 0;

    source_context = parser_init(source_path);
    if (!source_context) {
        occ_add_host_diagnostic(job, OCC_STAGE_OCC_HOST, 6001u,
            "The source file could not be opened by the OCC host.");
        goto cleanup;
    }
    /* The host owns this context only for source bytes and later AST attachment. */
    source_context->ast_root = NULL;

    path_length = strlen(source_path);
    if (path_length > UINT32_MAX ||
        path_length > SIZE_MAX - OIR_SOURCE_UNIT_HEADER_SIZE ||
        source_context->source_len >
            SIZE_MAX - OIR_SOURCE_UNIT_HEADER_SIZE - path_length) {
        occ_add_host_diagnostic(job, OCC_STAGE_OCC_HOST, 6002u,
            "The source unit exceeds the supported OIR size.");
        goto cleanup;
    }

    source_payload_capacity = OIR_SOURCE_UNIT_HEADER_SIZE + path_length +
        source_context->source_len;
    source_payload = (uint8_t*)malloc(source_payload_capacity);
    if (!source_payload) goto allocation_failure;
    oir_status = oir_source_unit_write(source_payload, source_payload_capacity,
        0u, (const uint8_t*)source_path, (uint32_t)path_length,
        (const uint8_t*)source_context->source_buffer,
        (uint64_t)source_context->source_len, &source_payload_length);
    if (oir_status != OIR_STATUS_OK) goto oir_failure;

    if (source_payload_length >
        SIZE_MAX - OIR_HEADER_SIZE - OIR_SECTION_HEADER_SIZE) goto allocation_failure;
    source_artifact_length = OIR_HEADER_SIZE + OIR_SECTION_HEADER_SIZE +
        source_payload_length;
    source_artifact = (uint8_t*)malloc(source_artifact_length);
    if (!source_artifact) goto allocation_failure;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_SOURCE_UNIT;
    header.payload_schema_major = OIR_SOURCE_UNIT_SCHEMA_MAJOR;
    header.payload_schema_minor = OIR_SOURCE_UNIT_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OCC_HOST;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job->job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = source_payload;
    section.length = source_payload_length;
    oir_status = oir_artifact_write(source_artifact, source_artifact_length,
        &header, &section, 1u, &source_artifact_length);
    if (oir_status != OIR_STATUS_OK) goto oir_failure;

#if defined(_WIN32)
    lexer_filename = "occ_lexer_stage.dll";
    parser_filename = "occ_parser_stage.dll";
    semantic_filename = "occ_semantic_stage.dll";
    lowering_filename = "occ_oir_lowering_stage.dll";
    verifier_filename = "occ_oir_verify_stage.dll";
#elif defined(__APPLE__)
    lexer_filename = "libocc_lexer_stage.dylib";
    parser_filename = "libocc_parser_stage.dylib";
    semantic_filename = "libocc_semantic_stage.dylib";
    lowering_filename = "libocc_oir_lowering_stage.dylib";
    verifier_filename = "libocc_oir_verify_stage.dylib";
#else
    lexer_filename = "libocc_lexer_stage.so";
    parser_filename = "libocc_parser_stage.so";
    semantic_filename = "libocc_semantic_stage.so";
    lowering_filename = "libocc_oir_lowering_stage.so";
    verifier_filename = "libocc_oir_verify_stage.so";
#endif
    if (!path_join(lexer_module_path, sizeof(lexer_module_path),
        executable_dir, lexer_filename) ||
        !path_join(parser_module_path, sizeof(parser_module_path),
        executable_dir, parser_filename) ||
        !path_join(semantic_module_path, sizeof(semantic_module_path),
        executable_dir, semantic_filename) ||
        !path_join(lowering_module_path, sizeof(lowering_module_path),
        executable_dir, lowering_filename) ||
        !path_join(verifier_module_path, sizeof(verifier_module_path),
        executable_dir, verifier_filename)) {
        occ_add_host_diagnostic(job, OCC_STAGE_OCC_HOST, 6005u,
            "A compiler stage module path could not be constructed.");
        goto cleanup;
    }

    if (occ_module_loader_open(&lexer_loaded, lexer_module_path,
        lexer_error, sizeof(lexer_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_LEXER, 6006u,
            lexer_error[0] ? lexer_error : "The lexer stage module could not be loaded.");
        goto cleanup;
    }

    memset(module_inputs, 0, sizeof(module_inputs));
    module_inputs[0].bytes = source_artifact;
    module_inputs[0].length = source_artifact_length;
    if (occ_module_loader_invoke(&lexer_loaded, module_inputs, 1u, job->job_id,
        &job->diagnostics, 256u, OCC_TOKEN_OUTPUT_MAX,
        &token_artifact, &token_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_LEXER, 6007u,
                "The lexer stage module failed to produce TOKEN_STREAM OIR.");
        }
        goto cleanup;
    }
    occ_module_loader_close(&lexer_loaded);

    if (occ_module_loader_open(&parser_loaded, parser_module_path,
        parser_error, sizeof(parser_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_PARSER, 6008u,
            parser_error[0] ? parser_error : "The parser stage module could not be loaded.");
        goto cleanup;
    }

    module_inputs[1].bytes = token_artifact;
    module_inputs[1].length = token_artifact_length;
    if (occ_module_loader_invoke(&parser_loaded, module_inputs, 2u, job->job_id,
        &job->diagnostics, 4096u, OCC_AST_OUTPUT_MAX,
        &ast_artifact, &ast_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_PARSER, 6009u,
                "The parser stage module rejected the source or failed to produce AST OIR.");
        }
        goto cleanup;
    }

    /* Semantic analysis is a separate DLL stage: AST OIR -> SEMANTIC_AST OIR. */
    if (occ_module_loader_open(&semantic_loaded, semantic_module_path,
        semantic_error, sizeof(semantic_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_SEMANTIC, 6012u,
            semantic_error[0] ? semantic_error : "The semantic stage module could not be loaded.");
        goto cleanup;
    }
    memset(module_inputs, 0, sizeof(module_inputs));
    module_inputs[0].bytes = ast_artifact;
    module_inputs[0].length = ast_artifact_length;
    if (occ_module_loader_invoke(&semantic_loaded, module_inputs, 1u, job->job_id,
        &job->diagnostics, 4096u, OCC_SEMANTIC_OUTPUT_MAX,
        &semantic_artifact, &semantic_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_SEMANTIC, 6013u,
                "The semantic stage module failed to produce SEMANTIC_AST OIR.");
        }
        goto cleanup;
    }
    occ_module_loader_close(&semantic_loaded);

    /* Lowering is now a first-class DLL stage: SEMANTIC_AST -> OIR_MODULE. */
    if (occ_module_loader_open(&lowering_loaded, lowering_module_path,
        lowering_error, sizeof(lowering_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_LOWERING, 6014u,
            lowering_error[0] ? lowering_error : "The OIR lowering stage module could not be loaded.");
        goto cleanup;
    }
    if (!lowering_loaded.module ||
        lowering_loaded.module->descriptor.stage_id != OCC_STAGE_OIR_LOWERING ||
        lowering_loaded.module->descriptor.output_artifact_kind != OIR_KIND_MODULE) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_LOWERING, 6015u,
            "The loaded lowering module does not match the required stage contract.");
        goto cleanup;
    }

    memset(module_inputs, 0, sizeof(module_inputs));
    module_inputs[0].bytes = semantic_artifact;
    module_inputs[0].length = semantic_artifact_length;
    if (occ_module_loader_invoke(&lowering_loaded, module_inputs, 1u,
        job->job_id, &job->diagnostics, 4096u, OCC_MODULE_OUTPUT_MAX,
        &lowered_artifact, &lowered_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_LOWERING, 6016u,
                "The OIR lowering stage failed to produce OIR_MODULE.");
        }
        goto cleanup;
    }

    if (!occ_validate_module_artifact(
        lowered_artifact, lowered_artifact_length, job->job_id, OCC_STAGE_OIR_LOWERING)) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_LOWERING, 6017u,
            "The OIR lowering output failed host-side artifact or payload validation.");
        goto cleanup;
    }
    occ_module_loader_close(&lowering_loaded);

    /* The independent verifier is a mandatory gate between lowering and
       every downstream optimizer/backend consumer. */
    if (occ_module_loader_open(&verifier_loaded, verifier_module_path,
        verifier_error, sizeof(verifier_error)) != OCC_MODULE_LOADER_OK) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6020u,
            verifier_error[0] ? verifier_error : "The OIR verifier stage module could not be loaded.");
        goto cleanup;
    }
    if (!verifier_loaded.module ||
        verifier_loaded.module->descriptor.stage_id != OCC_STAGE_OIR_VERIFY ||
        verifier_loaded.module->descriptor.output_artifact_kind != OIR_KIND_MODULE) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6021u,
            "The loaded verifier module does not match the verified OIR_MODULE stage contract.");
        goto cleanup;
    }
    memset(module_inputs, 0, sizeof(module_inputs));
    module_inputs[0].bytes = lowered_artifact;
    module_inputs[0].length = lowered_artifact_length;
    /* Provenance proof needs the originating Semantic AST as read-only evidence. */
    module_inputs[1].bytes = semantic_artifact;
    module_inputs[1].length = semantic_artifact_length;
    if (occ_module_loader_invoke(&verifier_loaded, module_inputs, 2u,
        job->job_id, &job->diagnostics, 4096u, OCC_VERIFIER_OUTPUT_MAX,
        &verified_artifact, &verified_artifact_length) != OCC_MODULE_LOADER_OK) {
        if (occ_diagnostics_count(&job->diagnostics) == 0u) {
            occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6022u,
                "The OIR verifier rejected the lowered module.");
        }
        goto cleanup;
    }
    if (!occ_validate_module_artifact(
        verified_artifact, verified_artifact_length, job->job_id, OCC_STAGE_OIR_VERIFY)) {
        occ_add_host_diagnostic(job, OCC_STAGE_OIR_VERIFY, 6023u,
            "The verifier output failed host-side verified OIR_MODULE validation.");
        goto cleanup;
    }
    occ_module_loader_close(&verifier_loaded);
    free(lowered_artifact);
    lowered_artifact = NULL;
    lowered_artifact_length = 0u;

    if (oir_artifact_open(ast_artifact, ast_artifact_length, &ast_view) != OIR_STATUS_OK ||
        ast_view.header.artifact_kind != OIR_KIND_AST ||
        ast_view.header.job_id != job->job_id) goto oir_failure;
    for (i = 0u; i < ast_view.section_count; ++i) {
        if (oir_artifact_get_section(&ast_view, (uint32_t)i,
            &ast_payload_section) != OIR_STATUS_OK) goto oir_failure;
        if (ast_payload_section.type == OIR_SECTION_PAYLOAD) break;
    }
    if (i == ast_view.section_count ||
        ast_payload_section.length > SIZE_MAX ||
        oir_ast_node_table_open(ast_payload_section.data,
            (size_t)ast_payload_section.length, &ast_table) != OIR_STATUS_OK)
        goto oir_failure;

    node_storage = (ASTNode**)calloc(ast_table.node_count, sizeof(*node_storage));
    incoming_counts = (uint32_t*)calloc(ast_table.node_count, sizeof(*incoming_counts));
    visited = (uint8_t*)calloc(ast_table.node_count, sizeof(*visited));
    graph_stack = (OirAstGraphStackEntry*)calloc(ast_table.node_count, sizeof(*graph_stack));
    if (!node_storage || !incoming_counts || !visited || !graph_stack)
        goto allocation_failure;

    oir_status = oir_ast_artifact_read_frontend_ast(ast_artifact, ast_artifact_length,
        node_storage, ast_table.node_count,
        incoming_counts, ast_table.node_count,
        visited, ast_table.node_count,
        graph_stack, ast_table.node_count, &ast_root);
    if (oir_status != OIR_STATUS_OK || !ast_root) goto oir_failure;

    source_context->ast_root = ast_root;
    ast_root = NULL;
    *out_context = source_context;
    source_context = NULL;
    *out_module_artifact = verified_artifact;
    *out_module_artifact_length = verified_artifact_length;
    verified_artifact = NULL;
    verified_artifact_length = 0u;
    *out_semantic_artifact = semantic_artifact;
    *out_semantic_artifact_length = semantic_artifact_length;
    semantic_artifact = NULL;
    semantic_artifact_length = 0u;
    success = 1;
    goto cleanup;

allocation_failure:
    occ_add_host_diagnostic(job, OCC_STAGE_OCC_HOST, 6010u,
        "Memory allocation failed while preparing the frontend stage handoff.");
    goto cleanup;
oir_failure:
    occ_add_host_diagnostic(job, OCC_STAGE_OIR, 6011u,
        "The OCC host could not construct or validate a frontend OIR artifact.");
    goto cleanup;
cleanup:
    if (!success && source_context && out_context && !*out_context) {
        *out_context = source_context;
        source_context = NULL;
    }
    if (ast_root) ast_destroy(ast_root);
    free(node_storage);
    free(incoming_counts);
    free(visited);
    free(graph_stack);
    free(lowered_artifact);
    free(verified_artifact);
    free(semantic_artifact);
    free(ast_artifact);
    free(token_artifact);
    occ_module_loader_close(&lowering_loaded);
    occ_module_loader_close(&verifier_loaded);
    occ_module_loader_close(&semantic_loaded);
    occ_module_loader_close(&parser_loaded);
    occ_module_loader_close(&lexer_loaded);
    free(source_payload);
    free(source_artifact);
    if (source_context) parser_destroy(source_context);
    return success;
}

static void occ_save_failure_checkpoint(
    OccCompilationContext* job,
    const char* source_path,
    const uint8_t* source_bytes,
    size_t source_length
);

static int get_executable_dir(char* out_dir, size_t out_size) {
    if (!out_dir || out_size == 0) return 0;

    char executable_path[OCC_PATH_BUFFER];

#if defined(_WIN32)
    DWORD length = GetModuleFileNameA(NULL, executable_path, (DWORD)sizeof(executable_path));
    if (length == 0 || length >= sizeof(executable_path)) return 0;
    executable_path[length] = '\0';
#elif defined(__APPLE__)
    uint32_t length = (uint32_t)sizeof(executable_path);
    if (_NSGetExecutablePath(executable_path, &length) != 0) return 0;
    executable_path[sizeof(executable_path) - 1] = '\0';
#else
    ssize_t length = readlink("/proc/self/exe", executable_path, sizeof(executable_path) - 1);
    if (length < 0 || (size_t)length >= sizeof(executable_path) - 1) return 0;
    executable_path[length] = '\0';
#endif

    char* slash = strrchr(executable_path, '/');
    char* backslash = strrchr(executable_path, '\\');
    char* last_separator = slash;
    if (backslash && (!last_separator || backslash > last_separator)) {
        last_separator = backslash;
    }
    if (!last_separator) return 0;

    if (last_separator == executable_path ||
        (last_separator == executable_path + 2 && executable_path[1] == ':')) {
        last_separator[1] = '\0';
    } else {
        *last_separator = '\0';
    }

    size_t dir_length = strlen(executable_path);
    if (dir_length + 1 > out_size) return 0;
    memcpy(out_dir, executable_path, dir_length + 1);
    return 1;
}

static int path_join(char* out, size_t out_size, const char* base, const char* relative) {
    if (!out || out_size == 0 || !base || !relative) return 0;

    size_t base_length = strlen(base);
    size_t relative_length = strlen(relative);
    int has_separator = base_length > 0 &&
        (base[base_length - 1] == '/' || base[base_length - 1] == '\\');
    size_t separator_length = (base_length > 0 && !has_separator) ? 1u : 0u;

    if (base_length + separator_length + relative_length + 1u > out_size) return 0;

    memcpy(out, base, base_length);
    if (separator_length) {
#if defined(_WIN32)
        out[base_length++] = '\\';
#else
        out[base_length++] = '/';
#endif
    }
    memcpy(out + base_length, relative, relative_length + 1u);
    return 1;
}

// Basit Config Okuyucu
static void get_config_language(const char* config_path, char* out_lang, size_t size) {
    // Varsayılan: İngilizce
    if (!out_lang || size == 0) return;
    strncpy(out_lang, "en", size - 1);
    out_lang[size - 1] = '\0';

    FILE* f = fopen(config_path, "r");
    if (!f) return;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "language", 8) != 0) continue;

        p += 8;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '=') continue;
        p++;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '"') continue;

        p++;
        char* end = strchr(p, '"');
        if (!end) continue;

        size_t len = (size_t)(end - p);
        if (len >= size) len = size - 1;
        memcpy(out_lang, p, len);
        out_lang[len] = '\0';
        break;
    }
    fclose(f);
}

// Target listeleme: platformdan bağımsız olarak executable yanındaki targets dizinini kullanır.
static void list_targets(const char* target_dir) {
    printf("\nKayitli Target Profilleri (targets/):\n");
    printf("-------------------------------------------\n");

#if defined(_WIN32)
    char pattern[OCC_PATH_BUFFER];
    if (!path_join(pattern, sizeof(pattern), target_dir, "*.target")) {
        printf("  (Target dizini yolu cok uzun)\n");
        printf("-------------------------------------------\n\n");
        return;
    }

    WIN32_FIND_DATAA find_data;
    HANDLE search = FindFirstFileA(pattern, &find_data);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (!(find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                printf("  - %s\n", find_data.cFileName);
            }
        } while (FindNextFileA(search, &find_data));
        FindClose(search);
    } else {
        printf("  (Target dosyasi bulunamadi: %s)\n", target_dir);
    }
#else
    DIR* directory = opendir(target_dir);
    if (!directory) {
        printf("  (Target dizini acilamadi: %s)\n", target_dir);
    } else {
        struct dirent* entry;
        int found = 0;
        while ((entry = readdir(directory)) != NULL) {
            size_t name_length = strlen(entry->d_name);
            if (name_length >= 7 &&
                strcmp(entry->d_name + name_length - 7, ".target") == 0) {
                printf("  - %s\n", entry->d_name);
                found = 1;
            }
        }
        if (!found) printf("  (Hicbir .target dosyasi bulunamadi)\n");
        closedir(directory);
    }
#endif

    printf("-------------------------------------------\n\n");
}


static int valid_target_profile_name(const char* name) {
    size_t i, n;
    if (!name || !(n = strlen(name)) || n >= 64u) return 0;
    for (i = 0u; i < n; ++i) {
        unsigned char ch = (unsigned char)name[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return 0;
    }
    return 1;
}

static int create_target_profile_scaffold(const char* dir) {
    char name[64], filename[96], path[OCC_PATH_BUFFER];
    FILE* f;
    size_t n, i;
    printf("Yeni profil adi: ");
    if (!fgets(name, sizeof(name), stdin)) return 0;
    n = strcspn(name, "\r\n");
    name[n] = '\0';
    if (!n || n >= sizeof(name)) return 0;
    for (i = 0u; i < n; ++i) {
        unsigned char ch = (unsigned char)name[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return 0;
    }
    if (snprintf(filename, sizeof(filename), "%s.target", name) < 0 ||
        !path_join(path, sizeof(path), dir, filename)) return 0;
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
        fprintf(stderr, "Hata: Target profili zaten mevcut.\n");
        return 0;
    }
    f = fopen(path, "wb");
    if (!f) return 0;
    if (fprintf(f,
        "# OCC unified Target Profile. Complete all fields using documented target facts.\n"
        "[target_info]\nschema_major = 2\nschema_minor = 0\nprofile_id = \"%s\"\nprofile_kind = \"family\"\n"
        "os = \"TODO\"\nruntime = \"TODO\"\npackage_format = \"TODO\"\nabi = \"TODO\"\n"
        "binary_format = \"TODO\"\nentry_point = \"_start\"\nstack_alignment_bytes = 16\npage_size_bytes = 4096\n\n"
        "[cpu]\nid = \"cpu0\"\nkind = \"cpu\"\nvendor = \"TODO\"\nmodel = \"TODO\"\n"
        "architecture = \"TODO\"\nisa_profile = \"TODO\"\ncore_count = 0\nword_size_bits = 64\n"
        "address_size_bits = 64\nendian = \"little\"\ngeneral_register_count = 1\n"
        "vector_register_count = 0\npredicate_register_count = 0\nvector_width_bits = 0\n"
        "atomic_widths = 8\nfp_formats = fp32\nfeatures = hardware_float\nisa_extensions = baseline\n", name) < 0) {
        fclose(f);
        remove(path);
        return 0;
    }
    if (fclose(f) != 0) {
        remove(path);
        return 0;
    }
    printf("Yeni Target Profile taslagi olusturuldu: %s\n", path);
    printf("TODO alanlarini tamamlayip profil semasina gore dogrulamadan kullanmayin.\n");
    return 1;
}

static uint64_t occ_make_job_id(void) {
    struct timespec now;
    static uint32_t sequence = 0u;
    uint64_t value;
    if (timespec_get(&now, TIME_UTC) == TIME_UTC && now.tv_sec >= 0) {
        value = (uint64_t)now.tv_sec * UINT64_C(1000000000) +
            (uint64_t)now.tv_nsec;
    } else {
        value = (uint64_t)time(NULL) * UINT64_C(1000000);
    }
    return value + (uint64_t)(++sequence);
}

static void occ_add_host_diagnostic(
    OccCompilationContext* job,
    uint32_t stage_id,
    uint32_t code,
    const char* message
) {
    OccDiagnosticInput input = {0};
    if (!job || !message) return;
    input.code = code;
    input.stage_id = stage_id;
    input.message_id = code;
    input.severity = OCC_DIAG_ERROR;
    input.message = message;
    input.message_length = strlen(message);
    (void)occ_diagnostics_add(&job->diagnostics, &input);
}

static void occ_save_failure_checkpoint(
    OccCompilationContext* job,
    const char* source_path,
    const uint8_t* source_bytes,
    size_t source_length
) {
    OccDiagnosticView last;
    uint32_t stage_id = OCC_STAGE_PARSER;
    char artifact_path[4096];

    if (!job || !source_path || (!source_bytes && source_length != 0u) ||
        occ_diagnostics_count(&job->diagnostics) == 0u) return;

    if (occ_diagnostics_get(&job->diagnostics,
        occ_diagnostics_count(&job->diagnostics) - 1u, &last) &&
        last.record && last.record->stage_id != 0u) {
        stage_id = last.record->stage_id;
    }

    if (occ_failure_store_save(
        "occ-errors", job->job_id, stage_id, source_path,
        source_bytes, source_length,
        &job->diagnostics, artifact_path, sizeof(artifact_path))) {
        fprintf(stderr, "Hata kaydi saklandi: %s\n", artifact_path);
    } else {
        fprintf(stderr, "Hata: OIR hata kaydi yazilamadi (job=%llu).\n",
            (unsigned long long)job->job_id);
    }
}

static int occ_stdin_is_interactive(void) {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

/* Resolve the native target from the running OS and machine architecture.
 * Do not infer CPU microarchitecture or silently choose a cross-target. */
static const char* occ_host_default_target(void) {
#if defined(_WIN32)
    SYSTEM_INFO native_info;
    GetNativeSystemInfo(&native_info);
    if (native_info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64)
        return "Win64";
    return NULL;
#elif defined(__APPLE__)
    struct utsname host_info;
    if (uname(&host_info) != 0) return NULL;
    if (strcmp(host_info.machine, "arm64") == 0 ||
        strcmp(host_info.machine, "aarch64") == 0)
        return "macOS_AArch64";
    return NULL;
#elif defined(__linux__)
    struct utsname host_info;
    if (uname(&host_info) != 0) return NULL;
    if (strcmp(host_info.machine, "x86_64") == 0 ||
        strcmp(host_info.machine, "amd64") == 0)
        return "Linux64";
    return NULL;
#else
    return NULL;
#endif
}

int main(int argc, char **argv) {
    int exit_code = 0;
    /* Resolve runtime assets from the executable location, not the caller's CWD. */
    char executable_dir[OCC_PATH_BUFFER];
    char config_path[OCC_PATH_BUFFER];
    char target_dir[OCC_PATH_BUFFER];
    char lang_path[OCC_PATH_BUFFER];
    char lang_relative[96];

    if (!get_executable_dir(executable_dir, sizeof(executable_dir)) ||
        !path_join(config_path, sizeof(config_path), executable_dir, "../occ.ocf") ||
        !path_join(target_dir, sizeof(target_dir), executable_dir, "../targets")) {
        fprintf(stderr, "Hata: OCC package/runtime dizinleri cozumlenemedi.\n");
        return 1;
    }

    char lang[16];
    get_config_language(config_path, lang, sizeof(lang));
    int lang_length = snprintf(lang_relative, sizeof(lang_relative), "../lang/messages_%s.conf", lang);
    if (lang_length < 0 || (size_t)lang_length >= sizeof(lang_relative) ||
        !path_join(lang_path, sizeof(lang_path), executable_dir, lang_relative)) {
        fprintf(stderr, "Hata: Dil dosyasi yolu olusturulamadi.\n");
        return 1;
    }
    msg_init(lang_path);

    if (argc > 1 && (strcmp(argv[1], "-nexus") == 0 ||
        strcmp(argv[1], "--nexus") == 0)) {
        if (argc != 2) {
            fprintf(stderr, "Hata: -nexus komutu baska argumanlarla kullanilamaz.\n");
            return 1;
        }
        return occ_execute_nxrun("occ.nxrun", argv[0]);
    }

    if (argc < 2) {
        printf("%s\n", msg_get(MSG_USAGE));
        printf("  --target <profile_name> : hedef sec\n");
        printf("  --target list : kayitli profilleri listele\n");
        printf("  --target new : profil taslagi olustur\n");
        printf("  --native, -native : host OS/mimarisine gore derle (varsayilan)\n");
        printf("  -nexus : occ.nxrun proje manifestini toplu derle\n");
        list_targets(target_dir);
        return 1;
    }

    // CLI argümanlarını sıradan bağımsız ayrıştır.
    const char* project_config_path = NULL;
    OccProjectConfig project_config;
    char project_target_name[OCC_PROJECT_CONFIG_MAX_VALUE_BYTES] = {0};
    memset(&project_config, 0, sizeof(project_config));
    const char* target_name = NULL;
    const char* cpu_name = NULL;
    char resolved_cpu_profile_name[OCC_CPU_PROFILE_ID_SIZE] = {0};
    int native_requested = 0;
    const char* source_file = NULL;
    int target_list_requested = 0;
    int target_new_requested = 0;
    int native_profile_requested = 0;
    uint8_t optimization_level = 0u;
    int optimization_option_seen = 0;
    int stop_after_verify = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("%s\n", msg_get(MSG_USAGE));
            printf("  --target <profile_name> : hedef sec\n");
            printf("  --target list : kayitli profilleri listele\n");
            printf("  --target new : profil taslagi olustur\n");
            printf("  --native, -native : calisan host OS/mimarisine gore derle (varsayilan)\n");
            printf("  --project-config <occ.ocf> : proje build ayarlarini yukle (su an Verifier-only)\n");
            printf("  --native-profile : targets/native.target olustur, dogrula veya manuel duzenlemeyi kabul et\n");
            printf("  --cpu <cpu_profile> : O1-O3 icin istege bagli; cross-target O4 icin zorunlu, native O4 icin kanitli profil varsa otomatik\n");
            printf("  --o4 : O1-O3 + Pass 13 hedefe bagimli zamanlama; native CPU profili guvenli bicimde cozulur\n");
            printf("  -nexus : occ.nxrun proje manifestini toplu derle\n");
            list_targets(target_dir);
                return 0;
        } else if (strcmp(argv[i], "--project-config") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '-' || project_config_path) {
                fprintf(stderr, "Hata: --project-config tek bir dosya yolu gerektirir.\n");
                return 1;
            }
            project_config_path = argv[++i];
        } else if (strcmp(argv[i], "--native") == 0 ||
                   strcmp(argv[i], "-native") == 0) {
            if (native_requested) {
                fprintf(stderr, "Hata: --native yalnizca bir kez belirtilebilir.\n");
                return 1;
            }
            native_requested = 1;
        } else if (strcmp(argv[i], "--native-profile") == 0) {
            if (native_profile_requested) { fprintf(stderr, "Hata: --native-profile yalnizca bir kez belirtilebilir.\n"); return 1; }
            native_profile_requested = 1;
        } else if (strcmp(argv[i], "--stop-after-verify") == 0) {
            stop_after_verify = 1;
        } else if (strcmp(argv[i], "--o1") == 0) {
            if (optimization_option_seen) {
                fprintf(stderr, "Hata: Birden fazla optimizasyon seviyesi belirtilemez.\n");
                return 1;
            }
            optimization_level = 1u;
            optimization_option_seen = 1;
        } else if (strcmp(argv[i], "--o2") == 0) {
            if (optimization_option_seen) {
                fprintf(stderr, "Hata: Birden fazla optimizasyon seviyesi belirtilemez.\n");
                return 1;
            }
            optimization_level = 2u;
            optimization_option_seen = 1;
        } else if (strcmp(argv[i], "--o3") == 0) {
            if (optimization_option_seen) {
                fprintf(stderr, "Hata: Birden fazla optimizasyon seviyesi belirtilemez.\n");
                return 1;
            }
            optimization_level = 3u;
            optimization_option_seen = 1;
        } else if (strcmp(argv[i], "--o4") == 0) {
            if (optimization_option_seen) {
                fprintf(stderr, "Hata: Birden fazla optimizasyon seviyesi belirtilemez.\n");
                return 1;
            }
            optimization_level = 4u;
            optimization_option_seen = 1;
        } else if (strcmp(argv[i], "--cpu") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '-' || cpu_name) {
                fprintf(stderr, "Hata: --cpu tek bir CPU profil adi gerektirir.\n");
                return 1;
            }
            cpu_name = argv[++i];
            if (!valid_target_profile_name(cpu_name)) {
                fprintf(stderr, "Hata: CPU profil adi yalnizca 1-63 harf, rakam, '_' veya '-' icerebilir.\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--target") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '-' || target_name ||
                target_list_requested || target_new_requested) {
                fprintf(stderr, "Hata: --target tek bir profil adi, list veya new gerektirir.\n");
                return 1;
            }
            target_name = argv[++i];
            if (!valid_target_profile_name(target_name)) {
                fprintf(stderr, "Hata: Target adi yalnizca 1-63 harf, rakam, '_' veya '-' icerebilir.\n");
                return 1;
            }
            if (strcmp(target_name, "list") == 0) target_list_requested = 1;
            else if (strcmp(target_name, "new") == 0) target_new_requested = 1;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Hata: Bilinmeyen seçenek: %s\n", argv[i]);
            return 1;
        } else if (!source_file) {
            source_file = argv[i];
        } else {
            fprintf(stderr, "Hata: Birden fazla kaynak dosyası belirtildi: %s\n", argv[i]);
            return 1;
        }
    }

    if (native_requested && target_name) {
        fprintf(stderr, "Hata: --native/-native ile --target birlikte kullanilamaz.\\n");
        return 1;
    }
    if ((target_list_requested || target_new_requested || native_profile_requested) && project_config_path) {
        fprintf(stderr, "Hata: --project-config normal kaynak derleme akisi disindaki komutlarla kullanilamaz.\\n");
        return 1;
    }

    if (project_config_path) {
        OccProjectConfigStatus config_status =
            occ_project_config_load(project_config_path, &project_config);
        if (config_status != OCC_PROJECT_CONFIG_OK) {
            fprintf(stderr, "Hata: Proje konfigurasyonu yuklenemedi (%s): %s\n",
                project_config_path, occ_project_config_status_string(config_status));
            return 1;
        }
        /* Never silently ignore settings that are not wired into the driver yet. */
        if (project_config.include_count != 0u ||
            project_config.dependency_count != 0u) {
            fprintf(stderr,
                "Hata: occ.ocf include/dependency kayitlari henuz driver/OCM "
                "resolver entegrasyonuna bagli degil.\n");
            occ_project_config_destroy(&project_config);
            return 1;
        }
        if (!target_name && !native_requested &&
            (project_config.present_fields & OCC_PROJECT_CONFIG_PRESENT_TARGET)) {
            if (snprintf(project_target_name, sizeof(project_target_name), "%s",
                    project_config.target) < 0 ||
                strlen(project_config.target) >= sizeof(project_target_name)) {
                fprintf(stderr, "Hata: occ.ocf target alani cok uzun.\\n");
                occ_project_config_destroy(&project_config);
                return 1;
            }
            target_name = project_target_name;
        }
        if (!optimization_option_seen) {
            if (strcmp(project_config.optimization, "o1") == 0) optimization_level = 1u;
            else if (strcmp(project_config.optimization, "o2") == 0) optimization_level = 2u;
            else if (strcmp(project_config.optimization, "o3") == 0) optimization_level = 3u;
            else if (strcmp(project_config.optimization, "o4") == 0) optimization_level = 4u;
        }
        if (!stop_after_verify) stop_after_verify = project_config.stop_after_verify;
        if (!stop_after_verify) {
            fprintf(stderr,
                "Hata: occ.ocf application output istegi mevcut driver tarafinda "
                "tamamlanamaz; genel executable linker henuz yok. Simdilik "
                "--stop-after-verify veya occ.ocf icinde stop_after_verify=true kullanin.\n");
            occ_project_config_destroy(&project_config);
            return 1;
        }
    }

    if (native_requested && target_name) {
        fprintf(stderr, "Hata: --native/-native ile --target birlikte kullanilamaz.\n");
        return 1;
    }

    if (target_list_requested) {
        if (source_file || cpu_name || native_requested || native_profile_requested || optimization_level != 0u) { fprintf(stderr, "Hata: --target list kaynak dosyayla kullanilamaz ve --native ile birlestirilemez.\n"); return 1; }
        list_targets(target_dir);
        return 0;
    }
    if (target_new_requested) {
        if (source_file || cpu_name || native_requested || native_profile_requested || optimization_level != 0u) { fprintf(stderr, "Hata: --target new kaynak dosyayla kullanilamaz ve --native ile birlestirilemez.\n"); return 1; }
        return create_target_profile_scaffold(target_dir) ? 0 : 1;
    }

    if (native_profile_requested) {
        const char* host_family;
        OccCpuInfo detected_cpu;
        OccCpuStatus detect_status;
        char profile_message[256];
        if (source_file || target_name || cpu_name || native_requested || project_config_path ||
            optimization_level != 0u || stop_after_verify) {
            fprintf(stderr, "Hata: --native-profile tek basina kullanilmalidir.\n");
            return 1;
        }
        host_family = occ_host_default_target();
        if (!host_family) {
            fprintf(stderr, "Hata: Bu host OS/mimari icin native target sablonu bulunamadi.\n");
            return 1;
        }
        memset(&detected_cpu, 0, sizeof(detected_cpu));
        detect_status = occ_cpu_detect(&detected_cpu);
        if (!occ_native_profile_prepare(target_dir, host_family, &detected_cpu,
                detect_status, occ_stdin_is_interactive(),
                profile_message, sizeof(profile_message))) {
            fprintf(stderr, "Hata: %s\n", profile_message);
            return 1;
        }
        printf("[OCC] %s\n", profile_message);
        return 0;
    }

    if (cpu_name && optimization_level == 0u) {
        fprintf(stderr, "Hata: --cpu yalnizca O1-O4 optimizasyon profilleriyle kullanilabilir.\n");
        return 1;
    }

    if (!source_file) {
        printf("%s\n", msg_get(MSG_USAGE));
        printf("  --o1 : guvenli OIR scalar optimizasyon profili\n");
        printf("  --o2 : O1 + SCCP ve CFG optimizasyon profili\n");
        list_targets(target_dir);
        return 1;
    }

    {
        int native_target_selected = (target_name == NULL);
        OccCpuInfo native_cpu_info;
        OccCpuStatus native_cpu_status = OCC_CPU_STATUS_DETECTION_FAILED;
        int native_cpu_ready = 0;
        if (!target_name) {
            const char* host_family = occ_host_default_target();
            char profile_message[256];
            if (!host_family) {
                fprintf(stderr,
                    "Hata: Bu host OS/mimari icin varsayilan target tanimli degil. "
                    "Lutfen --target ile bir hedef belirtin.\n");
                list_targets(target_dir);
                return 1;
            }
            memset(&native_cpu_info, 0, sizeof(native_cpu_info));
            native_cpu_status = occ_cpu_detect(&native_cpu_info);
            native_cpu_ready = 1;
            if (!occ_native_profile_prepare(target_dir, host_family, &native_cpu_info,
                    native_cpu_status, occ_stdin_is_interactive(),
                    profile_message, sizeof(profile_message))) {
                fprintf(stderr, "Hata: %s\n", profile_message);
                return 1;
            }
            target_name = "native";
            printf("[OCC] %s host target secildi: native (%s)\n",
                native_requested ? "Acik native" : "Otomatik native", host_family);
            printf("[OCC] %s\n", profile_message);
        }

        if (optimization_level == 4u && !cpu_name && native_target_selected) {
            OccCpuDatabaseMatch database_match;
            OccCpuDatabaseStatus database_status;
            if (!native_cpu_ready) {
                memset(&native_cpu_info, 0, sizeof(native_cpu_info));
                native_cpu_status = occ_cpu_detect(&native_cpu_info);
                native_cpu_ready = 1;
            }
            if ((native_cpu_status != OCC_CPU_STATUS_OK &&
                 native_cpu_status != OCC_CPU_STATUS_PARTIAL) ||
                !native_cpu_info.identity_available) {
                fprintf(stderr,
                    "Hata: O4 native CPU profili otomatik cozumlenemedi: "
                    "calisma zamaninda CPU kimligi guvenilir bicimde algilanamadi.\n");
                return 1;
            }
            database_status = occ_cpu_database_resolve(&native_cpu_info, &database_match);
            if (database_status != OCC_CPU_DATABASE_MATCH || !database_match.matched) {
                fprintf(stderr,
                    "Hata: O4 native CPU profili otomatik cozumlenemedi: "
                    "CPU kimligi veritabaninda bulunamadi (%s, family=%u, model=%u). "
                    "Kaniti tam bir --cpu profili belirtin.\n",
                    native_cpu_info.vendor, native_cpu_info.family, native_cpu_info.model);
                return 1;
            }
            if (!database_match.scheduling_profile_available) {
                fprintf(stderr,
                    "Hata: O4 native CPU profili otomatik cozumlenemedi: "
                    "%s mikro-mimarisi tanindi ancak kaniti tam bir schema 2.2 "
                    "zamanlama profili henuz kayitli degil.\n",
                    database_match.microarchitecture);
                return 1;
            }
            (void)snprintf(resolved_cpu_profile_name,
                sizeof(resolved_cpu_profile_name), "%s", database_match.profile_id);
            cpu_name = resolved_cpu_profile_name;
            printf("[OCC] Native CPU profili otomatik secildi: %s (%s)\n",
                cpu_name, database_match.microarchitecture);
        }
    }

    if (optimization_level == 4u && !cpu_name) {
        fprintf(stderr, "Hata: O4 icin --cpu <cpu_implementation_profile> zorunludur. "
            "Cross-target derlemede CPU profili acikca belirtilmelidir.\n");
        return 1;
    }

    // Target descriptor path is anchored to the executable's runtime layout.
    char target_filename[512];
    char target_path[OCC_PATH_BUFFER];
    char cpu_filename[512];
    char cpu_path[OCC_PATH_BUFFER];
    int target_filename_length = snprintf(target_filename, sizeof(target_filename), "%s.target", target_name);
    int cpu_filename_length = cpu_name ?
        snprintf(cpu_filename, sizeof(cpu_filename), "%s.target", cpu_name) : 0;
    if (target_filename_length < 0 ||
        (size_t)target_filename_length >= sizeof(target_filename) ||
        !path_join(target_path, sizeof(target_path), target_dir, target_filename) ||
        (cpu_name && (cpu_filename_length < 0 ||
            (size_t)cpu_filename_length >= sizeof(cpu_filename) ||
            !path_join(cpu_path, sizeof(cpu_path), target_dir, cpu_filename)))) {
        fprintf(stderr, "Hata: Target Profile yolu olusturulamadi.\n");
        return 1;
    }

    printf(msg_get(MSG_OCC_PROCESSING), source_file);

    OccCompilationOptions compilation_options = {0};
    OccCompilationContext job;
    uint64_t job_id = occ_make_job_id();
    compilation_options.target_name = target_name;
    compilation_options.optimization_level = optimization_level;
    if (!occ_compilation_init(&job, job_id, &compilation_options) ||
        !occ_compilation_begin(&job)) {
        fprintf(stderr, "Hata: Derleme isi baslatilamadi.\n");
        occ_compilation_destroy(&job);
        return 1;
    }

    ParserContext* ctx = NULL;
    uint8_t* module_artifact = NULL;
    size_t module_artifact_length = 0u;
    uint8_t* semantic_artifact = NULL;
    size_t semantic_artifact_length = 0u;
    uint8_t* target_profile_artifact = NULL;
    size_t target_profile_artifact_length = 0u;
    char target_profile_error[512] = {0};
    if (cpu_name &&
        !occ_target_profile_artifact_load_pair_named(target_path, cpu_path,
            target_name, cpu_name, optimization_level == 4u, job.job_id,
            &target_profile_artifact, &target_profile_artifact_length,
            target_profile_error, sizeof(target_profile_error))) {
        fprintf(stderr, "Hata: Cozulmus Target Profile: %s\n",
            target_profile_error[0] ? target_profile_error : "profil cifti yuklenemedi");
        exit_code = 1;
    } else if (optimization_level != 0u && !cpu_name &&
        !occ_target_profile_artifact_load_file(
            target_path, job.job_id, &target_profile_artifact,
            &target_profile_artifact_length, target_profile_error,
            sizeof(target_profile_error))) {
        fprintf(stderr, "Hata: Target Profile: %s\n",
            target_profile_error[0] ? target_profile_error : "profil yuklenemedi");
        exit_code = 1;
    }
    if (!occ_build_and_run_parser_module(source_file, executable_dir, &job, &ctx,
            &module_artifact, &module_artifact_length,
            &semantic_artifact, &semantic_artifact_length) ||
        !ctx || !ctx->ast_root || !module_artifact || module_artifact_length == 0u) {
        printf("%s\n", msg_get(MSG_OCC_FAIL_PARSER));
        exit_code = 1;
    }

    if (exit_code == 0 && job.optimization_level != 0u) {
        uint8_t* optimized_verified_module = NULL;
        size_t optimized_verified_module_length = 0u;
        if (!occ_run_optimizer_pipeline(executable_dir,
                module_artifact, module_artifact_length,
                semantic_artifact, semantic_artifact_length,
                target_profile_artifact, target_profile_artifact_length, &job,
                &optimized_verified_module, &optimized_verified_module_length)) {
            exit_code = 1;
        } else {
            free(module_artifact);
            module_artifact = optimized_verified_module;
            module_artifact_length = optimized_verified_module_length;
        }
    }

    if (exit_code == 0 && ctx && ctx->ast_root != NULL) {
        printf("%s\n", msg_get(MSG_OCC_SUCCESS_SEMANTIC));

        /* Semantic validation has already completed in occ_semantic_stage. */
        if (!occ_diagnostics_blocks_output(&job.diagnostics)) {
            char base_name[512];
            strncpy(base_name, source_file, sizeof(base_name) - 1);
            base_name[sizeof(base_name) - 1] = '\0';

            char *dot = strrchr(base_name, '.');
            char *slash = strrchr(base_name, '/');
            char *backslash = strrchr(base_name, '\\');
            char *last_sep = slash;
            if (backslash && (!last_sep || backslash > last_sep)) {
                last_sep = backslash;
            }

            if (dot && (!last_sep || dot > last_sep)) {
                *dot = '\0';
            }

            char ir_path[520];
            char module_path[640];
            int module_path_length;
            snprintf(ir_path, sizeof(ir_path), "%s.oir", base_name);
            module_path_length = snprintf(module_path, sizeof(module_path),
                "%s.module.oir", base_name);
            if (module_path_length < 0 ||
                (size_t)module_path_length >= sizeof(module_path)) {
                fprintf(stderr, "Hata: OIR_MODULE cikti yolu olusturulamadi.\n");
                occ_add_host_diagnostic(&job, OCC_STAGE_OIR_LOWERING, 6018u,
                    "The OIR_MODULE output path exceeds the supported path buffer.");
                exit_code = 1;
            } else if (!parser_save_ir(ctx, ir_path)) {
                fprintf(stderr, "Hata: IR dosyasi kaydedilemedi: %s\n", ir_path);
                occ_add_host_diagnostic(&job, OCC_STAGE_OIR, 4001u,
                    "Failed to write the OIR intermediate artifact.");
                exit_code = 1;
            } else if (!occ_write_artifact_file(module_path, module_artifact,
                module_artifact_length, job.job_id)) {
                fprintf(stderr, "Hata: OIR_MODULE artifact kaydedilemedi: %s\n", module_path);
                occ_add_host_diagnostic(&job, OCC_STAGE_OIR_LOWERING, 6019u,
                    "The validated OIR_MODULE artifact could not be persisted.");
                exit_code = 1;
            } else {
                printf("IR kaydedildi: %s\n", ir_path);
                printf("OIR_MODULE kaydedildi: %s\n", module_path);

                if (stop_after_verify) {
                    printf("Verifier cikisinda duruldu; Codegen calistirilmadi.\n");
                } else if (!occ_run_codegen_stage(executable_dir, target_path,
                    base_name, module_artifact, module_artifact_length, &job)) {
                    exit_code = 1;
                } else if (job.optimization_level == 0u) {
                /* The legacy text bridge consumes pre-OIR IR and is skipped when O1 is selected. */
                char codegen_path[OCC_PATH_BUFFER];
    #if defined(_WIN32)
                const char* codegen_filename = "codegen.dll";
    #elif defined(__APPLE__)
                const char* codegen_filename = "libcodegen.dylib";
    #else
                const char* codegen_filename = "libcodegen.so";
    #endif
                if (!path_join(codegen_path, sizeof(codegen_path), executable_dir, codegen_filename)) {
                    fprintf(stderr, "Hata: Codegen modul yolu olusturulamadi.\n");
                    exit_code = 1;
                }

    #if defined(_WIN32)
                HMODULE hCodegen = exit_code == 0 ? LoadLibraryA(codegen_path) : NULL;
                CodegenRunFn run = hCodegen
                    ? (CodegenRunFn)GetProcAddress(hCodegen, "codegen_run")
                    : NULL;
    #else
                void* hCodegen = exit_code == 0 ? dlopen(codegen_path, RTLD_NOW | RTLD_LOCAL) : NULL;
                CodegenRunFn run = hCodegen
                    ? (CodegenRunFn)dlsym(hCodegen, "codegen_run")
                    : NULL;
    #endif

                if (!hCodegen) {
                    fprintf(stderr, "Hata: Codegen modulu yuklenemedi.\n");
                    occ_add_host_diagnostic(&job, OCC_STAGE_CODEGEN, 5001u,
                        "The code generation module could not be loaded.");
                    exit_code = 1;
                } else if (!run) {
                    fprintf(stderr, "Hata: codegen_run sembolu bulunamadi.\n");
                    occ_add_host_diagnostic(&job, OCC_STAGE_CODEGEN, 5002u,
                        "The codegen_run entry point is missing.");
                    exit_code = 1;
                } else {
                    char asm_path[520];
                    snprintf(asm_path, sizeof(asm_path), "%s.s", base_name);
                    if (run(ir_path, target_path, asm_path) != 0) {
                        fprintf(stderr, "Hata: Codegen islemi basarisiz oldu.\n");
                        occ_add_host_diagnostic(&job, OCC_STAGE_CODEGEN, 5003u,
                            "The code generation stage returned failure.");
                        exit_code = 1;
                    }
                }

    #if defined(_WIN32)
                if (hCodegen) FreeLibrary(hCodegen);
    #else
                if (hCodegen) dlclose(hCodegen);
    #endif
                } else {
                    printf("O1 secildigi icin legacy metin Codegen koprusu atlandi.\n");
                }
            }
        } else {
            exit_code = 1;
        }

    } else {
        printf("%s\n", msg_get(MSG_OCC_FAIL_PARSER));
        exit_code = 1;
    }

    if (exit_code == 0) {
        if (!occ_compilation_complete(&job) ||
            !occ_compilation_can_publish_output(&job)) {
            exit_code = 1;
        }
    }

    if (exit_code != 0) {
        occ_print_job_diagnostics(&job.diagnostics);
        (void)occ_compilation_fail(&job);
        occ_save_failure_checkpoint(&job, source_file,
            ctx ? (const uint8_t*)ctx->source_buffer : NULL,
            ctx ? ctx->source_len : 0u);
    }

    free(module_artifact);
    free(semantic_artifact);
    free(target_profile_artifact);
    if (ctx) parser_destroy(ctx);
    occ_compilation_destroy(&job);
    return exit_code;
}


/* OCC project manifest runner. Paths are relative to the caller's project
 * directory; each source receives an independent compilation job. */
#define OCC_NXRUN_MAX_SOURCES 128u
#define OCC_NXRUN_SOURCE_SIZE 1024u
#define OCC_NXRUN_LINE_SIZE 2049u
#define OCC_NXRUN_MAX_BYTES (1024u * 1024u)

static char* occ_nxrun_trim(char* text) {
    char* end;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' ||
        end[-1] == '\r' || end[-1] == '\n')) --end;
    *end = '\0';
    return text;
}

static int occ_nxrun_string(const char* value, char* out, size_t out_size) {
    size_t n;
    if (!value || !out || out_size < 2u) return 0;
    n = strlen(value);
    if (n < 2u || value[0] != '"' || value[n - 1u] != '"') return 0;
    if (n - 2u >= out_size) return 0;
    if (memchr(value + 1u, '"', n - 2u) ||
        memchr(value + 1u, '\\', n - 2u)) return 0;
    memcpy(out, value + 1u, n - 2u);
    out[n - 2u] = '\0';
    return out[0] != '\0';
}

static int occ_nxrun_relative_source(const char* path) {
    const char* p;
    if (!path || !path[0] || path[0] == '/' || path[0] == '\\' ||
        (path[0] && path[1] == ':')) return 0;
    p = path;
    while (*p) {
        const char* start;
        size_t n;
        while (*p == '/' || *p == '\\') ++p;
        start = p;
        while (*p && *p != '/' && *p != '\\') ++p;
        n = (size_t)(p - start);
        if (n == 2u && start[0] == '.' && start[1] == '.') return 0;
        if (n == 0u) break;
    }
    return 1;
}

static int occ_execute_nxrun(const char* manifest_path, const char* executable_name) {
    FILE* file;
    char line[OCC_NXRUN_LINE_SIZE];
    char section[16] = "";
    char project_name[128] = "";
    char target_name[64] = "";
    char sources[OCC_NXRUN_MAX_SOURCES][OCC_NXRUN_SOURCE_SIZE];
    size_t source_count = 0u, i, j;
    unsigned int schema = 0u;
    int schema_seen = 0, project_seen = 0, target_seen = 0;
    int optimization_seen = 0, stop_seen = 0, stop_after_verify = 0;
    const char* optimization_flag = NULL;
    unsigned long line_number = 0u;
    size_t total_bytes = 0u;
    int failed = 0;

    memset(sources, 0, sizeof(sources));
    file = fopen(manifest_path, "rb");
    if (!file) {
        fprintf(stderr, "Hata: Proje manifesti acilamadi: %s\n", manifest_path);
        return 1;
    }

    while (fgets(line, sizeof(line), file)) {
        char* text;
        char* eq;
        ++line_number;
        if (strlen(line) > OCC_NXRUN_MAX_BYTES - total_bytes) {
            fprintf(stderr, "Hata: occ.nxrun 1 MiB sinirini asiyor.\n");
            failed = 1;
            break;
        }
        total_bytes += strlen(line);
        if (!strchr(line, '\n') && !feof(file)) {
            fprintf(stderr, "Hata: occ.nxrun satiri cok uzun (satir %lu).\n", line_number);
            failed = 1;
            break;
        }
        text = occ_nxrun_trim(line);
        if (!*text || *text == '#') continue;
        if (*text == '[') {
            size_t n = strlen(text);
            if (n < 3u || text[n - 1u] != ']') { failed = 1; break; }
            text[n - 1u] = '\0';
            if (strcmp(text + 1u, "project") == 0) strcpy(section, "project");
            else if (strcmp(text + 1u, "sources") == 0) strcpy(section, "sources");
            else { failed = 1; break; }
            continue;
        }
        eq = strchr(text, '=');
        if (!eq || !section[0]) { failed = 1; break; }
        *eq = '\0';
        {
            char* key = occ_nxrun_trim(text);
            char* value = occ_nxrun_trim(eq + 1u);
            if (strcmp(section, "project") == 0) {
                char parsed[128];
                if (strcmp(key, "schema") == 0) {
                    char* end = NULL;
                    unsigned long v;
                    if (schema_seen) { failed = 1; break; }
                    v = strtoul(value, &end, 10);
                    if (!end || *end || v != 1u) { failed = 1; break; }
                    schema = (unsigned int)v;
                    schema_seen = 1;
                } else if (strcmp(key, "name") == 0) {
                    if (project_seen || !occ_nxrun_string(value, parsed, sizeof(parsed))) { failed = 1; break; }
                    strcpy(project_name, parsed);
                    project_seen = 1;
                } else if (strcmp(key, "target") == 0) {
                    if (target_seen || !occ_nxrun_string(value, parsed, sizeof(parsed)) ||
                        !valid_target_profile_name(parsed)) { failed = 1; break; }
                    strcpy(target_name, parsed);
                    target_seen = 1;
                } else if (strcmp(key, "optimization") == 0) {
                    if (optimization_seen || !occ_nxrun_string(value, parsed, sizeof(parsed))) { failed = 1; break; }
                    if (strcmp(parsed, "none") == 0) optimization_flag = NULL;
                    else if (strcmp(parsed, "o1") == 0) optimization_flag = "--o1";
                    else if (strcmp(parsed, "o2") == 0) optimization_flag = "--o2";
                    else if (strcmp(parsed, "o3") == 0) optimization_flag = "--o3";
                    else { failed = 1; break; }
                    optimization_seen = 1;
                } else if (strcmp(key, "stop_after_verify") == 0) {
                    if (stop_seen) { failed = 1; break; }
                    if (strcmp(value, "true") == 0) stop_after_verify = 1;
                    else if (strcmp(value, "false") == 0) stop_after_verify = 0;
                    else { failed = 1; break; }
                    stop_seen = 1;
                } else { failed = 1; break; }
            } else {
                char parsed[OCC_NXRUN_SOURCE_SIZE];
                if (strcmp(key, "source") != 0 ||
                    source_count >= OCC_NXRUN_MAX_SOURCES ||
                    !occ_nxrun_string(value, parsed, sizeof(parsed)) ||
                    !occ_nxrun_relative_source(parsed)) { failed = 1; break; }
                for (i = 0u; i < source_count; ++i)
                    if (strcmp(sources[i], parsed) == 0) { failed = 1; break; }
                if (failed) break;
                strcpy(sources[source_count++], parsed);
            }
        }
        (void)schema;
    }
    if (ferror(file)) failed = 1;
    if (fclose(file) != 0) failed = 1;
    if (failed || !schema_seen || !project_seen || source_count == 0u) {
        fprintf(stderr,
            "Hata: occ.nxrun gecersiz. schema=1, project.name ve en az bir sources.source gereklidir (satir %lu).\n",
            line_number);
        return 1;
    }

    printf("[OCC] Proje: %s | Kaynak dosya: %u\n",
        project_name, (unsigned int)source_count);
    if (target_seen) printf("[OCC] Target: %s\n", target_name);
    if (optimization_seen) printf("[OCC] Optimization: %s\n",
        optimization_flag ? optimization_flag + 2 : "none");
    if (stop_after_verify) printf("[OCC] Codegen kapali: stop_after_verify=true\n");

    for (i = 0u; i < source_count; ++i) {
        char* child_argv[8];
        int child_argc = 1;
        int result;
        child_argv[0] = (char*)executable_name;
        if (target_seen) {
            child_argv[child_argc++] = "--target";
            child_argv[child_argc++] = target_name;
        }
        if (optimization_flag) child_argv[child_argc++] = (char*)optimization_flag;
        if (stop_after_verify) child_argv[child_argc++] = "--stop-after-verify";
        child_argv[child_argc++] = sources[i];
        child_argv[child_argc] = NULL;
        printf("\n[OCC] (%u/%u) %s\n",
            (unsigned int)(i + 1u), (unsigned int)source_count, sources[i]);
        result = main(child_argc, child_argv);
        if (result != 0) {
            fprintf(stderr, "[OCC] Kaynak derlemesi basarisiz: %s (kod=%d)\n",
                sources[i], result);
            failed = 1;
        }
    }
    for (j = 0u; j < source_count; ++j) sources[j][0] = '\0';
    printf("\n[OCC] Toplu derleme %s.\n", failed ? "hatalarla tamamlandi" : "tamamlandi");
    return failed ? 1 : 0;
}
