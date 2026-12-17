#if !defined(_WIN32)
#define _GNU_SOURCE
#endif
#include "occ_module_api.h"
#include "semantic.h"
#include "ast.h"
#include "oir_ast_artifact.h"
#include "oir_ast_frontend_index.h"
#include "oir_ast_node_table.h"
#include "oir_semantic_ast_artifact.h"
#include "module_import_bundle.h"
#include "semantic_import_environment.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif

#define SEMANTIC_INDEX_MAX ((size_t)2097152u)
typedef struct SemanticResolver {
    const OirAstPointerIndexEntry* entries;
    size_t capacity;
} SemanticResolver;
static const OccStageModuleV1 g_semantic_module;

#if defined(_WIN32)
static INIT_ONCE g_semantic_messages_once = INIT_ONCE_STATIC_INIT;
#else
static pthread_once_t g_semantic_messages_once = PTHREAD_ONCE_INIT;
#endif

/* The catalog is immutable after one-time initialization and lives until DLL unload. */
static void semantic_stage_load_messages(void) {
    char module_path[4096], config_path[4096], language_relative[64], message_path[4096];
    char language[16] = "en";
    FILE* config;
    char line[256];
    char* separator;
#if defined(_WIN32)
    HMODULE module_handle = NULL;
    DWORD length;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)(uintptr_t)&semantic_stage_load_messages, &module_handle)) return;
    length = GetModuleFileNameA(module_handle, module_path, (DWORD)sizeof(module_path));
    if (length == 0u || length >= sizeof(module_path)) return;
    module_path[length] = '\0';
#else
    Dl_info info;
    if (!dladdr((void*)(uintptr_t)&semantic_stage_load_messages, &info) ||
        !info.dli_fname || strlen(info.dli_fname) >= sizeof(module_path)) return;
    strcpy(module_path, info.dli_fname);
#endif
    separator = strrchr(module_path, '/');
#if defined(_WIN32)
    {
        char* backslash = strrchr(module_path, '\\');
        if (backslash && (!separator || backslash > separator)) separator = backslash;
    }
#endif
    if (!separator) return;
    *separator = '\0';
    {
        int n = snprintf(config_path, sizeof(config_path), "%s/../occ.ocf", module_path);
        if (n < 0 || (size_t)n >= sizeof(config_path)) return;
    }
    config = fopen(config_path, "r");
    if (config) {
        while (fgets(line, sizeof(line), config)) {
            char* p = line;
            char* end;
            while (*p == ' ' || *p == '\t') ++p;
            if (strncmp(p, "language", 8u) != 0) continue;
            p += 8u;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p++ != '=') continue;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p++ != '"') continue;
            end = strchr(p, '"');
            if (!end) continue;
            *end = '\0';
            if (p[0] && strlen(p) < sizeof(language)) {
                size_t j; int valid = 1;
                for (j = 0u; p[j] != '\0'; ++j) {
                    if (!((p[j] >= 'a' && p[j] <= 'z') ||
                          (p[j] >= 'A' && p[j] <= 'Z') ||
                          (p[j] >= '0' && p[j] <= '9') ||
                          p[j] == '_' || p[j] == '-')) {
                        valid = 0; break;
                    }
                }
                if (valid) strcpy(language, p);
            }
            break;
        }
        fclose(config);
    }
    {
        int n = snprintf(language_relative, sizeof(language_relative),
            "../lang/messages_%s.conf", language);
        if (n < 0 || (size_t)n >= sizeof(language_relative)) return;
        n = snprintf(message_path, sizeof(message_path), "%s/%s",
            module_path, language_relative);
        if (n < 0 || (size_t)n >= sizeof(message_path)) return;
    }
    msg_init(message_path);
}

#if defined(_WIN32)
static BOOL CALLBACK semantic_stage_messages_once(
    PINIT_ONCE once, PVOID parameter, PVOID* context
) {
    (void)once; (void)parameter; (void)context;
    semantic_stage_load_messages();
    return TRUE;
}
static void semantic_stage_ensure_messages(void) {
    (void)InitOnceExecuteOnce(&g_semantic_messages_once,
        semantic_stage_messages_once, NULL, NULL);
}
#else
static void semantic_stage_messages_once(void) {
    semantic_stage_load_messages();
}
static void semantic_stage_ensure_messages(void) {
    (void)pthread_once(&g_semantic_messages_once, semantic_stage_messages_once);
}
#endif

static OirStatus find_payload(const OirArtifactView* artifact, uint16_t type,
                              OirSectionView* out) {
    uint32_t i; int found=0;
    for(i=0u;i<artifact->section_count;i++) {
        OirSectionView s; OirStatus st=oir_artifact_get_section(artifact,i,&s);
        if(st!=OIR_STATUS_OK) return st;
        if(s.type==type) { if(found) return OIR_STATUS_DUPLICATE_PAYLOAD; *out=s; found=1; }
    }
    return found?OIR_STATUS_OK:OIR_STATUS_MISSING_PAYLOAD;
}
static uint32_t resolve_node(void* user,const ASTNode* node) {
    SemanticResolver* r=(SemanticResolver*)user;
    return (r&&r->entries&&node)?oir_ast_frontend_index_lookup(r->entries,r->capacity,node):0u;
}
static int add_size(size_t* n,size_t v) {
    if(v>SIZE_MAX-*n) return 0; *n+=v; return 1;
}
static int add_name(size_t* n,const char* s) {
    size_t length;
    if (!s || !*s) return 1;
    length = strlen(s);
    if (length > OIR_SEMANTIC_MAX_STRING_TABLE_SIZE ||
        *n > OIR_SEMANTIC_MAX_STRING_TABLE_SIZE - length) return 0;
    *n += length;
    return 1;
}
/* Keep this calculation synchronized with the canonical artifact writer. */
static int required_size(const uint8_t* ast,size_t ast_len,const SemanticResult* m,size_t source_map_len,size_t* out) {
    size_t n=OIR_HEADER_SIZE,ts=0u,ss=0u,rs=0u; uint32_t i,sections;
    if(!ast||!m||!out||!m->finalized||!m->scope_count ||
       m->scope_count>OIR_SEMANTIC_MAX_SCOPE_COUNT ||
       m->type_count>OIR_SEMANTIC_MAX_TYPE_COUNT ||
       m->symbol_count>OIR_SEMANTIC_MAX_SYMBOL_COUNT ||
       m->annotation_count>OIR_SEMANTIC_MAX_ANNOTATION_COUNT ||
       m->relation_count>OIR_SEMANTIC_MAX_RELATION_COUNT ||
       m->conversion_count>OIR_SEMANTIC_MAX_CONVERSION_COUNT ||
       m->runtime_check_count>OIR_SEMANTIC_MAX_RUNTIME_CHECK_COUNT ||
       !m->scopes || (m->type_count&&!m->types) ||
       (m->symbol_count&&!m->symbols) ||
       (m->annotation_count&&!m->annotations) ||
       (m->relation_count&&!m->relations) ||
       (m->conversion_count&&!m->conversions) ||
       (m->runtime_check_count&&!m->runtime_checks)) return 0;
    for(i=0;i<m->type_count;i++) if(!add_name(&ts,m->types[i].name)) return 0;
    for(i=0;i<m->symbol_count;i++) if(!add_name(&ss,m->symbols[i].name)) return 0;
    for(i=0;i<m->relation_count;i++) if(!add_name(&rs,m->relations[i].name)) return 0;
    sections=6u+(m->conversion_count?1u:0u)+
        (m->runtime_check_count?1u:0u)+(source_map_len?1u:0u);
    if(!add_size(&n,(size_t)sections*OIR_SECTION_HEADER_SIZE)||!add_size(&n,ast_len)||
       !add_size(&n,OIR_SEMANTIC_SCOPES_HEADER_SIZE+(size_t)m->scope_count*OIR_SEMANTIC_SCOPE_RECORD_SIZE)||
       !add_size(&n,OIR_SEMANTIC_TYPES_HEADER_SIZE+(size_t)m->type_count*OIR_SEMANTIC_TYPE_RECORD_SIZE)||!add_size(&n,ts)||
       !add_size(&n,OIR_SEMANTIC_SYMBOLS_HEADER_SIZE+(size_t)m->symbol_count*OIR_SEMANTIC_SYMBOL_RECORD_SIZE)||!add_size(&n,ss)||
       !add_size(&n,OIR_SEMANTIC_ANNOTATIONS_HEADER_SIZE+(size_t)m->annotation_count*OIR_SEMANTIC_ANNOTATION_RECORD_SIZE)||
       !add_size(&n,OIR_SEMANTIC_RELATIONS_HEADER_SIZE+(size_t)m->relation_count*OIR_SEMANTIC_RELATION_RECORD_SIZE)||!add_size(&n,rs)||
       (m->conversion_count&&!add_size(&n,OIR_SEMANTIC_CONVERSIONS_HEADER_SIZE+(size_t)m->conversion_count*OIR_SEMANTIC_CONVERSION_RECORD_SIZE)) ||
       (m->runtime_check_count&&!add_size(&n,OIR_SEMANTIC_RUNTIME_CHECKS_HEADER_SIZE+(size_t)m->runtime_check_count*OIR_SEMANTIC_RUNTIME_CHECK_RECORD_SIZE)) ||
       (source_map_len&&!add_size(&n,source_map_len))) return 0;
    *out=n; return 1;
}
static int send_diagnostics(const OccModuleInvocationV1* inv,const OccDiagnosticCollector* c) {
    size_t i;
    if(occ_diagnostics_count(c)&&!inv->diagnostic_sink.report) return 0;
    for(i=0;i<occ_diagnostics_count(c);i++) {
        OccDiagnosticView v; OccModuleDiagnosticV1 d;
        if(!occ_diagnostics_get(c,i,&v)||!v.record) return 0;
        memset(&d,0,sizeof(d)); d.struct_size=sizeof(d); d.code=v.record->code;
        d.message_id=v.record->message_id; d.severity=v.record->severity; d.span=v.record->span;
        d.message=v.message; d.message_length=v.record->message_length;
        d.hint=v.hint; d.hint_length=v.record->hint_length;
        if(!inv->diagnostic_sink.report(inv->diagnostic_sink.user_context,&d)) return 0;
    }
    return 1;
}
static uint32_t OCC_MODULE_CALL semantic_process(const OccModuleInvocationV1* inv,OccModuleResultV1* out) {
    OirArtifactView artifact; OirSectionView payload, source_map_section;
    OirSourceMapView source_map_view; OirAstNodeTableView table;
    ASTNode **storage=NULL,*root=NULL; uint32_t *incoming=NULL,count=0u;
    uint8_t *visited=NULL; OirAstGraphStackEntry *stack=NULL;
    OirAstPointerIndexEntry *index=NULL; size_t index_cap=2u,required=0u,written=0u;
    SemanticResolver resolver; SemanticContext sem; OccDiagnosticCollector diags;
    OirModuleImportsArtifactView imports_view;
    OirModuleInterfaceArtifactView* interface_views=NULL;
    OccModuleImportBundle import_bundle;
    OccSemanticImportEnvironment import_environment;
    size_t interface_count=0u,interface_index;
    int sem_init=0,diag_init=0,imports_open=0,bundle_bound=0,import_environment_init=0;
    int source_map_found=0;
    OirStatus st; uint32_t rc=OCC_MODULE_STATUS_FAILED;
    memset(&sem,0,sizeof(sem)); memset(&resolver,0,sizeof(resolver));
    memset(&imports_view,0,sizeof(imports_view));
    memset(&source_map_section,0,sizeof(source_map_section));
    memset(&source_map_view,0,sizeof(source_map_view));
    memset(&import_bundle,0,sizeof(import_bundle));
    memset(&import_environment,0,sizeof(import_environment));
    out->bytes_written=0u; out->required_output_capacity=0u; out->output_validity=OIR_VALIDITY_NONE;
    out->failure_code=0u; out->diagnostics_count=0u;
    if(occ_module_validate_invocation_v1(&g_semantic_module.descriptor,inv,out)!=OCC_MODULE_STATUS_OK||inv->input_count<1u)
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    if(oir_artifact_open(inv->inputs[0].bytes,(size_t)inv->inputs[0].length,&artifact)!=OIR_STATUS_OK||
       artifact.header.artifact_kind!=OIR_KIND_AST||
       artifact.header.payload_schema_major!=1u||artifact.header.payload_schema_minor!=0u||
       artifact.header.producer_stage_id!=OCC_STAGE_PARSER||
       artifact.header.validity!=OIR_VALIDITY_VALID||
       artifact.header.job_id!=inv->job_id||find_payload(&artifact,OIR_SECTION_PAYLOAD,&payload)!=OIR_STATUS_OK||
       oir_ast_node_table_open(payload.data,(size_t)payload.length,&table)!=OIR_STATUS_OK||!table.node_count) {
        out->failure_code=8301u; return OCC_MODULE_STATUS_INVALID_INVOCATION;
    }
    st=find_payload(&artifact,OIR_SECTION_SOURCE_MAP,&source_map_section);
    if(st==OIR_STATUS_OK) {
        if(source_map_section.version!=OIR_SOURCE_MAP_VERSION ||
           (source_map_section.flags&OIR_SECTION_FLAG_REQUIRED)==0u ||
           source_map_section.length>(uint64_t)SIZE_MAX ||
           oir_source_map_open(source_map_section.data,
                (size_t)source_map_section.length,&source_map_view)!=OIR_STATUS_OK) {
            out->failure_code=8316u; return OCC_MODULE_STATUS_INVALID_INVOCATION;
        }
        source_map_found=1;
    } else if(st!=OIR_STATUS_MISSING_PAYLOAD) {
        out->failure_code=8316u; return OCC_MODULE_STATUS_INVALID_INVOCATION;
    }

    /* Optional import bundle: AST first, verified OIM1 manifest second,
     * followed by one verified Module Interface artifact per unique dependency. */
    if(inv->input_count>1u) {
        OirStatus import_status;
        if(inv->input_count<2u) return OCC_MODULE_STATUS_INVALID_INVOCATION;
        import_status=oir_module_imports_artifact_open(inv->inputs[1].bytes,
            (size_t)inv->inputs[1].length,&imports_view);
        if(import_status!=OIR_STATUS_OK ||
           imports_view.envelope.header.job_id!=inv->job_id ||
           imports_view.envelope.header.producer_stage_id!=OCC_STAGE_OIR_VERIFY) {
            oir_module_imports_artifact_destroy(&imports_view);
            out->failure_code=8312u; return OCC_MODULE_STATUS_INVALID_INVOCATION;
        }
        imports_open=1;
        interface_count=(size_t)inv->input_count-2u;
        if(interface_count) {
            if(interface_count>SIZE_MAX/sizeof(*interface_views)) goto allocation_failure;
            interface_views=(OirModuleInterfaceArtifactView*)calloc(
                interface_count,sizeof(*interface_views));
            if(!interface_views) goto allocation_failure;
        }
        for(interface_index=0u;interface_index<interface_count;interface_index++) {
            import_status=oir_module_interface_artifact_open(
                inv->inputs[interface_index+2u].bytes,
                (size_t)inv->inputs[interface_index+2u].length,
                &interface_views[interface_index]);
            if(import_status!=OIR_STATUS_OK ||
               interface_views[interface_index].envelope.header.job_id!=inv->job_id ||
               interface_views[interface_index].envelope.header.producer_stage_id!=OCC_STAGE_OIR_VERIFY) {
                out->failure_code=8313u; rc=OCC_MODULE_STATUS_INVALID_INVOCATION; goto done;
            }
        }
        if(occ_module_import_bundle_bind(imports_view.imports.importer_identity,
            &imports_view,interface_views,interface_count,&import_bundle)!=
            OCC_MODULE_IMPORT_BUNDLE_OK) {
            out->failure_code=8314u; rc=OCC_MODULE_STATUS_INVALID_INVOCATION; goto done;
        }
        bundle_bound=1;
    }
    semantic_stage_ensure_messages();
    count=table.node_count;
    storage=(ASTNode**)calloc(count,sizeof(*storage)); incoming=(uint32_t*)calloc(count,sizeof(*incoming));
    visited=(uint8_t*)calloc(count,sizeof(*visited)); stack=(OirAstGraphStackEntry*)calloc(count,sizeof(*stack));
    if(!storage||!incoming||!visited||!stack) goto allocation_failure;
    st=oir_ast_artifact_read_frontend_ast(inv->inputs[0].bytes,(size_t)inv->inputs[0].length,
        storage,count,incoming,count,visited,count,stack,count,&root);
    if(st!=OIR_STATUS_OK||!root) { out->failure_code=8302u; rc=OCC_MODULE_STATUS_INVALID_INVOCATION; goto done; }
    while(index_cap<(size_t)count*2u&&index_cap<SEMANTIC_INDEX_MAX) index_cap*=2u;
    if(index_cap<(size_t)count*2u||index_cap>SEMANTIC_INDEX_MAX) { out->failure_code=8303u; goto done; }
    index=(OirAstPointerIndexEntry*)calloc(index_cap,sizeof(*index));
    if(!index) goto allocation_failure;
    st=oir_ast_frontend_index_build(root,index,index_cap,&count);
    if(st!=OIR_STATUS_OK) { out->failure_code=8304u; goto done; }
    resolver.entries=index; resolver.capacity=index_cap;
    semantic_init(&sem,"<oir-ast>",NULL); sem_init=1;
    if(sem.result_status!=SEMANTIC_RESULT_OK) goto allocation_failure;
    occ_diagnostics_init(&diags); diag_init=1;
    semantic_attach_diagnostics(&sem,&diags,OCC_STAGE_SEMANTIC);
    if(bundle_bound) {
        if(occ_semantic_import_environment_init(
            &import_bundle,&import_environment)!=OCC_SEMANTIC_IMPORT_ENV_OK) {
            out->failure_code=8315u; rc=OCC_MODULE_STATUS_FAILED; goto done;
        }
        import_environment_init=1;
        semantic_attach_import_environment(&sem,&import_environment);
    }
    semantic_attach_node_id_resolver(&sem,resolve_node,&resolver);
    semantic_check(&sem,root);
    out->diagnostics_count=(uint32_t)occ_diagnostics_count(&diags);
    if(sem.result_status==SEMANTIC_RESULT_OUT_OF_MEMORY||diags.allocation_failed) {
        if(!send_diagnostics(inv,&diags)) { out->failure_code=8305u; goto done; }
        out->failure_code=8311u; rc=OCC_MODULE_STATUS_FAILED; goto done;
    }
    if(sem.error_count) {
        if(!send_diagnostics(inv,&diags)) { out->failure_code=8305u; goto done; }
        out->failure_code=8306u; rc=OCC_MODULE_STATUS_FAILED; goto done;
    }
    if(semantic_finalize_result(&sem,count)!=SEMANTIC_RESULT_OK) { out->failure_code=8307u; goto done; }
    if(!required_size(payload.data,(size_t)payload.length,&sem.result,
        source_map_found?(size_t)source_map_section.length:0u,&required)) { out->failure_code=8308u; goto done; }
    out->required_output_capacity=(uint64_t)required;
    if(inv->output_capacity<(uint64_t)required) { rc=OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER; goto done; }
#if SIZE_MAX < UINT64_MAX
    if(inv->output_capacity>(uint64_t)SIZE_MAX) { out->failure_code=8309u; goto done; }
#endif
    st=oir_semantic_ast_artifact_write_with_source_map(payload.data,(size_t)payload.length,
        source_map_found?source_map_section.data:NULL,
        source_map_found?(size_t)source_map_section.length:0u,
        &sem.result,inv->job_id,inv->output_buffer,
        (size_t)inv->output_capacity,&written);
    if(st!=OIR_STATUS_OK||written!=required) { out->failure_code=8310u; goto done; }
    /*
     * Publish diagnostics only after the artifact has been written. A
     * NEED_OUTPUT_BUFFER retry must not duplicate externally visible reports.
     */
    if(!send_diagnostics(inv,&diags)) {
        out->failure_code=8305u;
        out->bytes_written=0u;
        out->output_validity=OIR_VALIDITY_NONE;
        rc=OCC_MODULE_STATUS_FAILED;
        goto done;
    }
    out->bytes_written=(uint64_t)written; out->required_output_capacity=0u;
    out->output_validity=OIR_VALIDITY_VALID; out->diagnostics_count=(uint32_t)occ_diagnostics_count(&diags);
    rc=OCC_MODULE_STATUS_OK; goto done;
allocation_failure:
    out->failure_code=8311u; rc=OCC_MODULE_STATUS_FAILED;
done:
    if(diag_init) {
        if(rc==OCC_MODULE_STATUS_FAILED&&occ_diagnostics_count(&diags)&&out->failure_code!=8305u&&out->failure_code!=8306u)
            (void)send_diagnostics(inv,&diags);
        occ_diagnostics_destroy(&diags);
    }
    if(sem_init) semantic_destroy(&sem);
    if(import_environment_init)
        occ_semantic_import_environment_destroy(&import_environment);
    if(bundle_bound) occ_module_import_bundle_destroy(&import_bundle);
    if(interface_views) {
        for(interface_index=0u;interface_index<interface_count;interface_index++)
            oir_module_interface_artifact_destroy(&interface_views[interface_index]);
    }
    free(interface_views);
    if(imports_open) oir_module_imports_artifact_destroy(&imports_view);
    if(root) ast_destroy(root);
    free(storage); free(incoming); free(visited); free(stack); free(index);
    return rc;
}
static const OccStageModuleV1 g_semantic_module={
    (uint32_t)sizeof(OccStageModuleV1),0u,
    {(uint32_t)sizeof(OccStageDescriptorV1),OCC_MODULE_ABI_MAJOR,OCC_MODULE_ABI_MINOR,
     0x00010003u,OCC_STAGE_SEMANTIC,1u,0u,0u,0u,
     (OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_AST)|
      OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE_IMPORTS)|
      OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE_INTERFACE)),
     OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_AST),
     OIR_KIND_SEMANTIC_AST,1u,64u,0u,
     (uint64_t)OCC_MODULE_CAP_DETERMINISTIC|(uint64_t)OCC_MODULE_CAP_DIAGNOSTIC_REPORTING,
     "nexsus-semantic"},semantic_process
};
/*
 * The host must stop all invocations before unloading a module. At that point
 * the immutable message catalog can be released without racing msg_get().
 */
#if defined(_WIN32)
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance; (void)reserved;
    if (reason == DLL_PROCESS_DETACH) msg_destroy();
    return TRUE;
}
#else
__attribute__((destructor))
static void semantic_stage_unload_messages(void) {
    msg_destroy();
}
#endif

OCC_MODULE_EXPORT const OccStageModuleV1* OCC_MODULE_CALL occ_get_stage_module_v1(void) {
    return &g_semantic_module;
}
