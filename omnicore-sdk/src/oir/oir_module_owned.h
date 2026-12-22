#ifndef OCC_OIR_MODULE_OWNED_H
#define OCC_OIR_MODULE_OWNED_H

#include "oir_module.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Owns a complete mutable copy of every OIR_MODULE table. The strings and
 * runtime-check payload are copied as well; no pointer aliases the source
 * artifact. Call destroy for every successfully initialized instance.
 */
typedef struct OirModuleOwnedInput {
    OirModuleInput input;
    OirModuleType* types;
    OirModuleFunction* functions;
    OirModuleBlock* blocks;
    OirModuleValue* values;
    OirModuleInstruction* instructions;
    OirModuleOperand* operands;
    uint8_t* strings;
    OirModuleFunctionSignature* function_signatures;
    uint32_t* parameter_type_ids;
    OirModuleRuntimeCheckObligation* runtime_check_obligations;
    uint8_t* runtime_check_payload;
    OirModuleBlockParameter* block_parameters;
    OirModuleEdgeArgument* edge_arguments;
    OirModuleAddressSpace* address_spaces;
    OirModulePointerDescriptor* pointer_descriptors;
    OirModuleMemoryAccess* memory_accesses;
    OirModuleFunctionEffect* function_effects;
} OirModuleOwnedInput;

OirStatus oir_module_owned_copy(
    const OirModuleView* source,
    OirModuleOwnedInput* out_owned
);

void oir_module_owned_destroy(OirModuleOwnedInput* owned);

#ifdef __cplusplus
}
#endif
#endif
