#ifndef OMNICORE_OIR_MODULE_H
#define OMNICORE_OIR_MODULE_H
#include "oir.h"
#include "oir_module_opcode.h"
#ifdef __cplusplus
extern "C" {
#endif
#define OIR_MODULE_SCHEMA_MAJOR 1u
#define OIR_MODULE_SCHEMA_MINOR 7u
#define OIR_MODULE_SCHEMA_MINOR_LEGACY 2u
#define OIR_MODULE_HEADER_SIZE 84u
#define OIR_MODULE_HEADER_SIZE_LEGACY 36u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_13 44u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_14 60u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_15 68u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_16 84u
#define OIR_MODULE_HEADER_SIZE_SCHEMA_17 84u
#define OIR_MODULE_RUNTIME_CHECK_PAYLOAD_MAX 16777216u
#define OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED 0x00000001u
#define OIR_MODULE_RUNTIME_CHECK_KNOWN_FLAGS OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED
#define OIR_MODULE_TABLE_COUNT_MAX 1000000u
#define OIR_MODULE_STRING_BYTES_MAX 16777216u
#define OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL 1u
typedef enum OirModuleTypeKind { OIR_MODULE_TYPE_INTEGER = 1, OIR_MODULE_TYPE_FLOAT = 2, OIR_MODULE_TYPE_BOOLEAN = 3, OIR_MODULE_TYPE_FUNCTION = 4, OIR_MODULE_TYPE_BIT = 5, OIR_MODULE_TYPE_BYTE = 6, OIR_MODULE_TYPE_BIT_VECTOR = 7, OIR_MODULE_TYPE_BYTE_BLOCK = 8, OIR_MODULE_TYPE_POINTER = 9 } OirModuleTypeKind;
#define OIR_MODULE_TYPE_FLAG_SIGNED 0x00000001u
#define OIR_MODULE_TYPE_FLAG_HARD   0x00000002u
#define OIR_MODULE_TYPE_FLAG_CONST  0x00000004u
/* Schema 1.7 scalar identity flags; record layout remains 12 bytes. */
#define OIR_MODULE_TYPE_FLAG_FLOAT_BINARY  0x00000008u
#define OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL 0x00000010u
#define OIR_MODULE_TYPE_FLAG_CHAR          0x00000020u
#define OIR_MODULE_TYPE_FLAG_RUNE          0x00000040u
#define OIR_MODULE_TYPE_FLAG_SCHEMA_17 (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY | \
    OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL | OIR_MODULE_TYPE_FLAG_CHAR | \
    OIR_MODULE_TYPE_FLAG_RUNE)
#define OIR_MODULE_TYPE_KNOWN_FLAGS (OIR_MODULE_TYPE_FLAG_SIGNED | \
    OIR_MODULE_TYPE_FLAG_HARD | OIR_MODULE_TYPE_FLAG_CONST | \
    OIR_MODULE_TYPE_FLAG_SCHEMA_17)
typedef struct OirModuleType { uint32_t id; uint16_t kind, bit_width; uint32_t flags; } OirModuleType;
typedef struct OirModuleFunction { uint32_t id,name_offset,name_length,function_type_id,entry_block_id; } OirModuleFunction;
typedef struct OirModuleBlock { uint32_t id,function_id,first_instruction,instruction_count; } OirModuleBlock;
typedef struct OirModuleValue { uint32_t id,type_id,defining_instruction_id,flags; } OirModuleValue;
typedef struct OirModuleInstruction { uint32_t id,block_id; uint16_t opcode_id,reserved; uint32_t result_value_id,first_operand,operand_count; } OirModuleInstruction;
typedef struct OirModuleOperand { uint32_t kind,reference_id; uint64_t immediate; } OirModuleOperand;
typedef struct OirModuleFunctionSignature { uint32_t function_type_id,return_type_id,first_parameter_type,parameter_count,calling_convention,flags; } OirModuleFunctionSignature;
typedef struct OirModuleBlockParameter { uint32_t block_id,parameter_index,value_id,flags; } OirModuleBlockParameter;
typedef struct OirModuleEdgeArgument { uint32_t terminator_instruction_id,successor_index,argument_index,value_id; } OirModuleEdgeArgument;
typedef struct OirModuleAddressSpace { uint32_t id,flags,capabilities,reserved; } OirModuleAddressSpace;
typedef struct OirModulePointerDescriptor { uint32_t pointer_type_id,pointee_type_id,address_space_id,flags; } OirModulePointerDescriptor;
typedef struct OirModuleMemoryAccess { uint32_t instruction_id,access_type_id,alignment_bytes,flags,atomic_order,sync_scope_id; } OirModuleMemoryAccess;
typedef struct OirModuleFunctionEffect { uint32_t function_id,effect_flags,reserved; } OirModuleFunctionEffect;
#define OIR_MODULE_ADDRESS_SPACE_PRIVATE 1u
#define OIR_MODULE_ADDRESS_SPACE_SHARED 2u
#define OIR_MODULE_ADDRESS_CAP_READ 0x00000001u
#define OIR_MODULE_ADDRESS_CAP_WRITE 0x00000002u
#define OIR_MODULE_ADDRESS_CAP_ATOMIC 0x00000004u
#define OIR_MODULE_MEMORY_ACCESS_VOLATILE 0x00000001u
#define OIR_MODULE_MEMORY_ACCESS_ATOMIC 0x00000002u
#define OIR_MODULE_MEMORY_ACCESS_KNOWN_FLAGS (OIR_MODULE_MEMORY_ACCESS_VOLATILE | OIR_MODULE_MEMORY_ACCESS_ATOMIC)
#define OIR_MODULE_ATOMIC_ORDER_NONE 0u
#define OIR_MODULE_ATOMIC_ORDER_RELAXED 1u
#define OIR_MODULE_ATOMIC_ORDER_ACQUIRE 2u
#define OIR_MODULE_ATOMIC_ORDER_RELEASE 3u
#define OIR_MODULE_ATOMIC_ORDER_ACQ_REL 4u
#define OIR_MODULE_ATOMIC_ORDER_SEQ_CST 5u
#define OIR_MODULE_SYNC_SCOPE_THREAD 1u
#define OIR_MODULE_SYNC_SCOPE_PROCESS 2u
#define OIR_MODULE_SYNC_SCOPE_SYSTEM 3u
#define OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY 0x00000001u
#define OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY 0x00000002u
#define OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP 0x00000004u
#define OIR_MODULE_FUNCTION_EFFECT_KNOWN_FLAGS (OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY | OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY | OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP)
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
 const OirModuleAddressSpace* address_spaces; uint32_t address_space_count;
 const OirModulePointerDescriptor* pointer_descriptors; uint32_t pointer_descriptor_count;
 const OirModuleMemoryAccess* memory_accesses; uint32_t memory_access_count;
 const OirModuleFunctionEffect* function_effects; uint32_t function_effect_count;
} OirModuleInput;
typedef struct OirModuleView {
 uint16_t schema_minor;
 uint32_t type_count,function_count,block_count,value_count,instruction_count,operand_count,strings_length;
 uint32_t function_signature_count,parameter_type_count;
 uint32_t runtime_check_obligation_count,runtime_check_payload_length;
 uint32_t block_parameter_count,edge_argument_count;
 uint32_t address_space_count,pointer_descriptor_count,memory_access_count,function_effect_count;
 uint16_t check_registry_major,check_registry_minor;
 uint16_t fault_registry_major,fault_registry_minor;
 const uint8_t *types,*functions,*blocks,*values,*instructions,*operands,*strings;
 const uint8_t *function_signatures,*parameter_type_ids,*runtime_check_obligations,*runtime_check_payload;
 const uint8_t *block_parameters,*edge_arguments,*address_spaces,*pointer_descriptors,*memory_accesses,*function_effects;
} OirModuleView;
OirStatus oir_module_open(const uint8_t*,size_t,OirModuleView*);
/* Rebuild the instruction table in canonical block order and remap every
 * OIR_MODULE-owned instruction reference. new_to_old_ids and
 * new_instruction_block_ids are indexed by new instruction position;
 * old_to_new_ids is indexed by old instruction ID minus one. The three
 * arrays must describe one complete permutation. Input is immutable and
 * may alias output. The completed payload is reopened/validated before OK.
 */
OirStatus oir_module_rewrite_instruction_order(
    uint8_t* output, size_t output_capacity,
    const uint8_t* input, size_t input_length,
    const uint32_t* new_to_old_ids,
    const uint32_t* old_to_new_ids,
    const uint32_t* new_instruction_block_ids,
    uint32_t instruction_count,
    size_t* out_written
);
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
OirStatus oir_module_get_address_space(const OirModuleView*,uint32_t,OirModuleAddressSpace*);
OirStatus oir_module_get_pointer_descriptor(const OirModuleView*,uint32_t,OirModulePointerDescriptor*);
OirStatus oir_module_get_memory_access(const OirModuleView*,uint32_t,OirModuleMemoryAccess*);
OirStatus oir_module_get_function_effect(const OirModuleView*,uint32_t,OirModuleFunctionEffect*);
#ifdef __cplusplus
}
#endif
#endif
