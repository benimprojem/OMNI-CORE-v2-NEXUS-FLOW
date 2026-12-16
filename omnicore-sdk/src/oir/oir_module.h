#ifndef OMNICORE_OIR_MODULE_H
#define OMNICORE_OIR_MODULE_H
#include "oir.h"
#include "oir_module_opcode.h"
#ifdef __cplusplus
extern "C" {
#endif
#define OIR_MODULE_SCHEMA_MAJOR 1u
#define OIR_MODULE_SCHEMA_MINOR 5u
#define OIR_MODULE_SCHEMA_MINOR_LEGACY 2u
#define OIR_MODULE_HEADER_SIZE 68u
#define OIR_MODULE_HEADER_SIZE_LEGACY 36u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_13 44u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_14 60u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_15 68u
#define OIR_MODULE_RUNTIME_CHECK_PAYLOAD_MAX 16777216u
#define OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED 0x00000001u
#define OIR_MODULE_RUNTIME_CHECK_KNOWN_FLAGS OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED
#define OIR_MODULE_TABLE_COUNT_MAX 1000000u
#define OIR_MODULE_STRING_BYTES_MAX 16777216u
#define OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL 1u
typedef enum OirModuleTypeKind { OIR_MODULE_TYPE_INTEGER = 1, OIR_MODULE_TYPE_FLOAT = 2, OIR_MODULE_TYPE_BOOLEAN = 3, OIR_MODULE_TYPE_FUNCTION = 4, OIR_MODULE_TYPE_BIT = 5, OIR_MODULE_TYPE_BYTE = 6, OIR_MODULE_TYPE_BIT_VECTOR = 7, OIR_MODULE_TYPE_BYTE_BLOCK = 8 } OirModuleTypeKind;
#define OIR_MODULE_TYPE_FLAG_SIGNED 0x00000001u
#define OIR_MODULE_TYPE_FLAG_HARD   0x00000002u
#define OIR_MODULE_TYPE_FLAG_CONST  0x00000004u
#define OIR_MODULE_TYPE_KNOWN_FLAGS (OIR_MODULE_TYPE_FLAG_SIGNED | OIR_MODULE_TYPE_FLAG_HARD | OIR_MODULE_TYPE_FLAG_CONST)
typedef struct OirModuleType { uint32_t id; uint16_t kind, bit_width; uint32_t flags; } OirModuleType;
typedef struct OirModuleFunction { uint32_t id,name_offset,name_length,function_type_id,entry_block_id; } OirModuleFunction;
typedef struct OirModuleBlock { uint32_t id,function_id,first_instruction,instruction_count; } OirModuleBlock;
typedef struct OirModuleValue { uint32_t id,type_id,defining_instruction_id,flags; } OirModuleValue;
typedef struct OirModuleInstruction { uint32_t id,block_id; uint16_t opcode_id,reserved; uint32_t result_value_id,first_operand,operand_count; } OirModuleInstruction;
typedef struct OirModuleOperand { uint32_t kind,reference_id; uint64_t immediate; } OirModuleOperand;
typedef struct OirModuleFunctionSignature { uint32_t function_type_id,return_type_id,first_parameter_type,parameter_count,calling_convention,flags; } OirModuleFunctionSignature;
typedef struct OirModuleBlockParameter { uint32_t block_id,parameter_index,value_id,flags; } OirModuleBlockParameter;
typedef struct OirModuleEdgeArgument { uint32_t terminator_instruction_id,successor_index,argument_index,value_id; } OirModuleEdgeArgument;
typedef struct OirModuleRuntimeCheckObligation {
 uint32_t obligation_id,check_kind_id,flags,source_node_id;
 uint32_t subject_instruction_id,subject_operand_ordinal,checked_value_id;
 uint32_t constraint_type_id,check_instruction_id,branch_instruction_id;
 uint32_t trap_instruction_id,payload_offset,payload_length;
} OirModuleRuntimeCheckObligation;
typedef struct OirModuleInput {
 const OirModuleType* types; uint32_t type_count;
 const OirModuleFunction* functions; uint32_t function_count;
 const OirModuleBlock* blocks; uint32_t block_count;
 const OirModuleValue* values; uint32_t value_count;
 const OirModuleInstruction* instructions; uint32_t instruction_count;
 const OirModuleOperand* operands; uint32_t operand_count;
 const uint8_t* strings; uint32_t strings_length;
 uint16_t schema_minor;
 const OirModuleFunctionSignature* function_signatures; uint32_t function_signature_count;
 const uint32_t* parameter_type_ids; uint32_t parameter_type_count;
 const OirModuleRuntimeCheckObligation* runtime_check_obligations;
 uint32_t runtime_check_obligation_count;
 const uint8_t* runtime_check_payload;
 uint32_t runtime_check_payload_length;
 uint16_t check_registry_major,check_registry_minor;
 uint16_t fault_registry_major,fault_registry_minor;
 const OirModuleBlockParameter* block_parameters; uint32_t block_parameter_count;
 const OirModuleEdgeArgument* edge_arguments; uint32_t edge_argument_count;
} OirModuleInput;
typedef struct OirModuleView {
 uint16_t schema_minor;
 uint32_t type_count,function_count,block_count,value_count,instruction_count,operand_count,strings_length;
 uint32_t function_signature_count,parameter_type_count;
 uint32_t runtime_check_obligation_count,runtime_check_payload_length;
 uint32_t block_parameter_count,edge_argument_count;
 uint16_t check_registry_major,check_registry_minor;
 uint16_t fault_registry_major,fault_registry_minor;
 const uint8_t *types,*functions,*blocks,*values,*instructions,*operands,*strings;
 const uint8_t *function_signatures,*parameter_type_ids,*runtime_check_obligations,*runtime_check_payload;
 const uint8_t *block_parameters,*edge_arguments;
} OirModuleView;
OirStatus oir_module_open(const uint8_t*,size_t,OirModuleView*);
OirStatus oir_module_write(uint8_t*,size_t,const OirModuleInput*,size_t*);
OirStatus oir_module_get_type(const OirModuleView*,uint32_t,OirModuleType*);
OirStatus oir_module_get_function(const OirModuleView*,uint32_t,OirModuleFunction*);
OirStatus oir_module_get_block(const OirModuleView*,uint32_t,OirModuleBlock*);
OirStatus oir_module_get_value(const OirModuleView*,uint32_t,OirModuleValue*);
OirStatus oir_module_get_instruction(const OirModuleView*,uint32_t,OirModuleInstruction*);
OirStatus oir_module_get_operand(const OirModuleView*,uint32_t,OirModuleOperand*);
OirStatus oir_module_get_function_signature(const OirModuleView*,uint32_t,OirModuleFunctionSignature*);
OirStatus oir_module_find_function_signature(const OirModuleView*,uint32_t,OirModuleFunctionSignature*);
OirStatus oir_module_get_parameter_type_id(const OirModuleView*,uint32_t,uint32_t*);
OirStatus oir_module_get_runtime_check_obligation(const OirModuleView*,uint32_t,OirModuleRuntimeCheckObligation*);
OirStatus oir_module_get_block_parameter(const OirModuleView*,uint32_t,OirModuleBlockParameter*);
OirStatus oir_module_get_edge_argument(const OirModuleView*,uint32_t,OirModuleEdgeArgument*);
#ifdef __cplusplus
}
#endif
#endif
