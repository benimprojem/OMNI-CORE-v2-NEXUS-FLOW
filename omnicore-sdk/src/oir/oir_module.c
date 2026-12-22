#include "oir_module.h"
#include <string.h>
#include <stdlib.h>
static uint16_t g16(const uint8_t*p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t g32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint64_t g64(const uint8_t*p){return (uint64_t)g32(p)|((uint64_t)g32(p+4)<<32);}
static void p16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void p32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static void p64(uint8_t*p,uint64_t v){p32(p,(uint32_t)v);p32(p+4,(uint32_t)(v>>32));}
static int utf8(const uint8_t*s,uint32_t n){uint32_t i=0;while(i<n){uint8_t a=s[i];uint32_t cp,k,j;if(!a)return 0;if(a<128){i++;continue;}if(a>=194&&a<=223){cp=a&31;k=1;}else if(a>=224&&a<=239){cp=a&15;k=2;}else if(a>=240&&a<=244){cp=a&7;k=3;}else return 0;if(k>n-i-1)return 0;for(j=1;j<=k;j++){uint8_t b=s[i+j];if((b&192)!=128)return 0;cp=(cp<<6)|(b&63);}if((k==1&&cp<128)||(k==2&&cp<2048)||(k==3&&cp<65536)||(cp>=55296&&cp<=57343)||cp>1114111)return 0;i+=k+1;}return 1;}
static int range(uint32_t a,uint32_t n,uint32_t max){return a<=max&&n<=max-a;}
OirStatus oir_module_open(const uint8_t*p,size_t n,OirModuleView*v){
 uint32_t z[17]={0},i,j,header_size=36;uint16_t schema_minor;uint64_t need=36;const uint8_t*q;uint8_t *signature_seen=NULL,*parameter_seen=NULL;
 if(!p||!v)return OIR_STATUS_INVALID_ARGUMENT;memset(v,0,sizeof(*v));
 if(n<36)return OIR_STATUS_INVALID_HEADER;
 schema_minor=g16(p+2);if(g16(p)!=OIR_MODULE_SCHEMA_MAJOR||schema_minor<1u||schema_minor>OIR_MODULE_SCHEMA_MINOR||g32(p+4)!=0)return OIR_STATUS_UNSUPPORTED_VERSION;
 if(schema_minor>=3u){if(n<(schema_minor>=6u?84u:(schema_minor>=5u?68u:(schema_minor>=4u?60u:44u))))return OIR_STATUS_INVALID_HEADER;header_size=schema_minor>=6u?84u:(schema_minor>=5u?68u:(schema_minor>=4u?60u:44u));z[7]=g32(p+36);z[8]=g32(p+40);if(z[7]>OIR_MODULE_TABLE_COUNT_MAX||z[8]>OIR_MODULE_TABLE_COUNT_MAX)return OIR_STATUS_INVALID_HEADER;}
 if(schema_minor>=4u){z[9]=g32(p+44);z[10]=g32(p+48);if(z[9]>OIR_MODULE_TABLE_COUNT_MAX||z[10]>OIR_MODULE_RUNTIME_CHECK_PAYLOAD_MAX)return OIR_STATUS_INVALID_HEADER;}
 if(schema_minor>=5u){z[11]=g32(p+60);z[12]=g32(p+64);if(z[11]>OIR_MODULE_TABLE_COUNT_MAX||z[12]>OIR_MODULE_TABLE_COUNT_MAX)return OIR_STATUS_INVALID_HEADER;}
 if(schema_minor>=6u){z[13]=g32(p+68);z[14]=g32(p+72);z[15]=g32(p+76);z[16]=g32(p+80);if(z[13]>OIR_MODULE_TABLE_COUNT_MAX||z[14]>OIR_MODULE_TABLE_COUNT_MAX||z[15]>OIR_MODULE_TABLE_COUNT_MAX||z[16]>OIR_MODULE_TABLE_COUNT_MAX)return OIR_STATUS_INVALID_HEADER;}
 for(i=0;i<7;i++){z[i]=g32(p+8+4*i);if(z[i]>OIR_MODULE_TABLE_COUNT_MAX&&i<6)return OIR_STATUS_INVALID_HEADER;}
 if(z[6]>OIR_MODULE_STRING_BYTES_MAX)return OIR_STATUS_INVALID_HEADER;
 need=header_size+(uint64_t)z[0]*12+(uint64_t)z[1]*20+(uint64_t)z[2]*16+(uint64_t)z[3]*16+(uint64_t)z[4]*24+(uint64_t)z[5]*16+z[6];
 if(schema_minor>=3u)need+=(uint64_t)z[7]*24+(uint64_t)z[8]*4;
 if(schema_minor>=4u)need+=(uint64_t)z[9]*52+(uint64_t)z[10];
 if(schema_minor>=5u)need+=(uint64_t)z[11]*16+(uint64_t)z[12]*16;
 if(schema_minor>=6u)need+=(uint64_t)z[13]*16+(uint64_t)z[14]*16+(uint64_t)z[15]*24+(uint64_t)z[16]*12;
 if(need!=n)return OIR_STATUS_LENGTH_MISMATCH;
 q=p+header_size;v->type_count=z[0];v->types=q;q+=(size_t)z[0]*12;v->function_count=z[1];v->functions=q;q+=(size_t)z[1]*20;
 v->block_count=z[2];v->blocks=q;q+=(size_t)z[2]*16;v->value_count=z[3];v->values=q;q+=(size_t)z[3]*16;
 v->instruction_count=z[4];v->instructions=q;q+=(size_t)z[4]*24;v->operand_count=z[5];v->operands=q;q+=(size_t)z[5]*16;
 v->strings=q;v->strings_length=z[6];q+=z[6];v->schema_minor=schema_minor;v->function_signature_count=z[7];v->parameter_type_count=z[8];if(schema_minor>=3u){v->function_signatures=q;q+=(size_t)z[7]*24u;v->parameter_type_ids=q;q+=(size_t)z[8]*4u;}
 if(schema_minor>=4u){v->runtime_check_obligation_count=z[9];v->runtime_check_payload_length=z[10];v->check_registry_major=g16(p+52);v->check_registry_minor=g16(p+54);v->fault_registry_major=g16(p+56);v->fault_registry_minor=g16(p+58);v->runtime_check_obligations=q;q+=(size_t)z[9]*52u;v->runtime_check_payload=q;q+=z[10];}
 if(schema_minor>=5u){v->block_parameter_count=z[11];v->edge_argument_count=z[12];v->block_parameters=q;q+=(size_t)z[11]*16u;v->edge_arguments=q;q+=(size_t)z[12]*16u;}
 if(schema_minor>=6u){v->address_space_count=z[13];v->pointer_descriptor_count=z[14];v->memory_access_count=z[15];v->function_effect_count=z[16];v->address_spaces=q;q+=(size_t)z[13]*16u;v->pointer_descriptors=q;q+=(size_t)z[14]*16u;v->memory_accesses=q;q+=(size_t)z[15]*24u;v->function_effects=q;}
 if(z[6]&&!utf8(v->strings,z[6]))return OIR_STATUS_INVALID_SECTION;
 for(i=0;i<z[0];i++){
  const uint8_t*x=v->types+i*12;
  uint16_t kind=g16(x+4),width=g16(x+6);
  uint32_t flags=g32(x+8),scalar_flags=flags&OIR_MODULE_TYPE_FLAG_SCHEMA_17;
  if(g32(x)!=i+1||kind<1||kind>(schema_minor>=6u?9u:(schema_minor>=2u?8u:4u))||
     (flags&~OIR_MODULE_TYPE_KNOWN_FLAGS)!=0u||
     (schema_minor<7u&&scalar_flags!=0u)||
     ((kind==OIR_MODULE_TYPE_FUNCTION)?(width!=0||flags!=0):
      (kind==OIR_MODULE_TYPE_POINTER?(width!=0):(!width)))||
     (kind!=OIR_MODULE_TYPE_INTEGER&&(flags&OIR_MODULE_TYPE_FLAG_SIGNED)!=0u))
      return OIR_STATUS_INVALID_SECTION;
  if(kind==OIR_MODULE_TYPE_INTEGER){
   if((scalar_flags&(OIR_MODULE_TYPE_FLAG_FLOAT_BINARY|OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL))!=0u||
      (scalar_flags&(OIR_MODULE_TYPE_FLAG_CHAR|OIR_MODULE_TYPE_FLAG_RUNE))==
        (OIR_MODULE_TYPE_FLAG_CHAR|OIR_MODULE_TYPE_FLAG_RUNE)||
      ((scalar_flags&OIR_MODULE_TYPE_FLAG_CHAR)!=0u&&
        (width!=8u||(flags&OIR_MODULE_TYPE_FLAG_SIGNED)!=0u))||
      ((scalar_flags&OIR_MODULE_TYPE_FLAG_RUNE)!=0u&&
        (width!=32u||(flags&OIR_MODULE_TYPE_FLAG_SIGNED)!=0u)))
       return OIR_STATUS_INVALID_SECTION;
  } else if(kind==OIR_MODULE_TYPE_FLOAT){
   if((scalar_flags&(OIR_MODULE_TYPE_FLAG_CHAR|OIR_MODULE_TYPE_FLAG_RUNE))!=0u||
      (scalar_flags&(OIR_MODULE_TYPE_FLAG_FLOAT_BINARY|OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL))==
        (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY|OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)||
      (schema_minor>=7u&&
       (scalar_flags&(OIR_MODULE_TYPE_FLAG_FLOAT_BINARY|OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL))==0u))
       return OIR_STATUS_INVALID_SECTION;
  } else if(scalar_flags!=0u) return OIR_STATUS_INVALID_SECTION;
  if((kind==OIR_MODULE_TYPE_BIT&&width!=1u)||(kind==OIR_MODULE_TYPE_BYTE&&width!=8u)||
     ((kind==OIR_MODULE_TYPE_BIT_VECTOR||kind==OIR_MODULE_TYPE_BYTE_BLOCK)&&
      width!=8u&&width!=16u&&width!=32u&&width!=64u&&width!=128u))
      return OIR_STATUS_INVALID_SECTION;
 }
 for(i=0;i<z[1];i++){const uint8_t*x=v->functions+i*20;uint32_t a=g32(x+4),b=g32(x+8);if(g32(x)!=i+1||!b||!range(a,b,z[6])||!utf8(v->strings+a,b)||!g32(x+12)||g32(x+12)>z[0]||g16(v->types+(size_t)(g32(x+12)-1u)*12u+4u)!=OIR_MODULE_TYPE_FUNCTION||!g32(x+16)||g32(x+16)>z[2])return OIR_STATUS_INVALID_SECTION;}
 if(schema_minor>=3u){
  signature_seen=(uint8_t*)calloc((size_t)z[0]+1u,1u);
  parameter_seen=(uint8_t*)calloc(z[8]?z[8]:1u,1u);
  if(!signature_seen||!parameter_seen){free(signature_seen);free(parameter_seen);return OIR_STATUS_OUT_OF_MEMORY;}
  for(i=0;i<z[7];i++){const uint8_t*x=v->function_signatures+(size_t)i*24u;uint32_t ft=g32(x),rt=g32(x+4),first=g32(x+8),count=g32(x+12),cc=g32(x+16),flags=g32(x+20);if(!ft||ft>z[0]||g16(v->types+(size_t)(ft-1u)*12u+4u)!=OIR_MODULE_TYPE_FUNCTION||signature_seen[ft]||rt>z[0]||(rt&&g16(v->types+(size_t)(rt-1u)*12u+4u)==OIR_MODULE_TYPE_FUNCTION)||cc!=OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL||flags||!range(first,count,z[8])||(count==0u&&first!=0u)){free(signature_seen);free(parameter_seen);return OIR_STATUS_INVALID_SECTION;}signature_seen[ft]=1u;for(j=0;j<count;j++){uint32_t pt=g32(v->parameter_type_ids+(size_t)(first+j)*4u);if(!pt||pt>z[0]||g16(v->types+(size_t)(pt-1u)*12u+4u)==OIR_MODULE_TYPE_FUNCTION||parameter_seen[first+j]){free(signature_seen);free(parameter_seen);return OIR_STATUS_INVALID_SECTION;}parameter_seen[first+j]=1u;}}
  for(i=0;i<z[0];i++)if(g16(v->types+(size_t)i*12u+4u)==OIR_MODULE_TYPE_FUNCTION&&!signature_seen[i+1u]){free(signature_seen);free(parameter_seen);return OIR_STATUS_INVALID_SECTION;}
  for(i=0;i<z[8];i++)if(!parameter_seen[i]){free(signature_seen);free(parameter_seen);return OIR_STATUS_INVALID_SECTION;}
  free(signature_seen);free(parameter_seen);signature_seen=NULL;parameter_seen=NULL;
 }
 for(i=0;i<z[2];i++){const uint8_t*x=v->blocks+i*16;if(g32(x)!=i+1||!g32(x+4)||g32(x+4)>z[1]||!range(g32(x+8),g32(x+12),z[4]))return OIR_STATUS_INVALID_SECTION;}
 for(i=0;i<z[3];i++){const uint8_t*x=v->values+i*16;if(g32(x)!=i+1||!g32(x+4)||g32(x+4)>z[0]||g32(x+8)>z[4]||g32(x+12))return OIR_STATUS_INVALID_SECTION;}
 for(i=0;i<z[4];i++){const uint8_t*x=v->instructions+i*24;uint32_t a=g32(x+16),b=g32(x+20),k[255],res=g32(x+12);if(g32(x)!=i+1||!g32(x+4)||g32(x+4)>z[2]||g16(x+10)||res>z[3]||b>255||!range(a,b,z[5]))return OIR_STATUS_INVALID_SECTION;
 for(j=0;j<b;j++){const uint8_t*y=v->operands+(size_t)(a+j)*16;k[j]=g32(y);if(k[j]==OIR_OPERAND_VALUE){if(!g32(y+4)||g32(y+4)>z[3])return OIR_STATUS_INVALID_SECTION;}else if(k[j]==OIR_OPERAND_BLOCK){if(!g32(y+4)||g32(y+4)>z[2])return OIR_STATUS_INVALID_SECTION;}else if(k[j]==OIR_OPERAND_FUNCTION){if(!g32(y+4)||g32(y+4)>z[1])return OIR_STATUS_INVALID_SECTION;}else if(k[j]==OIR_OPERAND_TYPE){if(!g32(y+4)||g32(y+4)>z[0])return OIR_STATUS_INVALID_SECTION;}else if(k[j]!=OIR_OPERAND_INTEGER_IMMEDIATE&&k[j]!=OIR_OPERAND_FLOAT_IMMEDIATE)return OIR_STATUS_INVALID_SECTION;}
 if(!oir_opcode_validate_shape(g16(x+8),k,b,res!=0))return OIR_STATUS_INVALID_SECTION;
 /* CHECK/TRAP require the schema 1.4 obligation envelope. Never accept them
  * inside legacy 1.1-1.3 modules where their safety provenance is absent. */
 if(schema_minor<4u&&(g16(x+8)==OIR_OP_CHECK||g16(x+8)==OIR_OP_TRAP))return OIR_STATUS_INVALID_SECTION;}
 if(schema_minor>=4u){
  uint32_t previous_instruction=0u,previous_ordinal=0u,previous_kind=0u,expected_payload_offset=0u;
  if((z[9]&&(!g16(p+52)||!g16(p+56)))||(!z[9]&&(g16(p+52)||g16(p+54)||g16(p+56)||g16(p+58)))||
     (z[9]&&!v->runtime_check_obligations)||(z[10]&&!v->runtime_check_payload))return OIR_STATUS_INVALID_SECTION;
  for(i=0;i<z[9];i++){
   const uint8_t*x=v->runtime_check_obligations+(size_t)i*52u;
   uint32_t id=g32(x),kind=g32(x+4),flags=g32(x+8),node=g32(x+12),subject=g32(x+16),ordinal=g32(x+20);
   uint32_t checked=g32(x+24),constraint=g32(x+28),check=g32(x+32),branch=g32(x+36),trap=g32(x+40),off=g32(x+44),len=g32(x+48);
   if(id!=i+1u||!kind||(flags&~OIR_MODULE_RUNTIME_CHECK_KNOWN_FLAGS)||!(flags&OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED)||
      !node||!subject||subject>z[4]||!checked||checked>z[3]||(constraint>z[0])||
      !check||check>z[4]||!branch||branch>z[4]||!trap||trap>z[4]||
      (len==0u?off!=0u:off!=expected_payload_offset)||!range(off,len,z[10]))return OIR_STATUS_INVALID_SECTION;
   if(i){if(subject<previous_instruction||(subject==previous_instruction&&ordinal<previous_ordinal)||
      (subject==previous_instruction&&ordinal==previous_ordinal&&kind<=previous_kind))return OIR_STATUS_INVALID_SECTION;
      if(id==g32(v->runtime_check_obligations+(size_t)(i-1u)*52u))return OIR_STATUS_INVALID_SECTION;}
   previous_instruction=subject;previous_ordinal=ordinal;previous_kind=kind;
   if(len){expected_payload_offset=off+len;}
  }
  if(expected_payload_offset!=z[10])return OIR_STATUS_INVALID_SECTION;
 } else if(z[9]||z[10])return OIR_STATUS_INVALID_SECTION;
 if(schema_minor>=5u){
  uint32_t pb=0u,pi=0u,et=0u,es=0u,ea=0u;
  uint8_t* seen=(uint8_t*)calloc((size_t)z[3]+1u,1u);
  if(!seen)return OIR_STATUS_OUT_OF_MEMORY;
  for(i=0;i<z[11];i++){const uint8_t*x=v->block_parameters+(size_t)i*16u;uint32_t b=g32(x),idx=g32(x+4),value=g32(x+8),flags=g32(x+12);if(!b||b>z[2]||!value||value>z[3]||flags||seen[value]||(i&&(b<pb||(b==pb&&idx!=pi+1u)))||(!i&&idx!=0u)||(i&&b>pb&&idx!=0u)){free(seen);return OIR_STATUS_INVALID_SECTION;}if(g32(v->values+(size_t)(value-1u)*16u+8u)!=0u){free(seen);return OIR_STATUS_INVALID_SECTION;}seen[value]=1u;pb=b;pi=idx;}
  for(i=0;i<z[3];i++){uint32_t def=g32(v->values+(size_t)i*16u+8u);if((def==0u)!=(seen[i+1u]!=0u)){free(seen);return OIR_STATUS_INVALID_SECTION;}}
  free(seen);
  for(i=0;i<z[12];i++){const uint8_t*x=v->edge_arguments+(size_t)i*16u;uint32_t term=g32(x),succ=g32(x+4),arg=g32(x+8),value=g32(x+12);if(!term||term>z[4]||succ>1u||!value||value>z[3]||(i&&(term<et||(term==et&&succ<es)||(term==et&&succ==es&&arg!=ea+1u)))||(!i&&arg!=0u)||(i&&(term>et||(term==et&&succ>es))&&arg!=0u)){return OIR_STATUS_INVALID_SECTION;}et=term;es=succ;ea=arg;}
 }
 if(schema_minor>=6u){
  uint8_t* address_seen=(uint8_t*)calloc(3u,1u);
  uint8_t* address_used=(uint8_t*)calloc(3u,1u);
  uint8_t* pointer_seen=(uint8_t*)calloc((size_t)z[0]+1u,1u);
  uint8_t* memory_seen=(uint8_t*)calloc((size_t)z[4]+1u,1u);
  uint8_t* effect_seen=(uint8_t*)calloc((size_t)z[1]+1u,1u);
  uint32_t previous=0u,expected_caps;
  if(!address_seen||!address_used||!pointer_seen||!memory_seen||!effect_seen){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_OUT_OF_MEMORY;}
  for(i=0;i<z[13];i++){
   const uint8_t*x=v->address_spaces+(size_t)i*16u;uint32_t id=g32(x),flags=g32(x+4),caps=g32(x+8),reserved=g32(x+12);
   expected_caps=OIR_MODULE_ADDRESS_CAP_READ|OIR_MODULE_ADDRESS_CAP_WRITE;
   if(id==OIR_MODULE_ADDRESS_SPACE_SHARED)expected_caps|=OIR_MODULE_ADDRESS_CAP_ATOMIC;
   if((id!=OIR_MODULE_ADDRESS_SPACE_PRIVATE&&id!=OIR_MODULE_ADDRESS_SPACE_SHARED)||address_seen[id]||(i&&id<=previous)||flags||caps!=expected_caps||reserved){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   address_seen[id]=1u;previous=id;
  }
  previous=0u;
  for(i=0;i<z[14];i++){
   const uint8_t*x=v->pointer_descriptors+(size_t)i*16u;uint32_t pt=g32(x),pointee=g32(x+4),space=g32(x+8),flags=g32(x+12);
   if(!pt||pt>z[0]||pt<=previous||g16(v->types+(size_t)(pt-1u)*12u+4u)!=OIR_MODULE_TYPE_POINTER||
      !pointee||pointee>z[0]||(g16(v->types+(size_t)(pointee-1u)*12u+4u)==OIR_MODULE_TYPE_FUNCTION||g16(v->types+(size_t)(pointee-1u)*12u+4u)==OIR_MODULE_TYPE_POINTER)||
      (space!=OIR_MODULE_ADDRESS_SPACE_PRIVATE&&space!=OIR_MODULE_ADDRESS_SPACE_SHARED)||!address_seen[space]||flags){
      free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   pointer_seen[pt]=1u;address_used[space]=1u;previous=pt;
  }
  for(i=1u;i<=2u;i++)if(address_seen[i]&&!address_used[i]){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
  for(i=0;i<z[0];i++){
   uint16_t kind=g16(v->types+(size_t)i*12u+4u);
   if((kind==OIR_MODULE_TYPE_POINTER)!=(pointer_seen[i+1u]!=0u)){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
  }
  previous=0u;
  for(i=0;i<z[15];i++){
   const uint8_t*x=v->memory_accesses+(size_t)i*24u;uint32_t ins=g32(x),type=g32(x+4),align=g32(x+8),flags=g32(x+12),order=g32(x+16),scope=g32(x+20);
   const uint8_t*ip;uint16_t op;uint16_t tk;uint16_t width;
   if(!ins||ins>z[4]||ins<=previous||!type||type>z[0]||!align||(align&(align-1u))||
      (flags&~OIR_MODULE_MEMORY_ACCESS_KNOWN_FLAGS)||memory_seen[ins]){
      free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   ip=v->instructions+(size_t)(ins-1u)*24u;op=g16(ip+8);
   if(op!=OIR_OP_LOAD&&op!=OIR_OP_STORE){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   tk=g16(v->types+(size_t)(type-1u)*12u+4u);width=g16(v->types+(size_t)(type-1u)*12u+6u);
   if(!(flags&OIR_MODULE_MEMORY_ACCESS_ATOMIC)){
    if(order!=OIR_MODULE_ATOMIC_ORDER_NONE||scope!=0u){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   }else{
    if(order==OIR_MODULE_ATOMIC_ORDER_NONE||order>OIR_MODULE_ATOMIC_ORDER_SEQ_CST||
       scope<OIR_MODULE_SYNC_SCOPE_THREAD||scope>OIR_MODULE_SYNC_SCOPE_SYSTEM||
       (tk!=OIR_MODULE_TYPE_INTEGER)||(width!=8u&&width!=16u&&width!=32u&&width!=64u)||align<(uint32_t)(width/8u)||
       (op==OIR_OP_LOAD&&(order==OIR_MODULE_ATOMIC_ORDER_RELEASE||order==OIR_MODULE_ATOMIC_ORDER_ACQ_REL))||
       (op==OIR_OP_STORE&&(order==OIR_MODULE_ATOMIC_ORDER_ACQUIRE||order==OIR_MODULE_ATOMIC_ORDER_ACQ_REL))){
      free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   }
   memory_seen[ins]=1u;previous=ins;
  }
  for(i=0;i<z[4];i++){
   uint16_t op=g16(v->instructions+(size_t)i*24u+8u);
   if(((op==OIR_OP_LOAD||op==OIR_OP_STORE)!=(memory_seen[i+1u]!=0u))){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
  }
  if(z[16]!=z[1]){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
  previous=0u;
  for(i=0;i<z[16];i++){
   const uint8_t*x=v->function_effects+(size_t)i*12u;uint32_t fn=g32(x),flags=g32(x+4),reserved=g32(x+8);
   if(!fn||fn>z[1]||fn<=previous||flags&~OIR_MODULE_FUNCTION_EFFECT_KNOWN_FLAGS||reserved){
    free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
   effect_seen[fn]=1u;previous=fn;
  }
  for(i=0;i<z[1];i++)if(!effect_seen[i+1u]){free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);return OIR_STATUS_INVALID_SECTION;}
  free(address_seen);free(address_used);free(pointer_seen);free(memory_seen);free(effect_seen);
 }
 for(i=0;i<z[5];i++){uint32_t k=g32(v->operands+(size_t)i*16);if(!k||(k&(k-1)))return OIR_STATUS_INVALID_SECTION;}
 return OIR_STATUS_OK;
}
#define DEC16(p) ((uint16_t)((p)[0]|((uint16_t)(p)[1]<<8)))
#define DEC32(p) ((uint32_t)(p)[0]|((uint32_t)(p)[1]<<8)|((uint32_t)(p)[2]<<16)|((uint32_t)(p)[3]<<24))
#define DEC64(p) ((uint64_t)DEC32(p)|((uint64_t)DEC32((p)+4)<<32))
#define GET(fn,T,field,count,sz,body) OirStatus fn(const OirModuleView*v,uint32_t i,T*out){const uint8_t*p;if(!v||!out||i>=v->count||!v->field)return OIR_STATUS_INVALID_ARGUMENT;p=v->field+(size_t)i*(sz);body;return OIR_STATUS_OK;}
GET(oir_module_get_type,OirModuleType,types,type_count,12,out->id=DEC32(p);out->kind=DEC16(p+4);out->bit_width=DEC16(p+6);out->flags=DEC32(p+8))
GET(oir_module_get_function,OirModuleFunction,functions,function_count,20,out->id=DEC32(p);out->name_offset=DEC32(p+4);out->name_length=DEC32(p+8);out->function_type_id=DEC32(p+12);out->entry_block_id=DEC32(p+16))
GET(oir_module_get_block,OirModuleBlock,blocks,block_count,16,out->id=DEC32(p);out->function_id=DEC32(p+4);out->first_instruction=DEC32(p+8);out->instruction_count=DEC32(p+12))
GET(oir_module_get_value,OirModuleValue,values,value_count,16,out->id=DEC32(p);out->type_id=DEC32(p+4);out->defining_instruction_id=DEC32(p+8);out->flags=DEC32(p+12))
GET(oir_module_get_instruction,OirModuleInstruction,instructions,instruction_count,24,out->id=DEC32(p);out->block_id=DEC32(p+4);out->opcode_id=DEC16(p+8);out->reserved=DEC16(p+10);out->result_value_id=DEC32(p+12);out->first_operand=DEC32(p+16);out->operand_count=DEC32(p+20))
GET(oir_module_get_operand,OirModuleOperand,operands,operand_count,16,out->kind=DEC32(p);out->reference_id=DEC32(p+4);out->immediate=DEC64(p+8))
GET(oir_module_get_block_parameter,OirModuleBlockParameter,block_parameters,block_parameter_count,16,out->block_id=DEC32(p);out->parameter_index=DEC32(p+4);out->value_id=DEC32(p+8);out->flags=DEC32(p+12))
GET(oir_module_get_edge_argument,OirModuleEdgeArgument,edge_arguments,edge_argument_count,16,out->terminator_instruction_id=DEC32(p);out->successor_index=DEC32(p+4);out->argument_index=DEC32(p+8);out->value_id=DEC32(p+12))
GET(oir_module_get_address_space,OirModuleAddressSpace,address_spaces,address_space_count,16,out->id=DEC32(p);out->flags=DEC32(p+4);out->capabilities=DEC32(p+8);out->reserved=DEC32(p+12))
GET(oir_module_get_pointer_descriptor,OirModulePointerDescriptor,pointer_descriptors,pointer_descriptor_count,16,out->pointer_type_id=DEC32(p);out->pointee_type_id=DEC32(p+4);out->address_space_id=DEC32(p+8);out->flags=DEC32(p+12))
GET(oir_module_get_memory_access,OirModuleMemoryAccess,memory_accesses,memory_access_count,24,out->instruction_id=DEC32(p);out->access_type_id=DEC32(p+4);out->alignment_bytes=DEC32(p+8);out->flags=DEC32(p+12);out->atomic_order=DEC32(p+16);out->sync_scope_id=DEC32(p+20))
GET(oir_module_get_function_effect,OirModuleFunctionEffect,function_effects,function_effect_count,12,out->function_id=DEC32(p);out->effect_flags=DEC32(p+4);out->reserved=DEC32(p+8))
#undef GET
OirStatus oir_module_get_function_signature(const OirModuleView*v,uint32_t i,OirModuleFunctionSignature*out){const uint8_t*p;if(!v||!out||v->schema_minor<3u||i>=v->function_signature_count||!v->function_signatures)return OIR_STATUS_INVALID_ARGUMENT;p=v->function_signatures+(size_t)i*24u;out->function_type_id=DEC32(p);out->return_type_id=DEC32(p+4);out->first_parameter_type=DEC32(p+8);out->parameter_count=DEC32(p+12);out->calling_convention=DEC32(p+16);out->flags=DEC32(p+20);return OIR_STATUS_OK;}
OirStatus oir_module_find_function_signature(const OirModuleView*v,uint32_t function_type_id,OirModuleFunctionSignature*out){uint32_t i;if(!v||!out||v->schema_minor<3u||!function_type_id)return OIR_STATUS_INVALID_ARGUMENT;for(i=0;i<v->function_signature_count;i++){OirModuleFunctionSignature item;if(oir_module_get_function_signature(v,i,&item)!=OIR_STATUS_OK)return OIR_STATUS_INVALID_SECTION;if(item.function_type_id==function_type_id){*out=item;return OIR_STATUS_OK;}}return OIR_STATUS_INVALID_SECTION;}
OirStatus oir_module_get_parameter_type_id(const OirModuleView*v,uint32_t i,uint32_t*out){if(!v||!out||v->schema_minor<3u||i>=v->parameter_type_count||!v->parameter_type_ids)return OIR_STATUS_INVALID_ARGUMENT;*out=DEC32(v->parameter_type_ids+(size_t)i*4u);return OIR_STATUS_OK;}
OirStatus oir_module_get_runtime_check_obligation(const OirModuleView*v,uint32_t i,OirModuleRuntimeCheckObligation*out){
 const uint8_t*p;
 if(!v||!out||v->schema_minor<4u||i>=v->runtime_check_obligation_count||!v->runtime_check_obligations)return OIR_STATUS_INVALID_ARGUMENT;
 p=v->runtime_check_obligations+(size_t)i*52u;
 out->obligation_id=DEC32(p);out->check_kind_id=DEC32(p+4);out->flags=DEC32(p+8);out->source_node_id=DEC32(p+12);
 out->subject_instruction_id=DEC32(p+16);out->subject_operand_ordinal=DEC32(p+20);out->checked_value_id=DEC32(p+24);
 out->constraint_type_id=DEC32(p+28);out->check_instruction_id=DEC32(p+32);out->branch_instruction_id=DEC32(p+36);
 out->trap_instruction_id=DEC32(p+40);out->payload_offset=DEC32(p+44);out->payload_length=DEC32(p+48);
 return OIR_STATUS_OK;
}
OirStatus oir_module_write(uint8_t*out,size_t cap,const OirModuleInput*in,size_t*written){
 uint64_t total;size_t at;uint32_t i;uint16_t schema_minor;OirModuleView check;
 if(written)*written=0;if(!out||!in||!written)return OIR_STATUS_INVALID_ARGUMENT;
 if(in->type_count>OIR_MODULE_TABLE_COUNT_MAX||in->function_count>OIR_MODULE_TABLE_COUNT_MAX||in->block_count>OIR_MODULE_TABLE_COUNT_MAX||in->value_count>OIR_MODULE_TABLE_COUNT_MAX||in->instruction_count>OIR_MODULE_TABLE_COUNT_MAX||in->operand_count>OIR_MODULE_TABLE_COUNT_MAX||in->function_signature_count>OIR_MODULE_TABLE_COUNT_MAX||in->parameter_type_count>OIR_MODULE_TABLE_COUNT_MAX||in->runtime_check_obligation_count>OIR_MODULE_TABLE_COUNT_MAX||in->runtime_check_payload_length>OIR_MODULE_RUNTIME_CHECK_PAYLOAD_MAX||in->block_parameter_count>OIR_MODULE_TABLE_COUNT_MAX||in->edge_argument_count>OIR_MODULE_TABLE_COUNT_MAX||in->address_space_count>OIR_MODULE_TABLE_COUNT_MAX||in->pointer_descriptor_count>OIR_MODULE_TABLE_COUNT_MAX||in->memory_access_count>OIR_MODULE_TABLE_COUNT_MAX||in->function_effect_count>OIR_MODULE_TABLE_COUNT_MAX||in->strings_length>OIR_MODULE_STRING_BYTES_MAX)return OIR_STATUS_INVALID_ARGUMENT;
 if((in->type_count&&!in->types)||(in->function_count&&!in->functions)||(in->block_count&&!in->blocks)||(in->value_count&&!in->values)||(in->instruction_count&&!in->instructions)||(in->operand_count&&!in->operands)||(in->strings_length&&!in->strings)||(in->runtime_check_obligation_count&&!in->runtime_check_obligations)||(in->runtime_check_payload_length&&!in->runtime_check_payload)||(in->block_parameter_count&&!in->block_parameters)||(in->edge_argument_count&&!in->edge_arguments)||(in->address_space_count&&!in->address_spaces)||(in->pointer_descriptor_count&&!in->pointer_descriptors)||(in->memory_access_count&&!in->memory_accesses)||(in->function_effect_count&&!in->function_effects))return OIR_STATUS_INVALID_ARGUMENT;
 schema_minor=in->schema_minor?in->schema_minor:OIR_MODULE_SCHEMA_MINOR_LEGACY;if(schema_minor<1u||schema_minor>OIR_MODULE_SCHEMA_MINOR)return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor<3u&&(in->function_signature_count||in->parameter_type_count||in->function_signatures||in->parameter_type_ids))return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor>=3u&&((in->function_signature_count&&!in->function_signatures)||(in->parameter_type_count&&!in->parameter_type_ids)))return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor<4u&&(in->runtime_check_obligation_count||in->runtime_check_payload_length||in->runtime_check_obligations||in->runtime_check_payload||in->check_registry_major||in->check_registry_minor||in->fault_registry_major||in->fault_registry_minor))return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor>=4u&&((in->runtime_check_obligation_count&&(!in->runtime_check_obligations||!in->check_registry_major||!in->fault_registry_major))||(in->runtime_check_payload_length&&!in->runtime_check_payload)))return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor<5u&&(in->block_parameter_count||in->edge_argument_count||in->block_parameters||in->edge_arguments))return OIR_STATUS_INVALID_ARGUMENT;
 if(schema_minor<6u&&(in->address_space_count||in->pointer_descriptor_count||in->memory_access_count||in->function_effect_count||in->address_spaces||in->pointer_descriptors||in->memory_accesses||in->function_effects))return OIR_STATUS_INVALID_ARGUMENT;
 total=(schema_minor>=6u?84u:(schema_minor>=5u?68u:(schema_minor>=4u?60u:(schema_minor>=3u?44u:36u))))+(uint64_t)in->type_count*12+(uint64_t)in->function_count*20+(uint64_t)in->block_count*16+(uint64_t)in->value_count*16+(uint64_t)in->instruction_count*24+(uint64_t)in->operand_count*16+in->strings_length;
 if(schema_minor>=3u)total+=(uint64_t)in->function_signature_count*24+(uint64_t)in->parameter_type_count*4;
 if(schema_minor>=4u)total+=(uint64_t)in->runtime_check_obligation_count*52+(uint64_t)in->runtime_check_payload_length;
 if(schema_minor>=5u)total+=(uint64_t)in->block_parameter_count*16+(uint64_t)in->edge_argument_count*16;
 if(schema_minor>=6u)total+=(uint64_t)in->address_space_count*16+(uint64_t)in->pointer_descriptor_count*16+(uint64_t)in->memory_access_count*24+(uint64_t)in->function_effect_count*12;
 if(total>cap)return OIR_STATUS_BUFFER_TOO_SMALL;
 p16(out,OIR_MODULE_SCHEMA_MAJOR);p16(out+2,schema_minor);p32(out+4,0);p32(out+8,in->type_count);p32(out+12,in->function_count);p32(out+16,in->block_count);p32(out+20,in->value_count);p32(out+24,in->instruction_count);p32(out+28,in->operand_count);p32(out+32,in->strings_length);if(schema_minor>=3u){p32(out+36,in->function_signature_count);p32(out+40,in->parameter_type_count);}if(schema_minor>=4u){p32(out+44,in->runtime_check_obligation_count);p32(out+48,in->runtime_check_payload_length);p16(out+52,in->check_registry_major);p16(out+54,in->check_registry_minor);p16(out+56,in->fault_registry_major);p16(out+58,in->fault_registry_minor);}if(schema_minor>=5u){p32(out+60,in->block_parameter_count);p32(out+64,in->edge_argument_count);}if(schema_minor>=6u){p32(out+68,in->address_space_count);p32(out+72,in->pointer_descriptor_count);p32(out+76,in->memory_access_count);p32(out+80,in->function_effect_count);}at=schema_minor>=6u?84u:(schema_minor>=5u?68u:(schema_minor>=4u?60u:(schema_minor>=3u?44u:36u)));
 for(i=0;i<in->type_count;i++){p32(out+at,in->types[i].id);p16(out+at+4,in->types[i].kind);p16(out+at+6,in->types[i].bit_width);p32(out+at+8,in->types[i].flags);at+=12;}
 for(i=0;i<in->function_count;i++){const OirModuleFunction*x=in->functions+i;p32(out+at,x->id);p32(out+at+4,x->name_offset);p32(out+at+8,x->name_length);p32(out+at+12,x->function_type_id);p32(out+at+16,x->entry_block_id);at+=20;}
 for(i=0;i<in->block_count;i++){const OirModuleBlock*x=in->blocks+i;p32(out+at,x->id);p32(out+at+4,x->function_id);p32(out+at+8,x->first_instruction);p32(out+at+12,x->instruction_count);at+=16;}
 for(i=0;i<in->value_count;i++){const OirModuleValue*x=in->values+i;p32(out+at,x->id);p32(out+at+4,x->type_id);p32(out+at+8,x->defining_instruction_id);p32(out+at+12,x->flags);at+=16;}
 for(i=0;i<in->instruction_count;i++){const OirModuleInstruction*x=in->instructions+i;p32(out+at,x->id);p32(out+at+4,x->block_id);p16(out+at+8,x->opcode_id);p16(out+at+10,x->reserved);p32(out+at+12,x->result_value_id);p32(out+at+16,x->first_operand);p32(out+at+20,x->operand_count);at+=24;}
 for(i=0;i<in->operand_count;i++){const OirModuleOperand*x=in->operands+i;p32(out+at,x->kind);p32(out+at+4,x->reference_id);p64(out+at+8,x->immediate);at+=16;}
 if(in->strings_length)memcpy(out+at,in->strings,in->strings_length);at+=in->strings_length;
 if(schema_minor>=3u){for(i=0;i<in->function_signature_count;i++){const OirModuleFunctionSignature*x=in->function_signatures+i;p32(out+at,x->function_type_id);p32(out+at+4,x->return_type_id);p32(out+at+8,x->first_parameter_type);p32(out+at+12,x->parameter_count);p32(out+at+16,x->calling_convention);p32(out+at+20,x->flags);at+=24;}for(i=0;i<in->parameter_type_count;i++){p32(out+at,in->parameter_type_ids[i]);at+=4;}}
 if(schema_minor>=4u){for(i=0;i<in->runtime_check_obligation_count;i++){const OirModuleRuntimeCheckObligation*x=in->runtime_check_obligations+i;const uint32_t f[13]={x->obligation_id,x->check_kind_id,x->flags,x->source_node_id,x->subject_instruction_id,x->subject_operand_ordinal,x->checked_value_id,x->constraint_type_id,x->check_instruction_id,x->branch_instruction_id,x->trap_instruction_id,x->payload_offset,x->payload_length};uint32_t j;for(j=0;j<13u;j++)p32(out+at+j*4u,f[j]);at+=52u;}if(in->runtime_check_payload_length)memcpy(out+at,in->runtime_check_payload,in->runtime_check_payload_length);at+=in->runtime_check_payload_length;}
 if(schema_minor>=5u){for(i=0;i<in->block_parameter_count;i++){const OirModuleBlockParameter*x=in->block_parameters+i;p32(out+at,x->block_id);p32(out+at+4,x->parameter_index);p32(out+at+8,x->value_id);p32(out+at+12,x->flags);at+=16u;}for(i=0;i<in->edge_argument_count;i++){const OirModuleEdgeArgument*x=in->edge_arguments+i;p32(out+at,x->terminator_instruction_id);p32(out+at+4,x->successor_index);p32(out+at+8,x->argument_index);p32(out+at+12,x->value_id);at+=16u;}}
 if(schema_minor>=6u){for(i=0;i<in->address_space_count;i++){const OirModuleAddressSpace*x=in->address_spaces+i;p32(out+at,x->id);p32(out+at+4,x->flags);p32(out+at+8,x->capabilities);p32(out+at+12,x->reserved);at+=16u;}for(i=0;i<in->pointer_descriptor_count;i++){const OirModulePointerDescriptor*x=in->pointer_descriptors+i;p32(out+at,x->pointer_type_id);p32(out+at+4,x->pointee_type_id);p32(out+at+8,x->address_space_id);p32(out+at+12,x->flags);at+=16u;}for(i=0;i<in->memory_access_count;i++){const OirModuleMemoryAccess*x=in->memory_accesses+i;p32(out+at,x->instruction_id);p32(out+at+4,x->access_type_id);p32(out+at+8,x->alignment_bytes);p32(out+at+12,x->flags);p32(out+at+16,x->atomic_order);p32(out+at+20,x->sync_scope_id);at+=24u;}for(i=0;i<in->function_effect_count;i++){const OirModuleFunctionEffect*x=in->function_effects+i;p32(out+at,x->function_id);p32(out+at+4,x->effect_flags);p32(out+at+8,x->reserved);at+=12u;}}
 {OirStatus s=oir_module_open(out,at,&check);if(s!=OIR_STATUS_OK)return s;}*written=at;return OIR_STATUS_OK;
}
#undef DEC16
#undef DEC32
#undef DEC64


static int remap_instruction_reference(uint8_t* field,
    const uint32_t* old_to_new_ids, uint32_t instruction_count,
    int allow_zero) {
    uint32_t old_id = g32(field);
    if (old_id == 0u) return allow_zero;
    if (old_id > instruction_count || old_to_new_ids[old_id - 1u] == 0u)
        return 0;
    p32(field, old_to_new_ids[old_id - 1u]);
    return 1;
}

OirStatus oir_module_rewrite_instruction_order(
    uint8_t* output, size_t output_capacity,
    const uint8_t* input, size_t input_length,
    const uint32_t* new_to_old_ids,
    const uint32_t* old_to_new_ids,
    const uint32_t* new_instruction_block_ids,
    uint32_t instruction_count,
    size_t* out_written) {
    OirModuleView source, rewritten;
    uint8_t* snapshot = NULL;
    uint8_t* seen = NULL;
    uint32_t* block_first = NULL;
    uint32_t* block_counts = NULL;
    uint32_t i, previous_block = 0u;
    OirStatus status = OIR_STATUS_INVALID_ARGUMENT;
    if (out_written) *out_written = 0u;
    if (!output || !input || !out_written ||
        (instruction_count != 0u &&
         (!new_to_old_ids || !old_to_new_ids || !new_instruction_block_ids)))
        return OIR_STATUS_INVALID_ARGUMENT;
    if (output_capacity < input_length) return OIR_STATUS_BUFFER_TOO_SMALL;
    snapshot = (uint8_t*)malloc(input_length ? input_length : 1u);
    if (!snapshot) return OIR_STATUS_OUT_OF_MEMORY;
    memcpy(snapshot, input, input_length);
    status = oir_module_open(snapshot, input_length, &source);
    if (status != OIR_STATUS_OK) goto cleanup;
    if (source.instruction_count != instruction_count) {
        status = OIR_STATUS_INVALID_ARGUMENT;
        goto cleanup;
    }
    seen = (uint8_t*)calloc((size_t)instruction_count + 1u, 1u);
    block_first = (uint32_t*)malloc(
        (source.block_count ? (size_t)source.block_count : 1u) * sizeof(uint32_t));
    block_counts = (uint32_t*)calloc(
        source.block_count ? (size_t)source.block_count : 1u, sizeof(uint32_t));
    if (!seen || !block_first || !block_counts) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto cleanup;
    }
    for (i = 0u; i < source.block_count; ++i)
        block_first[i] = UINT32_MAX;
    for (i = 0u; i < instruction_count; ++i) {
        uint32_t old_id = new_to_old_ids[i];
        uint32_t new_block = new_instruction_block_ids[i];
        if (old_id == 0u || old_id > instruction_count ||
            seen[old_id] != 0u ||
            old_to_new_ids[old_id - 1u] != i + 1u ||
            new_block == 0u || new_block > source.block_count ||
            new_block < previous_block) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
        seen[old_id] = 1u;
        previous_block = new_block;
        if (block_first[new_block - 1u] == UINT32_MAX)
            block_first[new_block - 1u] = i;
        block_counts[new_block - 1u]++;
    }
    for (i = 1u; i <= instruction_count; ++i) {
        if (seen[i] == 0u || old_to_new_ids[i - 1u] == 0u ||
            old_to_new_ids[i - 1u] > instruction_count) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    {
        uint32_t cursor = 0u;
        for (i = 0u; i < source.block_count; ++i) {
            if (block_first[i] == UINT32_MAX) block_first[i] = cursor;
            if (block_first[i] != cursor ||
                block_counts[i] > instruction_count - cursor) {
                status = OIR_STATUS_INVALID_SECTION;
                goto cleanup;
            }
            cursor += block_counts[i];
        }
        if (cursor != instruction_count) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    memmove(output, snapshot, input_length);
    status = oir_module_open(output, input_length, &rewritten);
    if (status != OIR_STATUS_OK) goto cleanup;
    for (i = 0u; i < instruction_count; ++i) {
        const uint8_t* old_record = source.instructions +
            (size_t)(new_to_old_ids[i] - 1u) * 24u;
        uint8_t* new_record = (uint8_t*)rewritten.instructions +
            (size_t)i * 24u;
        memcpy(new_record, old_record, 24u);
        p32(new_record, i + 1u);
        p32(new_record + 4u, new_instruction_block_ids[i]);
    }
    for (i = 0u; i < rewritten.block_count; ++i) {
        uint8_t* block = (uint8_t*)rewritten.blocks + (size_t)i * 16u;
        p32(block + 8u, block_first[i]);
        p32(block + 12u, block_counts[i]);
    }
    for (i = 0u; i < rewritten.value_count; ++i) {
        uint8_t* value = (uint8_t*)rewritten.values + (size_t)i * 16u;
        if (!remap_instruction_reference(value + 8u, old_to_new_ids,
                instruction_count, 1)) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    for (i = 0u; i < rewritten.runtime_check_obligation_count; ++i) {
        uint8_t* obligation = (uint8_t*)rewritten.runtime_check_obligations +
            (size_t)i * 52u;
        if (!remap_instruction_reference(obligation + 16u, old_to_new_ids,
                instruction_count, 1) ||
            !remap_instruction_reference(obligation + 32u, old_to_new_ids,
                instruction_count, 1) ||
            !remap_instruction_reference(obligation + 36u, old_to_new_ids,
                instruction_count, 1) ||
            !remap_instruction_reference(obligation + 40u, old_to_new_ids,
                instruction_count, 1)) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    for (i = 0u; i < rewritten.edge_argument_count; ++i) {
        uint8_t* edge = (uint8_t*)rewritten.edge_arguments + (size_t)i * 16u;
        if (!remap_instruction_reference(edge, old_to_new_ids,
                instruction_count, 0)) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    for (i = 0u; i < rewritten.memory_access_count; ++i) {
        uint8_t* access = (uint8_t*)rewritten.memory_accesses + (size_t)i * 24u;
        if (!remap_instruction_reference(access, old_to_new_ids,
                instruction_count, 0)) {
            status = OIR_STATUS_INVALID_SECTION;
            goto cleanup;
        }
    }
    status = oir_module_open(output, input_length, &rewritten);
    if (status == OIR_STATUS_OK) *out_written = input_length;
cleanup:
    free(snapshot);
    free(seen);
    free(block_first);
    free(block_counts);
    return status;
}

