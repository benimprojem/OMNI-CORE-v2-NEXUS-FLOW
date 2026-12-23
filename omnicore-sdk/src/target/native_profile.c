#include "native_profile.h"

#include "target_profile_parser.h"
#include "target_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define OCC_NATIVE_TEXT_LIMIT (1024u * 1024u)
#define OCC_NATIVE_LINE_LIMIT 2048u

static void set_message(char* out, size_t cap, const char* value) {
    if (out && cap) (void)snprintf(out, cap, "%s", value ? value : "");
}

static int append_text(char* out, size_t cap, size_t* used, const char* text) {
    size_t n;
    if (!out || !used || !text || *used >= cap) return 0;
    n = strlen(text);
    if (n > cap - *used - 1u) return 0;
    memcpy(out + *used, text, n);
    *used += n;
    out[*used] = '\0';
    return 1;
}

static uint64_t hash_bytes(const void* bytes, size_t length) {
    const unsigned char* p=(const unsigned char*)bytes;
    uint64_t h=UINT64_C(14695981039346656037);
    size_t i;
    for(i=0u;p&&i<length;++i) { h^=p[i]; h*=UINT64_C(1099511628211); }
    return h;
}

static uint64_t fingerprint(const char* family, const OccCpuInfo* cpu, const char* template_text, size_t template_size) {
    uint64_t h = UINT64_C(14695981039346656037);
    const unsigned char* p;
    uint32_t values[7];
    size_t i;
    const char* identity = cpu && cpu->identity_available ? cpu->vendor : "unknown";
    p = (const unsigned char*)family;
    while (*p) { h ^= *p++; h *= UINT64_C(1099511628211); }
    p = (const unsigned char*)identity;
    while (*p) { h ^= *p++; h *= UINT64_C(1099511628211); }
    p = (const unsigned char*)(cpu && cpu->identity_available ? cpu->brand : "");
    while (*p) { h ^= *p++; h *= UINT64_C(1099511628211); }
    values[0] = cpu ? (uint32_t)cpu->architecture : 0u;
    values[1] = cpu ? cpu->family : 0u;
    values[2] = cpu ? cpu->model : 0u;
    values[3] = cpu ? cpu->stepping : 0u;
    values[4] = cpu ? cpu->physical_core_count : 0u;
    values[5] = cpu ? cpu->logical_processor_count : 0u;
    values[6] = cpu ? cpu->identity_available : 0u;
    for (i = 0u; i < sizeof(values); ++i) { h ^= ((const unsigned char*)values)[i]; h *= UINT64_C(1099511628211); }
    for (i = 0u; template_text && i < template_size; ++i) { h ^= (unsigned char)template_text[i]; h *= UINT64_C(1099511628211); }
    return h;
}

static void copy_profile_string(char* out, size_t cap, const char* value, const char* fallback) {
    const unsigned char* p=(const unsigned char*)((value&&value[0])?value:fallback);
    size_t used=0u;
    if(!out||cap==0u) return;
    while(p&&*p&&used+1u<cap) {
        unsigned char ch=*p++;
        out[used++]=(ch<0x20u||ch>0x7eu||ch=='"'||ch=='\\')?'_':(char)ch;
    }
    out[used]='\0';
}

static int make_features(const OccCpuInfo* cpu, char* out, size_t cap,
                         char* isa_profile, size_t isa_cap,
                         uint32_t* vector_width) {
    if (!out || !cap || !isa_profile || !isa_cap || !vector_width) return 0;
    *vector_width = 0u;
    if (cpu && cpu->architecture == OCC_CPU_ARCH_X86_64) {
        (void)snprintf(out,cap,"sse2");
        (void)snprintf(isa_profile,isa_cap,"x86-64-baseline");
        *vector_width = 128u;
    } else if (cpu && cpu->architecture == OCC_CPU_ARCH_ARM64) {
        (void)snprintf(out,cap,"neon");
        (void)snprintf(isa_profile,isa_cap,"armv8-a+neon");
        *vector_width = 128u;
    } else {
        (void)snprintf(out,cap,"baseline");
        (void)snprintf(isa_profile,isa_cap,"generic-baseline");
    }
    return 1;
}
static int replace_assignment(char* output, size_t output_cap, size_t* used,
                               const char* line, const char* section,
                               const char* wanted_section, const char* key,
                               const char* value, int* replaced) {
    char current_key[96];
    const char* eq = strchr(line, '=');
    const char* start = line;
    const char* end;
    size_t n;
    if (!eq || strcmp(section,wanted_section) != 0) return 1;
    while (*start == ' ' || *start == '\t') ++start;
    end = eq;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
    n = (size_t)(end-start);
    if (n == 0u || n >= sizeof(current_key)) return 1;
    memcpy(current_key,start,n); current_key[n]='\0';
    if (strcmp(current_key,key) != 0) return 1;
    if (*replaced) return 0;
    {
        char rebuilt[OCC_NATIVE_LINE_LIMIT];
        size_t prefix = (size_t)(eq-line+1);
        int count;
        if (prefix >= sizeof(rebuilt)) return 0;
        memcpy(rebuilt,line,prefix); rebuilt[prefix]='\0';
        count = snprintf(rebuilt+prefix,sizeof(rebuilt)-prefix," \"%s\"\n",value);
        if (count < 0 || (size_t)count >= sizeof(rebuilt)-prefix) return 0;
        *replaced = 1;
        return append_text(output,output_cap,used,rebuilt);
    }
}

static int replace_raw_assignment(char* output, size_t output_cap, size_t* used,
                                  const char* line, const char* section,
                                  const char* wanted_section, const char* key,
                                  const char* value, int* replaced) {
    char current_key[96];
    const char* eq = strchr(line, '=');
    const char* p = line;
    const char* end;
    size_t n;

    if (!eq || strcmp(section, wanted_section) != 0) return 1;
    while (*p == ' ' || *p == '\t') ++p;
    end = eq;
    while (end > p && (end[-1] == ' ' || end[-1] == '\t')) --end;
    n = (size_t)(end - p);
    if (n == 0u || n >= sizeof(current_key)) return 1;
    memcpy(current_key, p, n);
    current_key[n] = '\0';
    if (strcmp(current_key, key) != 0) return 1;
    if (*replaced) return 0;

    {
        char rebuilt[OCC_NATIVE_LINE_LIMIT];
        size_t prefix = (size_t)(eq - line + 1);
        int count;
        if (prefix >= sizeof(rebuilt)) return 0;
        memcpy(rebuilt, line, prefix);
        rebuilt[prefix] = '\0';
        count = snprintf(rebuilt + prefix, sizeof(rebuilt) - prefix, " %s\n", value);
        if (count < 0 || (size_t)count >= sizeof(rebuilt) - prefix) return 0;
        *replaced = 1;
        return append_text(output, output_cap, used, rebuilt);
    }
}

static int replace_number(char* output, size_t output_cap, size_t* used,
                          const char* line, const char* section,
                          const char* wanted_section, const char* key,
                          uint32_t value, int* replaced) {
    char number[32];
    char current_key[96];
    const char* eq = strchr(line, '=');
    const char* p = line;
    const char* end;
    size_t n;

    (void)snprintf(number, sizeof(number), "%u", value);
    if (!eq || strcmp(section, wanted_section) != 0) return 1;
    while (*p == ' ' || *p == '\t') ++p;
    end = eq;
    while (end > p && (end[-1] == ' ' || end[-1] == '\t')) --end;
    n = (size_t)(end - p);
    if (n == 0u || n >= sizeof(current_key)) return 1;
    memcpy(current_key, p, n);
    current_key[n] = '\0';
    if (strcmp(current_key, key) != 0) return 1;
    if (*replaced) return 0;

    {
        char rebuilt[OCC_NATIVE_LINE_LIMIT];
        size_t prefix = (size_t)(eq - line + 1);
        int count;
        if (prefix >= sizeof(rebuilt)) return 0;
        memcpy(rebuilt, line, prefix);
        rebuilt[prefix] = '\0';
        count = snprintf(rebuilt + prefix, sizeof(rebuilt) - prefix, " %s\n", number);
        if (count < 0 || (size_t)count >= sizeof(rebuilt) - prefix) return 0;
        *replaced = 1;
        return append_text(output, output_cap, used, rebuilt);
    }
}

static int rewrite_profile(const char* input, size_t input_size, const char* family,
                           const OccCpuInfo* cpu, OccCpuStatus status,
                           uint64_t id, char** out_text, size_t* out_size) {
    char* output; size_t cap=input_size+2048u, used=0u, offset=0u;
    char section[64]="", extensions[512], isa[96], vendor[64], model[64], generic_features[160];
    OccCpuInfo normalized_cpu;
    const OccCpuInfo* effective_cpu=cpu;
    uint32_t vector_width=0u, core_count=0u; int have_identity=cpu&&cpu->identity_available;
    int r_id=0,r_vendor=0,r_model=0,r_isa=0,r_core=0,r_vector=0,r_vregs=0,r_pregs=0,r_ext=0,r_features=0;
    char header[1024];
    int header_length;
    if(!input||!family||!out_text||!out_size) return 0;
    output=(char*)malloc(cap); if(!output) return 0; output[0]='\0';
    if(cpu->architecture==OCC_CPU_ARCH_UNKNOWN) {
        normalized_cpu=*cpu;
        if(strstr(family,"AArch64") || strstr(family,"aarch64")) normalized_cpu.architecture=OCC_CPU_ARCH_ARM64;
        else if(strcmp(family,"Win64")==0 || strcmp(family,"Linux64")==0) normalized_cpu.architecture=OCC_CPU_ARCH_X86_64;
        effective_cpu=&normalized_cpu;
    }
    if((strstr(family,"AArch64")||strstr(family,"aarch64")) && effective_cpu->architecture!=OCC_CPU_ARCH_ARM64) { free(output); return 0; }
    if((strcmp(family,"Win64")==0||strcmp(family,"Linux64")==0) && effective_cpu->architecture!=OCC_CPU_ARCH_X86_64) { free(output); return 0; }
    header_length=snprintf(header,sizeof(header),"# OCC_NATIVE_PROFILE_SCHEMA=1\n# OCC_NATIVE_FINGERPRINT=%016llx\n# OCC_NATIVE_DETECTION=%s\n# OCC_NATIVE_IDENTITY=%s\n# OCC_NATIVE_CPU_FAMILY=%u\n# OCC_NATIVE_CPU_MODEL=%u\n# OCC_NATIVE_CPU_STEPPING=%u\n# OCC_NATIVE_CALLING_CORE_FEATURE_MASK=%016llx\n# OCC_NATIVE_LOGICAL_PROCESSORS=%u\n# OCC_NATIVE_PHYSICAL_CORES=%u\n# OCC_NATIVE_CACHE_L1D_BYTES=%u\n# OCC_NATIVE_CACHE_L1I_BYTES=%u\n# OCC_NATIVE_CACHE_L2_BYTES=%u\n# OCC_NATIVE_CACHE_L3_BYTES=%u\n# OCC_NATIVE_FEATURES=architecture-baseline-only\n# OCC_NATIVE_SCOPE=calling-logical-processor; optional features not enabled until per-core intersection exists\n# OCC_NATIVE_CORE_COUNT_SOURCE=%s\n# OCC_NATIVE_BASE=%s\n",
        (unsigned long long)id, status==OCC_CPU_STATUS_OK?"complete":status==OCC_CPU_STATUS_PARTIAL?"partial":"unavailable",
        have_identity?"available":"unavailable",cpu->family,cpu->model,cpu->stepping,(unsigned long long)cpu->feature_flags,cpu->logical_processor_count,cpu->physical_core_count,cpu->cache_l1_data_bytes,cpu->cache_l1_instruction_bytes,cpu->cache_l2_bytes,cpu->cache_l3_bytes,cpu->physical_core_count?"physical":cpu->logical_processor_count?"logical-fallback":"unavailable",family);
    if(header_length<0 || (size_t)header_length>=sizeof(header) || !append_text(output,cap,&used,header)) { free(output); return 0; }
    if(!make_features(effective_cpu,extensions,sizeof(extensions),isa,sizeof(isa),&vector_width)) { free(output); return 0; }
    (void)snprintf(generic_features,sizeof(generic_features),"%s",
        (effective_cpu->architecture==OCC_CPU_ARCH_X86_64 || effective_cpu->architecture==OCC_CPU_ARCH_ARM64) ?
        "atomics,unaligned_access,hardware_float,hardware_divide,privilege_levels,vector" :
        "atomics,unaligned_access,hardware_float,hardware_divide,privilege_levels");
    copy_profile_string(vendor,sizeof(vendor),have_identity?cpu->vendor:NULL,"generic");
    copy_profile_string(model,sizeof(model),have_identity?cpu->brand:NULL,"host-cpu-identity-unavailable");
    if(cpu) core_count=cpu->physical_core_count?cpu->physical_core_count:cpu->logical_processor_count;
    while(offset<input_size) {
        size_t end=offset; char line[OCC_NATIVE_LINE_LIMIT + 1u]; size_t n, before_line=used;
        while(end<input_size&&input[end]!='\n') ++end;
        n=end-offset; if(end<input_size) ++end;
        if(n>=OCC_NATIVE_LINE_LIMIT) { free(output); return 0; }
        memcpy(line,input+offset,n); line[n]='\0'; if(end>offset+n) { line[n]='\n'; line[n+1]='\0'; }
        { char* p=line; while(*p==' '||*p=='\t') ++p;
          if(*p=='[') { size_t sn=strcspn(p+1,"]\r\n"); if(sn>=sizeof(section)) { free(output); return 0; } memcpy(section,p+1,sn); section[sn]='\0'; } }
        if(!replace_assignment(output,cap,&used,line,section,"target_info","profile_id","native",&r_id) ||
           !replace_assignment(output,cap,&used,line,section,"cpu","vendor",vendor,&r_vendor) ||
           !replace_assignment(output,cap,&used,line,section,"cpu","model",model,&r_model) ||
           !replace_assignment(output,cap,&used,line,section,"cpu","isa_profile",isa,&r_isa) ||
           !replace_number(output,cap,&used,line,section,"cpu","core_count",core_count,&r_core) ||
           !replace_number(output,cap,&used,line,section,"cpu","vector_width_bits",vector_width,&r_vector) ||
           !replace_number(output,cap,&used,line,section,"cpu","vector_register_count",effective_cpu->architecture==OCC_CPU_ARCH_ARM64?32u:16u,&r_vregs) ||
           !replace_number(output,cap,&used,line,section,"cpu","predicate_register_count",0u,&r_pregs) ||
           !replace_raw_assignment(output,cap,&used,line,section,"cpu","isa_extensions",extensions,&r_ext)) { free(output); return 0; }
        /* Keep the target's generic architectural feature flags. ISA extensions above are the runtime-gated set. */
        if(!replace_raw_assignment(output,cap,&used,line,section,"cpu","features",
             generic_features,&r_features)) { free(output); return 0; }
        if(used==before_line && !append_text(output,cap,&used,line)) { free(output); return 0; }
        offset=end;
    }
    if(!r_id||!r_vendor||!r_model||!r_isa||!r_core||!r_vector||!r_vregs||!r_pregs||!r_ext||!r_features) { free(output); return 0; }
    {
        char hash_line[96];
        char* final_text;
        int count=snprintf(hash_line,sizeof(hash_line),"# OCC_NATIVE_CONTENT_HASH=%016llx\n",
            (unsigned long long)hash_bytes(output,used));
        if(count<0||(size_t)count>=sizeof(hash_line)) { free(output); return 0; }
        final_text=(char*)malloc(used+(size_t)count+1u);
        if(!final_text) { free(output); return 0; }
        memcpy(final_text,hash_line,(size_t)count);
        memcpy(final_text+(size_t)count,output,used);
        final_text[used+(size_t)count]='\0';
        free(output);
        output=final_text;
        used+=(size_t)count;
    }
    *out_text=output; *out_size=used; return 1;
}

static int atomic_write(const char* path, const char* text, size_t length) {
    char temp[4096]; FILE* f; int ok;
    { int n=snprintf(temp,sizeof(temp),"%s.tmp",path); if(n<0||(size_t)n>=sizeof(temp)) return 0; }
    f=fopen(temp,"wb"); if(!f) return 0;
    ok=fwrite(text,1u,length,f)==length && fflush(f)==0;
    if(fclose(f)!=0) ok=0;
    if(!ok) { remove(temp); return 0; }
#ifdef _WIN32
    if(!MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) { remove(temp); return 0; }
#else
    if(rename(temp,path)!=0) { remove(temp); return 0; }
#endif
    return 1;
}

static int read_file(const char* path, char** out, size_t* out_size) {
    FILE* f=fopen(path,"rb"); long length; char* data;
    if(!f) return 0;
    if(fseek(f,0,SEEK_END)!=0 || (length=ftell(f))<0 || (unsigned long)length>OCC_NATIVE_TEXT_LIMIT || fseek(f,0,SEEK_SET)!=0) { fclose(f); return 0; }
    data=(char*)malloc((size_t)length+1u); if(!data) { fclose(f); return 0; }
    { int read_ok=fread(data,1u,(size_t)length,f)==(size_t)length; int close_ok=fclose(f)==0; if(!read_ok||!close_ok) { free(data); return 0; } }
    data[length]='\0'; *out=data; *out_size=(size_t)length; return 1;
}

static int profile_is_compatible_native(const char* path,
                                          const char* template_text,
                                          size_t template_size) {
    OccTargetProfile* profile=(OccTargetProfile*)malloc(sizeof(*profile));
    OccTargetProfile* family=(OccTargetProfile*)malloc(sizeof(*family));
    char error[256];
    int ok=0;
    if(!profile||!family) { free(profile); free(family); return 0; }
    if(occ_target_profile_load(path,profile,error,sizeof(error)) &&
       occ_target_profile_parse_text((const uint8_t*)template_text,template_size,
            family,error,sizeof(error)) &&
       profile->profile_kind==OCC_TARGET_PROFILE_FAMILY &&
       strcmp(profile->profile_id,"native")==0 &&
       family->profile_kind==OCC_TARGET_PROFILE_FAMILY &&
       profile->schema_major==family->schema_major &&
       profile->schema_minor==family->schema_minor &&
       strcmp(profile->os,family->os)==0 &&
       strcmp(profile->runtime,family->runtime)==0 &&
       strcmp(profile->package_format,family->package_format)==0 &&
       strcmp(profile->abi,family->abi)==0 &&
       strcmp(profile->binary_format,family->binary_format)==0 &&
       strcmp(profile->entry_point,family->entry_point)==0 &&
       profile->stack_alignment_bytes==family->stack_alignment_bytes &&
       profile->page_size_bytes==family->page_size_bytes &&
       profile->device_count==1u && family->device_count==1u &&
       profile->devices[0].kind==OCC_TARGET_DEVICE_CPU &&
       strcmp(profile->devices[0].architecture,family->devices[0].architecture)==0 &&
       profile->devices[0].word_size_bits==family->devices[0].word_size_bits &&
       profile->devices[0].address_size_bits==family->devices[0].address_size_bits &&
       profile->devices[0].endian==family->devices[0].endian) ok=1;
    free(profile);
    free(family);
    return ok;
}

static int existing_content_hash_matches(const char* path) {
    char* data=NULL;
    size_t length=0u, line_end=0u;
    unsigned long long stored=0u;
    uint64_t actual;
    if(!read_file(path,&data,&length)) return 0;
    while(line_end<length&&data[line_end]!='\n') ++line_end;
    if(line_end>=length || sscanf(data,"# OCC_NATIVE_CONTENT_HASH=%llx",&stored)!=1) {
        free(data); return 0;
    }
    actual=hash_bytes(data+line_end+1u,length-line_end-1u);
    free(data);
    return actual==(uint64_t)stored;
}

static int mark_user_assertions(const char* path) {
    static const char marker[] =
        "# OCC_NATIVE_USER_ASSERTIONS=manual edits accepted; optional ISA features asserted for every execution core\n";
    static const char hash_prefix[] = "# OCC_NATIVE_CONTENT_HASH=";
    char* data=NULL;
    char* body=NULL;
    char* final_text=NULL;
    size_t length=0u, body_offset=0u, marker_size=sizeof(marker)-1u, body_size, final_size;
    char hash_line[96];
    int count, ok;
    if(!read_file(path,&data,&length)) return 0;
    while(body_offset<length&&data[body_offset]!='\n') ++body_offset;
    if(body_offset<length &&
       strncmp(data,hash_prefix,sizeof(hash_prefix)-1u)==0) ++body_offset;
    else body_offset=0u;
    if(strstr(data+body_offset,"# OCC_NATIVE_USER_ASSERTIONS=")!=NULL) marker_size=0u;
    body_size=length-body_offset;
    if(body_size>OCC_NATIVE_TEXT_LIMIT-marker_size) { free(data); return 0; }
    body=(char*)malloc(marker_size+body_size);
    if(!body) { free(data); return 0; }
    if(marker_size) memcpy(body,marker,marker_size);
    memcpy(body+marker_size,data+body_offset,body_size);
    count=snprintf(hash_line,sizeof(hash_line),"# OCC_NATIVE_CONTENT_HASH=%016llx\n",
        (unsigned long long)hash_bytes(body,marker_size+body_size));
    if(count<0||(size_t)count>=sizeof(hash_line)) { free(data); free(body); return 0; }
    final_size=(size_t)count+marker_size+body_size;
    final_text=(char*)malloc(final_size);
    if(!final_text) { free(data); free(body); return 0; }
    memcpy(final_text,hash_line,(size_t)count);
    memcpy(final_text+(size_t)count,body,marker_size+body_size);
    ok=atomic_write(path,final_text,final_size);
    free(data); free(body); free(final_text);
    return ok;
}

static int existing_fingerprint(const char* path, uint64_t* value) {
    FILE* f=fopen(path,"rb"); char line[160]; unsigned long long parsed;
    if(!f) return 0;
    while(fgets(line,sizeof(line),f)) {
        if(sscanf(line,"# OCC_NATIVE_FINGERPRINT=%llx",&parsed)==1) { fclose(f); *value=(uint64_t)parsed; return 1; }
        if(line[0]!='#') break;
    }
    fclose(f); return 0;
}

int occ_native_profile_prepare(const char* directory, const char* family,
                               const OccCpuInfo* cpu, OccCpuStatus status,
                               int interactive, char* message, size_t message_size) {
    char template_path[4096], native_path[4096], *template_text=NULL, *new_text=NULL;
    size_t template_size=0u, new_size=0u; uint64_t id, old_id=0u;
    int exists, valid, same;
    if(message&&message_size) message[0]='\0';
    if(!directory||!family||!cpu||!*directory||!*family ||
       !memchr(cpu->vendor,'\0',sizeof(cpu->vendor)) ||
       !memchr(cpu->brand,'\0',sizeof(cpu->brand))) {
        set_message(message,message_size,"Native profil parametreleri veya CPU metin alanlari gecersiz.");
        return 0;
    }
    { int a=snprintf(template_path,sizeof(template_path),"%s/%s.target",directory,family);
      int b=snprintf(native_path,sizeof(native_path),"%s/native.target",directory);
      if(a<0||b<0||(size_t)a>=sizeof(template_path)||(size_t)b>=sizeof(native_path)) { set_message(message,message_size,"Native profil yolu cok uzun."); return 0; } }
    if(!read_file(template_path,&template_text,&template_size)) { set_message(message,message_size,"Host family target sablonu okunamadi."); return 0; }
    id=fingerprint(family,cpu,template_text,template_size);
    { FILE* f=fopen(native_path,"rb"); exists=f!=NULL; if(f) fclose(f); }
    if(exists) {
        int schema_valid=profile_is_compatible_native(native_path,template_text,template_size);
        int content_valid=existing_content_hash_matches(native_path);
        same=existing_fingerprint(native_path,&old_id)&&old_id==id;
        if(schema_valid&&content_valid&&same) {
            free(template_text);
            set_message(message,message_size,"targets/native.target guncel; mevcut profil kullaniliyor.");
            return 1;
        }
        if(!interactive) {
            free(template_text);
            set_message(message,message_size,"targets/native.target degismis, eskimis veya gecersiz. Etkilesimli occ --native-profile ile inceleyin.");
            return 0;
        }
        if(schema_valid&&same&&!content_valid) {
            char answer[16];
            fprintf(stderr,"[OCC] native.target manuel olarak degistirilmis. Mevcut alanlari koruyup ISA uzantilarinin tum cekirdeklerde desteklendigini beyan ediyor musunuz? [k]oru / [r]untime baseline ile yenile / [c]ancel: ");
            if(!fgets(answer,sizeof(answer),stdin)) {
                free(template_text);
                set_message(message,message_size,"Native profil islemi iptal edildi.");
                return 0;
            }
            if(answer[0]=='k'||answer[0]=='K') {
                free(template_text);
                if(!mark_user_assertions(native_path) || !existing_content_hash_matches(native_path)) {
                    set_message(message,message_size,"Kullanici beyanli native profil guvenli bicimde kaydedilemedi.");
                    return 0;
                }
                set_message(message,message_size,"Manuel native profil korundu; ISA alanlari kullanici tarafindan tum host icin beyan edildi.");
                return 1;
            }
            if(answer[0]!='r'&&answer[0]!='R') {
                free(template_text);
                set_message(message,message_size,"Native profil islemi kullanici tarafindan iptal edildi.");
                return 0;
            }
        } else {
            char answer[16];
            fprintf(stderr,"[OCC] native.target %s. Runtime bilgileriyle yeniden olusturulsun mu? [y/N]: ",
                schema_valid?"eskimis":"gecersiz");
            if(!fgets(answer,sizeof(answer),stdin) || (answer[0]!='y'&&answer[0]!='Y')) {
                free(template_text);
                set_message(message,message_size,"Native profil guncellemesi kullanici tarafindan iptal edildi.");
                return 0;
            }
        }
    }
    if(!rewrite_profile(template_text,template_size,family,cpu,status,id,&new_text,&new_size)) { free(template_text); set_message(message,message_size,"Native target profili otomatik olusturulamadi; sablon alanlari beklenen semayla uyusmuyor."); return 0; }
    free(template_text);
    { char* temp_validate=(char*)malloc(new_size+1u); OccTargetProfile* profile=(OccTargetProfile*)malloc(sizeof(*profile)); char error[256]; int ok=0;
      if(temp_validate&&profile) { memcpy(temp_validate,new_text,new_size); temp_validate[new_size]='\0'; ok=occ_target_profile_parse_text((const uint8_t*)temp_validate,new_size,profile,error,sizeof(error)); }
      free(temp_validate); free(profile);
      if(!ok) { free(new_text); set_message(message,message_size,"Otomatik native profil sema dogrulamasindan gecmedi."); return 0; } }
    if(!atomic_write(native_path,new_text,new_size)) { free(new_text); set_message(message,message_size,"native.target atomik olarak kaydedilemedi."); return 0; }
    free(new_text);
    set_message(message,message_size,status==OCC_CPU_STATUS_OK?"targets/native.target otomatik algilanan host bilgileriyle olusturuldu.":"targets/native.target guvenli mimari baseline ile olusturuldu; bilinmeyen CPU uzantilari kapali birakildi.");
    return 1;
}