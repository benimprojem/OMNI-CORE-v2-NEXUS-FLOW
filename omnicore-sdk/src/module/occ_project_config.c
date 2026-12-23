#include "occ_project_config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define OCF_LINE_BYTES OCC_PROJECT_CONFIG_MAX_PATH_BYTES

enum {
    F_NAME=1u<<0, F_SCHEMA=1u<<1, F_OUTPUT_KIND=1u<<2, F_OUTPUT_FORMAT=1u<<3,
    F_OUTPUT_FILE=1u<<4, F_HEADER_SCHEMA=1u<<5, F_HEADER_TITLE=1u<<6,
    F_HEADER_VERSION=1u<<7, F_HEADER_ABI=1u<<8, F_HEADER_ENTRY=1u<<9
};
typedef enum OcfSection {
    SEC_NONE=0, SEC_PROJECT, SEC_INCLUDE, SEC_DEPENDENCIES, SEC_BUILD,
    SEC_OUTPUT, SEC_OUTPUT_HEADER
} OcfSection;

static char* duplicate_text(const char* s) {
    size_t n; char* p;
    if (!s) return NULL;
    n=strlen(s); p=(char*)malloc(n+1u);
    if (p) memcpy(p,s,n+1u);
    return p;
}
static char* trim(char* s) {
    char* e;
    while (*s && isspace((unsigned char)*s)) ++s;
    e=s+strlen(s); while(e>s && isspace((unsigned char)e[-1])) --e;
    *e='\0'; return s;
}
static int has_control(const char* s) {
    const unsigned char* p=(const unsigned char*)s;
    while(p&&*p) { if(*p<0x20u||*p==0x7fu) return 1; ++p; }
    return 0;
}
static char* project_root(const char* path) {
    char* copy=duplicate_text(path); char* a; char* b; char* sep;
    if(!copy) return NULL;
    a=strrchr(copy,'/'); b=strrchr(copy,'\\'); sep=a;
    if(b&&(!sep||b>sep)) sep=b;
    if(!sep) { free(copy); return duplicate_text("."); }
    if(sep==copy || (sep==copy+2 && copy[1]==':')) sep[1]='\0';
    else *sep='\0';
    return copy;
}
static int parse_value(char* raw, char** out) {
    size_t n; char* v=trim(raw);
    if(!v[0]) return 0;
    if(v[0]=='"') {
        char* end=strchr(v+1,'"');
        if(!end || trim(end+1)[0]) return 0;
        *end='\0'; v++;
    } else if(strchr(v,'"')) return 0;
    n=strlen(v);
    if(!n || n>=OCC_PROJECT_CONFIG_MAX_PATH_BYTES || has_control(v)) return 0;
    *out=v; return 1;
}
static int parse_section(char* line, OcfSection* out) {
    char* end; char* name; char* tail;
    if(line[0]!='[') return 0;
    end=strchr(line+1,']'); if(!end) return 0;
    *end='\0'; name=trim(line+1); tail=trim(end+1);
    if(tail[0]) return 0;
    if(!strcmp(name,"project")) *out=SEC_PROJECT;
    else if(!strcmp(name,"include")) *out=SEC_INCLUDE;
    else if(!strcmp(name,"dependencies")) *out=SEC_DEPENDENCIES;
    else if(!strcmp(name,"build")) *out=SEC_BUILD;
    else if(!strcmp(name,"output")) *out=SEC_OUTPUT;
    else if(!strcmp(name,"output.header")) *out=SEC_OUTPUT_HEADER;
    else return -1;
    return 1;
}
static int copy_single(char* dst,size_t cap,const char* value,uint32_t* mask,uint32_t bit) {
    size_t n=strlen(value);
    if((*mask&bit)||!n||n>=cap) return 0;
    memcpy(dst,value,n+1u); *mask|=bit; return 1;
}
static int add_repeat(char** list,size_t* count,size_t max,const char* value) {
    size_t i; char* p;
    for(i=0;i<*count;i++) if(!strcmp(list[i],value)) return 1;
    if(*count>=max) return -1;
    p=duplicate_text(value); if(!p) return -2;
    list[(*count)++]=p; return 1;
}
static int valid_relative_path(const char* p) {
    const char* s=p; size_t n=strlen(p);
    if(!n||n>=OCC_PROJECT_CONFIG_MAX_PATH_BYTES||p[0]=='/'||
       (isalpha((unsigned char)p[0])&&p[1]==':')||p[0]=='\\') return 0;
    while(*s) {
        const char* start=s;
        while(*s&&*s!='/'&&*s!='\\') ++s;
        if((size_t)(s-start)==2u&&start[0]=='.'&&start[1]=='.') return 0;
        if(s==start) return 0;
        if(*s) ++s;
    }
    return 1;
}
static int valid_dependency(const char* p) {
    const char* at=strchr(p,'@'); const unsigned char* s=(const unsigned char*)p;
    if(!at||at==p||!at[1]||strchr(at+1,'@')) return 0;
    for(;s<(const unsigned char*)at;s++)
        if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||
             (*s>='0'&&*s<='9')||*s=='-'||*s=='_'||*s=='.')) return 0;
    for(s=(const unsigned char*)at+1;*s;s++)
        if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||
             (*s>='0'&&*s<='9')||*s=='.'||*s=='-'||*s=='+'||
             *s=='^'||*s=='~'||*s=='<'||*s=='>'||*s=='='||*s==','||*s=='*')) return 0;
    return 1;
}
static int parse_bool(const char* s,uint8_t* out) {
    if(!strcmp(s,"true")) {*out=1u;return 1;}
    if(!strcmp(s,"false")) {*out=0u;return 1;}
    return 0;
}
static int known_optimization(const char* s) {
    return !strcmp(s,"none")||!strcmp(s,"o1")||!strcmp(s,"o2")||
           !strcmp(s,"o3")||!strcmp(s,"o4");
}
static int parse_u32(const char* s,uint32_t* out) {
    char* end; unsigned long v;
    errno=0; v=strtoul(s,&end,10);
    if(errno||end==s||*end||v>UINT32_MAX) return 0;
    *out=(uint32_t)v; return 1;
}
void occ_project_config_destroy(OccProjectConfig* c) {
    size_t i; if(!c)return;
    free(c->project_root);
    for(i=0;i<c->include_count;i++) free(c->include_paths[i]);
    for(i=0;i<c->dependency_count;i++) free(c->dependencies[i]);
    memset(c,0,sizeof(*c));
}
OccProjectConfigStatus occ_project_config_load(const char* path,OccProjectConfig* out) {
    FILE* f; OccProjectConfig c; OcfSection section=SEC_NONE;
    char line[OCF_LINE_BYTES]; size_t total=0u; uint32_t seen=0u;
    OccProjectConfigStatus status=OCC_PROJECT_CONFIG_OK;
    if(!path||!path[0]||!out) return OCC_PROJECT_CONFIG_INVALID_ARGUMENT;
    memset(out,0,sizeof(*out)); memset(&c,0,sizeof(c));
    c.project_root=project_root(path);
    if(!c.project_root) return OCC_PROJECT_CONFIG_OUT_OF_MEMORY;
    f=fopen(path,"rb"); if(!f){occ_project_config_destroy(&c);return OCC_PROJECT_CONFIG_IO_ERROR;}
    while(fgets(line,sizeof(line),f)) {
        size_t n=strlen(line); char* p; int quoted=0; char* q;
        if(n>OCC_PROJECT_CONFIG_MAX_FILE_BYTES-total){status=OCC_PROJECT_CONFIG_LIMIT_EXCEEDED;break;}
        total+=n;
        if(n==sizeof(line)-1u&&line[n-1u]!='\n'&&!feof(f)){status=OCC_PROJECT_CONFIG_LIMIT_EXCEEDED;break;}
        for(q=line;*q;q++){if(*q=='"')quoted=!quoted;else if(*q=='#'&&!quoted){*q='\0';break;}}
        p=trim(line); if(!p[0]) continue;
        if(p[0]=='[') {
            int sr=parse_section(p,&section);
            if(sr<=0){status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            continue;
        }
        {
            char* eq=strchr(p,'='); char* key; char* value;
            if(section==SEC_INCLUDE && !eq) {
                if(!valid_relative_path(p)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}
                {int a=add_repeat(c.include_paths,&c.include_count,OCC_PROJECT_CONFIG_MAX_INCLUDE_PATHS,p);
                 if(a==-2)status=OCC_PROJECT_CONFIG_OUT_OF_MEMORY;else if(a<0)status=OCC_PROJECT_CONFIG_LIMIT_EXCEEDED;}
                if(status!=OCC_PROJECT_CONFIG_OK)break;
                continue;
            }
            if(!eq){status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            *eq='\0'; key=trim(p);
            if(!parse_value(eq+1,&value)){status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            if(section==SEC_PROJECT) {
                if(!strcmp(key,"schema")) {
                    uint32_t schema; if((seen&F_SCHEMA)||!parse_u32(value,&schema)||schema!=1u){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}
                    seen|=F_SCHEMA;
                } else if(!strcmp(key,"name")) {if(!copy_single(c.name,sizeof(c.name),value,&seen,F_NAME)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"version")) {if(!copy_single(c.version,sizeof(c.version),value,&seen,1u<<16)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"edition")) {if(!copy_single(c.edition,sizeof(c.edition),value,&seen,1u<<17)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"language")) {if(!copy_single(c.language,sizeof(c.language),value,&seen,1u<<18)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else {status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            } else if(section==SEC_INCLUDE) {
                if(strcmp(key,"path")){status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
                if(!valid_relative_path(value)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}
                {int a=add_repeat(c.include_paths,&c.include_count,OCC_PROJECT_CONFIG_MAX_INCLUDE_PATHS,value);
                 if(a==-2)status=OCC_PROJECT_CONFIG_OUT_OF_MEMORY;else if(a<0)status=OCC_PROJECT_CONFIG_LIMIT_EXCEEDED;}
                if(status!=OCC_PROJECT_CONFIG_OK)break;
            } else if(section==SEC_DEPENDENCIES) {
                if(strcmp(key,"package")||!valid_dependency(value)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}
                {int a=add_repeat(c.dependencies,&c.dependency_count,OCC_PROJECT_CONFIG_MAX_DEPENDENCIES,value);
                 if(a==-2)status=OCC_PROJECT_CONFIG_OUT_OF_MEMORY;else if(a<0)status=OCC_PROJECT_CONFIG_LIMIT_EXCEEDED;}
                if(status!=OCC_PROJECT_CONFIG_OK)break;
            } else if(section==SEC_BUILD) {
                if(!strcmp(key,"target")) {if(!copy_single(c.target,sizeof(c.target),value,&seen,1u<<19)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"optimization")) {if(!known_optimization(value)||!copy_single(c.optimization,sizeof(c.optimization),value,&seen,1u<<20)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"stop_after_verify")) {if(seen&(1u<<21)||!parse_bool(value,&c.stop_after_verify)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}seen|=1u<<21;}
                else {status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            } else if(section==SEC_OUTPUT) {
                if(!strcmp(key,"kind")) {if(strcmp(value,"application")||!copy_single(c.output_kind,sizeof(c.output_kind),value,&seen,F_OUTPUT_KIND)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"format")) {if(strcmp(value,"NX64")||!copy_single(c.output_format,sizeof(c.output_format),value,&seen,F_OUTPUT_FORMAT)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"file")) {if(!valid_relative_path(value)||!copy_single(c.output_file,sizeof(c.output_file),value,&seen,F_OUTPUT_FILE)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else {status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            } else if(section==SEC_OUTPUT_HEADER) {
                if(!strcmp(key,"schema")) {if((seen&F_HEADER_SCHEMA)||!parse_u32(value,&c.header_schema)||c.header_schema!=1u){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}seen|=F_HEADER_SCHEMA;}
                else if(!strcmp(key,"title")) {if(!copy_single(c.header_title,sizeof(c.header_title),value,&seen,F_HEADER_TITLE)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"version")) {if(!copy_single(c.header_version,sizeof(c.header_version),value,&seen,F_HEADER_VERSION)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"abi")) {if(strcmp(value,"NXABI")||!copy_single(c.header_abi,sizeof(c.header_abi),value,&seen,F_HEADER_ABI)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"entry_point")) {if(strcmp(value,"_start")||!copy_single(c.header_entry_point,sizeof(c.header_entry_point),value,&seen,F_HEADER_ENTRY)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else if(!strcmp(key,"target")) {if(!copy_single(c.header_target,sizeof(c.header_target),value,&seen,1u<<22)){status=OCC_PROJECT_CONFIG_INVALID_VALUE;break;}}
                else {status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
            } else {status=OCC_PROJECT_CONFIG_SYNTAX_ERROR;break;}
        }
    }
    if(ferror(f)&&status==OCC_PROJECT_CONFIG_OK)status=OCC_PROJECT_CONFIG_IO_ERROR;
    if(fclose(f)!=0&&status==OCC_PROJECT_CONFIG_OK)status=OCC_PROJECT_CONFIG_IO_ERROR;
    if(status==OCC_PROJECT_CONFIG_OK) {
        uint32_t required=F_NAME|F_SCHEMA|F_OUTPUT_KIND|F_OUTPUT_FORMAT|F_OUTPUT_FILE|
            F_HEADER_SCHEMA|F_HEADER_TITLE|F_HEADER_VERSION|F_HEADER_ABI|F_HEADER_ENTRY;
        if((seen&required)!=required) status=OCC_PROJECT_CONFIG_INVALID_VALUE;
        else if(c.header_target[0]&&c.target[0]&&strcmp(c.header_target,c.target))status=OCC_PROJECT_CONFIG_INVALID_VALUE;
    }
    if(status!=OCC_PROJECT_CONFIG_OK){occ_project_config_destroy(&c);return status;}
    if(!c.language[0])strcpy(c.language,"nexus-flow");
    if(!c.optimization[0])strcpy(c.optimization,"none");
    *out=c; return OCC_PROJECT_CONFIG_OK;
}
const char* occ_project_config_status_string(OccProjectConfigStatus s) {
    switch(s) {
        case OCC_PROJECT_CONFIG_OK:return "ok";
        case OCC_PROJECT_CONFIG_INVALID_ARGUMENT:return "invalid argument";
        case OCC_PROJECT_CONFIG_IO_ERROR:return "I/O error";
        case OCC_PROJECT_CONFIG_SYNTAX_ERROR:return "syntax error";
        case OCC_PROJECT_CONFIG_LIMIT_EXCEEDED:return "resource limit exceeded";
        case OCC_PROJECT_CONFIG_OUT_OF_MEMORY:return "out of memory";
        case OCC_PROJECT_CONFIG_INVALID_VALUE:return "invalid value";
        default:return "unknown project config status";
    }
}
