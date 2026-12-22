#include "oir_lowering.h"
#include "oir_type_map.h"
#include "oir_module_opcode.h"
#include "oir_runtime_check_registry.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define N_PROGRAM 1u
#define N_BLOCK 2u
#define N_VAR_DECL 3u
#define N_FUNCTION 4u
#define N_LITERAL 13u
#define N_IDENTIFIER 14u
#define N_BINARY 15u
#define N_CAST 22u
#define N_ASSIGNMENT 18u
#define N_IF 24u
#define N_RETURN 26u
#define T_NUMBER 4u
#define T_TRUE 7u
#define T_FALSE 8u
#define T_RET 9u
#define T_PLUS 96u
#define T_MINUS 97u
#define T_STAR 98u
#define T_SLASH 99u
#define T_EQ 109u
#define T_NEQ 110u
#define T_GT 111u
#define T_LT 112u
#define T_GTE 113u
#define T_LTE 114u
#define T_ASSIGN 102u
#define T_BIT_AND 118u
#define T_BIT_OR 119u
#define T_BIT_XOR 120u
#define T_BIT_SHL 165u
#define T_BIT_SHR 166u

static uint16_t u16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t u64(const uint8_t* p) {
    return (uint64_t)u32(p) | ((uint64_t)u32(p + 4) << 32);
}
static OirStatus node(const OirAstNodeTableView* a, uint32_t id, OirAstNodeRecord* n) {
    if (!id || id > a->node_count) return OIR_STATUS_INVALID_SECTION;
    return oir_ast_node_table_get(a, id - 1u, n);
}
static OirStatus field(const OirAstNodeTableView* a, uint32_t id, uint16_t fid,
    uint8_t kind, OirAstTlvField* f) {
    if (!id || id > a->node_count ||
        oir_ast_node_table_get_field(a, id - 1u, fid, f) != OIR_STATUS_OK ||
        f->value_type != kind) return OIR_STATUS_INVALID_SECTION;
    return OIR_STATUS_OK;
}
static OirStatus ref(const OirAstNodeTableView* a, uint32_t id, uint16_t fid, uint32_t* out) {
    OirAstTlvField f;
    OirStatus s = field(a, id, fid, OIR_AST_VALUE_NODE_REF, &f);
    if (s == OIR_STATUS_OK) *out = u32(f.value);
    return s;
}
static OirStatus token(const OirAstNodeTableView* a, uint32_t id, uint16_t fid, uint16_t* out) {
    OirAstTlvField f;
    OirStatus s = field(a, id, fid, OIR_AST_VALUE_TOKEN_ID, &f);
    if (s != OIR_STATUS_OK || f.value_length != 2u) return OIR_STATUS_INVALID_SECTION;
    *out = u16(f.value);
    return OIR_STATUS_OK;
}
static OirStatus string_ref(const OirAstNodeTableView* a, uint32_t id, uint16_t fid,
    const uint8_t** bytes, uint32_t* length) {
    OirAstTlvField f;
    OirStatus s = field(a, id, fid, OIR_AST_VALUE_STRING_REF, &f);
    if (s != OIR_STATUS_OK) return s;
    *length = u32(f.value + 4);
    return oir_ast_node_table_get_string(a, u32(f.value), *length, bytes);
}
static OirStatus annotation_get(const OirSemanticAstArtifactView* a,
    uint32_t node_id, OirSemanticAnnotation* out) {
    uint32_t lo = 0u, hi = a->annotations.record_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirSemanticAnnotation x;
        OirStatus s = oir_semantic_annotations_get(&a->annotations, mid, &x);
        if (s != OIR_STATUS_OK) return s;
        if (x.node_id < node_id) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= a->annotations.record_count ||
        oir_semantic_annotations_get(&a->annotations, lo, out) != OIR_STATUS_OK ||
        out->node_id != node_id) return OIR_STATUS_INVALID_SECTION;
    return OIR_STATUS_OK;
}
static OirStatus annotation_type(const OirSemanticAstArtifactView* a, uint32_t node_id,
    OirSemanticType* out, const uint8_t** name) {
    OirSemanticAnnotation x;
    uint32_t i;
    OirStatus s = annotation_get(a, node_id, &x);
    if (s != OIR_STATUS_OK || !x.resolved_type_id) return OIR_STATUS_INVALID_SECTION;
    for (i = 0u; i < a->types.record_count; ++i) {
        OirSemanticType t;
        const uint8_t* n = NULL;
        s = oir_semantic_types_get(&a->types, i, &t, &n);
        if (s != OIR_STATUS_OK) return s;
        if (t.type_id == x.resolved_type_id) {
            *out = t; *name = n;
            return OIR_STATUS_OK;
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}

typedef struct ExprState {
    const OirSemanticAstArtifactView* artifact;
    OirLoweringWorkspace* ws;
    uint32_t values, instructions, operands;
    uint32_t local_count;
    uint32_t current_block_id;
    uint32_t block_count;
    uint32_t bool_type_id;
    uint32_t function_return_type_id;
    uint32_t module_type_count;
} ExprState;

static OirStatus module_type_for_semantic_id(
    const ExprState* st, uint32_t semantic_type_id, uint32_t* out_module_type_id
) {
    if (!st || !out_module_type_id || semantic_type_id == 0u ||
        semantic_type_id >= st->ws->semantic_type_map_capacity ||
        !st->ws->semantic_type_to_module_type_ids)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_module_type_id = st->ws->semantic_type_to_module_type_ids[semantic_type_id];
    return *out_module_type_id != 0u ? OIR_STATUS_OK : OIR_STATUS_INVALID_SECTION;
}

static OirStatus module_type_for_node(
    ExprState* st, uint32_t node_id, uint32_t* out_module_type_id
) {
    OirSemanticAnnotation annotation;
    OirSemanticType type;
    const uint8_t* name = NULL;
    OirStatus status;
    if (!st || !out_module_type_id ||
        (status = annotation_get(st->artifact,node_id,&annotation)) != OIR_STATUS_OK ||
        !annotation.resolved_type_id ||
        (status = annotation_type(st->artifact,node_id,&type,&name)) != OIR_STATUS_OK ||
        !name || type.kind != OIR_SEMANTIC_TYPE_PRIMITIVE)
        return OIR_STATUS_INVALID_SECTION;
    return module_type_for_semantic_id(st,annotation.resolved_type_id,out_module_type_id);
}

static OirStatus check_type(ExprState* st, uint32_t id) {
    uint32_t module_type_id = 0u;
    return module_type_for_node(st,id,&module_type_id);
}

static OirStatus ensure_bool_type(ExprState* st, uint32_t node_id) {
    OirSemanticType type;
    const uint8_t* name = NULL;
    OirSemanticAnnotation annotation;
    OirStatus status;
    if (!st || !node_id) return OIR_STATUS_INVALID_ARGUMENT;
    if (st->bool_type_id != 0u) return OIR_STATUS_OK;
    status = annotation_type(st->artifact,node_id,&type,&name);
    if (status != OIR_STATUS_OK || !name ||
        type.kind != OIR_SEMANTIC_TYPE_PRIMITIVE ||
        type.name_length != 4u || memcmp(name,"bool",4u)!=0 ||
        annotation_get(st->artifact,node_id,&annotation)!=OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    status = module_type_for_semantic_id(st,annotation.resolved_type_id,
        &st->bool_type_id);
    return status;
}

static OirStatus begin_block(ExprState* st, uint32_t block_id) {
    OirModuleBlock* block;
    if (!st || block_id == 0u || block_id > st->ws->block_capacity)
        return OIR_STATUS_BUFFER_TOO_SMALL;
    block = &st->ws->blocks[block_id - 1u];
    memset(block, 0, sizeof(*block));
    block->id = block_id;
    block->function_id = 1u;
    block->first_instruction = st->instructions;
    st->current_block_id = block_id;
    if (block_id > st->block_count) st->block_count = block_id;
    return OIR_STATUS_OK;
}

static OirStatus finish_block(ExprState* st, uint32_t block_id) {
    OirModuleBlock* block;
    if (!st || block_id == 0u || block_id > st->block_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    block = &st->ws->blocks[block_id - 1u];
    if (st->instructions < block->first_instruction)
        return OIR_STATUS_INVALID_SECTION;
    block->instruction_count = st->instructions - block->first_instruction;
    return block->instruction_count ? OIR_STATUS_OK : OIR_STATUS_INVALID_SECTION;
}
static OirStatus alloc_inst(ExprState* st, uint32_t operands,
    uint32_t ast_node_id, uint32_t* id, uint32_t* first) {
    if (st->instructions >= st->ws->instruction_capacity ||
        st->operands > st->ws->operand_capacity ||
        operands > st->ws->operand_capacity - st->operands)
        return OIR_STATUS_BUFFER_TOO_SMALL;
    if (st->ws->instruction_ast_node_ids &&
        (st->ws->instruction_origin_capacity <= st->instructions ||
         ast_node_id == 0u))
        return OIR_STATUS_BUFFER_TOO_SMALL;
    *id = ++st->instructions;
    if (st->ws->instruction_ast_node_ids)
        st->ws->instruction_ast_node_ids[*id - 1u] = ast_node_id;
    *first = st->operands;
    st->operands += operands;
    return OIR_STATUS_OK;
}

static OirStatus find_semantic_conversion(
    const OirSemanticAstArtifactView* artifact, uint32_t node_id,
    uint32_t operand_ordinal, uint32_t* out_index,
    OirSemanticConversion* out_conversion, int* out_found
) {
    uint32_t lo=0u, hi;
    if (!artifact || !out_index || !out_conversion || !out_found)
        return OIR_STATUS_INVALID_ARGUMENT;
    hi=artifact->conversions.record_count;
    *out_found=0; *out_index=0u;
    while(lo<hi) {
        uint32_t mid=lo+(hi-lo)/2u;
        OirSemanticConversion conversion;
        OirStatus status=oir_semantic_conversions_get(&artifact->conversions,mid,&conversion);
        if(status!=OIR_STATUS_OK) return status;
        if(conversion.node_id<node_id ||
           (conversion.node_id==node_id&&conversion.operand_ordinal<operand_ordinal))
            lo=mid+1u;
        else
            hi=mid;
    }
    if(lo>=artifact->conversions.record_count) return OIR_STATUS_OK;
    if(oir_semantic_conversions_get(&artifact->conversions,lo,out_conversion)!=OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if(out_conversion->node_id==node_id&&
       out_conversion->operand_ordinal==operand_ordinal) {
        *out_index=lo; *out_found=1;
    }
    return OIR_STATUS_OK;
}

static OirStatus find_semantic_runtime_check(
    const OirSemanticAstArtifactView* artifact, uint32_t node_id,
    uint32_t operand_ordinal, OirSemanticRuntimeCheck* out_check,
    int* out_found
) {
    uint32_t lo = 0u, hi;
    if (!artifact || !out_check || !out_found)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_found = 0;
    memset(out_check, 0, sizeof(*out_check));
    if (!artifact->has_runtime_checks) return OIR_STATUS_OK;
    hi = artifact->runtime_checks.record_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirSemanticRuntimeCheck check;
        OirStatus status = oir_semantic_runtime_checks_get(
            &artifact->runtime_checks, mid, &check);
        if (status != OIR_STATUS_OK) return status;
        if (check.node_id < node_id ||
            (check.node_id == node_id && check.operand_ordinal < operand_ordinal))
            lo = mid + 1u;
        else
            hi = mid;
    }
    if (lo >= artifact->runtime_checks.record_count) return OIR_STATUS_OK;
    if (oir_semantic_runtime_checks_get(
            &artifact->runtime_checks, lo, out_check) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (out_check->node_id == node_id &&
        out_check->operand_ordinal == operand_ordinal)
        *out_found = 1;
    return OIR_STATUS_OK;
}

static int is_integer_storage_type(const OirModuleType* type) {
    return type && (type->kind == OIR_MODULE_TYPE_INTEGER ||
                    type->kind == OIR_MODULE_TYPE_BYTE);
}

static OirStatus apply_semantic_conversion(
    ExprState* st, uint32_t node_id, uint32_t operand_ordinal,
    uint32_t* inout_value_id
) {
    OirSemanticConversion conversion;
    OirSemanticRuntimeCheck runtime_check;
    OirConversionMapRecord* mapping;
    OirModuleType source_type, destination_type;
    uint32_t conversion_index = 0u, source_module_type_id, destination_module_type_id;
    uint32_t source_value_id, result_value_id, cast_instruction_id = 0u;
    uint32_t check_instruction_id = 0u, branch_instruction_id = 0u;
    uint32_t trap_instruction_id = 0u, check_result_value_id = 0u;
    uint32_t success_block_id = 0u, failure_block_id = 0u;
    int found = 0, has_runtime_check = 0;
    int source_scalar = 0, destination_scalar = 0;
    OirStatus status;

    if (!st || !inout_value_id || !*inout_value_id || *inout_value_id > st->values)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (!st->artifact->has_conversions ||
        st->artifact->conversions.record_count == 0u)
        return OIR_STATUS_OK;
    status = find_semantic_conversion(st->artifact, node_id, operand_ordinal,
        &conversion_index, &conversion, &found);
    if (status != OIR_STATUS_OK || !found) return status;
    status = find_semantic_runtime_check(st->artifact, node_id, operand_ordinal,
        &runtime_check, &has_runtime_check);
    if (status != OIR_STATUS_OK) return status;
    if (!st->ws->conversion_map_records ||
        conversion_index >= st->ws->conversion_map_capacity ||
        st->ws->conversion_map_records[conversion_index].source_value_id != 0u)
        return OIR_STATUS_BUFFER_TOO_SMALL;

    source_value_id = *inout_value_id;
    if (conversion.source_type_id == 0u ||
        conversion.source_type_id >= st->ws->semantic_type_map_capacity ||
        conversion.destination_type_id == 0u ||
        conversion.destination_type_id >= st->ws->semantic_type_map_capacity)
        return OIR_STATUS_INVALID_SECTION;
    source_module_type_id =
        st->ws->semantic_type_to_module_type_ids[conversion.source_type_id];
    destination_module_type_id =
        st->ws->semantic_type_to_module_type_ids[conversion.destination_type_id];
    if (!source_module_type_id || !destination_module_type_id ||
        source_module_type_id > st->module_type_count ||
        destination_module_type_id > st->module_type_count ||
        st->ws->values[source_value_id - 1u].type_id != source_module_type_id)
        return OIR_STATUS_INVALID_SECTION;

    source_type = st->ws->types[source_module_type_id - 1u];
    destination_type = st->ws->types[destination_module_type_id - 1u];
    {
        uint32_t scalar_flags = OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE;
        source_scalar = (source_type.flags & scalar_flags) != 0u;
        destination_scalar = (destination_type.flags & scalar_flags) != 0u;
        if (source_type.kind == OIR_MODULE_TYPE_FLOAT &&
            destination_type.kind == OIR_MODULE_TYPE_FLOAT &&
            (source_type.flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)) !=
            (destination_type.flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL))
            )
            return OIR_STATUS_INVALID_SECTION;

        if (has_runtime_check) {
            if (runtime_check.kind != OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE ||
                runtime_check.node_id != node_id ||
                runtime_check.operand_ordinal != operand_ordinal ||
                runtime_check.source_type_id != conversion.source_type_id ||
                runtime_check.constraint_type_id != conversion.destination_type_id ||
                (conversion.kind != OIR_SEMANTIC_CONVERSION_NARROWING &&
                 conversion.kind != OIR_SEMANTIC_CONVERSION_SIGNEDNESS &&
                 conversion.kind != OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST) ||
                conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT ||
                !destination_scalar ||
                !is_integer_storage_type(&source_type) ||
                !is_integer_storage_type(&destination_type) ||
                !st->bool_type_id ||
                !st->ws->runtime_check_obligations ||
                st->ws->runtime_check_obligation_count >=
                    st->ws->runtime_check_obligation_capacity)
                return OIR_STATUS_INVALID_SECTION;
        } else if (source_scalar || destination_scalar) {
            if (conversion.kind == OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST ||
                conversion.kind == OIR_SEMANTIC_CONVERSION_NARROWING) {
                if (conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT ||
                    !is_integer_storage_type(&source_type) ||
                    !is_integer_storage_type(&destination_type))
                    return OIR_STATUS_INVALID_SECTION;
            } else if (conversion.kind != OIR_SEMANTIC_CONVERSION_IDENTITY &&
                       conversion.kind != OIR_SEMANTIC_CONVERSION_WIDENING &&
                       conversion.kind != OIR_SEMANTIC_CONVERSION_SIGNEDNESS &&
                       conversion.kind != OIR_SEMANTIC_CONVERSION_HARD_TYPE) {
                return OIR_STATUS_INVALID_SECTION;
            }
        }
    }

    mapping = &st->ws->conversion_map_records[conversion_index];
    memset(mapping, 0, sizeof(*mapping));
    mapping->node_id = node_id;
    mapping->operand_ordinal = operand_ordinal;
    mapping->source_value_id = source_value_id;
    mapping->source_semantic_type_id = conversion.source_type_id;
    mapping->destination_semantic_type_id = conversion.destination_type_id;
    mapping->source_module_type_id = source_module_type_id;
    mapping->destination_module_type_id = destination_module_type_id;
    mapping->conversion_kind = conversion.kind;
    mapping->flags = conversion.flags;

    if (conversion.kind == OIR_SEMANTIC_CONVERSION_IDENTITY) {
        if (has_runtime_check ||
            source_module_type_id != destination_module_type_id ||
            conversion.source_type_id != conversion.destination_type_id)
            return OIR_STATUS_INVALID_SECTION;
        result_value_id = source_value_id;
    } else {
        if (st->values >= st->ws->value_capacity ||
            !st->ws->instructions ||
            (conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_IMPLICIT &&
             conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT))
            return OIR_STATUS_INVALID_SECTION;
        if (conversion.kind == OIR_SEMANTIC_CONVERSION_WIDENING) {
            if (source_type.kind != destination_type.kind ||
                destination_type.bit_width <= source_type.bit_width ||
                (source_type.kind == OIR_MODULE_TYPE_INTEGER &&
                 ((source_type.flags ^ destination_type.flags) &
                    OIR_MODULE_TYPE_FLAG_SIGNED) != 0u))
                return OIR_STATUS_INVALID_SECTION;
        } else if (conversion.kind == OIR_SEMANTIC_CONVERSION_NARROWING) {
            if ((has_runtime_check &&
                 (!destination_scalar ||
                  conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT)) ||
                conversion.flags == OIR_SEMANTIC_CONVERSION_FLAG_IMPLICIT ||
                source_type.kind != destination_type.kind ||
                destination_type.bit_width >= source_type.bit_width ||
                (source_type.kind == OIR_MODULE_TYPE_INTEGER &&
                 ((source_type.flags ^ destination_type.flags) &
                    OIR_MODULE_TYPE_FLAG_SIGNED) != 0u))
                return OIR_STATUS_INVALID_SECTION;
        } else if (conversion.kind == OIR_SEMANTIC_CONVERSION_SIGNEDNESS) {
            if ((has_runtime_check &&
                 (!destination_scalar ||
                  conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT)) ||
                source_type.kind != OIR_MODULE_TYPE_INTEGER ||
                destination_type.kind != OIR_MODULE_TYPE_INTEGER ||
                ((!source_scalar && !destination_scalar) &&
                 source_type.bit_width != destination_type.bit_width) ||
                ((source_type.flags ^ destination_type.flags) &
                    OIR_MODULE_TYPE_FLAG_SIGNED) == 0u)
                return OIR_STATUS_INVALID_SECTION;
        } else if (conversion.kind == OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST) {
            int scalar_conversion =
                ((source_type.flags | destination_type.flags) &
                    (OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u;
            if (conversion.flags != OIR_SEMANTIC_CONVERSION_FLAG_EXPLICIT ||
                (scalar_conversion
                    ? (!is_integer_storage_type(&source_type) ||
                       !is_integer_storage_type(&destination_type))
                    : ((source_type.kind != OIR_MODULE_TYPE_INTEGER &&
                        source_type.kind != OIR_MODULE_TYPE_FLOAT) ||
                       (destination_type.kind != OIR_MODULE_TYPE_INTEGER &&
                        destination_type.kind != OIR_MODULE_TYPE_FLOAT))))
                return OIR_STATUS_INVALID_SECTION;
        } else if (conversion.kind == OIR_SEMANTIC_CONVERSION_HARD_TYPE) {
            uint32_t hard_mask = OIR_MODULE_TYPE_FLAG_HARD;
            if (has_runtime_check ||
                source_type.kind != destination_type.kind ||
                source_type.bit_width != destination_type.bit_width ||
                (source_type.flags & ~hard_mask) !=
                    (destination_type.flags & ~hard_mask) ||
                ((source_type.flags ^ destination_type.flags) & hard_mask) == 0u)
                return OIR_STATUS_INVALID_SECTION;
        } else {
            return OIR_STATUS_INVALID_SECTION;
        }

        if (has_runtime_check) {
            uint32_t iid = 0u, first = 0u;
            if (st->ws->block_capacity < 2u ||
                st->block_count > st->ws->block_capacity - 2u ||
                st->ws->value_capacity < 2u ||
                st->values > st->ws->value_capacity - 2u)
                return OIR_STATUS_BUFFER_TOO_SMALL;
            failure_block_id = ++st->block_count;
            success_block_id = ++st->block_count;

            if ((status = alloc_inst(st, 3u, node_id, &iid, &first)) != OIR_STATUS_OK)
                return status;
            check_instruction_id = iid;
            check_result_value_id = ++st->values;
            memset(&st->ws->instructions[iid - 1u], 0,
                sizeof(st->ws->instructions[0]));
            st->ws->instructions[iid - 1u].id = iid;
            st->ws->instructions[iid - 1u].block_id = st->current_block_id;
            st->ws->instructions[iid - 1u].opcode_id = OIR_OP_CHECK;
            st->ws->instructions[iid - 1u].result_value_id = check_result_value_id;
            st->ws->instructions[iid - 1u].first_operand = first;
            st->ws->instructions[iid - 1u].operand_count = 3u;
            st->ws->operands[first].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
            st->ws->operands[first].immediate = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
            st->ws->operands[first + 1u].kind = OIR_OPERAND_VALUE;
            st->ws->operands[first + 1u].reference_id = source_value_id;
            st->ws->operands[first + 2u].kind = OIR_OPERAND_TYPE;
            st->ws->operands[first + 2u].reference_id = destination_module_type_id;
            st->ws->values[check_result_value_id - 1u].id = check_result_value_id;
            st->ws->values[check_result_value_id - 1u].type_id = st->bool_type_id;
            st->ws->values[check_result_value_id - 1u].defining_instruction_id = iid;
            st->ws->values[check_result_value_id - 1u].flags = 0u;

            if ((status = alloc_inst(st, 3u, node_id, &iid, &first)) != OIR_STATUS_OK)
                return status;
            branch_instruction_id = iid;
            memset(&st->ws->instructions[iid - 1u], 0,
                sizeof(st->ws->instructions[0]));
            st->ws->instructions[iid - 1u].id = iid;
            st->ws->instructions[iid - 1u].block_id = st->current_block_id;
            st->ws->instructions[iid - 1u].opcode_id = OIR_OP_COND_BRANCH;
            st->ws->instructions[iid - 1u].first_operand = first;
            st->ws->instructions[iid - 1u].operand_count = 3u;
            st->ws->operands[first].kind = OIR_OPERAND_VALUE;
            st->ws->operands[first].reference_id = check_result_value_id;
            st->ws->operands[first + 1u].kind = OIR_OPERAND_BLOCK;
            st->ws->operands[first + 1u].reference_id = success_block_id;
            st->ws->operands[first + 2u].kind = OIR_OPERAND_BLOCK;
            st->ws->operands[first + 2u].reference_id = failure_block_id;
            if ((status = finish_block(st, st->current_block_id)) != OIR_STATUS_OK)
                return status;

            if ((status = begin_block(st, failure_block_id)) != OIR_STATUS_OK ||
                (status = alloc_inst(st, 3u, node_id, &iid, &first)) != OIR_STATUS_OK)
                return status;
            trap_instruction_id = iid;
            memset(&st->ws->instructions[iid - 1u], 0,
                sizeof(st->ws->instructions[0]));
            st->ws->instructions[iid - 1u].id = iid;
            st->ws->instructions[iid - 1u].block_id = failure_block_id;
            st->ws->instructions[iid - 1u].opcode_id = OIR_OP_TRAP;
            st->ws->instructions[iid - 1u].first_operand = first;
            st->ws->instructions[iid - 1u].operand_count = 3u;
            st->ws->operands[first].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
            st->ws->operands[first].immediate = OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE;
            st->ws->operands[first + 1u].kind = OIR_OPERAND_INTEGER_IMMEDIATE;
            st->ws->operands[first + 1u].immediate = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
            st->ws->operands[first + 2u].kind = OIR_OPERAND_VALUE;
            st->ws->operands[first + 2u].reference_id = source_value_id;
            if ((status = finish_block(st, failure_block_id)) != OIR_STATUS_OK)
                return status;

            if ((status = begin_block(st, success_block_id)) != OIR_STATUS_OK)
                return status;
        } else {
            success_block_id = st->current_block_id;
        }

        {
            uint32_t iid = 0u, first = 0u;
            if ((status = alloc_inst(st, 2u, node_id, &iid, &first)) != OIR_STATUS_OK)
                return status;
            result_value_id = ++st->values;
            memset(&st->ws->instructions[iid - 1u], 0,
                sizeof(st->ws->instructions[0]));
            st->ws->instructions[iid - 1u].id = iid;
            st->ws->instructions[iid - 1u].block_id = st->current_block_id;
            st->ws->instructions[iid - 1u].opcode_id = OIR_OP_CAST;
            st->ws->instructions[iid - 1u].result_value_id = result_value_id;
            st->ws->instructions[iid - 1u].first_operand = first;
            st->ws->instructions[iid - 1u].operand_count = 2u;
            st->ws->operands[first].kind = OIR_OPERAND_VALUE;
            st->ws->operands[first].reference_id = source_value_id;
            st->ws->operands[first + 1u].kind = OIR_OPERAND_TYPE;
            st->ws->operands[first + 1u].reference_id = destination_module_type_id;
            st->ws->values[result_value_id - 1u].id = result_value_id;
            st->ws->values[result_value_id - 1u].type_id = destination_module_type_id;
            st->ws->values[result_value_id - 1u].defining_instruction_id = iid;
            st->ws->values[result_value_id - 1u].flags = 0u;
            cast_instruction_id = iid;
        }

        if (has_runtime_check) {
            OirModuleRuntimeCheckObligation* obligation =
                &st->ws->runtime_check_obligations[
                    st->ws->runtime_check_obligation_count];
            memset(obligation, 0, sizeof(*obligation));
            obligation->obligation_id =
                st->ws->runtime_check_obligation_count + 1u;
            obligation->check_kind_id = OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
            obligation->flags = OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED;
            obligation->source_node_id = node_id;
            obligation->subject_instruction_id = cast_instruction_id;
            obligation->subject_operand_ordinal = 0u;
            obligation->checked_value_id = source_value_id;
            obligation->constraint_type_id = destination_module_type_id;
            obligation->check_instruction_id = check_instruction_id;
            obligation->branch_instruction_id = branch_instruction_id;
            obligation->trap_instruction_id = trap_instruction_id;
            ++st->ws->runtime_check_obligation_count;
        }
    }
    mapping->result_value_id = result_value_id;
    mapping->cast_instruction_id = cast_instruction_id;
    ++st->ws->conversion_map_count;
    *inout_value_id = result_value_id;
    return OIR_STATUS_OK;
}

static OirStatus lower_expr(ExprState*, uint32_t, uint32_t*, uint32_t);

static OirStatus lower_identifier(ExprState* st, uint32_t node_id, uint32_t* out) {
    OirSemanticAnnotation a;
    uint32_t i, expected_type_id = 0u;
    OirStatus s = annotation_get(st->artifact, node_id, &a);
    if (s != OIR_STATUS_OK || !a.resolved_symbol_id ||
        (s = module_type_for_node(st,node_id,&expected_type_id)) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    for (i = 0u; i < st->local_count; ++i) {
        if (st->ws->locals[i].symbol_id == a.resolved_symbol_id) {
            uint32_t value_id = st->ws->locals[i].value_id;
            if (!value_id || value_id > st->values ||
                st->ws->values[value_id - 1u].type_id != expected_type_id)
                return OIR_STATUS_INVALID_SECTION;
            *out = value_id;
            return OIR_STATUS_OK;
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}

static OirStatus semantic_type_by_id(
    const OirSemanticAstArtifactView* artifact, uint32_t type_id,
    OirSemanticType* out_type, const uint8_t** out_name
) {
    uint32_t i;
    if (!artifact || !type_id || !out_type) return OIR_STATUS_INVALID_ARGUMENT;
    if (out_name) *out_name = NULL;
    for (i = 0u; i < artifact->types.record_count; ++i) {
        OirSemanticType type;
        const uint8_t* name = NULL;
        OirStatus status = oir_semantic_types_get(&artifact->types,i,&type,&name);
        if (status != OIR_STATUS_OK) return status;
        if (type.type_id == type_id) {
            *out_type = type;
            if (out_name) *out_name = name;
            return OIR_STATUS_OK;
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}

static OirStatus symbol_matches_declaration(const OirSemanticAstArtifactView* a,
    uint32_t symbol_id, uint32_t declaration_node_id, uint32_t type_id) {
    uint32_t i;
    for (i = 0u; i < a->symbols.record_count; ++i) {
        OirSemanticSymbol symbol;
        OirStatus s = oir_semantic_symbols_get(&a->symbols, i, &symbol, NULL);
        if (s != OIR_STATUS_OK) return s;
        if (symbol.symbol_id == symbol_id) {
            return symbol.kind == OIR_SEMANTIC_SYMBOL_VARIABLE &&
                symbol.declaration_node_id == declaration_node_id &&
                symbol.type_id == type_id ? OIR_STATUS_OK : OIR_STATUS_INVALID_SECTION;
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}

static OirStatus lower_assignment_statement(ExprState* st, uint32_t node_id) {
    OirAstNodeRecord n, lhs;
    OirSemanticAnnotation left_annotation;
    OirSemanticSymbol symbol;
    uint32_t left_id = 0u, right_id = 0u, i, local_index = UINT32_MAX;
    uint32_t target_module_type_id = 0u;
    uint16_t op = 0u;
    OirStatus s;

    if ((s=node(&st->artifact->ast,node_id,&n))!=OIR_STATUS_OK ||
        n.node_kind_id!=N_ASSIGNMENT ||
        (s=token(&st->artifact->ast,node_id,1u,&op))!=OIR_STATUS_OK ||
        op!=T_ASSIGN ||
        (s=ref(&st->artifact->ast,node_id,2u,&left_id))!=OIR_STATUS_OK ||
        !left_id ||
        (s=ref(&st->artifact->ast,node_id,3u,&right_id))!=OIR_STATUS_OK ||
        !right_id ||
        (s=node(&st->artifact->ast,left_id,&lhs))!=OIR_STATUS_OK ||
        lhs.node_kind_id!=N_IDENTIFIER ||
        (s=annotation_get(st->artifact,left_id,&left_annotation))!=OIR_STATUS_OK ||
        !left_annotation.resolved_symbol_id ||
        (s=check_type(st,left_id))!=OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;

    for (i=0u;i<st->artifact->symbols.record_count;i++) {
        if (oir_semantic_symbols_get(&st->artifact->symbols,i,&symbol,NULL)!=OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (symbol.symbol_id==left_annotation.resolved_symbol_id) break;
    }
    if (i>=st->artifact->symbols.record_count ||
        symbol.kind!=OIR_SEMANTIC_SYMBOL_VARIABLE ||
        symbol.type_id!=left_annotation.resolved_type_id)
        return OIR_STATUS_INVALID_SECTION;

    {
        OirSemanticType symbol_type;
        if (semantic_type_by_id(st->artifact,symbol.type_id,&symbol_type,NULL)!=OIR_STATUS_OK ||
            (symbol_type.flags&OIR_SEMANTIC_TYPE_FLAG_CONST)!=0u ||
            symbol_type.kind!=OIR_SEMANTIC_TYPE_PRIMITIVE ||
            module_type_for_semantic_id(st,symbol.type_id,&target_module_type_id)!=OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
    }

    for (i=0u;i<st->local_count;i++) {
        if (st->ws->locals[i].symbol_id==symbol.symbol_id) {
            local_index=i;
            break;
        }
    }
    if (local_index==UINT32_MAX) return OIR_STATUS_INVALID_SECTION;

    {
        uint32_t new_value_id=0u;
        if ((s=lower_expr(st,right_id,&new_value_id,0u))!=OIR_STATUS_OK ||
            (s=apply_semantic_conversion(st,node_id,0u,&new_value_id))!=OIR_STATUS_OK)
            return s;
        if (!new_value_id || new_value_id > st->values ||
            st->ws->values[new_value_id-1u].type_id != target_module_type_id)
            return OIR_STATUS_INVALID_SECTION;
        st->ws->locals[local_index].value_id=new_value_id;
    }
    return OIR_STATUS_OK;
}

static OirStatus lower_literal(ExprState* st, const OirAstNodeRecord* n, uint32_t* out) {
    OirAstTlvField f;
    uint16_t tok, opcode;
    uint32_t kind, iid, first, vid, operand_kind, result_type_id = 0u;
    uint64_t imm;
    OirModuleType* ty;
    OirStatus s;
    if ((s = token(&st->artifact->ast, n->node_id, 1u, &tok)) != OIR_STATUS_OK ||
        (s = field(&st->artifact->ast, n->node_id, 2u, OIR_AST_VALUE_U32, &f)) != OIR_STATUS_OK)
        return s;
    kind = u32(f.value);
    if (kind == 4u && (tok == T_TRUE || tok == T_FALSE)) {
        if ((s = ensure_bool_type(st, n->node_id)) != OIR_STATUS_OK) return s;
        result_type_id = st->bool_type_id;
        ty = &st->ws->types[result_type_id - 1u];
        imm = tok == T_TRUE ? 1u : 0u;
        opcode = OIR_OP_CONST_BOOL;
        operand_kind = OIR_OPERAND_INTEGER_IMMEDIATE;
    } else {
        if ((s = module_type_for_node(st,n->node_id,&result_type_id)) != OIR_STATUS_OK) return s;
        ty = &st->ws->types[result_type_id - 1u];
        if (kind == 0u && tok == T_NUMBER && ty->kind == OIR_MODULE_TYPE_INTEGER) {
            s = field(&st->artifact->ast, n->node_id, 3u, OIR_AST_VALUE_I64, &f);
            if (s != OIR_STATUS_OK) return s;
            imm = u64(f.value); opcode = OIR_OP_CONST_INT;
            operand_kind = OIR_OPERAND_INTEGER_IMMEDIATE;
        } else if (kind == 1u && tok == T_NUMBER && ty->kind == OIR_MODULE_TYPE_FLOAT) {
            s = field(&st->artifact->ast, n->node_id, 4u, OIR_AST_VALUE_F64, &f);
            if (s != OIR_STATUS_OK) return s;
            imm = u64(f.value); opcode = OIR_OP_CONST_FLOAT;
            operand_kind = OIR_OPERAND_FLOAT_IMMEDIATE;
        } else {
            return OIR_STATUS_INVALID_SECTION;
        }
    }

    if (st->values >= st->ws->value_capacity) return OIR_STATUS_BUFFER_TOO_SMALL;
    if ((s = alloc_inst(st, 1u, n->node_id, &iid, &first)) != OIR_STATUS_OK) return s;
    vid = ++st->values;
    memset(&st->ws->instructions[iid-1u], 0, sizeof(st->ws->instructions[0]));
    st->ws->instructions[iid-1u].id = iid;
    st->ws->instructions[iid-1u].block_id = st->current_block_id;
    st->ws->instructions[iid-1u].opcode_id = opcode;
    st->ws->instructions[iid-1u].result_value_id = vid;
    st->ws->instructions[iid-1u].first_operand = first;
    st->ws->instructions[iid-1u].operand_count = 1u;
    memset(&st->ws->operands[first], 0, sizeof(st->ws->operands[0]));
    st->ws->operands[first].kind = operand_kind;
    st->ws->operands[first].immediate = imm;
    st->ws->values[vid-1u].id = vid;
    st->ws->values[vid-1u].type_id = result_type_id;
    st->ws->values[vid-1u].defining_instruction_id = iid;
    st->ws->values[vid-1u].flags = 0u;
    *out = vid;
    return OIR_STATUS_OK;
}

static int lowering_type_is_numeric(const OirModuleType* type) {
    if (!type) return 0;
    if (type->kind == OIR_MODULE_TYPE_INTEGER)
        return (type->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
            OIR_MODULE_TYPE_FLAG_RUNE)) == 0u;
    return type->kind == OIR_MODULE_TYPE_FLOAT;
}
static int lowering_type_is_bitwise(const OirModuleType* type) {
    if (!type) return 0;
    return (type->kind == OIR_MODULE_TYPE_INTEGER &&
        (type->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
            OIR_MODULE_TYPE_FLAG_RUNE)) == 0u) ||
        type->kind == OIR_MODULE_TYPE_BIT ||
        type->kind == OIR_MODULE_TYPE_BYTE ||
        type->kind == OIR_MODULE_TYPE_BIT_VECTOR ||
        type->kind == OIR_MODULE_TYPE_BYTE_BLOCK;
}

static OirStatus lower_binary(ExprState* st, const OirAstNodeRecord* n,
    uint32_t* out, uint32_t depth) {
    uint16_t tok, opcode;
    uint32_t lid, rid, lv, rv, iid, first, vid, result_type_id = 0u;
    uint32_t left_type_id, right_type_id;
    OirAstNodeRecord ln, rn;
    OirModuleType* ty;
    OirStatus s;
    int comparison = 0;
    int bitwise = 0;
    int shift = 0;
    if (depth >= OIR_AST_NODE_DEPTH_MAX) return OIR_STATUS_INVALID_SECTION;
    if ((s = token(&st->artifact->ast, n->node_id, 1u, &tok)) != OIR_STATUS_OK)
        return s;

    switch (tok) {
        case T_PLUS: opcode = OIR_OP_ADD; break;
        case T_MINUS: opcode = OIR_OP_SUB; break;
        case T_STAR: opcode = OIR_OP_MUL; break;
        case T_SLASH: opcode = OIR_OP_DIV; break;
        case T_EQ: opcode = OIR_OP_CMP_EQ; comparison = 1; break;
        case T_NEQ: opcode = OIR_OP_CMP_NE; comparison = 1; break;
        case T_LT: opcode = OIR_OP_CMP_LT; comparison = 1; break;
        case T_LTE: opcode = OIR_OP_CMP_LE; comparison = 1; break;
        case T_GT: opcode = OIR_OP_CMP_GT; comparison = 1; break;
        case T_GTE: opcode = OIR_OP_CMP_GE; comparison = 1; break;
        case T_BIT_AND: opcode = OIR_OP_BIT_AND; bitwise = 1; break;
        case T_BIT_OR: opcode = OIR_OP_BIT_OR; bitwise = 1; break;
        case T_BIT_XOR: opcode = OIR_OP_BIT_XOR; bitwise = 1; break;
        case T_BIT_SHL: opcode = OIR_OP_BIT_SHL; shift = 1; break;
        case T_BIT_SHR: opcode = OIR_OP_BIT_SHR; shift = 1; break;
        default: return OIR_STATUS_INVALID_SECTION;
    }

    if (comparison) {
        if ((s = ensure_bool_type(st, n->node_id)) != OIR_STATUS_OK)
            return s;
        result_type_id = st->bool_type_id;
    } else if ((s = module_type_for_node(st,n->node_id,&result_type_id)) != OIR_STATUS_OK) {
        return s;
    }

    if ((s = ref(&st->artifact->ast, n->node_id, 2u, &lid)) != OIR_STATUS_OK || !lid ||
        (s = ref(&st->artifact->ast, n->node_id, 3u, &rid)) != OIR_STATUS_OK || !rid)
        return OIR_STATUS_INVALID_SECTION;
    if ((s = node(&st->artifact->ast, lid, &ln)) != OIR_STATUS_OK || ln.next_node_id ||
        (s = node(&st->artifact->ast, rid, &rn)) != OIR_STATUS_OK || rn.next_node_id)
        return OIR_STATUS_INVALID_SECTION;
    if ((s = lower_expr(st, lid, &lv, depth+1u)) != OIR_STATUS_OK ||
        (s = lower_expr(st, rid, &rv, depth+1u)) != OIR_STATUS_OK) return s;
    if ((s=apply_semantic_conversion(st,n->node_id,0u,&lv))!=OIR_STATUS_OK ||
        (s=apply_semantic_conversion(st,n->node_id,1u,&rv))!=OIR_STATUS_OK)
        return s;
    if (lv == 0u || rv == 0u || lv > st->values || rv > st->values)
        return OIR_STATUS_INVALID_SECTION;
    left_type_id = st->ws->values[lv - 1u].type_id;
    right_type_id = st->ws->values[rv - 1u].type_id;
    if (left_type_id == 0u || right_type_id == 0u ||
        left_type_id > st->module_type_count ||
        right_type_id > st->module_type_count ||
        (!shift && left_type_id != right_type_id))
        return OIR_STATUS_INVALID_SECTION;
    ty = &st->ws->types[left_type_id - 1u];
    if (comparison) {
        if (ty->kind != OIR_MODULE_TYPE_INTEGER &&
            ty->kind != OIR_MODULE_TYPE_FLOAT)
            return OIR_STATUS_INVALID_SECTION;
    } else if (shift) {
        const OirModuleType* shift_count_type=&st->ws->types[right_type_id-1u];
        if (ty->kind != OIR_MODULE_TYPE_INTEGER ||
            (ty->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                OIR_MODULE_TYPE_FLAG_RUNE)) != 0u ||
            shift_count_type->kind != OIR_MODULE_TYPE_INTEGER ||
            (shift_count_type->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                OIR_MODULE_TYPE_FLAG_RUNE)) != 0u ||
            result_type_id != left_type_id)
            return OIR_STATUS_INVALID_SECTION;
    } else if (bitwise) {
        if (!lowering_type_is_bitwise(ty) || result_type_id != left_type_id)
            return OIR_STATUS_INVALID_SECTION;
    } else if (!lowering_type_is_numeric(ty) || result_type_id != left_type_id) {
        return OIR_STATUS_INVALID_SECTION;
    }
    if (st->values >= st->ws->value_capacity) return OIR_STATUS_BUFFER_TOO_SMALL;
    if ((s = alloc_inst(st, 2u, n->node_id, &iid, &first)) != OIR_STATUS_OK) return s;
    vid = ++st->values;
    memset(&st->ws->instructions[iid-1u], 0, sizeof(st->ws->instructions[0]));
    st->ws->instructions[iid-1u].id = iid;
    st->ws->instructions[iid-1u].block_id = st->current_block_id;
    st->ws->instructions[iid-1u].opcode_id = opcode;
    st->ws->instructions[iid-1u].result_value_id = vid;
    st->ws->instructions[iid-1u].first_operand = first;
    st->ws->instructions[iid-1u].operand_count = 2u;
    memset(&st->ws->operands[first], 0, 2u*sizeof(st->ws->operands[0]));
    st->ws->operands[first].kind = OIR_OPERAND_VALUE;
    st->ws->operands[first].reference_id = lv;
    st->ws->operands[first+1u].kind = OIR_OPERAND_VALUE;
    st->ws->operands[first+1u].reference_id = rv;
    st->ws->values[vid-1u].id = vid;
    st->ws->values[vid-1u].type_id = result_type_id;
    st->ws->values[vid-1u].defining_instruction_id = iid;
    st->ws->values[vid-1u].flags = 0u;
    *out = vid;
    return OIR_STATUS_OK;
}

static OirStatus lower_cast(ExprState* st,const OirAstNodeRecord* cast_node,
    uint32_t* out,uint32_t depth) {
    uint32_t expression_node=0u,value_id=0u,target_type_node=0u,destination_type_id=0u;
    OirStatus status;
    if(depth>=OIR_AST_NODE_DEPTH_MAX||
       ref(&st->artifact->ast,cast_node->node_id,1u,&expression_node)!=OIR_STATUS_OK||
       !expression_node||
       ref(&st->artifact->ast,cast_node->node_id,2u,&target_type_node)!=OIR_STATUS_OK||
       !target_type_node)
        return OIR_STATUS_INVALID_SECTION;
    if((status=lower_expr(st,expression_node,&value_id,depth+1u))!=OIR_STATUS_OK)
        return status;
    if((status=apply_semantic_conversion(st,cast_node->node_id,0u,&value_id))!=OIR_STATUS_OK||
       (status=module_type_for_node(st,cast_node->node_id,&destination_type_id))!=OIR_STATUS_OK)
        return status;
    if(!value_id||value_id>st->values||
       st->ws->values[value_id-1u].type_id!=destination_type_id)
        return OIR_STATUS_INVALID_SECTION;
    *out=value_id;
    return OIR_STATUS_OK;
}

static OirStatus lower_expr(ExprState* st, uint32_t id, uint32_t* out, uint32_t depth) {
    OirAstNodeRecord n;
    OirStatus s;
    if (depth > OIR_AST_NODE_DEPTH_MAX) return OIR_STATUS_INVALID_SECTION;
    if ((s = node(&st->artifact->ast, id, &n)) != OIR_STATUS_OK || n.next_node_id)
        return OIR_STATUS_INVALID_SECTION;
    if (n.node_kind_id == N_LITERAL) return lower_literal(st, &n, out);
    if (n.node_kind_id == N_IDENTIFIER) return lower_identifier(st, id, out);
    if (n.node_kind_id == N_BINARY) return lower_binary(st, &n, out, depth);
    if (n.node_kind_id == N_CAST) return lower_cast(st,&n,out,depth);
    return OIR_STATUS_INVALID_SECTION;
}


static OirStatus lower_variable_declaration(ExprState* st, uint32_t node_id) {
    OirAstNodeRecord declaration;
    OirSemanticAnnotation annotation;
    uint32_t initializer_id = 0u, value_id = 0u, module_type_id = 0u;
    OirStatus status;
    if (!st || !st->ws->locals ||
        st->local_count >= st->ws->local_capacity ||
        (status = node(&st->artifact->ast, node_id, &declaration)) != OIR_STATUS_OK ||
        declaration.node_kind_id != N_VAR_DECL ||
        (status = ref(&st->artifact->ast, node_id, 7u, &initializer_id)) != OIR_STATUS_OK ||
        !initializer_id ||
        (status = annotation_get(st->artifact, node_id, &annotation)) != OIR_STATUS_OK ||
        !annotation.resolved_symbol_id || !annotation.resolved_type_id ||
        (status = check_type(st, node_id)) != OIR_STATUS_OK ||
        (status = symbol_matches_declaration(st->artifact,
            annotation.resolved_symbol_id, node_id,
            annotation.resolved_type_id)) != OIR_STATUS_OK ||
        (status = module_type_for_semantic_id(st,
            annotation.resolved_type_id, &module_type_id)) != OIR_STATUS_OK ||
        (status = lower_expr(st, initializer_id, &value_id, 0u)) != OIR_STATUS_OK ||
        (status = apply_semantic_conversion(st, node_id, 0u, &value_id)) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (!value_id || value_id > st->values ||
        st->ws->values[value_id - 1u].type_id != module_type_id)
        return OIR_STATUS_INVALID_SECTION;
    st->ws->locals[st->local_count].symbol_id = annotation.resolved_symbol_id;
    st->ws->locals[st->local_count].value_id = value_id;
    ++st->local_count;
    return OIR_STATUS_OK;
}

static OirStatus lower_return_current_block(
    ExprState* st, uint32_t return_node_id
) {
    OirAstNodeRecord ret;
    uint32_t expr_id = 0u, value_id = 0u, ret_iid = 0u, ret_first = 0u;
    uint16_t ret_tok = 0u;
    OirStatus status;
    if ((status = node(&st->artifact->ast, return_node_id, &ret)) != OIR_STATUS_OK ||
        ret.node_kind_id != N_RETURN ||
        (status = token(&st->artifact->ast, return_node_id, 1u, &ret_tok)) != OIR_STATUS_OK ||
        ret_tok != T_RET ||
        (status = ref(&st->artifact->ast, return_node_id, 2u, &expr_id)) != OIR_STATUS_OK ||
        !expr_id ||
        (status = lower_expr(st, expr_id, &value_id, 0u)) != OIR_STATUS_OK ||
        (status = apply_semantic_conversion(st, return_node_id, 0u, &value_id)) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (value_id == 0u || value_id > st->values ||
        st->ws->values[value_id - 1u].type_id != st->function_return_type_id)
        return OIR_STATUS_INVALID_SECTION;
    if ((status = alloc_inst(st, 1u, return_node_id, &ret_iid, &ret_first)) != OIR_STATUS_OK)
        return status;
    memset(&st->ws->instructions[ret_iid - 1u], 0, sizeof(st->ws->instructions[0]));
    st->ws->instructions[ret_iid - 1u].id = ret_iid;
    st->ws->instructions[ret_iid - 1u].block_id = st->current_block_id;
    st->ws->instructions[ret_iid - 1u].opcode_id = OIR_OP_RETURN;
    st->ws->instructions[ret_iid - 1u].first_operand = ret_first;
    st->ws->instructions[ret_iid - 1u].operand_count = 1u;
    st->ws->operands[ret_first].kind = OIR_OPERAND_VALUE;
    st->ws->operands[ret_first].reference_id = value_id;
    st->ws->operands[ret_first].immediate = 0u;
    return finish_block(st, st->current_block_id);
}

static OirStatus lower_if_tree(
    ExprState* st, uint32_t if_node_id, int* out_terminated, uint32_t depth
);

static OirStatus lower_statement_list(
    ExprState* st, uint32_t first_statement_id,
    int* out_terminated, uint32_t depth
) {
    uint32_t current_id = first_statement_id;
    int terminated = 0;
    if (!st || !out_terminated || depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_terminated = 0;
    while (current_id != 0u) {
        OirAstNodeRecord statement;
        OirStatus status = node(&st->artifact->ast, current_id, &statement);
        if (status != OIR_STATUS_OK) return status;
        if (terminated) return OIR_STATUS_INVALID_SECTION;
        if (statement.node_kind_id == N_VAR_DECL) {
            status = lower_variable_declaration(st, current_id);
        } else if (statement.node_kind_id == N_ASSIGNMENT) {
            status = lower_assignment_statement(st, current_id);
        } else if (statement.node_kind_id == N_RETURN) {
            status = lower_return_current_block(st, current_id);
            if (status == OIR_STATUS_OK) terminated = 1;
        } else if (statement.node_kind_id == N_IF) {
            status = lower_if_tree(st, current_id, &terminated, depth + 1u);
        } else {
            return OIR_STATUS_INVALID_SECTION;
        }
        if (status != OIR_STATUS_OK) return status;
        current_id = statement.next_node_id;
    }
    *out_terminated = terminated;
    return OIR_STATUS_OK;
}


static OirStatus ast_if_terminates(
    const OirSemanticAstArtifactView* artifact, uint32_t if_node_id,
    int* out_terminated, uint32_t depth
);

static OirStatus ast_branch_terminates(
    const OirSemanticAstArtifactView* artifact, uint32_t branch_node_id,
    int* out_terminated, uint32_t depth
) {
    OirAstNodeRecord branch;
    OirStatus status;
    uint32_t first_statement_id = 0u;
    if (!artifact || !out_terminated || depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_terminated = 0;
    status = node(&artifact->ast, branch_node_id, &branch);
    if (status != OIR_STATUS_OK) return status;
    if (branch.node_kind_id == N_RETURN) {
        *out_terminated = 1;
        return OIR_STATUS_OK;
    }
    if (branch.node_kind_id == N_IF)
        return ast_if_terminates(artifact, branch_node_id,
            out_terminated, depth + 1u);
    if (branch.node_kind_id != N_BLOCK) return OIR_STATUS_OK;
    if ((status = ref(&artifact->ast, branch_node_id, 1u,
            &first_statement_id)) != OIR_STATUS_OK)
        return status;
    while (first_statement_id != 0u) {
        OirAstNodeRecord statement;
        int statement_terminates = 0;
        if ((status = node(&artifact->ast, first_statement_id,
                &statement)) != OIR_STATUS_OK)
            return status;
        if (statement.node_kind_id == N_RETURN) {
            *out_terminated = 1;
            return OIR_STATUS_OK;
        }
        if (statement.node_kind_id == N_IF) {
            if ((status = ast_if_terminates(artifact, first_statement_id,
                    &statement_terminates, depth + 1u)) != OIR_STATUS_OK)
                return status;
            if (statement_terminates) {
                *out_terminated = 1;
                return OIR_STATUS_OK;
            }
        }
        first_statement_id = statement.next_node_id;
    }
    return OIR_STATUS_OK;
}

static OirStatus ast_if_terminates(
    const OirSemanticAstArtifactView* artifact, uint32_t if_node_id,
    int* out_terminated, uint32_t depth
) {
    OirAstNodeRecord if_node;
    uint32_t then_branch_id = 0u, else_branch_id = 0u;
    int then_terminates = 0, else_terminates = 0;
    OirStatus status;
    if (!artifact || !out_terminated || depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_terminated = 0;
    if ((status = node(&artifact->ast, if_node_id, &if_node)) != OIR_STATUS_OK ||
        if_node.node_kind_id != N_IF ||
        (status = ref(&artifact->ast, if_node_id, 2u,
            &then_branch_id)) != OIR_STATUS_OK || !then_branch_id ||
        (status = ref(&artifact->ast, if_node_id, 3u,
            &else_branch_id)) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (else_branch_id == 0u) return OIR_STATUS_OK;
    if ((status = ast_branch_terminates(artifact, then_branch_id,
            &then_terminates, depth + 1u)) != OIR_STATUS_OK ||
        (status = ast_branch_terminates(artifact, else_branch_id,
            &else_terminates, depth + 1u)) != OIR_STATUS_OK)
        return status;
    *out_terminated = then_terminates && else_terminates;
    return OIR_STATUS_OK;
}

static OirStatus ast_branch_assigns_symbol(
    const OirSemanticAstArtifactView* artifact, uint32_t branch_node_id,
    uint32_t symbol_id, int* out_assigned, uint32_t depth
) {
    OirAstNodeRecord branch;
    OirStatus status;
    uint32_t statement_id = branch_node_id;
    if (!artifact || !symbol_id || !out_assigned ||
        depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_assigned = 0;
    if ((status = node(&artifact->ast, branch_node_id, &branch)) != OIR_STATUS_OK)
        return status;
    if (branch.node_kind_id == N_RETURN) return OIR_STATUS_OK;
    if (branch.node_kind_id == N_IF) {
        uint32_t then_id = 0u, else_id = 0u;
        int found = 0;
        if ((status = ref(&artifact->ast, branch_node_id, 2u, &then_id)) != OIR_STATUS_OK ||
            (status = ref(&artifact->ast, branch_node_id, 3u, &else_id)) != OIR_STATUS_OK ||
            !then_id)
            return OIR_STATUS_INVALID_SECTION;
        if ((status = ast_branch_assigns_symbol(artifact, then_id, symbol_id,
                &found, depth + 1u)) != OIR_STATUS_OK)
            return status;
        if (found) {
            *out_assigned = 1;
            return OIR_STATUS_OK;
        }
        if (else_id != 0u)
            return ast_branch_assigns_symbol(artifact, else_id, symbol_id,
                out_assigned, depth + 1u);
        return OIR_STATUS_OK;
    }
    if (branch.node_kind_id == N_BLOCK) {
        if ((status = ref(&artifact->ast, branch_node_id, 1u,
                &statement_id)) != OIR_STATUS_OK)
            return status;
    } else {
        statement_id = branch_node_id;
    }
    while (statement_id != 0u) {
        OirAstNodeRecord statement;
        if ((status = node(&artifact->ast, statement_id, &statement)) != OIR_STATUS_OK)
            return status;
        if (statement.node_kind_id == N_RETURN) return OIR_STATUS_OK;
        if (statement.node_kind_id == N_ASSIGNMENT) {
            uint32_t lhs_id = 0u;
            OirSemanticAnnotation lhs_annotation;
            if ((status = ref(&artifact->ast, statement_id, 2u,
                    &lhs_id)) != OIR_STATUS_OK || !lhs_id ||
                (status = annotation_get(artifact, lhs_id,
                    &lhs_annotation)) != OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (lhs_annotation.resolved_symbol_id == symbol_id) {
                *out_assigned = 1;
                return OIR_STATUS_OK;
            }
        } else if (statement.node_kind_id == N_IF) {
            int nested = 0;
            if ((status = ast_branch_assigns_symbol(artifact, statement_id,
                    symbol_id, &nested, depth + 1u)) != OIR_STATUS_OK)
                return status;
            if (nested) {
                *out_assigned = 1;
                return OIR_STATUS_OK;
            }
        } else if (statement.node_kind_id != N_VAR_DECL) {
            return OIR_STATUS_INVALID_SECTION;
        }
        statement_id = statement.next_node_id;
    }
    return OIR_STATUS_OK;
}

static OirStatus lower_branch_to_join(
    ExprState* st, uint32_t origin_node_id, uint32_t join_block_id,
    uint32_t join_parameter_start, uint32_t join_parameter_count,
    const uint32_t* join_local_indices, uint32_t source_local_count
) {
    uint32_t iid = 0u, first = 0u, i;
    OirStatus status;
    if (!st || join_block_id == 0u ||
        source_local_count > st->local_count ||
        (join_parameter_count != 0u && !join_local_indices) ||
        join_parameter_count > source_local_count ||
        join_parameter_start > st->ws->block_parameter_count ||
        join_parameter_count >
            st->ws->block_parameter_count - join_parameter_start ||
        join_parameter_start > st->ws->parameter_type_capacity ||
        join_parameter_count >
            st->ws->parameter_type_capacity - join_parameter_start ||
        st->ws->edge_argument_count > st->ws->edge_argument_capacity ||
        join_parameter_count >
            st->ws->edge_argument_capacity - st->ws->edge_argument_count)
        return OIR_STATUS_BUFFER_TOO_SMALL;
    if ((status = alloc_inst(st, 1u, origin_node_id, &iid, &first)) != OIR_STATUS_OK)
        return status;
    memset(&st->ws->instructions[iid - 1u], 0, sizeof(st->ws->instructions[0]));
    st->ws->instructions[iid - 1u].id = iid;
    st->ws->instructions[iid - 1u].block_id = st->current_block_id;
    st->ws->instructions[iid - 1u].opcode_id = OIR_OP_BRANCH;
    st->ws->instructions[iid - 1u].first_operand = first;
    st->ws->instructions[iid - 1u].operand_count = 1u;
    st->ws->operands[first].kind = OIR_OPERAND_BLOCK;
    st->ws->operands[first].reference_id = join_block_id;
    st->ws->operands[first].immediate = 0u;
    for (i = 0u; i < join_parameter_count; ++i) {
        uint32_t local_index = join_local_indices[i];
        uint32_t value_id;
        uint32_t type_id = st->ws->parameter_type_ids[
            join_parameter_start + i];
        if (local_index >= source_local_count)
            return OIR_STATUS_INVALID_SECTION;
        value_id = st->ws->locals[local_index].value_id;
        if (value_id == 0u || value_id > st->values ||
            st->ws->values[value_id - 1u].type_id != type_id)
            return OIR_STATUS_INVALID_SECTION;
        st->ws->edge_arguments[st->ws->edge_argument_count].terminator_instruction_id = iid;
        st->ws->edge_arguments[st->ws->edge_argument_count].successor_index = 0u;
        st->ws->edge_arguments[st->ws->edge_argument_count].argument_index = i;
        st->ws->edge_arguments[st->ws->edge_argument_count].value_id = value_id;
        ++st->ws->edge_argument_count;
    }
    return finish_block(st, st->current_block_id);
}

static OirStatus lower_branch(
    ExprState* st, uint32_t branch_node_id, uint32_t block_id,
    uint32_t join_block_id, uint32_t join_parameter_start,
    uint32_t join_parameter_count, const uint32_t* join_local_indices,
    uint32_t source_local_count, int* out_terminated, uint32_t depth
) {
    OirAstNodeRecord branch;
    OirStatus status;
    uint32_t first_statement_id = branch_node_id;
    if (!out_terminated || depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_terminated = 0;
    if ((status = begin_block(st, block_id)) != OIR_STATUS_OK ||
        (status = node(&st->artifact->ast, branch_node_id, &branch)) != OIR_STATUS_OK)
        return status;
    if (branch.node_kind_id == N_BLOCK) {
        if (branch.next_node_id ||
            (status = ref(&st->artifact->ast, branch_node_id, 1u,
                &first_statement_id)) != OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
    } else if (branch.node_kind_id != N_IF && branch.node_kind_id != N_RETURN) {
        return OIR_STATUS_INVALID_SECTION;
    }
    status = lower_statement_list(st, first_statement_id, out_terminated,
        depth + 1u);
    if (status != OIR_STATUS_OK || *out_terminated) return status;
    if (join_block_id == 0u) return OIR_STATUS_INVALID_SECTION;
    return lower_branch_to_join(st, branch_node_id, join_block_id,
        join_parameter_start, join_parameter_count, join_local_indices,
        source_local_count);
}

static OirStatus lower_if_tree(
    ExprState* st, uint32_t if_node_id, int* out_terminated, uint32_t depth
) {
    OirAstNodeRecord if_node;
    OirLoweringLocal* saved_locals = NULL;
    uint32_t* join_local_indices = NULL;
    uint32_t saved_local_count, join_parameter_count = 0u;
    uint32_t condition_id = 0u, then_branch_id = 0u;
    uint32_t else_branch_id = 0u, then_block_id, else_block_id, join_block_id = 0u;
    uint32_t condition_value = 0u, iid = 0u, first = 0u;
    uint32_t join_parameter_start, i;
    int then_terminates_before = 0, else_terminates_before = 0;
    int then_terminated = 0, else_terminated = 0, needs_join;
    OirStatus status;
    if (!st || !out_terminated || depth > OIR_AST_NODE_DEPTH_MAX)
        return OIR_STATUS_INVALID_ARGUMENT;
    *out_terminated = 0;
    if ((status = node(&st->artifact->ast, if_node_id, &if_node)) != OIR_STATUS_OK ||
        if_node.node_kind_id != N_IF ||
        (status = ref(&st->artifact->ast, if_node_id, 1u, &condition_id)) != OIR_STATUS_OK ||
        !condition_id ||
        (status = ref(&st->artifact->ast, if_node_id, 2u, &then_branch_id)) != OIR_STATUS_OK ||
        !then_branch_id ||
        (status = ref(&st->artifact->ast, if_node_id, 3u, &else_branch_id)) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if ((status = ast_branch_terminates(st->artifact, then_branch_id,
            &then_terminates_before, depth + 1u)) != OIR_STATUS_OK)
        return status;
    if (else_branch_id != 0u) {
        if ((status = ast_branch_terminates(st->artifact, else_branch_id,
                &else_terminates_before, depth + 1u)) != OIR_STATUS_OK)
            return status;
    } else {
        else_terminates_before = 0;
    }
    needs_join = !then_terminates_before || !else_terminates_before;

    saved_local_count = st->local_count;
    if (saved_local_count != 0u) {
        size_t snapshot_bytes = (size_t)saved_local_count *
            sizeof(*saved_locals);
        if (snapshot_bytes / sizeof(*saved_locals) !=
            (size_t)saved_local_count)
            return OIR_STATUS_OVERFLOW;
        saved_locals = (OirLoweringLocal*)malloc(snapshot_bytes);
        if (!saved_locals) return OIR_STATUS_OUT_OF_MEMORY;
        memcpy(saved_locals, st->ws->locals, snapshot_bytes);
    }
    if (st->ws->block_capacity < (needs_join ? 3u : 2u) ||
        st->block_count > st->ws->block_capacity -
            (needs_join ? 3u : 2u)) {
        free(saved_locals);
        return OIR_STATUS_BUFFER_TOO_SMALL;
    }
    then_block_id = ++st->block_count;
    else_block_id = ++st->block_count;
    if (needs_join) join_block_id = ++st->block_count;

    status = lower_expr(st, condition_id, &condition_value, 0u);
    if (status != OIR_STATUS_OK || condition_value == 0u ||
        condition_value > st->values || st->bool_type_id == 0u ||
        st->ws->values[condition_value - 1u].type_id != st->bool_type_id) {
        free(saved_locals);
        return OIR_STATUS_INVALID_SECTION;
    }

    join_parameter_start = st->ws->block_parameter_count;
    if (needs_join && saved_local_count != 0u) {
        size_t index_bytes = (size_t)saved_local_count *
            sizeof(*join_local_indices);
        if (index_bytes / sizeof(*join_local_indices) !=
            (size_t)saved_local_count) {
            free(saved_locals);
            return OIR_STATUS_OVERFLOW;
        }
        join_local_indices = (uint32_t*)malloc(index_bytes);
        if (!join_local_indices) {
            free(saved_locals);
            return OIR_STATUS_OUT_OF_MEMORY;
        }
        for (i = 0u; i < saved_local_count; ++i) {
            int assigned_then = 0, assigned_else = 0;
            if ((status = ast_branch_assigns_symbol(st->artifact,
                    then_branch_id, saved_locals[i].symbol_id,
                    &assigned_then, depth + 1u)) != OIR_STATUS_OK ||
                (else_branch_id != 0u &&
                 (status = ast_branch_assigns_symbol(st->artifact,
                    else_branch_id, saved_locals[i].symbol_id,
                    &assigned_else, depth + 1u)) != OIR_STATUS_OK)) {
                free(join_local_indices);
                free(saved_locals);
                return status;
            }
            if (assigned_then || assigned_else)
                join_local_indices[join_parameter_count++] = i;
        }
    }
    if (needs_join) {
        if (st->ws->block_parameter_count >
                st->ws->block_parameter_capacity ||
            st->ws->block_parameter_count >
                st->ws->parameter_type_capacity ||
            join_parameter_count >
                st->ws->block_parameter_capacity -
                    st->ws->block_parameter_count ||
            join_parameter_count >
                st->ws->parameter_type_capacity -
                    st->ws->block_parameter_count) {
            free(join_local_indices);
            free(saved_locals);
            return OIR_STATUS_BUFFER_TOO_SMALL;
        }
        if (join_parameter_count > st->ws->value_capacity - st->values) {
            free(join_local_indices);
            free(saved_locals);
            return OIR_STATUS_BUFFER_TOO_SMALL;
        }
        for (i = 0u; i < join_parameter_count; ++i) {
            uint32_t local_index = join_local_indices[i];
            uint32_t source_value_id = saved_locals[local_index].value_id;
            uint32_t type_id;
            uint32_t parameter_value_id = ++st->values;
            if (source_value_id == 0u || source_value_id > parameter_value_id - 1u) {
                free(join_local_indices);
                free(saved_locals);
                return OIR_STATUS_INVALID_SECTION;
            }
            type_id = st->ws->values[source_value_id - 1u].type_id;
            if (type_id == 0u || type_id > st->module_type_count) {
                free(join_local_indices);
                free(saved_locals);
                return OIR_STATUS_INVALID_SECTION;
            }
            memset(&st->ws->values[parameter_value_id - 1u], 0,
                sizeof(st->ws->values[0]));
            st->ws->values[parameter_value_id - 1u].id = parameter_value_id;
            st->ws->values[parameter_value_id - 1u].type_id = type_id;
            st->ws->block_parameters[st->ws->block_parameter_count].block_id =
                join_block_id;
            st->ws->block_parameters[st->ws->block_parameter_count].parameter_index = i;
            st->ws->block_parameters[st->ws->block_parameter_count].value_id =
                parameter_value_id;
            st->ws->block_parameters[st->ws->block_parameter_count].flags = 0u;
            st->ws->parameter_type_ids[st->ws->block_parameter_count] = type_id;
            ++st->ws->block_parameter_count;
        }
    }

    status = alloc_inst(st, 3u, if_node_id, &iid, &first);
    if (status != OIR_STATUS_OK) {
        free(join_local_indices);
        free(saved_locals);
        return status;
    }
    memset(&st->ws->instructions[iid - 1u], 0, sizeof(st->ws->instructions[0]));
    st->ws->instructions[iid - 1u].id = iid;
    st->ws->instructions[iid - 1u].block_id = st->current_block_id;
    st->ws->instructions[iid - 1u].opcode_id = OIR_OP_COND_BRANCH;
    st->ws->instructions[iid - 1u].first_operand = first;
    st->ws->instructions[iid - 1u].operand_count = 3u;
    st->ws->operands[first].kind = OIR_OPERAND_VALUE;
    st->ws->operands[first].reference_id = condition_value;
    st->ws->operands[first + 1u].kind = OIR_OPERAND_BLOCK;
    st->ws->operands[first + 1u].reference_id = then_block_id;
    st->ws->operands[first + 2u].kind = OIR_OPERAND_BLOCK;
    st->ws->operands[first + 2u].reference_id = else_block_id;
    if ((status = finish_block(st, st->current_block_id)) != OIR_STATUS_OK) {
        free(join_local_indices);
        free(saved_locals);
        return status;
    }

    status = lower_branch(st, then_branch_id, then_block_id, join_block_id,
        join_parameter_start, join_parameter_count, join_local_indices,
        saved_local_count, &then_terminated, depth + 1u);
    if (status != OIR_STATUS_OK || then_terminated != then_terminates_before) {
        free(join_local_indices);
        free(saved_locals);
        return status != OIR_STATUS_OK ? status : OIR_STATUS_INVALID_SECTION;
    }
    if (saved_local_count != 0u)
        memcpy(st->ws->locals, saved_locals,
            (size_t)saved_local_count * sizeof(*saved_locals));
    st->local_count = saved_local_count;

    if (else_branch_id != 0u) {
        status = lower_branch(st, else_branch_id, else_block_id, join_block_id,
            join_parameter_start, join_parameter_count, join_local_indices,
            saved_local_count, &else_terminated, depth + 1u);
    } else {
        status = begin_block(st, else_block_id);
        if (status == OIR_STATUS_OK) {
            else_terminated = 0;
            status = lower_branch_to_join(st, if_node_id, join_block_id,
                join_parameter_start, join_parameter_count, join_local_indices,
                saved_local_count);
        }
    }
    if (saved_local_count != 0u)
        memcpy(st->ws->locals, saved_locals,
            (size_t)saved_local_count * sizeof(*saved_locals));
    st->local_count = saved_local_count;
    free(saved_locals);
    if (status != OIR_STATUS_OK || else_terminated != else_terminates_before) {
        free(join_local_indices);
        return status != OIR_STATUS_OK ? status : OIR_STATUS_INVALID_SECTION;
    }

    if (needs_join) {
        if ((status = begin_block(st, join_block_id)) != OIR_STATUS_OK) {
            free(join_local_indices);
            return status;
        }
        for (i = 0u; i < join_parameter_count; ++i)
            st->ws->locals[join_local_indices[i]].value_id =
                st->ws->block_parameters[join_parameter_start + i].value_id;
        st->local_count = saved_local_count;
        *out_terminated = 0;
    } else {
        *out_terminated = 1;
    }
    free(join_local_indices);
    return OIR_STATUS_OK;
}

static int semantic_type_is_referenced(
    const OirSemanticAstArtifactView* artifact, uint32_t type_id
) {
    uint32_t i;
    if (!artifact || !type_id) return 0;
    for (i=0u;i<artifact->annotations.record_count;i++) {
        OirSemanticAnnotation annotation;
        if (oir_semantic_annotations_get(&artifact->annotations,i,&annotation)!=OIR_STATUS_OK)
            return 0;
        if (annotation.resolved_type_id==type_id) return 1;
    }
    if (artifact->has_conversions) {
        for (i=0u;i<artifact->conversions.record_count;i++) {
            OirSemanticConversion conversion;
            if (oir_semantic_conversions_get(&artifact->conversions,i,&conversion)!=OIR_STATUS_OK)
                return 0;
            if (conversion.source_type_id==type_id ||
                conversion.destination_type_id==type_id) return 1;
        }
    }
    /* CHECK produces a bool SSA value even when the source program has no
       explicit bool expression; include the canonical bool primitive. */
    if (artifact->has_runtime_checks &&
        artifact->runtime_checks.record_count != 0u) {
        OirSemanticType semantic_type;
        const uint8_t* semantic_name = NULL;
        if (semantic_type_by_id(artifact, type_id, &semantic_type,
                &semantic_name) == OIR_STATUS_OK &&
            semantic_type.kind == OIR_SEMANTIC_TYPE_PRIMITIVE &&
            semantic_type.name_length == 4u && semantic_name &&
            memcmp(semantic_name, "bool", 4u) == 0)
            return 1;
    }
    return 0;
}

OirStatus oir_lower_semantic_ast_return(
    const OirSemanticAstArtifactView* a, OirLoweringWorkspace* w,
    uint8_t* output, size_t capacity, size_t* written) {
    OirAstNodeRecord root, fn, body;
    OirAstTlvField f;
    OirSemanticAnnotation fa;
    OirSemanticType ft;
    const uint8_t *fname=NULL, *declared=NULL, *type_name=NULL;
    uint32_t fname_len=0u, declared_len=0u, decl=0u, body_id=0u;
    uint32_t statement_id=0u;
    uint32_t type_off=0u, type_len, function_type_id, module_type_count=0u;
    int hard=0;
    ExprState st;
    OirModuleInput m;
    OirModuleFunctionSignature function_signature;
    OirModuleFunctionEffect function_effect;
    OirStatus s;
    if (written) *written=0u;
    if (!a || !w || !output || !written || !w->types || !w->functions ||
        !w->blocks || !w->values || !w->instructions || !w->operands || !w->strings)
        return OIR_STATUS_INVALID_ARGUMENT;
    w->block_parameter_count = 0u;
    w->edge_argument_count = 0u;
    if ((w->block_parameter_capacity != 0u &&
            (!w->block_parameters || !w->parameter_type_ids)) ||
        (w->edge_argument_capacity != 0u && !w->edge_arguments))
        return OIR_STATUS_INVALID_ARGUMENT;
    if (w->type_capacity<2u || !w->function_capacity || !w->block_capacity ||
        !w->value_capacity || w->instruction_capacity<2u || w->operand_capacity<2u ||
        !w->string_capacity) return OIR_STATUS_BUFFER_TOO_SMALL;
    if ((s=node(&a->ast,a->ast.root_node_id,&root))!=OIR_STATUS_OK || root.node_kind_id!=N_PROGRAM ||
        (s=ref(&a->ast,root.node_id,1u,&decl))!=OIR_STATUS_OK || !decl ||
        (s=node(&a->ast,decl,&fn))!=OIR_STATUS_OK || fn.node_kind_id!=N_FUNCTION || fn.next_node_id)
        return OIR_STATUS_INVALID_SECTION;
    if ((s=field(&a->ast,fn.node_id,3u,OIR_AST_VALUE_BOOL,&f))!=OIR_STATUS_OK || f.value[0])
        return OIR_STATUS_INVALID_SECTION;
    if ((s=ref(&a->ast,fn.node_id,6u,&decl))!=OIR_STATUS_OK || decl)
        return OIR_STATUS_INVALID_SECTION;
    if ((s=string_ref(&a->ast,fn.node_id,1u,&fname,&fname_len))!=OIR_STATUS_OK ||
        !fname_len || fname_len>w->string_capacity ||
        (s=string_ref(&a->ast,fn.node_id,2u,&declared,&declared_len))!=OIR_STATUS_OK ||
        !declared_len) return OIR_STATUS_INVALID_SECTION;
    if ((s=ref(&a->ast,fn.node_id,7u,&body_id))!=OIR_STATUS_OK || !body_id ||
        (s=node(&a->ast,body_id,&body))!=OIR_STATUS_OK || body.node_kind_id!=N_BLOCK ||
        (s=ref(&a->ast,body_id,1u,&statement_id))!=OIR_STATUS_OK || !statement_id)
        return OIR_STATUS_INVALID_SECTION;
    {
        uint32_t lo=0u, hi=a->annotations.record_count;
        while (lo<hi) {
            uint32_t mid=lo+(hi-lo)/2u;
            OirSemanticAnnotation x;
            if (oir_semantic_annotations_get(&a->annotations,mid,&x)!=OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (x.node_id<fn.node_id) lo=mid+1u; else hi=mid;
        }
        if (lo>=a->annotations.record_count ||
            oir_semantic_annotations_get(&a->annotations,lo,&fa)!=OIR_STATUS_OK ||
            fa.node_id!=fn.node_id || !fa.resolved_type_id) return OIR_STATUS_INVALID_SECTION;
    }
    {
        uint32_t i;
        int found=0;
        for (i=0u;i<a->types.record_count;i++) {
            const uint8_t* n=NULL;
            if (oir_semantic_types_get(&a->types,i,&ft,&n)!=OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (ft.type_id==fa.resolved_type_id) { type_name=n; found=1; break; }
        }
        if (!found || !type_name) return OIR_STATUS_INVALID_SECTION;
    }
    type_len=declared_len;
    if (declared[0]=='!') { hard=1; type_off=1u; --type_len; }
    if (type_len!=ft.name_length || memcmp(declared+type_off,type_name,type_len) ||
        hard!=((ft.flags&OIR_SEMANTIC_TYPE_FLAG_HARD)!=0u)) return OIR_STATUS_INVALID_SECTION;
    if (!w->semantic_type_to_module_type_ids ||
        w->semantic_type_map_capacity <= a->types.record_count ||
        w->type_capacity <= a->types.record_count)
        return OIR_STATUS_BUFFER_TOO_SMALL;
    memset(w->types,0,(size_t)w->type_capacity*sizeof(w->types[0]));
    memset(w->semantic_type_to_module_type_ids,0,
        (size_t)w->semantic_type_map_capacity*sizeof(w->semantic_type_to_module_type_ids[0]));
    for (uint32_t type_index=0u;type_index<a->types.record_count;type_index++) {
        OirSemanticType semantic_type;
        const uint8_t* semantic_name=NULL;
        OirModuleType mapped_type;
        if (oir_semantic_types_get(&a->types,type_index,&semantic_type,
                &semantic_name)!=OIR_STATUS_OK)
            return OIR_STATUS_INVALID_SECTION;
        if (semantic_type.kind!=OIR_SEMANTIC_TYPE_PRIMITIVE ||
            !semantic_type_is_referenced(a,semantic_type.type_id)) continue;
        if (semantic_type.type_id==0u ||
            semantic_type.type_id>=w->semantic_type_map_capacity)
            return OIR_STATUS_INVALID_SECTION;
        if (oir_type_map_primitive(&semantic_type,semantic_name,
                semantic_type.name_length,module_type_count+1u,&mapped_type)!=OIR_STATUS_OK)
            continue; /* Unsupported, unreferenced primitive types remain unmapped. */
        if (module_type_count+1u>=w->type_capacity)
            return OIR_STATUS_BUFFER_TOO_SMALL;
        w->types[module_type_count]=mapped_type;
        w->semantic_type_to_module_type_ids[semantic_type.type_id]=module_type_count+1u;
        ++module_type_count;
    }
    if (fa.resolved_type_id>=w->semantic_type_map_capacity ||
        w->semantic_type_to_module_type_ids[fa.resolved_type_id]==0u)
        return OIR_STATUS_INVALID_SECTION;
    memset(&st,0,sizeof(st));
    st.artifact=a; st.ws=w; st.module_type_count=module_type_count;
    st.function_return_type_id=w->semantic_type_to_module_type_ids[fa.resolved_type_id];
    st.current_block_id=1u;
    st.block_count=1u;
    {
        uint32_t bool_type_id=0u;
        for (uint32_t type_index=0u;type_index<a->types.record_count;type_index++) {
            OirSemanticType semantic_type;
            const uint8_t* semantic_name=NULL;
            if (oir_semantic_types_get(&a->types,type_index,&semantic_type,&semantic_name)!=OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
            if (semantic_type.kind==OIR_SEMANTIC_TYPE_PRIMITIVE &&
                semantic_type.name_length==4u &&
                memcmp(semantic_name,"bool",4u)==0)
                bool_type_id=w->semantic_type_to_module_type_ids[semantic_type.type_id];
        }
        if (bool_type_id == 0u &&
            a->has_runtime_checks && a->runtime_checks.record_count != 0u) {
            OirModuleType* bool_type;
            if (module_type_count + 1u >= w->type_capacity)
                return OIR_STATUS_BUFFER_TOO_SMALL;
            bool_type = &w->types[module_type_count];
            memset(bool_type, 0, sizeof(*bool_type));
            bool_type->id = module_type_count + 1u;
            bool_type->kind = OIR_MODULE_TYPE_BOOLEAN;
            bool_type->bit_width = 1u;
            ++module_type_count;
            bool_type_id = module_type_count;
        }
        st.bool_type_id=bool_type_id;
        st.module_type_count=module_type_count;
    }
    if ((s=begin_block(&st,1u))!=OIR_STATUS_OK) return s;

    /* Multi-statement scalar blocks are lowered in source order. Branch
       environments are isolated until explicit SSA join support is added. */
    {
        int function_terminated = 0;
        s = lower_statement_list(&st, statement_id,
            &function_terminated, 0u);
        if (s != OIR_STATUS_OK || !function_terminated) {
            fprintf(stderr, "OIR lower statement list status=%u terminated=%d blocks=%u values=%u ins=%u operands=%u params=%u edges=%u\\n",
                (unsigned)s, function_terminated, st.block_count, st.values,
                st.instructions, st.operands, w->block_parameter_count,
                w->edge_argument_count);
            return s != OIR_STATUS_OK ? s : OIR_STATUS_INVALID_SECTION;
        }
    }

    {
        uint32_t expected_conversions=a->has_conversions ?
            a->conversions.record_count : 0u;
        uint32_t conversion_index;
        if(expected_conversions!=w->conversion_map_count ||
           expected_conversions>w->conversion_map_capacity ||
           (expected_conversions&&!w->conversion_map_records))
            return OIR_STATUS_INVALID_SECTION;
        for(conversion_index=0u;conversion_index<expected_conversions;conversion_index++)
            if(w->conversion_map_records[conversion_index].source_value_id==0u)
                return OIR_STATUS_INVALID_SECTION;
        if (w->runtime_check_obligation_count !=
                (a->has_runtime_checks ? a->runtime_checks.record_count : 0u) ||
            (w->runtime_check_obligation_count != 0u &&
             (!w->runtime_check_obligations ||
              w->runtime_check_obligation_count >
                w->runtime_check_obligation_capacity)))
            return OIR_STATUS_INVALID_SECTION;
    }
    function_type_id = st.module_type_count + 1u;
    if (w->type_capacity < function_type_id) return OIR_STATUS_BUFFER_TOO_SMALL;
    w->types[function_type_id - 1u].id=function_type_id;
    w->types[function_type_id - 1u].kind=OIR_MODULE_TYPE_FUNCTION;
    memcpy(w->strings,fname,fname_len);
    w->functions[0].id=1u; w->functions[0].name_offset=0u;
    w->functions[0].name_length=fname_len;
    w->functions[0].function_type_id=function_type_id;
    w->functions[0].entry_block_id=1u;
    memset(&m,0,sizeof(m));
    m.types=w->types; m.type_count=function_type_id;
    m.functions=w->functions; m.function_count=1u;
    m.blocks=w->blocks; m.block_count=st.block_count; m.values=w->values; m.value_count=st.values;
    m.instructions=w->instructions; m.instruction_count=st.instructions;
    m.operands=w->operands; m.operand_count=st.operands;
    m.strings=w->strings; m.strings_length=fname_len;
    m.schema_minor=OIR_MODULE_SCHEMA_MINOR;
    memset(&function_signature,0,sizeof(function_signature));
    function_signature.function_type_id=function_type_id;
    function_signature.return_type_id=st.function_return_type_id;
    function_signature.calling_convention=OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL;
    m.function_signatures=&function_signature;
    m.function_signature_count=1u;
    /* parameter_type_ids belongs to the function-signature parameter
       table. Block-parameter types are derived from their SSA value records;
       the workspace array above is only temporary lowering state. */
    m.parameter_type_ids=NULL;
    m.parameter_type_count=0u;
    m.block_parameters=w->block_parameters;
    m.block_parameter_count=w->block_parameter_count;
    m.edge_arguments=w->edge_arguments;
    m.edge_argument_count=w->edge_argument_count;
    memset(&function_effect,0,sizeof(function_effect));
    function_effect.function_id=1u;
    {
        uint32_t instruction_index;
        for(instruction_index=0u;instruction_index<st.instructions;instruction_index++) {
            OirModuleInstruction* instruction=&w->instructions[instruction_index];
            const OirOpcodeDescriptor* opcode=oir_opcode_lookup(instruction->opcode_id);
            if(!opcode) return OIR_STATUS_INVALID_SECTION;
            if((opcode->flags&OIR_OPCODE_FLAG_READS_MEMORY)!=0u)
                function_effect.effect_flags|=OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY;
            if((opcode->flags&OIR_OPCODE_FLAG_WRITES_MEMORY)!=0u)
                function_effect.effect_flags|=OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY;
            if((opcode->flags&OIR_OPCODE_FLAG_MAY_TRAP)!=0u)
                function_effect.effect_flags|=OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP;
        }
    }
    m.function_effects=&function_effect;
    m.function_effect_count=1u;
    m.runtime_check_obligations=w->runtime_check_obligations;
    m.runtime_check_obligation_count=w->runtime_check_obligation_count;
    if (w->runtime_check_obligation_count != 0u) {
        m.check_registry_major=OIR_RUNTIME_CHECK_REGISTRY_MAJOR;
        m.check_registry_minor=OIR_RUNTIME_CHECK_REGISTRY_MINOR;
        m.fault_registry_major=OIR_RUNTIME_FAULT_REGISTRY_MAJOR;
        m.fault_registry_minor=OIR_RUNTIME_FAULT_REGISTRY_MINOR;
    }
    s = oir_module_write(output,capacity,&m,written);
    if (s != OIR_STATUS_OK)
        fprintf(stderr, "OIR lower module write status=%u blocks=%u values=%u ins=%u operands=%u params=%u edges=%u param_types=%u\\n",
            (unsigned)s, m.block_count, m.value_count, m.instruction_count,
            m.operand_count, m.block_parameter_count, m.edge_argument_count,
            m.parameter_type_count);
    return s;
}
