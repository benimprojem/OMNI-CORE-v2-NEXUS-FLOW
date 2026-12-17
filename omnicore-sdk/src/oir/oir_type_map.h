#ifndef OMNICORE_OIR_TYPE_MAP_H
#define OMNICORE_OIR_TYPE_MAP_H

#include "oir_module.h"
#include "oir_semantic_ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Map one validated SEMANTIC_AST primitive type to the initial OIR scalar
 * registry. The caller supplies the destination module-local type ID.
 *
 * Supported names include i8..i128, u8..u128, binary f32/f64/f128,
 * decimal d32/d64/d128, char, rune, bool, bit, byte and fixed-width
 * bit/byte representation types. Schema 1.7 flags preserve float family
 * and CHAR/RUNE identity without changing the 12-byte type record layout.
 * Unsupported primitive names (including str, void and any) fail closed.
 */
OirStatus oir_type_map_primitive(
    const OirSemanticType* semantic_type,
    const uint8_t* primitive_name,
    uint32_t primitive_name_length,
    uint32_t module_type_id,
    OirModuleType* out_type
);

#ifdef __cplusplus
}
#endif

#endif
