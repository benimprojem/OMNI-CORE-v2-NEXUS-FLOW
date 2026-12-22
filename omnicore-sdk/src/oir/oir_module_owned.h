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

/* Append-only mutation helpers used by transactional OIR rewrites. IDs must
 * be the next dense one-based ID. Each successful append refreshes the
 * matching OirModuleInput pointer/count. A failed append leaves the snapshot
 * unchanged. Appending instructions does not rebuild block instruction ranges;
 * the caller must finish canonical block ordering/ranges before serialization.
 * Block-parameter/edge-argument appends require schema >= 5.
 */
OirStatus oir_module_owned_append_value(
    OirModuleOwnedInput* owned, const OirModuleValue* value);
OirStatus oir_module_owned_append_operand(
    OirModuleOwnedInput* owned, const OirModuleOperand* operand);
OirStatus oir_module_owned_append_instruction(
    OirModuleOwnedInput* owned, const OirModuleInstruction* instruction);
OirStatus oir_module_owned_append_block_parameter(
    OirModuleOwnedInput* owned, const OirModuleBlockParameter* parameter);
OirStatus oir_module_owned_append_edge_argument(
    OirModuleOwnedInput* owned, const OirModuleEdgeArgument* argument);

#ifdef __cplusplus
}
#endif
#endif
