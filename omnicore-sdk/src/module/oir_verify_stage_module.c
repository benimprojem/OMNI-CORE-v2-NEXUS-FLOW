#include "occ_module_api.h"
#include "oir_module.h"
#include "oir_runtime_check_registry.h"
#include "oir_semantic_ast_artifact.h"
#include "oir_ast_tlv.h"
#include "oir_source_map.h"
#include "oir_conversion_map.h"
#include "oir_type_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OIR_VERIFY_MAX_BLOCKS 8192u
#define OIR_VERIFY_MAX_DOM_WORDS ((OIR_VERIFY_MAX_BLOCKS + 64u) / 64u)
#define OIR_VERIFY_MAX_RECORDS 1000000u
#define OIR_VERIFY_MAX_UNUSED_WARNINGS 32u
#define OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS 32u

/* Stable OIR Verifier diagnostic codes. Keep these independent of the OCC ABI. */
enum {
    OIR_VERIFY_DIAG_MODULE_LIMIT = 8607u,
    OIR_VERIFY_DIAG_INTERNAL_WORKSPACE = 8608u,
    OIR_VERIFY_DIAG_PAYLOAD_DECODE = 8609u,
    OIR_VERIFY_DIAG_TYPE_RECORD = 8610u,
    OIR_VERIFY_DIAG_BLOCK_OWNERSHIP = 8611u,
    OIR_VERIFY_DIAG_INSTRUCTION_COVERAGE = 8612u,
    OIR_VERIFY_DIAG_FUNCTION_ENTRY = 8613u,
    OIR_VERIFY_DIAG_SSA_DEFINITION = 8614u,
    OIR_VERIFY_DIAG_OPCODE_SHAPE = 8615u,
    OIR_VERIFY_DIAG_OPCODE_TYPE = 8616u,
    OIR_VERIFY_DIAG_CFG_EDGE = 8617u,
    OIR_VERIFY_DIAG_TERMINATOR = 8618u,
    OIR_VERIFY_DIAG_DOMINANCE = 8619u,
    OIR_VERIFY_DIAG_SSA_USE = 8620u,
    OIR_VERIFY_WARN_UNUSED_VALUE = 8621u,
    OIR_VERIFY_NOTE_UNUSED_VALUE_LIMIT = 8622u,
    OIR_VERIFY_DIAG_TYPE_ERROR_LIMIT = 8623u,
    OIR_VERIFY_DIAG_SSA_DEFINITION_ERROR_LIMIT = 8624u,
    OIR_VERIFY_DIAG_OPCODE_TYPE_ERROR_LIMIT = 8625u,
    OIR_VERIFY_DIAG_RUNTIME_CHECK = 8626u,
    OIR_VERIFY_DIAG_MEMORY_EFFECT = 8627u,
    OIR_VERIFY_DIAG_PROVENANCE = 8628u
};

typedef struct OirVerifyFailure {
    uint32_t code;
    uint32_t function_id;
    uint32_t block_id;
    uint32_t instruction_id;
    uint32_t value_id;
    uint32_t type_id;
} OirVerifyFailure;

static const OccStageModuleV1 g_oir_verify_module;

static int get_type(const OirModuleView* m, uint32_t id, OirModuleType* out) {
    return id != 0u && id <= m->type_count &&
        oir_module_get_type(m, id - 1u, out) == OIR_STATUS_OK && out->id == id;
}
static int get_function(const OirModuleView* m, uint32_t id, OirModuleFunction* out) {
    return id != 0u && id <= m->function_count &&
        oir_module_get_function(m, id - 1u, out) == OIR_STATUS_OK && out->id == id;
}
static int get_value(const OirModuleView* m, uint32_t id, OirModuleValue* out) {
    return id != 0u && id <= m->value_count &&
        oir_module_get_value(m, id - 1u, out) == OIR_STATUS_OK && out->id == id;
}
static int get_operand(const OirModuleView* m, const OirModuleInstruction* ins,
    uint32_t index, OirModuleOperand* out) {
    return index < ins->operand_count &&
        oir_module_get_operand(m, ins->first_operand + index, out) == OIR_STATUS_OK;
}
static int get_value_operand(const OirModuleView* m, const OirModuleInstruction* ins,
    uint32_t index, OirModuleValue* out) {
    OirModuleOperand op;
    return get_operand(m, ins, index, &op) &&
        op.kind == OIR_OPERAND_VALUE && get_value(m, op.reference_id, out);
}
static int get_block_operand(const OirModuleView* m, const OirModuleInstruction* ins,
    uint32_t index, uint32_t* out_id) {
    OirModuleOperand op;
    if (!get_operand(m, ins, index, &op) || op.kind != OIR_OPERAND_BLOCK ||
        op.reference_id == 0u || op.reference_id > m->block_count) return 0;
    *out_id = op.reference_id;
    return 1;
}
static int type_is_numeric(const OirModuleType* t) {
    if (!t) return 0;
    if (t->kind == OIR_MODULE_TYPE_INTEGER)
        return (t->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
            OIR_MODULE_TYPE_FLAG_RUNE)) == 0u &&
            (t->bit_width == 8u || t->bit_width == 16u ||
             t->bit_width == 32u || t->bit_width == 64u ||
             t->bit_width == 128u);
    if (t->kind == OIR_MODULE_TYPE_FLOAT)
        return t->bit_width == 32u || t->bit_width == 64u ||
            t->bit_width == 128u;
    return 0;
}
static int type_is_bitwise(const OirModuleType* t) {
    if (!t) return 0;
    return (t->kind == OIR_MODULE_TYPE_INTEGER &&
            (t->flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                OIR_MODULE_TYPE_FLAG_RUNE)) == 0u) ||
        t->kind == OIR_MODULE_TYPE_BIT ||
        t->kind == OIR_MODULE_TYPE_BYTE ||
        t->kind == OIR_MODULE_TYPE_BIT_VECTOR ||
        t->kind == OIR_MODULE_TYPE_BYTE_BLOCK;
}
/* Shared local type contracts for constant and arithmetic instructions.
   This subset is record-local once the type and SSA value tables are valid. */
static int validate_instruction_type_contract(const OirModuleView* m, const OirModuleInstruction* ins) {
    OirModuleValue result, a, b;
    OirModuleType rt, at;
    if (!m || !ins) return 0;
    switch (ins->opcode_id) {
        case OIR_OP_CONST_INT: {
            OirModuleOperand immediate;
            if (!ins->result_value_id || !get_value(m, ins->result_value_id, &result) ||
                !get_type(m, result.type_id, &rt) || rt.kind != OIR_MODULE_TYPE_INTEGER ||
                ins->operand_count != 1u || !get_operand(m, ins, 0u, &immediate) ||
                immediate.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
                return 0;
            if ((rt.flags & OIR_MODULE_TYPE_FLAG_CHAR) != 0u)
                return immediate.immediate <= 255u;
            if ((rt.flags & OIR_MODULE_TYPE_FLAG_RUNE) != 0u)
                return immediate.immediate <= 0x10FFFFu &&
                    !(immediate.immediate >= 0xD800u && immediate.immediate <= 0xDFFFu);
            return 1;
        }
        case OIR_OP_CONST_FLOAT:
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) && get_type(m, result.type_id, &rt) && rt.kind == OIR_MODULE_TYPE_FLOAT;
        case OIR_OP_CONST_BOOL: {
            OirModuleOperand immediate;
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) && get_type(m, result.type_id, &rt) && rt.kind == OIR_MODULE_TYPE_BOOLEAN && ins->operand_count == 1u && get_operand(m, ins, 0u, &immediate) && immediate.kind == OIR_OPERAND_INTEGER_IMMEDIATE && immediate.immediate <= 1u;
        }
        case OIR_OP_ADD: case OIR_OP_SUB: case OIR_OP_MUL: case OIR_OP_DIV: case OIR_OP_REM:
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) && get_type(m, result.type_id, &rt) && type_is_numeric(&rt) && get_value_operand(m, ins, 0u, &a) && get_value_operand(m, ins, 1u, &b) && a.type_id == result.type_id && b.type_id == result.type_id && (ins->opcode_id != OIR_OP_REM || rt.kind == OIR_MODULE_TYPE_INTEGER);
        case OIR_OP_NEG:
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) && get_type(m, result.type_id, &rt) && type_is_numeric(&rt) && get_value_operand(m, ins, 0u, &a) && a.type_id == result.type_id;
        case OIR_OP_BIT_AND: case OIR_OP_BIT_OR: case OIR_OP_BIT_XOR:
            return ins->result_value_id != 0u &&
                get_value(m, ins->result_value_id, &result) &&
                get_type(m, result.type_id, &rt) && type_is_bitwise(&rt) &&
                get_value_operand(m, ins, 0u, &a) &&
                get_value_operand(m, ins, 1u, &b) &&
                a.type_id == result.type_id && b.type_id == result.type_id;
        case OIR_OP_BIT_NOT:
            return ins->result_value_id != 0u &&
                get_value(m, ins->result_value_id, &result) &&
                get_type(m, result.type_id, &rt) && type_is_bitwise(&rt) &&
                get_value_operand(m, ins, 0u, &a) &&
                a.type_id == result.type_id;
        case OIR_OP_BIT_SHL: case OIR_OP_BIT_SHR: {
            OirModuleOperand lhs_op, rhs_op;
            OirModuleValue lhs_value, rhs_value, result_value;
            OirModuleType lhs_type, rhs_type, result_type;
            if (!ins->result_value_id ||
                !get_value(m, ins->result_value_id, &result_value) ||
                !get_type(m, result_value.type_id, &result_type) ||
                result_type.kind != OIR_MODULE_TYPE_INTEGER ||
                !get_operand(m, ins, 0u, &lhs_op) || lhs_op.kind != OIR_OPERAND_VALUE ||
                !get_operand(m, ins, 1u, &rhs_op) || rhs_op.kind != OIR_OPERAND_VALUE ||
                !get_value(m, lhs_op.reference_id, &lhs_value) ||
                !get_value(m, rhs_op.reference_id, &rhs_value) ||
                lhs_value.type_id != result_value.type_id ||
                !get_type(m, lhs_value.type_id, &lhs_type) ||
                !get_type(m, rhs_value.type_id, &rhs_type) ||
                lhs_type.kind != OIR_MODULE_TYPE_INTEGER ||
                rhs_type.kind != OIR_MODULE_TYPE_INTEGER)
                return 0;
            return 1;
        }
        case OIR_OP_CMP_EQ: case OIR_OP_CMP_NE: case OIR_OP_CMP_LT:
        case OIR_OP_CMP_LE: case OIR_OP_CMP_GT: case OIR_OP_CMP_GE:
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) &&
                get_type(m, result.type_id, &rt) && rt.kind == OIR_MODULE_TYPE_BOOLEAN &&
                get_value_operand(m, ins, 0u, &a) && get_value_operand(m, ins, 1u, &b) &&
                a.type_id == b.type_id && get_type(m, a.type_id, &at) &&
                at.kind != OIR_MODULE_TYPE_POINTER;
        case OIR_OP_CAST: {
            OirModuleOperand target_type;
            OirModuleType cast_type, source_type;
            return ins->result_value_id != 0u && get_value(m, ins->result_value_id, &result) &&
                get_type(m, result.type_id, &rt) && rt.kind != OIR_MODULE_TYPE_FUNCTION &&
                rt.kind != OIR_MODULE_TYPE_POINTER && get_value_operand(m, ins, 0u, &a) &&
                get_type(m, a.type_id, &source_type) &&
                source_type.kind != OIR_MODULE_TYPE_POINTER &&
                get_operand(m, ins, 1u, &target_type) &&
                target_type.kind == OIR_OPERAND_TYPE && target_type.reference_id == result.type_id &&
                get_type(m, target_type.reference_id, &cast_type) &&
                cast_type.kind != OIR_MODULE_TYPE_FUNCTION &&
                cast_type.kind != OIR_MODULE_TYPE_POINTER;
        }
        case OIR_OP_CALL: {
            OirModuleOperand callee_operand;
            OirModuleFunction callee;
            OirModuleFunctionSignature signature;
            uint32_t i;
            if (m->schema_minor < 3u || ins->operand_count == 0u ||
                !get_operand(m, ins, 0u, &callee_operand) ||
                callee_operand.kind != OIR_OPERAND_FUNCTION ||
                !get_function(m, callee_operand.reference_id, &callee) ||
                oir_module_find_function_signature(m, callee.function_type_id,
                    &signature) != OIR_STATUS_OK ||
                signature.calling_convention !=
                    OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL ||
                ins->operand_count != signature.parameter_count + 1u)
                return 0;
            for (i = 0u; i < signature.parameter_count; ++i) {
                OirModuleValue argument;
                uint32_t expected_type;
                if (!get_value_operand(m, ins, i + 1u, &argument) ||
                    oir_module_get_parameter_type_id(m,
                        signature.first_parameter_type + i,
                        &expected_type) != OIR_STATUS_OK ||
                    argument.type_id != expected_type)
                    return 0;
            }
            if (signature.return_type_id == 0u)
                return ins->result_value_id == 0u;
            return ins->result_value_id != 0u &&
                get_value(m, ins->result_value_id, &result) &&
                result.type_id == signature.return_type_id;
        }
        default: return 1;
    }
}

static uint32_t validate_instruction_type_records(const OirModuleView* m, OirVerifyFailure* failures, uint32_t capacity, uint32_t* omitted) {
    uint32_t i, count = 0u;
    if (omitted) *omitted = 0u;
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        int fetched = oir_module_get_instruction(m, i, &ins) == OIR_STATUS_OK;
        int contract = fetched ? validate_instruction_type_contract(m, &ins) : 0;
        if (!fetched || !contract) {
            if (count < capacity) {
                memset(&failures[count], 0, sizeof(failures[count]));
                failures[count].code = OIR_VERIFY_DIAG_OPCODE_TYPE;
                failures[count].instruction_id = i + 1u;
                if (oir_module_get_instruction(m, i, &ins) == OIR_STATUS_OK) failures[count].block_id = ins.block_id;
                ++count;
            } else if (omitted && *omitted != UINT32_MAX) ++(*omitted);
        }
    }
    return count;
}
static int bit_get(const uint64_t* bits, uint32_t id) {
    return (int)((bits[id >> 6] >> (id & 63u)) & UINT64_C(1));
}
static void bit_set(uint64_t* bits, uint32_t id) {
    bits[id >> 6] |= UINT64_C(1) << (id & 63u);
}
static int has_terminator(const OirModuleInstruction* ins) {
    const OirOpcodeDescriptor* d = oir_opcode_lookup(ins->opcode_id);
    return d && (d->flags & OIR_OPCODE_FLAG_TERMINATOR) != 0u;
}

/* Type records are independent: report every malformed entry before
   skipping all passes that consume the type table. */
#define OIR_VERIFY_MAX_TYPE_ERRORS 32u
static uint32_t validate_type_records(const OirModuleView* m,
    OirVerifyFailure* failures, uint32_t capacity, uint32_t* omitted) {
    uint32_t i, count = 0u;
    if (omitted) *omitted = 0u;
    for (i = 0u; i < m->type_count; ++i) {
        OirModuleType t;
        int valid = oir_module_get_type(m, i, &t) == OIR_STATUS_OK;
        if (valid) {
            if (t.kind == OIR_MODULE_TYPE_INTEGER) {
                uint32_t scalar_flags = t.flags & OIR_MODULE_TYPE_FLAG_SCHEMA_17;
                valid = t.bit_width == 8u || t.bit_width == 16u ||
                    t.bit_width == 32u || t.bit_width == 64u ||
                    (m->schema_minor >= 7u && t.bit_width == 128u);
                if (m->schema_minor < 7u && scalar_flags != 0u) valid = 0;
                if ((scalar_flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                        OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)) != 0u ||
                    (scalar_flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                        OIR_MODULE_TYPE_FLAG_RUNE)) ==
                        (OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE) ||
                    ((scalar_flags & OIR_MODULE_TYPE_FLAG_CHAR) != 0u &&
                        (t.bit_width != 8u ||
                         (t.flags & OIR_MODULE_TYPE_FLAG_SIGNED) != 0u)) ||
                    ((scalar_flags & OIR_MODULE_TYPE_FLAG_RUNE) != 0u &&
                        (t.bit_width != 32u ||
                         (t.flags & OIR_MODULE_TYPE_FLAG_SIGNED) != 0u)))
                    valid = 0;
            } else if (t.kind == OIR_MODULE_TYPE_FLOAT) {
                uint32_t family_flags = t.flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                    OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL);
                valid = t.bit_width == 32u || t.bit_width == 64u ||
                    (m->schema_minor >= 7u && t.bit_width == 128u);
                if (m->schema_minor >= 7u &&
                    (family_flags == 0u ||
                     family_flags == (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                        OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)))
                    valid = 0;
                if ((t.flags & (OIR_MODULE_TYPE_FLAG_CHAR |
                    OIR_MODULE_TYPE_FLAG_RUNE)) != 0u) valid = 0;
            }
            else if (t.kind == OIR_MODULE_TYPE_BOOLEAN ||
                     t.kind == OIR_MODULE_TYPE_BIT)
                valid = t.bit_width == 1u;
            else if (t.kind == OIR_MODULE_TYPE_BYTE)
                valid = t.bit_width == 8u;
            else if (t.kind == OIR_MODULE_TYPE_POINTER)
                valid = m->schema_minor >= 6u && t.bit_width == 0u;
            else if (t.kind == OIR_MODULE_TYPE_BIT_VECTOR ||
                     t.kind == OIR_MODULE_TYPE_BYTE_BLOCK)
                valid = t.bit_width == 8u || t.bit_width == 16u ||
                    t.bit_width == 32u || t.bit_width == 64u ||
                    t.bit_width == 128u;
            else valid = t.kind == OIR_MODULE_TYPE_FUNCTION;
        }
        if (!valid) {
            if (count < capacity) {
                memset(&failures[count], 0, sizeof(failures[count]));
                failures[count].code = OIR_VERIFY_DIAG_TYPE_RECORD;
                failures[count].type_id = i + 1u;
                ++count;
            } else if (omitted && *omitted != UINT32_MAX) {
                ++(*omitted);
            }
        }
    }
    return count;
}

/* Pass 1: validate block/function ownership and instruction coverage.
   Type records have already passed their independent prerequisite pass. */
static int validate_structure(const OirModuleView* m,
    uint32_t* block_function, uint8_t* covered, OirVerifyFailure* failure) {
    uint32_t i, j, f;

    /* Establish unique block ownership and exact, non-overlapping instruction ranges. */
    for (i = 0u; i < m->block_count; ++i) {
        OirModuleBlock block;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_BLOCK_OWNERSHIP; failure->block_id = i + 1u; }
        if (oir_module_get_block(m, i, &block) != OIR_STATUS_OK ||
            block.id != i + 1u || block.function_id == 0u ||
            block.function_id > m->function_count || block.instruction_count == 0u ||
            block.first_instruction > m->instruction_count ||
            block.instruction_count > m->instruction_count - block.first_instruction)
            return 0;

        block_function[block.id] = block.function_id;
        for (j = 0u; j < block.instruction_count; ++j) {
            uint32_t index = block.first_instruction + j;
            OirModuleInstruction ins;
            if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_INSTRUCTION_COVERAGE; failure->instruction_id = index + 1u; failure->block_id = block.id; failure->function_id = block.function_id; }
            if (covered[index] ||
                oir_module_get_instruction(m, index, &ins) != OIR_STATUS_OK ||
                ins.id != index + 1u || ins.block_id != block.id) return 0;
            covered[index] = 1u;
        }
    }
    for (i = 1u; i <= m->instruction_count; ++i) {
        if (!covered[i - 1u]) {
            if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_INSTRUCTION_COVERAGE; failure->instruction_id = i; }
            return 0;
        }
    }

    /* Functions must have a valid function type and an entry block they own. */
    for (f = 0u; f < m->function_count; ++f) {
        OirModuleFunction fn;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_FUNCTION_ENTRY; failure->function_id = f + 1u; }
        OirModuleType ft;
        if (oir_module_get_function(m, f, &fn) != OIR_STATUS_OK ||
            fn.id != f + 1u || !get_type(m, fn.function_type_id, &ft) ||
            ft.kind != OIR_MODULE_TYPE_FUNCTION || fn.entry_block_id == 0u ||
            fn.entry_block_id > m->block_count ||
            block_function[fn.entry_block_id] != fn.id) return 0;
        /* A valid owned entry block already proves that this function owns
           at least one block. Avoid rescanning the full block table per function. */
        if (failure) failure->block_id = fn.entry_block_id;
    }

    return 1;
}

static int get_block_parameter_at(const OirModuleView* m, uint32_t block_id,
    uint32_t parameter_index, OirModuleBlockParameter* out) {
    uint32_t lo = 0u, hi;
    if (!m || m->schema_minor < 5u || !out) return 0;
    hi = m->block_parameter_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModuleBlockParameter p;
        if (oir_module_get_block_parameter(m, mid, &p) != OIR_STATUS_OK) return 0;
        if (p.block_id < block_id ||
            (p.block_id == block_id && p.parameter_index < parameter_index)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= m->block_parameter_count ||
        oir_module_get_block_parameter(m, lo, out) != OIR_STATUS_OK) return 0;
    return out->block_id == block_id && out->parameter_index == parameter_index;
}

/* SSA value records can be checked independently once type records are valid.
   Collect bounded record-local errors before building definition lookup tables. */
static uint32_t validate_ssa_value_records(const OirModuleView* m,
    OirVerifyFailure* failures, uint32_t capacity, uint32_t* omitted) {
    uint32_t i, count = 0u;
    uint8_t* parameter_seen = NULL;
    if (omitted) *omitted = 0u;
    if (m->schema_minor >= 5u) {
        parameter_seen = (uint8_t*)calloc((size_t)m->value_count + 1u, 1u);
        if (!parameter_seen) { if (omitted) *omitted = UINT32_MAX; return 0u; }
        for (i = 0u; i < m->block_parameter_count; ++i) {
            OirModuleBlockParameter p;
            if (oir_module_get_block_parameter(m, i, &p) != OIR_STATUS_OK ||
                p.value_id == 0u || p.value_id > m->value_count || parameter_seen[p.value_id]) {
                free(parameter_seen); if (omitted) *omitted = UINT32_MAX; return 0u;
            }
            parameter_seen[p.value_id] = 1u;
        }
    }
    for (i = 0u; i < m->value_count; ++i) {
        OirModuleValue value;
        OirModuleType value_type;
        OirModuleInstruction definition;
        int valid = oir_module_get_value(m, i, &value) == OIR_STATUS_OK;
        if (valid) {
            if (value.id == i + 1u && get_type(m, value.type_id, &value_type) &&
                value_type.kind != OIR_MODULE_TYPE_FUNCTION) {
                if (value.defining_instruction_id == 0u && m->schema_minor >= 5u) {
                    valid = parameter_seen && parameter_seen[value.id];
                } else {
                    if (m->schema_minor >= 5u && parameter_seen && parameter_seen[value.id]) valid = 0;
                    else
                    valid = value.defining_instruction_id != 0u &&
                        value.defining_instruction_id <= m->instruction_count &&
                        oir_module_get_instruction(m,
                            value.defining_instruction_id - 1u, &definition) == OIR_STATUS_OK &&
                        definition.result_value_id == value.id;
                }
            } else valid = 0;
        }
        if (!valid) {
            if (count < capacity) {
                memset(&failures[count], 0, sizeof(failures[count]));
                failures[count].code = OIR_VERIFY_DIAG_SSA_DEFINITION;
                failures[count].value_id = i + 1u;
                ++count;
            } else if (omitted && *omitted != UINT32_MAX) {
                ++(*omitted);
            }
        }
    }
    free(parameter_seen);
    return count;
}

/* Once every SSA value record is valid, independently verify the reverse
   instruction -> value links. A value may have one defining instruction only;
   duplicate result references are instruction-local failures and can be bounded. */
static uint32_t validate_instruction_result_records(const OirModuleView* m,
    OirVerifyFailure* failures, uint32_t capacity, uint32_t* omitted) {
    uint32_t i, count = 0u;
    if (omitted) *omitted = 0u;
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction instruction;
        OirModuleValue value;
        int valid = oir_module_get_instruction(m, i, &instruction) == OIR_STATUS_OK;
        if (valid && instruction.result_value_id != 0u) {
            valid = get_value(m, instruction.result_value_id, &value) &&
                value.defining_instruction_id == instruction.id;
            if (!valid) {
                if (count < capacity) {
                    memset(&failures[count], 0, sizeof(failures[count]));
                    failures[count].code = OIR_VERIFY_DIAG_SSA_DEFINITION;
                    failures[count].instruction_id = i + 1u;
                    failures[count].value_id = instruction.result_value_id;
                    ++count;
                } else if (omitted && *omitted != UINT32_MAX) {
                    ++(*omitted);
                }
            }
        }
    }
    return count;
}

/* Pass 2: validate the SSA value table and build definition lookup tables. */
static int validate_ssa_definitions(const OirModuleView* m,
    uint32_t* definition_instruction, uint32_t* definition_block,
    OirVerifyFailure* failure) {
    uint32_t i;
    uint32_t* parameter_blocks = NULL;

    if (m->schema_minor >= 5u) {
        parameter_blocks = (uint32_t*)calloc((size_t)m->value_count + 1u, sizeof(uint32_t));
        if (!parameter_blocks) return 0;
        for (i = 0u; i < m->block_parameter_count; ++i) {
            OirModuleBlockParameter p;
            if (oir_module_get_block_parameter(m, i, &p) != OIR_STATUS_OK ||
                !p.value_id || p.value_id > m->value_count || parameter_blocks[p.value_id]) {
                free(parameter_blocks); return 0;
            }
            parameter_blocks[p.value_id] = p.block_id;
        }
    }

    /* Every value has exactly one matching definition record. */
    for (i = 0u; i < m->value_count; ++i) {
        OirModuleValue v;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_SSA_DEFINITION; failure->value_id = i + 1u; }
        OirModuleType value_type;
        OirModuleInstruction def;
        if (oir_module_get_value(m, i, &v) != OIR_STATUS_OK ||
            v.id != i + 1u || !get_type(m, v.type_id, &value_type) ||
            value_type.kind == OIR_MODULE_TYPE_FUNCTION) { free(parameter_blocks); return 0; }
        if (v.defining_instruction_id == 0u) {
            uint32_t parameter_block = parameter_blocks ? parameter_blocks[v.id] : 0u;
            if (m->schema_minor < 5u || !parameter_block || parameter_block > m->block_count) {
                free(parameter_blocks); return 0;
            }
            definition_instruction[v.id] = 0u;
            definition_block[v.id] = parameter_block;
        } else {
            if (v.defining_instruction_id > m->instruction_count ||
                oir_module_get_instruction(m, v.defining_instruction_id - 1u, &def) != OIR_STATUS_OK ||
                def.result_value_id != v.id) { free(parameter_blocks); return 0; }
            definition_instruction[v.id] = v.defining_instruction_id;
            definition_block[v.id] = def.block_id;
        }
    }
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        OirModuleValue result;
        if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK) { free(parameter_blocks); return 0; }
        if (ins.result_value_id != 0u) {
            if (!get_value(m, ins.result_value_id, &result) ||
                result.defining_instruction_id != ins.id ||
                definition_instruction[ins.result_value_id] != ins.id) { free(parameter_blocks); return 0; }
        }
    }

    free(parameter_blocks);
    return 1;
}

/* Pass 3: validate opcode shape/types and collect CFG predecessor edges. */
static int validate_instructions(const OirModuleView* m,
    const uint32_t* block_function, uint64_t* pred, size_t words,
    OirVerifyFailure* failure) {
    uint32_t i, j;

    /* Validate opcode-specific types and collect CFG predecessor edges. */
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_OPCODE_TYPE; failure->instruction_id = i + 1u; }
        OirModuleValue a, b, result;
        OirModuleType at, bt, rt;
        uint32_t target_a, target_b;
        const OirOpcodeDescriptor* desc;
        if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK ||
            ins.block_id == 0u || ins.block_id > m->block_count) return 0;
        if (failure) { failure->block_id = ins.block_id; failure->function_id = block_function[ins.block_id]; }
        uint32_t operand_kinds[255];
        desc = oir_opcode_lookup(ins.opcode_id);
        if (!desc || ins.operand_count > 255u) return 0;
        for (j = 0u; j < ins.operand_count; ++j) {
            OirModuleOperand operand;
            if (!get_operand(m, &ins, j, &operand)) return 0;
            operand_kinds[j] = operand.kind;
        }
        if (failure) failure->code = OIR_VERIFY_DIAG_OPCODE_SHAPE;
        if (!oir_opcode_validate_shape(ins.opcode_id, operand_kinds,
            ins.operand_count, ins.result_value_id != 0u)) return 0;
        if (failure) failure->code = OIR_VERIFY_DIAG_OPCODE_TYPE;
        if (!validate_instruction_type_contract(m, &ins)) return 0;
        if (ins.result_value_id && (!get_value(m, ins.result_value_id, &result) ||
            !get_type(m, result.type_id, &rt))) return 0;
        if (!ins.result_value_id) memset(&rt, 0, sizeof(rt));

        switch (ins.opcode_id) {
            case OIR_OP_CONST_INT: case OIR_OP_CONST_FLOAT:
            case OIR_OP_CONST_BOOL: case OIR_OP_ADD: case OIR_OP_SUB:
            case OIR_OP_MUL: case OIR_OP_DIV: case OIR_OP_REM:
            case OIR_OP_NEG: case OIR_OP_BIT_AND: case OIR_OP_BIT_OR:
            case OIR_OP_BIT_XOR: case OIR_OP_BIT_NOT:
            case OIR_OP_BIT_SHL: case OIR_OP_BIT_SHR:
            case OIR_OP_CMP_EQ: case OIR_OP_CMP_NE:
            case OIR_OP_CMP_LT: case OIR_OP_CMP_LE: case OIR_OP_CMP_GT:
            case OIR_OP_CMP_GE: case OIR_OP_CAST:
                break;
            case OIR_OP_CALL: {
                OirModuleOperand callee;
                if (!get_operand(m, &ins, 0u, &callee) ||
                    callee.kind != OIR_OPERAND_FUNCTION || callee.reference_id == 0u ||
                    callee.reference_id > m->function_count) return 0;
                break;
            }
            case OIR_OP_LOAD:
                if (!ins.result_value_id || !get_value_operand(m, &ins, 0u, &a)) return 0;
                break;
            case OIR_OP_STORE:
                /* Pointer/value type compatibility is deferred until the
                   memory and pointer type model is part of the OIR schema. */
                if (ins.result_value_id || !get_value_operand(m, &ins, 0u, &a) ||
                    !get_value_operand(m, &ins, 1u, &b)) return 0;
                break;
            case OIR_OP_BRANCH:
                if (failure) failure->code = OIR_VERIFY_DIAG_CFG_EDGE;
                if (ins.result_value_id || !get_block_operand(m, &ins, 0u, &target_a) ||
                    block_function[target_a] != block_function[ins.block_id]) return 0;
                bit_set(pred + (size_t)target_a * words, ins.block_id);
                break;
            case OIR_OP_COND_BRANCH:
                if (failure) failure->code = OIR_VERIFY_DIAG_CFG_EDGE;
                if (ins.result_value_id || !get_value_operand(m, &ins, 0u, &a) ||
                    !get_type(m, a.type_id, &at) || at.kind != OIR_MODULE_TYPE_BOOLEAN ||
                    !get_block_operand(m, &ins, 1u, &target_a) ||
                    !get_block_operand(m, &ins, 2u, &target_b) ||
                    block_function[target_a] != block_function[ins.block_id] ||
                    block_function[target_b] != block_function[ins.block_id]) return 0;
                bit_set(pred + (size_t)target_a * words, ins.block_id);
                bit_set(pred + (size_t)target_b * words, ins.block_id);
                break;
            case OIR_OP_CHECK: {
                OirModuleOperand kind_operand;
                if (!ins.result_value_id ||
                    !get_type(m, result.type_id, &rt) ||
                    rt.kind != OIR_MODULE_TYPE_BOOLEAN ||
                    !get_operand(m, &ins, 0u, &kind_operand) ||
                    kind_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
                    return 0;
                break;
            }
            case OIR_OP_TRAP: {
                OirModuleOperand fault_operand, kind_operand;
                if (ins.result_value_id ||
                    !get_operand(m, &ins, 0u, &fault_operand) ||
                    !get_operand(m, &ins, 1u, &kind_operand) ||
                    fault_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
                    kind_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
                    return 0;
                break;
            }
            case OIR_OP_RETURN:
            case OIR_OP_UNREACHABLE:
                if (ins.result_value_id) return 0;
                break;
            default:
                return 0;
        }
        (void)bt;
    }

    return 1;
}


/* Pass 4a: validate block-parameter definitions, entry signatures and every
   predecessor edge's ordered arguments before dominance/use analysis. */
static uint32_t block_parameter_count(const OirModuleView* m, uint32_t block_id) {
    uint32_t lo = 0u, hi = m->block_parameter_count, first, count = 0u;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModuleBlockParameter p;
        if (oir_module_get_block_parameter(m, mid, &p) != OIR_STATUS_OK) return UINT32_MAX;
        if (p.block_id < block_id) lo = mid + 1u; else hi = mid;
    }
    first = lo;
    while (lo < m->block_parameter_count) {
        OirModuleBlockParameter p;
        if (oir_module_get_block_parameter(m, lo, &p) != OIR_STATUS_OK) return UINT32_MAX;
        if (p.block_id != block_id) break;
        ++count; ++lo;
    }
    (void)first;
    return count;
}

static int validate_block_parameter_contracts(const OirModuleView* m,
    const uint32_t* block_function, const uint64_t* pred, size_t words,
    OirVerifyFailure* failure) {
    uint32_t i, f, edge_index = 0u;
    if (m->schema_minor < 5u) return 1;
    for (i = 0u; i < m->block_parameter_count; ++i) {
        OirModuleBlockParameter p;
        OirModuleBlock block;
        OirModuleValue value;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_SSA_DEFINITION; }
        if (oir_module_get_block_parameter(m, i, &p) != OIR_STATUS_OK ||
            p.block_id == 0u || p.block_id > m->block_count ||
            p.value_id == 0u || p.value_id > m->value_count || p.flags != 0u ||
            oir_module_get_block(m, p.block_id - 1u, &block) != OIR_STATUS_OK ||
            oir_module_get_value(m, p.value_id - 1u, &value) != OIR_STATUS_OK ||
            value.defining_instruction_id != 0u ||
            block_function[p.block_id] != block.function_id) return 0;
        if (failure) { failure->block_id = p.block_id; failure->function_id = block.function_id; failure->value_id = p.value_id; }
    }
    for (f = 0u; f < m->function_count; ++f) {
        OirModuleFunction fn;
        OirModuleFunctionSignature sig;
        uint32_t count, j;
        if (oir_module_get_function(m, f, &fn) != OIR_STATUS_OK ||
            oir_module_find_function_signature(m, fn.function_type_id, &sig) != OIR_STATUS_OK)
            return 0;
        count = block_parameter_count(m, fn.entry_block_id);
        if (count == UINT32_MAX || count != sig.parameter_count) {
            if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_SSA_DEFINITION; failure->function_id = fn.id; failure->block_id = fn.entry_block_id; }
            return 0;
        }
        for (j = 0u; j < count; ++j) {
            OirModuleBlockParameter p;
            OirModuleValue value;
            uint32_t expected_type = 0u;
            if (!get_block_parameter_at(m, fn.entry_block_id, j, &p)) return 0;
            if (oir_module_get_value(m, p.value_id - 1u, &value) != OIR_STATUS_OK ||
                oir_module_get_parameter_type_id(m, sig.first_parameter_type + j, &expected_type) != OIR_STATUS_OK ||
                value.type_id != expected_type) {
                if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_SSA_DEFINITION; failure->function_id = fn.id; failure->block_id = fn.entry_block_id; failure->value_id = p.value_id; }
                return 0;
            }
        }
    }
    for (i = 1u; i <= m->block_count; ++i) {
        OirModuleBlock b;
        uint32_t count = block_parameter_count(m, i);
        uint64_t* predecessors = (uint64_t*)(pred + (size_t)i * words);
        uint32_t j;
        int has_predecessor = 0;
        if (count == UINT32_MAX || oir_module_get_block(m, i - 1u, &b) != OIR_STATUS_OK) return 0;
        for (j = 1u; j <= m->block_count; ++j) if (bit_get(predecessors, j)) { has_predecessor = 1; break; }
        {
            OirModuleFunction owner;
            if (oir_module_get_function(m, b.function_id - 1u, &owner) != OIR_STATUS_OK) return 0;
            if (owner.entry_block_id == i && has_predecessor) {
                if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_CFG_EDGE; failure->block_id=i; failure->function_id=b.function_id; }
                return 0;
            }
            if (count && !has_predecessor && owner.entry_block_id != i) {
                if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_CFG_EDGE; failure->block_id=i; failure->function_id=b.function_id; }
                return 0;
            }
        }
    }
    /* Every edge is visited in instruction/successor order; the encoded table
       must contain exactly the target block's ordered parameter values. */
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction term;
        uint32_t succ_count = 0u, succ;
        if (oir_module_get_instruction(m, i, &term) != OIR_STATUS_OK) return 0;
        if (term.opcode_id == OIR_OP_BRANCH) succ_count = 1u;
        else if (term.opcode_id == OIR_OP_COND_BRANCH) succ_count = 2u;
        for (succ = 0u; succ < succ_count; ++succ) {
            uint32_t target = 0u, expected, arg = 0u;
            if (!get_block_operand(m, &term, term.opcode_id == OIR_OP_BRANCH ? 0u : succ + 1u, &target)) return 0;
            expected = block_parameter_count(m, target);
            if (expected == UINT32_MAX) return 0;
            while (edge_index < m->edge_argument_count) {
                OirModuleEdgeArgument edge;
                if (oir_module_get_edge_argument(m, edge_index, &edge) != OIR_STATUS_OK) return 0;
                if (edge.terminator_instruction_id != term.id || edge.successor_index != succ) break;
                if (arg >= expected || edge.argument_index != arg) return 0;
                {
                    OirModuleBlockParameter target_parameter;
                    OirModuleValue incoming, parameter_value;
                    if (!get_block_parameter_at(m, target, arg, &target_parameter) ||
                        oir_module_get_value(m, edge.value_id - 1u, &incoming) != OIR_STATUS_OK ||
                        oir_module_get_value(m, target_parameter.value_id - 1u, &parameter_value) != OIR_STATUS_OK ||
                        incoming.type_id != parameter_value.type_id) {
                        if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_CFG_EDGE; failure->instruction_id=term.id; failure->block_id=target; failure->value_id=edge.value_id; }
                        return 0;
                    }
                }
                ++arg; ++edge_index;
            }
            if (arg != expected) { if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_CFG_EDGE; failure->instruction_id=term.id; failure->block_id=target; } return 0; }
        }
    }
    if (edge_index != m->edge_argument_count) {
        if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_CFG_EDGE; }
        return 0;
    }
    return 1;
}

/* Pass 4: enforce exactly one final terminator in every basic block. */
static int validate_terminators(const OirModuleView* m, OirVerifyFailure* failure) {
    uint32_t i, j;

    /* A block has exactly one final terminator; no instruction may follow it. */
    for (i = 1u; i <= m->block_count; ++i) {
        OirModuleBlock b;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_TERMINATOR; failure->block_id = i; }
        OirModuleInstruction last;
        if (oir_module_get_block(m, i - 1u, &b) != OIR_STATUS_OK ||
            oir_module_get_instruction(m, b.first_instruction + b.instruction_count - 1u,
                &last) != OIR_STATUS_OK) return 0;
        if (failure) failure->instruction_id = last.id;
        if (!has_terminator(&last)) return 0;
        for (j = 0u; j + 1u < b.instruction_count; ++j) {
            OirModuleInstruction ins;
            if (oir_module_get_instruction(m, b.first_instruction + j, &ins) != OIR_STATUS_OK ||
                has_terminator(&ins)) return 0;
        }
    }

    return 1;
}

/* Pass 5: compute reachability and dominators for each function. */
static int validate_dominance(const OirModuleView* m,
    const uint32_t* block_function, const uint64_t* pred, uint64_t* dom,
    uint8_t* reachable, uint32_t* queue, size_t words,
    OirVerifyFailure* failure) {
    uint32_t f, j;
    /* 8192 blocks require at most 129 words; keep the scratch row bounded
       and avoid heap allocation inside the iterative fixed-point loop. */
    uint64_t temp[OIR_VERIFY_MAX_DOM_WORDS];

    /* Per-function reachability and iterative dominators for SSA use validation. */
    for (f = 0u; f < m->function_count; ++f) {
        OirModuleFunction fn;
        uint32_t head = 0u, tail = 0u, b;
        int changed = 1;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_DOMINANCE; failure->function_id = f + 1u; }
        if (oir_module_get_function(m, f, &fn) != OIR_STATUS_OK) return 0;
        memset(reachable, 0, (size_t)m->block_count + 1u);
        queue[tail++] = fn.entry_block_id;
        reachable[fn.entry_block_id] = 1u;
        while (head < tail) {
            uint32_t current = queue[head++];
            if (failure) failure->block_id = current;
            OirModuleBlock cb;
            OirModuleInstruction term;
            uint32_t targets[2], count = 0u, k;
            if (oir_module_get_block(m, current - 1u, &cb) != OIR_STATUS_OK ||
                oir_module_get_instruction(m,
                    cb.first_instruction + cb.instruction_count - 1u, &term) != OIR_STATUS_OK) return 0;
            if (term.opcode_id == OIR_OP_BRANCH) {
                if (!get_block_operand(m, &term, 0u, &targets[count++])) return 0;
            } else if (term.opcode_id == OIR_OP_COND_BRANCH) {
                if (!get_block_operand(m, &term, 1u, &targets[count++]) ||
                    !get_block_operand(m, &term, 2u, &targets[count++])) return 0;
            }
            for (k = 0u; k < count; ++k) {
                uint32_t t = targets[k];
                if (failure) failure->block_id = t;
                if (block_function[t] != fn.id) return 0;
                if (!reachable[t]) { reachable[t] = 1u; queue[tail++] = t; }
            }
        }
        for (b = 1u; b <= m->block_count; ++b) {
            uint64_t* row = dom + (size_t)b * words;
            if (block_function[b] != fn.id) continue;
            if (reachable[b]) {
                for (j = 1u; j <= m->block_count; ++j)
                    if (block_function[j] == fn.id && reachable[j]) bit_set(row, j);
            } else {
                /* Unreachable blocks remain independently verifiable. They
                   cannot dominate another block or consume external SSA defs. */
                memset(row, 0, words * sizeof(uint64_t));
                bit_set(row, b);
            }
            if (b == fn.entry_block_id) {
                memset(row, 0, words * sizeof(uint64_t));
                bit_set(row, b);
            }
        }
        while (changed) {
            changed = 0;
            for (b = 1u; b <= m->block_count; ++b) {
                uint64_t* row = dom + (size_t)b * words;
                const uint64_t* pred_row;
                int have_pred = 0;
                if (block_function[b] != fn.id || b == fn.entry_block_id || !reachable[b]) continue;
                if (failure) failure->block_id = b;
                memset(temp, 0xFF, words * sizeof(uint64_t));
                pred_row = pred + (size_t)b * words;
                for (j = 1u; j <= m->block_count; ++j) {
                    if (bit_get(pred_row, j) && reachable[j]) {
                        uint32_t k;
                        uint64_t* pdom = dom + (size_t)j * words;
                        for (k = 0u; k < words; ++k) temp[k] &= pdom[k];
                        have_pred = 1;
                    }
                }
                if (!have_pred) return 0;
                bit_set(temp, b);
                if (memcmp(row, temp, words * sizeof(uint64_t)) != 0) {
                    memcpy(row, temp, words * sizeof(uint64_t));
                    changed = 1;
                }
            }
        }
    }

    return 1;
}

/* Pass 6: validate local SSA order and cross-block dominance for every use. */
static int validate_ssa_uses(const OirModuleView* m,
    const uint32_t* block_function, const uint32_t* definition_instruction,
    const uint32_t* definition_block, const uint64_t* dom, size_t words,
    uint32_t* use_count, OirVerifyFailure* failure) {
    uint32_t i, j;

    /* Validate every SSA use: local definitions precede uses; external-block
       definitions must dominate the use block. */
    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_SSA_USE; failure->instruction_id = i + 1u; }
        if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK) return 0;
        if (failure) { failure->block_id = ins.block_id; failure->function_id = block_function[ins.block_id]; }
        for (j = 0u; j < ins.operand_count; ++j) {
            OirModuleOperand op;
            if (!get_operand(m, &ins, j, &op)) return 0;
            if (op.kind == OIR_OPERAND_VALUE) {
                OirModuleValue v;
                uint32_t def_id, def_block;
                if (failure) failure->value_id = op.reference_id;
                if (!get_value(m, op.reference_id, &v)) return 0;
                def_id = definition_instruction[v.id];
                def_block = definition_block[v.id];
                if (def_id != 0u && def_block == ins.block_id && def_id >= ins.id) return 0;
                if (def_block != ins.block_id &&
                    !bit_get(dom + (size_t)ins.block_id * words, def_block)) return 0;
                if (use_count[op.reference_id] == UINT32_MAX) return 0;
                use_count[op.reference_id]++;
            }
        }
    }

    /* Edge arguments are SSA uses at the end of their predecessor block. */
    if (m->schema_minor >= 5u) {
        uint32_t edge_index;
        for (edge_index = 0u; edge_index < m->edge_argument_count; ++edge_index) {
            OirModuleEdgeArgument edge;
            OirModuleInstruction term;
            OirModuleValue value;
            uint32_t def_id, def_block;
            if (failure) { memset(failure,0,sizeof(*failure)); failure->code=OIR_VERIFY_DIAG_SSA_USE; }
            if (oir_module_get_edge_argument(m, edge_index, &edge) != OIR_STATUS_OK ||
                oir_module_get_instruction(m, edge.terminator_instruction_id - 1u, &term) != OIR_STATUS_OK ||
                !get_value(m, edge.value_id, &value)) return 0;
            if (failure) { failure->instruction_id=term.id; failure->block_id=term.block_id; failure->function_id=block_function[term.block_id]; failure->value_id=edge.value_id; }
            def_id = definition_instruction[value.id];
            def_block = definition_block[value.id];
            if (def_id != 0u && def_block == term.block_id && def_id >= term.id) return 0;
            if (def_block != term.block_id &&
                !bit_get(dom + (size_t)term.block_id * words, def_block)) return 0;
            if (use_count[value.id] == UINT32_MAX) return 0;
            use_count[value.id]++;
        }
    }
    return 1;
}


static int runtime_check_failure(OirVerifyFailure* failure,
    uint32_t instruction_id, uint32_t block_id) {
    if (failure) {
        memset(failure, 0, sizeof(*failure));
        failure->code = OIR_VERIFY_DIAG_RUNTIME_CHECK;
        failure->instruction_id = instruction_id;
        failure->block_id = block_id;
    }
    return 0;
}

/* Runtime checks are verified only after CFG, dominance and SSA are valid.
   The failure edge terminates directly in TRAP, so it cannot rejoin the
   protected path. Existing predecessor/dominator data is reused unchanged. */
static int validate_runtime_check_obligations(const OirModuleView* m,
    const uint32_t* block_function, const uint64_t* pred,
    const uint64_t* dom, size_t words,
    const uint32_t* use_count, OirVerifyFailure* failure) {
    uint8_t* guard_owner = NULL;
    uint32_t i;
    int ok = 0;

    if (!m || !block_function || !pred || !dom || !use_count)
        return runtime_check_failure(failure, 0u, 0u);

    /* Legacy schemas cannot carry CHECK/TRAP provenance; their codec already
       rejects those opcodes. Keep their pre-runtime-check verification path. */
    if (m->schema_minor < 4u) return 1;

    if (m->runtime_check_obligation_count == 0u) {
        for (i = 0u; i < m->instruction_count; ++i) {
            OirModuleInstruction ins;
            if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK)
                return runtime_check_failure(failure, i + 1u, 0u);
            if (ins.opcode_id == OIR_OP_CHECK || ins.opcode_id == OIR_OP_TRAP)
                return runtime_check_failure(failure, ins.id, ins.block_id);
        }
        return 1;
    }

    if (m->check_registry_major != OIR_RUNTIME_CHECK_REGISTRY_MAJOR ||
        m->check_registry_minor > OIR_RUNTIME_CHECK_REGISTRY_MINOR ||
        m->fault_registry_major != OIR_RUNTIME_FAULT_REGISTRY_MAJOR ||
        m->fault_registry_minor > OIR_RUNTIME_FAULT_REGISTRY_MINOR)
        return runtime_check_failure(failure, 0u, 0u);

    guard_owner = (uint8_t*)calloc((size_t)m->instruction_count + 1u, 1u);
    if (!guard_owner) {
        if (failure) {
            memset(failure, 0, sizeof(*failure));
            failure->code = OIR_VERIFY_DIAG_INTERNAL_WORKSPACE;
        }
        return 0;
    }

    for (i = 0u; i < m->runtime_check_obligation_count; ++i) {
        OirModuleRuntimeCheckObligation obligation;
        OirModuleInstruction check, branch, trap, subject;
        OirModuleBlock success_block_record, failure_block_record;
        OirModuleOperand operand, branch_condition, success_target, failure_target;
        OirModuleOperand trap_fault, trap_kind;
        const OirRuntimeCheckKindDescriptor* check_desc;
        const OirRuntimeFaultDescriptor* fault_desc;
        OirModuleValue checked_value, check_result;
        OirModuleType checked_type, check_result_type;
        uint32_t operand_kinds[OIR_RUNTIME_CHECK_MAX_OPERANDS];
        uint32_t j, success_block, failure_block;
        int valid = 1;

        if (oir_module_get_runtime_check_obligation(m, i, &obligation) != OIR_STATUS_OK)
            { runtime_check_failure(failure, 0u, 0u); goto done; }
        check_desc = oir_runtime_check_kind_lookup(obligation.check_kind_id);
        if (!check_desc ||
            obligation.check_instruction_id == obligation.branch_instruction_id ||
            obligation.check_instruction_id == obligation.trap_instruction_id ||
            obligation.branch_instruction_id == obligation.trap_instruction_id ||
            guard_owner[obligation.check_instruction_id] ||
            guard_owner[obligation.branch_instruction_id] ||
            guard_owner[obligation.trap_instruction_id]) {
            runtime_check_failure(failure, obligation.check_instruction_id, 0u);
            goto done;
        }
        if (oir_module_get_instruction(m, obligation.check_instruction_id - 1u,
                &check) != OIR_STATUS_OK ||
            oir_module_get_instruction(m, obligation.branch_instruction_id - 1u,
                &branch) != OIR_STATUS_OK ||
            oir_module_get_instruction(m, obligation.trap_instruction_id - 1u,
                &trap) != OIR_STATUS_OK ||
            oir_module_get_instruction(m, obligation.subject_instruction_id - 1u,
                &subject) != OIR_STATUS_OK ||
            check.opcode_id != OIR_OP_CHECK ||
            branch.opcode_id != OIR_OP_COND_BRANCH ||
            trap.opcode_id != OIR_OP_TRAP ||
            subject.opcode_id == OIR_OP_CHECK || subject.opcode_id == OIR_OP_TRAP ||
            subject.opcode_id == OIR_OP_COND_BRANCH) {
            runtime_check_failure(failure, obligation.check_instruction_id, 0u);
            goto done;
        }
        if (check.block_id != branch.block_id || check.id >= branch.id ||
            check.operand_count < 2u ||
            !get_operand(m, &check, 0u, &operand) ||
            operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
            operand.immediate != obligation.check_kind_id ||
            check.operand_count != (uint32_t)check_desc->operand_count + 1u ||
            !check.result_value_id ||
            !get_value(m, check.result_value_id, &check_result) ||
            !get_type(m, check_result.type_id, &check_result_type) ||
            check_result_type.kind != OIR_MODULE_TYPE_BOOLEAN ||
            use_count[check.result_value_id] != 1u ||
            (check_desc->flags & OIR_RUNTIME_CHECK_FLAG_NON_TRAPPING_PREDICATE) == 0u) {
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        }
        for (j = 0u; j < check_desc->operand_count; ++j) {
            OirModuleOperand op;
            if (!get_operand(m, &check, j + 1u, &op)) {
                valid = 0;
                break;
            }
            operand_kinds[j] = op.kind;
        }
        if (!valid || !oir_runtime_check_validate_shape(obligation.check_kind_id,
                operand_kinds, check_desc->operand_count)) {
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        }
        if (check_desc->checked_value_operand >= check_desc->operand_count ||
            !get_operand(m, &check, (uint32_t)check_desc->checked_value_operand + 1u,
                &operand) ||
            operand.kind != OIR_OPERAND_VALUE ||
            operand.reference_id != obligation.checked_value_id ||
            !get_value(m, obligation.checked_value_id, &checked_value) ||
            !get_type(m, checked_value.type_id, &checked_type)) {
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        }
        if (check_desc->constraint_type_operand != OIR_RUNTIME_CHECK_NO_OPERAND) {
            OirModuleType constraint_type;
            if (!get_operand(m, &check,
                    (uint32_t)check_desc->constraint_type_operand + 1u, &operand) ||
                operand.kind != OIR_OPERAND_TYPE ||
                operand.reference_id != obligation.constraint_type_id ||
                !get_type(m, obligation.constraint_type_id, &constraint_type) ||
                constraint_type.kind == OIR_MODULE_TYPE_FUNCTION) {
                runtime_check_failure(failure, check.id, check.block_id);
                goto done;
            }
        } else if (obligation.constraint_type_id != 0u) {
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        }
        if (check_desc->constraint_type_value_operand != OIR_RUNTIME_CHECK_NO_OPERAND) {
            if (!get_operand(m, &check,
                    (uint32_t)check_desc->constraint_type_value_operand + 1u, &operand) ||
                operand.kind != OIR_OPERAND_VALUE || obligation.constraint_type_id != 0u) {
                runtime_check_failure(failure, check.id, check.block_id);
                goto done;
            }
        }

        /* Initial language-specific type rules. New checks must add an explicit
           rule here before their registry IDs can be accepted as executable. */
        if (obligation.check_kind_id == OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE) {
            OirModuleType source_type, target_type;
            OirModuleOperand cast_target_type;
            /* The initial scalar obligation represents a checked conversion.
               Bind the semantic target type to the exact CAST instruction;
               merely checking the same source value is not sufficient. */
            if (subject.opcode_id != OIR_OP_CAST ||
                obligation.subject_operand_ordinal != 0u ||
                !get_operand(m, &subject, 1u, &cast_target_type) ||
                cast_target_type.kind != OIR_OPERAND_TYPE ||
                cast_target_type.reference_id != obligation.constraint_type_id ||
                !get_type(m, checked_value.type_id, &source_type) ||
                (source_type.kind != OIR_MODULE_TYPE_INTEGER &&
                 source_type.kind != OIR_MODULE_TYPE_BYTE) ||
                !get_type(m, obligation.constraint_type_id, &target_type) ||
                (target_type.kind != OIR_MODULE_TYPE_INTEGER &&
                 target_type.kind != OIR_MODULE_TYPE_BYTE)) {
                runtime_check_failure(failure, check.id, check.block_id);
                goto done;
            }
        } else if (obligation.check_kind_id == OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS) {
            /* OIR_MODULE has no length-bearing UTF-8 string type yet. Reject
               this descriptor until byte length and embedded-NUL semantics
               can be proven from the value's declared representation. */
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        } else {
            runtime_check_failure(failure, check.id, check.block_id);
            goto done;
        }

        if (!get_operand(m, &branch, 0u, &branch_condition) ||
            branch_condition.kind != OIR_OPERAND_VALUE ||
            branch_condition.reference_id != check.result_value_id ||
            !get_operand(m, &branch, 1u, &success_target) ||
            !get_operand(m, &branch, 2u, &failure_target) ||
            success_target.kind != OIR_OPERAND_BLOCK ||
            failure_target.kind != OIR_OPERAND_BLOCK ||
            success_target.reference_id == failure_target.reference_id) {
            runtime_check_failure(failure, branch.id, branch.block_id);
            goto done;
        }
        success_block = success_target.reference_id;
        failure_block = failure_target.reference_id;
        if (success_block == branch.block_id ||
            success_block == 0u || success_block > m->block_count ||
            failure_block == 0u || failure_block > m->block_count ||
            block_function[success_block] != block_function[branch.block_id] ||
            block_function[failure_block] != block_function[branch.block_id] ||
            !bit_get(dom + (size_t)success_block * words, branch.block_id) ||
            !bit_get(dom + (size_t)subject.block_id * words, success_block) ||
            block_function[subject.block_id] != block_function[branch.block_id] ||
            !get_operand(m, &subject, obligation.subject_operand_ordinal, &operand) ||
            operand.kind != OIR_OPERAND_VALUE ||
            operand.reference_id != obligation.checked_value_id) {
            runtime_check_failure(failure, subject.id, subject.block_id);
            goto done;
        }
        {
            size_t pred_word;
            uint32_t predecessor_count = 0u;
            for (pred_word = 0u; pred_word < words; ++pred_word) {
                uint64_t bits = pred[(size_t)failure_block * words + pred_word];
                while (bits) {
                    bits &= bits - 1u;
                    ++predecessor_count;
                }
            }
            if (predecessor_count != 1u ||
                !bit_get(pred + (size_t)failure_block * words, branch.block_id)) {
                runtime_check_failure(failure, trap.id, trap.block_id);
                goto done;
            }
        }
        if (oir_module_get_block(m, success_block - 1u, &success_block_record) != OIR_STATUS_OK ||
            oir_module_get_block(m, failure_block - 1u, &failure_block_record) != OIR_STATUS_OK ||
            trap.block_id != failure_block || failure_block_record.instruction_count != 1u ||
            failure_block_record.first_instruction != trap.id - 1u ||
            failure_block_record.function_id != block_function[branch.block_id] ||
            success_block_record.function_id != block_function[branch.block_id]) {
            runtime_check_failure(failure, trap.id, trap.block_id);
            goto done;
        }
        if (!get_operand(m, &trap, 0u, &trap_fault) ||
            !get_operand(m, &trap, 1u, &trap_kind) ||
            trap_fault.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
            trap_kind.kind != OIR_OPERAND_INTEGER_IMMEDIATE) {
            runtime_check_failure(failure, trap.id, trap.block_id);
            goto done;
        }
        fault_desc = oir_runtime_fault_lookup((uint32_t)trap_fault.immediate);
        if (trap_fault.immediate > UINT32_MAX || trap_kind.immediate > UINT32_MAX ||
            !fault_desc || trap_kind.immediate != obligation.check_kind_id ||
            fault_desc->fault_id != check_desc->fault_id ||
            fault_desc->check_kind_id != obligation.check_kind_id ||
            !oir_runtime_fault_validate_shape((uint32_t)trap_fault.immediate,
                obligation.check_kind_id, trap.operand_count - 2u) ||
            fault_desc->payload_value_count != trap.operand_count - 2u ||
            obligation.payload_length != 0u) {
            runtime_check_failure(failure, trap.id, trap.block_id);
            goto done;
        }
        for (j = 0u; j < fault_desc->payload_value_count; ++j) {
            OirModuleOperand payload, source;
            uint8_t source_index = fault_desc->payload_source_operand[j];
            if (source_index >= check_desc->operand_count ||
                !get_operand(m, &trap, j + 2u, &payload) ||
                !get_operand(m, &check, (uint32_t)source_index + 1u, &source) ||
                payload.kind != OIR_OPERAND_VALUE ||
                source.kind != OIR_OPERAND_VALUE ||
                payload.reference_id != source.reference_id) {
                runtime_check_failure(failure, trap.id, trap.block_id);
                goto done;
            }
        }

        guard_owner[check.id] = 1u;
        guard_owner[branch.id] = 1u;
        guard_owner[trap.id] = 1u;
    }

    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK) {
            runtime_check_failure(failure, i + 1u, 0u);
            goto done;
        }
        if ((ins.opcode_id == OIR_OP_CHECK || ins.opcode_id == OIR_OP_TRAP) &&
            !guard_owner[ins.id]) {
            runtime_check_failure(failure, ins.id, ins.block_id);
            goto done;
        }
    }
    ok = 1;
done:
    free(guard_owner);
    return ok;
}

static int find_pointer_descriptor(const OirModuleView* m, uint32_t type_id,
    OirModulePointerDescriptor* out) {
    uint32_t lo = 0u, hi = m->pointer_descriptor_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModulePointerDescriptor item;
        if (oir_module_get_pointer_descriptor(m, mid, &item) != OIR_STATUS_OK) return 0;
        if (item.pointer_type_id < type_id) lo = mid + 1u;
        else hi = mid;
    }
    return lo < m->pointer_descriptor_count &&
        oir_module_get_pointer_descriptor(m, lo, out) == OIR_STATUS_OK &&
        out->pointer_type_id == type_id;
}

static int find_address_space(const OirModuleView* m, uint32_t id,
    OirModuleAddressSpace* out) {
    uint32_t lo = 0u, hi = m->address_space_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModuleAddressSpace item;
        if (oir_module_get_address_space(m, mid, &item) != OIR_STATUS_OK) return 0;
        if (item.id < id) lo = mid + 1u;
        else hi = mid;
    }
    return lo < m->address_space_count &&
        oir_module_get_address_space(m, lo, out) == OIR_STATUS_OK &&
        out->id == id;
}

static int find_memory_access(const OirModuleView* m, uint32_t instruction_id,
    OirModuleMemoryAccess* out) {
    uint32_t lo = 0u, hi = m->memory_access_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirModuleMemoryAccess item;
        if (oir_module_get_memory_access(m, mid, &item) != OIR_STATUS_OK) return 0;
        if (item.instruction_id < instruction_id) lo = mid + 1u;
        else hi = mid;
    }
    return lo < m->memory_access_count &&
        oir_module_get_memory_access(m, lo, out) == OIR_STATUS_OK &&
        out->instruction_id == instruction_id;
}

static int memory_effect_failure(OirVerifyFailure* failure,
    uint32_t function_id, uint32_t instruction_id, uint32_t type_id) {
    if (failure) {
        memset(failure, 0, sizeof(*failure));
        failure->code = OIR_VERIFY_DIAG_MEMORY_EFFECT;
        failure->function_id = function_id;
        failure->instruction_id = instruction_id;
        failure->type_id = type_id;
    }
    return 0;
}

/* Schema 1.6 memory/effect proof. This runs only after codec, SSA and CFG
   prerequisites have passed. The producer's function summaries are upper
   bounds; this pass derives effects and propagates them through CALL edges. */
static int validate_memory_effect_contracts(const OirModuleView* m,
    const uint32_t* block_function, OirVerifyFailure* failure) {
    uint32_t *effects = NULL, *call_head = NULL, *call_caller = NULL;
    uint32_t *call_next = NULL, *queue = NULL;
    uint8_t *in_queue = NULL;
    uint32_t i, edge_count = 0u, q_head = 0u, q_tail = 0u, q_count = 0u;
    int ok = 0;

    if (!m || !block_function) return memory_effect_failure(failure, 0u, 0u, 0u);
    if (m->schema_minor < 6u) return 1;
    effects = (uint32_t*)calloc((size_t)m->function_count + 1u, sizeof(uint32_t));
    call_head = (uint32_t*)calloc((size_t)m->function_count + 1u, sizeof(uint32_t));
    call_caller = (uint32_t*)calloc((size_t)m->instruction_count + 1u, sizeof(uint32_t));
    call_next = (uint32_t*)calloc((size_t)m->instruction_count + 1u, sizeof(uint32_t));
    queue = (uint32_t*)calloc((size_t)m->function_count + 1u, sizeof(uint32_t));
    in_queue = (uint8_t*)calloc((size_t)m->function_count + 1u, 1u);
    if (!effects || !call_head || !call_caller || !call_next || !queue || !in_queue) {
        if (failure) { memset(failure, 0, sizeof(*failure)); failure->code = OIR_VERIFY_DIAG_INTERNAL_WORKSPACE; }
        goto done;
    }

    for (i = 0u; i < m->instruction_count; ++i) {
        OirModuleInstruction ins;
        const OirOpcodeDescriptor* opcode;
        uint32_t owner, direct = 0u;
        if (oir_module_get_instruction(m, i, &ins) != OIR_STATUS_OK ||
            !ins.block_id || ins.block_id > m->block_count) {
            memory_effect_failure(failure, 0u, i + 1u, 0u); goto done;
        }
        owner = block_function[ins.block_id];
        opcode = oir_opcode_lookup(ins.opcode_id);
        if (!owner || owner > m->function_count || !opcode) {
            memory_effect_failure(failure, owner, ins.id, 0u); goto done;
        }
        if (opcode->flags & OIR_OPCODE_FLAG_READS_MEMORY)
            direct |= OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY;
        if (opcode->flags & OIR_OPCODE_FLAG_WRITES_MEMORY)
            direct |= OIR_MODULE_FUNCTION_EFFECT_WRITES_MEMORY;
        if (opcode->flags & OIR_OPCODE_FLAG_MAY_TRAP)
            direct |= OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP;

        if (ins.opcode_id == OIR_OP_LOAD || ins.opcode_id == OIR_OP_STORE) {
            OirModuleMemoryAccess access;
            OirModuleValue address, stored, loaded;
            OirModuleType pointer_type, access_type;
            OirModulePointerDescriptor pointer;
            OirModuleAddressSpace space;
            uint32_t required_cap = ins.opcode_id == OIR_OP_LOAD
                ? OIR_MODULE_ADDRESS_CAP_READ : OIR_MODULE_ADDRESS_CAP_WRITE;
            if (!find_memory_access(m, ins.id, &access) ||
                !get_value_operand(m, &ins, 0u, &address) ||
                !get_type(m, address.type_id, &pointer_type) ||
                pointer_type.kind != OIR_MODULE_TYPE_POINTER ||
                !find_pointer_descriptor(m, address.type_id, &pointer) ||
                !find_address_space(m, pointer.address_space_id, &space) ||
                !get_type(m, access.access_type_id, &access_type) ||
                access_type.kind == OIR_MODULE_TYPE_BOOLEAN ||
                access_type.kind == OIR_MODULE_TYPE_BIT ||
                access_type.kind == OIR_MODULE_TYPE_FUNCTION ||
                access_type.kind == OIR_MODULE_TYPE_POINTER ||
                (access_type.bit_width % 8u) != 0u ||
                pointer.pointee_type_id != access.access_type_id ||
                !(space.capabilities & required_cap)) {
                memory_effect_failure(failure, owner, ins.id, 0u); goto done;
            }
            if (access.flags & OIR_MODULE_MEMORY_ACCESS_ATOMIC) {
                if (!(space.capabilities & OIR_MODULE_ADDRESS_CAP_ATOMIC)) {
                    memory_effect_failure(failure, owner, ins.id, address.type_id); goto done;
                }
            }
            if (ins.opcode_id == OIR_OP_LOAD) {
                if (!ins.result_value_id || !get_value(m, ins.result_value_id, &loaded) ||
                    loaded.type_id != access.access_type_id) {
                    memory_effect_failure(failure, owner, ins.id, access.access_type_id); goto done;
                }
            } else {
                if (ins.result_value_id || !get_value_operand(m, &ins, 1u, &stored) ||
                    stored.type_id != access.access_type_id) {
                    memory_effect_failure(failure, owner, ins.id, access.access_type_id); goto done;
                }
            }
        } else if (ins.opcode_id == OIR_OP_CALL) {
            OirModuleOperand callee_operand;
            if (!get_operand(m, &ins, 0u, &callee_operand) ||
                callee_operand.kind != OIR_OPERAND_FUNCTION ||
                !callee_operand.reference_id || callee_operand.reference_id > m->function_count) {
                memory_effect_failure(failure, owner, ins.id, 0u); goto done;
            }
            ++edge_count;
            call_caller[ins.id] = owner;
            call_next[ins.id] = call_head[callee_operand.reference_id];
            call_head[callee_operand.reference_id] = ins.id;
        } else if (ins.opcode_id == OIR_OP_CHECK) {
            OirModuleOperand kind_operand;
            const OirRuntimeCheckKindDescriptor* check_desc;
            if (!get_operand(m, &ins, 0u, &kind_operand) ||
                kind_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE ||
                kind_operand.immediate > UINT32_MAX ||
                !(check_desc = oir_runtime_check_kind_lookup((uint32_t)kind_operand.immediate))) {
                memory_effect_failure(failure, owner, ins.id, 0u); goto done;
            }
            if (check_desc->flags & OIR_RUNTIME_CHECK_FLAG_READS_RUNTIME_METADATA)
                direct |= OIR_MODULE_FUNCTION_EFFECT_READS_MEMORY;
            if (!(check_desc->flags & OIR_RUNTIME_CHECK_FLAG_NON_TRAPPING_PREDICATE))
                direct |= OIR_MODULE_FUNCTION_EFFECT_MAY_TRAP;
        }
        effects[owner] |= direct;
    }
    (void)edge_count;

    /* Worklist propagates callee effects to callers, including recursive SCCs. */
    for (i = 1u; i <= m->function_count; ++i) {
        queue[q_tail++] = i; if (q_tail > m->function_count) q_tail = 0u;
        ++q_count; in_queue[i] = 1u;
    }
    while (q_count) {
        uint32_t callee = queue[q_head++], edge;
        if (q_head > m->function_count) q_head = 0u;
        --q_count; in_queue[callee] = 0u;
        for (edge = call_head[callee]; edge; edge = call_next[edge]) {
            uint32_t caller = call_caller[edge], merged;
            if (!caller || caller > m->function_count) {
                memory_effect_failure(failure, caller, edge, 0u); goto done;
            }
            merged = effects[caller] | effects[callee];
            if (merged != effects[caller]) {
                effects[caller] = merged;
                if (!in_queue[caller]) {
                    queue[q_tail++] = caller;
                    if (q_tail > m->function_count) q_tail = 0u;
                    ++q_count; in_queue[caller] = 1u;
                }
            }
        }
    }

    for (i = 0u; i < m->function_count; ++i) {
        OirModuleFunctionEffect declared;
        if (oir_module_get_function_effect(m, i, &declared) != OIR_STATUS_OK ||
            declared.function_id != i + 1u ||
            (effects[i + 1u] & ~declared.effect_flags) != 0u) {
            memory_effect_failure(failure, i + 1u, 0u, 0u); goto done;
        }
    }
    ok = 1;
done:
    free(effects); free(call_head); free(call_caller); free(call_next);
    free(queue); free(in_queue);
    return ok;
}

static int validate_module(const OirModuleView* m, OirVerifyFailure* failure,
    uint32_t** out_use_count) {
    uint32_t *block_function = NULL;
    uint32_t *definition_instruction = NULL, *definition_block = NULL;
    uint32_t *use_count = NULL;
    uint8_t *covered = NULL, *reachable = NULL;
    uint32_t *queue = NULL;
    uint64_t *pred = NULL, *dom = NULL;
    size_t words, matrix_words;
    int ok = 0;

    if (failure) memset(failure, 0, sizeof(*failure));
    if (out_use_count) *out_use_count = NULL;
    if (!out_use_count || !m || m->function_count == 0u || m->block_count == 0u ||
        m->instruction_count == 0u || m->block_count > OIR_VERIFY_MAX_BLOCKS ||
        m->function_count > OIR_VERIFY_MAX_RECORDS ||
        m->instruction_count > OIR_VERIFY_MAX_RECORDS ||
        m->value_count > OIR_VERIFY_MAX_RECORDS) {
        if (failure) failure->code = OIR_VERIFY_DIAG_MODULE_LIMIT;
        return 0;
    }

    words = ((size_t)m->block_count + 1u + 63u) / 64u;
    if (words == 0u || (size_t)m->block_count + 1u > SIZE_MAX / words) {
        if (failure) failure->code = OIR_VERIFY_DIAG_MODULE_LIMIT;
        return 0;
    }
    matrix_words = ((size_t)m->block_count + 1u) * words;
    if (matrix_words > SIZE_MAX / sizeof(uint64_t)) {
        if (failure) failure->code = OIR_VERIFY_DIAG_MODULE_LIMIT;
        return 0;
    }

    block_function = (uint32_t*)calloc((size_t)m->block_count + 1u, sizeof(uint32_t));
    definition_instruction = (uint32_t*)calloc((size_t)m->value_count + 1u, sizeof(uint32_t));
    definition_block = (uint32_t*)calloc((size_t)m->value_count + 1u, sizeof(uint32_t));
    use_count = (uint32_t*)calloc((size_t)m->value_count + 1u, sizeof(uint32_t));
    covered = (uint8_t*)calloc((size_t)m->instruction_count + 1u, 1u);
    reachable = (uint8_t*)calloc((size_t)m->block_count + 1u, 1u);
    queue = (uint32_t*)calloc((size_t)m->block_count + 1u, sizeof(uint32_t));
    pred = (uint64_t*)calloc(matrix_words, sizeof(uint64_t));
    dom = (uint64_t*)calloc(matrix_words, sizeof(uint64_t));
    if (!block_function || !definition_instruction ||
        !definition_block || !use_count || !covered || !reachable || !queue || !pred || !dom) {
        if (failure) failure->code = OIR_VERIFY_DIAG_INTERNAL_WORKSPACE;
        goto done;
    }

    if (!validate_structure(m, block_function, covered, failure)) goto done;

    if (!validate_ssa_definitions(m, definition_instruction, definition_block, failure))
        goto done;

    if (!validate_instructions(m, block_function, pred, words, failure)) goto done;

    if (!validate_block_parameter_contracts(m, block_function, pred, words, failure)) goto done;

    if (!validate_terminators(m, failure)) goto done;

    if (!validate_dominance(m, block_function, pred, dom, reachable, queue, words, failure) ||
        !validate_ssa_uses(m, block_function, definition_instruction, definition_block, dom, words, use_count, failure))
        goto done;

    if (!validate_runtime_check_obligations(m, block_function, pred, dom, words,
            use_count, failure))
        goto done;

    if (!validate_memory_effect_contracts(m, block_function, failure))
        goto done;

    ok = 1;
    *out_use_count = use_count;
    use_count = NULL;
done:
    free(block_function);
    free(definition_instruction); free(definition_block); free(use_count);
    free(covered); free(reachable); free(queue); free(pred); free(dom);
    return ok;
}

static int find_sections(const OirArtifactView* artifact, OirSectionInput** out_sections) {
    OirSectionInput* sections;
    uint32_t i;
    int payload_count = 0;
    if (!artifact || !out_sections || artifact->section_count == 0u) return 0;
    sections = (OirSectionInput*)calloc(artifact->section_count, sizeof(*sections));
    if (!sections) return 0;
    for (i = 0u; i < artifact->section_count; ++i) {
        OirSectionView view;
        if (oir_artifact_get_section(artifact, i, &view) != OIR_STATUS_OK) {
            free(sections); return 0;
        }
        sections[i].type = view.type;
        sections[i].version = view.version;
        sections[i].flags = view.flags;
        sections[i].data = view.data;
        sections[i].length = view.length;
        if (view.type == OIR_SECTION_PAYLOAD) ++payload_count;
    }
    if (payload_count != 1) { free(sections); return 0; }
    *out_sections = sections;
    return 1;
}


static uint32_t provenance_read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t provenance_read_u64(const uint8_t* p) {
    return (uint64_t)provenance_read_u32(p) |
        ((uint64_t)provenance_read_u32(p + 4) << 32);
}
static OirStatus provenance_find_section(
    const OirArtifactView* artifact, uint16_t type, OirSectionView* out,
    int* out_found
) {
    uint32_t i;
    int found = 0;
    if (!artifact || !out || !out_found) return OIR_STATUS_INVALID_ARGUMENT;
    memset(out, 0, sizeof(*out));
    *out_found = 0;
    for (i = 0u; i < artifact->section_count; ++i) {
        OirSectionView section;
        OirStatus status = oir_artifact_get_section(artifact, i, &section);
        if (status != OIR_STATUS_OK) return status;
        if (section.type == type) {
            if (found) return OIR_STATUS_INVALID_SECTION;
            *out = section;
            found = 1;
        }
    }
    *out_found = found;
    return OIR_STATUS_OK;
}
static int provenance_optional_field(
    const OirAstNodeTableView* ast, uint32_t node_index, uint16_t field_id,
    uint8_t value_type, uint32_t value_length, OirAstTlvField* out
) {
    OirStatus status = oir_ast_node_table_get_field(ast, node_index, field_id, out);
    if (status == OIR_STATUS_INVALID_ARGUMENT) return 0;
    if (status != OIR_STATUS_OK || out->value_type != value_type ||
        out->value_length != value_length) return -1;
    return 1;
}
static int provenance_find_span(
    const OirSourceMapView* map, uint32_t source_id, uint32_t node_id,
    OirSourceMapSpan* out_span
) {
    uint32_t lo = 0u, hi = map->span_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirSourceMapSpan span;
        if (oir_source_map_get_span(map, mid, &span) != OIR_STATUS_OK) return 0;
        if (span.source_id < source_id ||
            (span.source_id == source_id && span.ast_node_id < node_id))
            lo = mid + 1u;
        else
            hi = mid;
    }
    if (lo >= map->span_count ||
        oir_source_map_get_span(map, lo, out_span) != OIR_STATUS_OK)
        return 0;
    return out_span->source_id == source_id && out_span->ast_node_id == node_id;
}
static int provenance_span_matches_ast(
    const OirAstNodeTableView* ast, uint32_t node_index,
    const OirSourceMapSpan* span
) {
    OirAstNodeRecord node;
    OirAstTlvField start, end, end_line, end_column, source;
    int f0, f1, f2, f3, f4;
    if (oir_ast_node_table_get(ast, node_index, &node) != OIR_STATUS_OK)
        return 0;
    f0 = provenance_optional_field(ast, node_index, 0xFFF0u,
        OIR_AST_VALUE_U64, 8u, &start);
    f1 = provenance_optional_field(ast, node_index, 0xFFF1u,
        OIR_AST_VALUE_U64, 8u, &end);
    f2 = provenance_optional_field(ast, node_index, 0xFFF2u,
        OIR_AST_VALUE_U32, 4u, &end_line);
    f3 = provenance_optional_field(ast, node_index, 0xFFF3u,
        OIR_AST_VALUE_U32, 4u, &end_column);
    f4 = provenance_optional_field(ast, node_index, 0xFFF4u,
        OIR_AST_VALUE_U32, 4u, &source);
    if (f0 != 1 || f1 != 1 || f2 != 1 || f3 != 1 || f4 != 1)
        return 0;
    return node.node_id == span->ast_node_id &&
        provenance_read_u32(source.value) == span->source_id &&
        provenance_read_u64(start.value) == span->start_offset &&
        provenance_read_u64(end.value) == span->end_offset &&
        node.start_line == span->start_line &&
        node.start_column == span->start_column &&
        provenance_read_u32(end_line.value) == span->end_line &&
        provenance_read_u32(end_column.value) == span->end_column;
}


static OirStatus provenance_semantic_type_by_id(
    const OirSemanticAstArtifactView* semantic, uint32_t type_id,
    OirSemanticType* out_type, const uint8_t** out_name
) {
    uint32_t i;
    if (!semantic || !type_id || !out_type) return OIR_STATUS_INVALID_ARGUMENT;
    if (out_name) *out_name = NULL;
    for (i = 0u; i < semantic->types.record_count; ++i) {
        OirSemanticType type;
        const uint8_t* name = NULL;
        OirStatus status = oir_semantic_types_get(&semantic->types,i,&type,&name);
        if (status != OIR_STATUS_OK) return status;
        if (type.type_id == type_id) {
            *out_type = type;
            if (out_name) *out_name = name;
            return OIR_STATUS_OK;
        }
    }
    return OIR_STATUS_INVALID_SECTION;
}
static OirStatus provenance_conversion_map_find(
    const OirConversionMapView* map, uint32_t node_id, uint32_t operand_ordinal,
    OirConversionMapRecord* out_record
) {
    uint32_t lo = 0u, hi;
    if (!map || !out_record) return OIR_STATUS_INVALID_ARGUMENT;
    hi = map->record_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirConversionMapRecord candidate;
        OirStatus status = oir_conversion_map_get(map, mid, &candidate);
        if (status != OIR_STATUS_OK) return status;
        if (candidate.node_id < node_id ||
            (candidate.node_id == node_id &&
             candidate.operand_ordinal < operand_ordinal))
            lo = mid + 1u;
        else
            hi = mid;
    }
    if (lo >= map->record_count ||
        oir_conversion_map_get(map, lo, out_record) != OIR_STATUS_OK ||
        out_record->node_id != node_id ||
        out_record->operand_ordinal != operand_ordinal)
        return OIR_STATUS_INVALID_SECTION;
    return OIR_STATUS_OK;
}

static int provenance_has_scalar_runtime_guard(
    const OirSemanticAstArtifactView* semantic,
    uint32_t node_id, uint32_t operand_ordinal,
    uint32_t source_type_id, uint32_t destination_type_id
) {
    uint32_t i;
    if (!semantic || !semantic->has_runtime_checks) return 0;
    for (i = 0u; i < semantic->runtime_checks.record_count; ++i) {
        OirSemanticRuntimeCheck check;
        if (oir_semantic_runtime_checks_get(&semantic->runtime_checks, i,
                &check) != OIR_STATUS_OK)
            return 0;
        if (check.node_id == node_id &&
            check.operand_ordinal == operand_ordinal &&
            check.source_type_id == source_type_id &&
            check.constraint_type_id == destination_type_id)
            return check.kind == OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE;
    }
    return 0;
}

static int provenance_integer_storage_type(const OirModuleType* type) {
    return type && (type->kind == OIR_MODULE_TYPE_INTEGER ||
                    type->kind == OIR_MODULE_TYPE_BYTE);
}

static int provenance_constant_integer_value(
    const OirModuleView* module,
    uint32_t value_id,
    uint32_t depth,
    uint64_t* out_value
);

static int provenance_constant_signed_value(
    const OirModuleView* module,
    uint32_t value_id,
    uint32_t depth,
    int64_t* out_value
) {
    OirModuleValue value;
    OirModuleType type;
    uint64_t raw;
    if (!module || !value_id || !out_value ||
        !provenance_constant_integer_value(module, value_id, depth, &raw) ||
        !get_value(module, value_id, &value) ||
        value.type_id == 0u || value.type_id > module->type_count ||
        oir_module_get_type(module, value.type_id - 1u, &type) != OIR_STATUS_OK)
        return 0;
    if ((type.flags & OIR_MODULE_TYPE_FLAG_SIGNED) != 0u) {
        memcpy(out_value, &raw, sizeof(*out_value));
        return 1;
    }
    if (raw > (uint64_t)INT64_MAX) return 0;
    *out_value = (int64_t)raw;
    return 1;
}

static int provenance_constant_integer_value(
    const OirModuleView* module,
    uint32_t value_id,
    uint32_t depth,
    uint64_t* out_value
) {
    OirModuleValue value;
    OirModuleInstruction defining_instruction;
    OirModuleOperand left_operand, right_operand;
    int64_t left, right, result;
    if (!module || !value_id || !out_value || depth > 8u ||
        !get_value(module, value_id, &value) ||
        value.defining_instruction_id == 0u ||
        value.defining_instruction_id > module->instruction_count ||
        oir_module_get_instruction(module, value.defining_instruction_id - 1u,
            &defining_instruction) != OIR_STATUS_OK ||
        defining_instruction.result_value_id != value_id)
        return 0;
    if (defining_instruction.opcode_id == OIR_OP_CONST_INT) {
        if (!get_operand(module, &defining_instruction, 0u, &left_operand) ||
            left_operand.kind != OIR_OPERAND_INTEGER_IMMEDIATE)
            return 0;
        *out_value = left_operand.immediate;
        return 1;
    }
    if (defining_instruction.opcode_id == OIR_OP_CAST) {
        if (!get_operand(module, &defining_instruction, 0u, &left_operand) ||
            left_operand.kind != OIR_OPERAND_VALUE)
            return 0;
        return provenance_constant_integer_value(module,
            left_operand.reference_id, depth + 1u, out_value);
    }
    if (defining_instruction.opcode_id == OIR_OP_NEG) {
        if (!get_operand(module, &defining_instruction, 0u, &left_operand) ||
            left_operand.kind != OIR_OPERAND_VALUE ||
            !provenance_constant_signed_value(module,
                left_operand.reference_id, depth + 1u, &left) ||
            left == INT64_MIN)
            return 0;
        *out_value = (uint64_t)(-left);
        return 1;
    }
    if (defining_instruction.opcode_id != OIR_OP_ADD &&
        defining_instruction.opcode_id != OIR_OP_SUB &&
        defining_instruction.opcode_id != OIR_OP_MUL &&
        defining_instruction.opcode_id != OIR_OP_DIV &&
        defining_instruction.opcode_id != OIR_OP_REM)
        return 0;
    if (!get_operand(module, &defining_instruction, 0u, &left_operand) ||
        !get_operand(module, &defining_instruction, 1u, &right_operand) ||
        left_operand.kind != OIR_OPERAND_VALUE ||
        right_operand.kind != OIR_OPERAND_VALUE ||
        !provenance_constant_signed_value(module, left_operand.reference_id,
            depth + 1u, &left) ||
        !provenance_constant_signed_value(module, right_operand.reference_id,
            depth + 1u, &right))
        return 0;
    switch (defining_instruction.opcode_id) {
        case OIR_OP_ADD:
            if ((right > 0 && left > INT64_MAX - right) ||
                (right < 0 && left < INT64_MIN - right)) return 0;
            result = left + right;
            break;
        case OIR_OP_SUB:
            if ((right < 0 && left > INT64_MAX + right) ||
                (right > 0 && left < INT64_MIN + right)) return 0;
            result = left - right;
            break;
        case OIR_OP_MUL:
            if (left == 0 || right == 0) result = 0;
            else {
                if ((left == -1 && right == INT64_MIN) ||
                    (right == -1 && left == INT64_MIN)) return 0;
                if (left > 0) {
                    if ((right > 0 && left > INT64_MAX / right) ||
                        (right < 0 && right < INT64_MIN / left)) return 0;
                } else {
                    if ((right > 0 && left < INT64_MIN / right) ||
                        (right < 0 && left < INT64_MAX / right)) return 0;
                }
                result = left * right;
            }
            break;
        case OIR_OP_DIV:
            if (right == 0 || (left == INT64_MIN && right == -1)) return 0;
            result = left / right;
            break;
        case OIR_OP_REM:
            if (right == 0 || (left == INT64_MIN && right == -1)) return 0;
            result = left % right;
            break;
        default:
            return 0;
    }
    *out_value = (uint64_t)result;
    return 1;
}
/* A scalar target without a runtime guard is accepted only when the source
   is a statically known safe constant. Constant CAST chains are followed;
   char -> rune is intrinsically safe. */
static int provenance_scalar_cast_constant_safe(
    const OirModuleView* module,
    const OirConversionMapRecord* mapping,
    const OirModuleType* source_type,
    const OirModuleType* destination_type
) {
    uint64_t value;
    uint32_t width;
    if (!module || !mapping || !source_type || !destination_type)
        return 0;
    if ((source_type->flags & OIR_MODULE_TYPE_FLAG_CHAR) != 0u &&
        (destination_type->flags & OIR_MODULE_TYPE_FLAG_RUNE) != 0u)
        return 1;
    if (!provenance_constant_integer_value(module,
            mapping->source_value_id, 0u, &value))
        return 0;
    if ((source_type->flags & OIR_MODULE_TYPE_FLAG_SIGNED) != 0u) {
        width = source_type->bit_width;
        if (width == 0u || width > 64u) return 0;
        if (width < 64u) {
            uint64_t mask = (UINT64_C(1) << width) - UINT64_C(1);
            uint64_t sign = UINT64_C(1) << (width - 1u);
            value &= mask;
            if ((value & sign) != 0u) return 0;
        } else if ((value & (UINT64_C(1) << 63u)) != 0u) {
            return 0;
        }
    }
    if ((destination_type->flags & OIR_MODULE_TYPE_FLAG_CHAR) != 0u)
        return value <= UINT64_C(0xff);
    if ((destination_type->flags & OIR_MODULE_TYPE_FLAG_RUNE) != 0u)
        return value <= UINT64_C(0x10ffff) &&
            !(value >= UINT64_C(0xd800) && value <= UINT64_C(0xdfff));
    return 0;
}

static int provenance_module_type_matches_semantic(
    const OirModuleView* module, const OirSemanticAstArtifactView* semantic,
    uint32_t semantic_type_id, uint32_t module_type_id
) {
    OirSemanticType semantic_type;
    OirModuleType expected, actual;
    const uint8_t* name = NULL;
    if (!module_type_id ||
        provenance_semantic_type_by_id(semantic,semantic_type_id,
            &semantic_type,&name)!=OIR_STATUS_OK ||
        !name || semantic_type.kind!=OIR_SEMANTIC_TYPE_PRIMITIVE ||
        oir_type_map_primitive(&semantic_type,name,semantic_type.name_length,
            module_type_id,&expected)!=OIR_STATUS_OK ||
        oir_module_get_type(module,module_type_id-1u,&actual)!=OIR_STATUS_OK)
        return 0;
    return actual.id==expected.id && actual.kind==expected.kind &&
        actual.bit_width==expected.bit_width && actual.flags==expected.flags;
}
static OirStatus verify_conversion_provenance(
    const OirModuleView* module, const OirSemanticAstArtifactView* semantic,
    const OirSourceMapView* source_map,
    const OirConversionMapView* conversion_map, int has_conversion_map
) {
    uint8_t* cast_seen = NULL;
    uint32_t i;
    uint32_t semantic_count = semantic->has_conversions ?
        semantic->conversions.record_count : 0u;
    uint32_t map_count = has_conversion_map ? conversion_map->record_count : 0u;
    OirStatus status = OIR_STATUS_INVALID_SECTION;

    if (semantic_count != map_count ||
        (has_conversion_map &&
         conversion_map->semantic_conversion_count != semantic_count))
        return OIR_STATUS_INVALID_SECTION;
    if (semantic_count != 0u) {
        cast_seen = (uint8_t*)calloc((size_t)module->instruction_count + 1u,1u);
        if (!cast_seen) return OIR_STATUS_OUT_OF_MEMORY;
    }

    for (i = 0u; i < semantic_count; ++i) {
        OirSemanticConversion semantic_conversion;
        OirConversionMapRecord mapping;
        OirModuleType source_module_type, destination_module_type;
        OirModuleValue source_value, result_value;
        uint16_t flags, kind;
        int source_scalar, destination_scalar, scalar_conversion, has_scalar_guard;
        if (oir_semantic_conversions_get(&semantic->conversions,i,
                &semantic_conversion)!=OIR_STATUS_OK ||
            oir_conversion_map_get(conversion_map,i,&mapping)!=OIR_STATUS_OK ||
            mapping.node_id!=semantic_conversion.node_id ||
            mapping.operand_ordinal!=semantic_conversion.operand_ordinal ||
            mapping.source_semantic_type_id!=semantic_conversion.source_type_id ||
            mapping.destination_semantic_type_id!=semantic_conversion.destination_type_id ||
            mapping.conversion_kind!=semantic_conversion.kind ||
            mapping.flags!=semantic_conversion.flags ||
            !provenance_module_type_matches_semantic(module,semantic,
                mapping.source_semantic_type_id,mapping.source_module_type_id) ||
            !provenance_module_type_matches_semantic(module,semantic,
                mapping.destination_semantic_type_id,mapping.destination_module_type_id) ||
            oir_module_get_type(module,mapping.source_module_type_id-1u,
                &source_module_type)!=OIR_STATUS_OK ||
            oir_module_get_type(module,mapping.destination_module_type_id-1u,
                &destination_module_type)!=OIR_STATUS_OK ||
            !mapping.source_value_id || !mapping.result_value_id ||
            oir_module_get_value(module,mapping.source_value_id-1u,
                &source_value)!=OIR_STATUS_OK ||
            oir_module_get_value(module,mapping.result_value_id-1u,
                &result_value)!=OIR_STATUS_OK ||
            source_value.type_id!=mapping.source_module_type_id ||
            result_value.type_id!=mapping.destination_module_type_id)
            goto done;

        flags = mapping.flags;
        kind = mapping.conversion_kind;
        if (flags != OIR_CONVERSION_MAP_FLAG_IMPLICIT &&
            flags != OIR_CONVERSION_MAP_FLAG_EXPLICIT)
            goto done;
        source_scalar = (source_module_type.flags &
            (OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u;
        destination_scalar = (destination_module_type.flags &
            (OIR_MODULE_TYPE_FLAG_CHAR | OIR_MODULE_TYPE_FLAG_RUNE)) != 0u;
        scalar_conversion = source_scalar || destination_scalar;
        has_scalar_guard = provenance_has_scalar_runtime_guard(semantic,
            mapping.node_id, mapping.operand_ordinal,
            mapping.source_semantic_type_id, mapping.destination_semantic_type_id);
        if (scalar_conversion) {
            if (has_scalar_guard &&
                ((kind != OIR_SEMANTIC_CONVERSION_NARROWING &&
                  kind != OIR_SEMANTIC_CONVERSION_SIGNEDNESS &&
                  kind != OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST) ||
                 flags != OIR_CONVERSION_MAP_FLAG_EXPLICIT ||
                 !destination_scalar ||
                 !provenance_integer_storage_type(&source_module_type) ||
                 !provenance_integer_storage_type(&destination_module_type)))
                goto done;
            if (kind == OIR_SEMANTIC_CONVERSION_NARROWING ||
                kind == OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST) {
                if (flags != OIR_CONVERSION_MAP_FLAG_EXPLICIT ||
                    !provenance_integer_storage_type(&source_module_type) ||
                    !provenance_integer_storage_type(&destination_module_type) ||
                    (destination_scalar && !has_scalar_guard &&
                     !provenance_scalar_cast_constant_safe(module, &mapping,
                        &source_module_type, &destination_module_type)))
                    goto done;
            } else if (kind != OIR_SEMANTIC_CONVERSION_IDENTITY &&
                       kind != OIR_SEMANTIC_CONVERSION_WIDENING &&
                       kind != OIR_SEMANTIC_CONVERSION_SIGNEDNESS &&
                       kind != OIR_SEMANTIC_CONVERSION_HARD_TYPE) {
                goto done;
            } else if (destination_scalar &&
                       kind != OIR_SEMANTIC_CONVERSION_IDENTITY &&
                       kind != OIR_SEMANTIC_CONVERSION_HARD_TYPE &&
                       !has_scalar_guard &&
                       !provenance_scalar_cast_constant_safe(module, &mapping,
                            &source_module_type, &destination_module_type)) {
                goto done;
            }
        }
        if (source_module_type.kind==OIR_MODULE_TYPE_FLOAT &&
            destination_module_type.kind==OIR_MODULE_TYPE_FLOAT &&
            (source_module_type.flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)) !=
            (destination_module_type.flags & (OIR_MODULE_TYPE_FLAG_FLOAT_BINARY |
                OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL)))
            goto done;

        if (kind==OIR_SEMANTIC_CONVERSION_IDENTITY) {
            if (mapping.cast_instruction_id!=0u ||
                mapping.source_value_id!=mapping.result_value_id ||
                mapping.source_semantic_type_id!=mapping.destination_semantic_type_id ||
                mapping.source_module_type_id!=mapping.destination_module_type_id)
                goto done;
            continue;
        }

        if (mapping.cast_instruction_id==0u ||
            mapping.cast_instruction_id>module->instruction_count ||
            mapping.source_value_id==mapping.result_value_id)
            goto done;
        {
            OirModuleInstruction cast;
            OirModuleOperand source_operand, target_operand;
            OirSourceMapEntity cast_origin;
            if (oir_module_get_instruction(module,mapping.cast_instruction_id-1u,
                    &cast)!=OIR_STATUS_OK ||
                cast.opcode_id!=OIR_OP_CAST || cast.result_value_id!=mapping.result_value_id ||
                cast.operand_count!=2u ||
                oir_module_get_operand(module,cast.first_operand,&source_operand)!=OIR_STATUS_OK ||
                oir_module_get_operand(module,cast.first_operand+1u,&target_operand)!=OIR_STATUS_OK ||
                source_operand.kind!=OIR_OPERAND_VALUE ||
                source_operand.reference_id!=mapping.source_value_id ||
                target_operand.kind!=OIR_OPERAND_TYPE ||
                target_operand.reference_id!=mapping.destination_module_type_id ||
                result_value.defining_instruction_id!=mapping.cast_instruction_id ||
                oir_source_map_get_entity(source_map,mapping.cast_instruction_id-1u,
                    &cast_origin)!=OIR_STATUS_OK ||
                cast_origin.ast_node_id!=mapping.node_id)
                goto done;
        }
        if (kind==OIR_SEMANTIC_CONVERSION_NARROWING &&
            flags==OIR_CONVERSION_MAP_FLAG_IMPLICIT)
            goto done;
        if (kind==OIR_SEMANTIC_CONVERSION_WIDENING) {
            if (source_module_type.kind!=destination_module_type.kind ||
                destination_module_type.bit_width<=source_module_type.bit_width ||
                (source_module_type.kind==OIR_MODULE_TYPE_INTEGER &&
                 ((source_module_type.flags^destination_module_type.flags)&
                    OIR_MODULE_TYPE_FLAG_SIGNED)!=0u))
                goto done;
        } else if (kind==OIR_SEMANTIC_CONVERSION_NARROWING) {
            if (source_module_type.kind!=destination_module_type.kind ||
                destination_module_type.bit_width>=source_module_type.bit_width ||
                (source_module_type.kind==OIR_MODULE_TYPE_INTEGER &&
                 ((source_module_type.flags^destination_module_type.flags)&
                    OIR_MODULE_TYPE_FLAG_SIGNED)!=0u))
                goto done;
        } else if (kind==OIR_SEMANTIC_CONVERSION_SIGNEDNESS) {
            if ((has_scalar_guard &&
                 (!destination_scalar || flags!=OIR_CONVERSION_MAP_FLAG_EXPLICIT)) ||
                source_module_type.kind!=OIR_MODULE_TYPE_INTEGER ||
                destination_module_type.kind!=OIR_MODULE_TYPE_INTEGER ||
                ((!source_scalar && !destination_scalar) &&
                 source_module_type.bit_width!=destination_module_type.bit_width) ||
                ((source_module_type.flags^destination_module_type.flags)&
                    OIR_MODULE_TYPE_FLAG_SIGNED)==0u)
                goto done;
        } else if (kind==OIR_SEMANTIC_CONVERSION_EXPLICIT_CAST) {
            if (flags!=OIR_CONVERSION_MAP_FLAG_EXPLICIT ||
                (scalar_conversion
                    ? (!provenance_integer_storage_type(&source_module_type) ||
                       !provenance_integer_storage_type(&destination_module_type))
                    : ((source_module_type.kind!=OIR_MODULE_TYPE_INTEGER &&
                        source_module_type.kind!=OIR_MODULE_TYPE_FLOAT) ||
                       (destination_module_type.kind!=OIR_MODULE_TYPE_INTEGER &&
                        destination_module_type.kind!=OIR_MODULE_TYPE_FLOAT))))
                goto done;
        } else if (kind==OIR_SEMANTIC_CONVERSION_HARD_TYPE) {
            uint32_t hard_mask=OIR_MODULE_TYPE_FLAG_HARD;
            if (source_module_type.kind!=destination_module_type.kind ||
                source_module_type.bit_width!=destination_module_type.bit_width ||
                (source_module_type.flags&~hard_mask)!=
                    (destination_module_type.flags&~hard_mask) ||
                ((source_module_type.flags^destination_module_type.flags)&hard_mask)==0u)
                goto done;
        } else {
            goto done;
        }

        if(cast_seen[mapping.cast_instruction_id]) goto done;
        cast_seen[mapping.cast_instruction_id]=1u;
    }

    /*
     * Bind every Semantic runtime-check record to exactly one conversion-map
     * record and one executable OIR obligation. Module-only verification has
     * already proven the CHECK/branch/TRAP CFG; this pass proves that the
     * proven guard protects the conversion described by Semantic.
     *
     * This initial cross-artifact slice deliberately accepts only scalar
     * target-range checks. String byte-index checks remain fail-closed.
     */
    {
        uint32_t runtime_count = semantic->has_runtime_checks ?
            semantic->runtime_checks.record_count : 0u;
        uint32_t* obligation_by_subject = NULL;
        uint32_t obligation_index;
        if (module->runtime_check_obligation_count != runtime_count)
            goto done;
        if (runtime_count != 0u) {
            obligation_by_subject = (uint32_t*)calloc(
                (size_t)module->instruction_count + 1u,
                sizeof(*obligation_by_subject));
            if (!obligation_by_subject) {
                status = OIR_STATUS_OUT_OF_MEMORY;
                goto done;
            }
        }
        for (obligation_index = 0u;
             obligation_index < module->runtime_check_obligation_count;
             ++obligation_index) {
            OirModuleRuntimeCheckObligation obligation;
            if (oir_module_get_runtime_check_obligation(module, obligation_index,
                    &obligation) != OIR_STATUS_OK ||
                obligation.subject_instruction_id == 0u ||
                obligation.subject_instruction_id > module->instruction_count ||
                obligation_by_subject[obligation.subject_instruction_id] != 0u) {
                free(obligation_by_subject);
                goto done;
            }
            obligation_by_subject[obligation.subject_instruction_id] =
                obligation_index + 1u;
        }
        for (i = 0u; i < runtime_count; ++i) {
            OirSemanticRuntimeCheck semantic_check;
            OirConversionMapRecord mapping;
            OirModuleRuntimeCheckObligation obligation;
            uint32_t obligation_slot;
            if (oir_semantic_runtime_checks_get(&semantic->runtime_checks, i,
                    &semantic_check) != OIR_STATUS_OK ||
                semantic_check.kind != OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE ||
                provenance_conversion_map_find(conversion_map,
                    semantic_check.node_id, semantic_check.operand_ordinal,
                    &mapping) != OIR_STATUS_OK ||
                mapping.source_semantic_type_id != semantic_check.source_type_id ||
                mapping.destination_semantic_type_id != semantic_check.constraint_type_id ||
                mapping.cast_instruction_id == 0u ||
                mapping.cast_instruction_id > module->instruction_count) {
                free(obligation_by_subject);
                goto done;
            }
            obligation_slot = obligation_by_subject[mapping.cast_instruction_id];
            if (obligation_slot == 0u ||
                oir_module_get_runtime_check_obligation(module,
                    obligation_slot - 1u, &obligation) != OIR_STATUS_OK ||
                obligation.source_node_id != semantic_check.node_id ||
                obligation.check_kind_id != OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE ||
                obligation.subject_instruction_id != mapping.cast_instruction_id ||
                obligation.subject_operand_ordinal != 0u ||
                obligation.checked_value_id != mapping.source_value_id ||
                obligation.constraint_type_id != mapping.destination_module_type_id) {
                free(obligation_by_subject);
                goto done;
            }
            /* Consume the index so a second Semantic record cannot reuse it. */
            obligation_by_subject[mapping.cast_instruction_id] = 0u;
        }
        free(obligation_by_subject);
    }

    for (i=0u;i<module->instruction_count;i++) {
        OirModuleInstruction instruction;
        if (oir_module_get_instruction(module,i,&instruction)!=OIR_STATUS_OK)
            goto done;
        if (instruction.opcode_id==OIR_OP_CAST &&
            (!cast_seen || !cast_seen[instruction.id]))
            goto done;
    }
    status=OIR_STATUS_OK;
done:
    free(cast_seen);
    return status;
}


/* Full provenance proof is separate from module-only structural validation. */
static OirStatus verify_artifact_provenance(
    const OirArtifactView* module_artifact,
    const OirModuleView* module,
    const uint8_t* semantic_bytes,
    size_t semantic_length,
    uint64_t job_id
) {
    OirArtifactView semantic_envelope;
    OirSectionView semantic_payload, module_map_section, conversion_section;
    OirAstNodeTableView ast;
    OirSemanticAstArtifactView semantic;
    OirSourceMapView module_map;
    OirConversionMapView conversion_map;
    uint32_t *incoming = NULL, *owner_scope = NULL;
    uint8_t* visited = NULL;
    OirAstGraphStackEntry* graph_stack = NULL;
    size_t node_count, i;
    int found = 0, found_module_map = 0, found_conversion_map = 0;
    OirStatus status = OIR_STATUS_INVALID_SECTION;

    memset(&semantic, 0, sizeof(semantic));
    memset(&module_map, 0, sizeof(module_map));
    memset(&conversion_map,0,sizeof(conversion_map));
    if (!module_artifact || !module || !semantic_bytes || semantic_length == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (oir_artifact_open(semantic_bytes, semantic_length, &semantic_envelope) != OIR_STATUS_OK ||
        semantic_envelope.header.artifact_kind != OIR_KIND_SEMANTIC_AST ||
        semantic_envelope.header.payload_schema_major != OIR_SEMANTIC_AST_SCHEMA_MAJOR ||
        semantic_envelope.header.payload_schema_minor != OIR_SEMANTIC_AST_SCHEMA_MINOR ||
        semantic_envelope.header.producer_stage_id != OCC_STAGE_SEMANTIC ||
        semantic_envelope.header.validity != OIR_VALIDITY_VALID ||
        semantic_envelope.header.job_id != job_id)
        return OIR_STATUS_INVALID_HEADER;

    status = provenance_find_section(&semantic_envelope, OIR_SECTION_PAYLOAD,
        &semantic_payload, &found);
    if (status != OIR_STATUS_OK || !found ||
        semantic_payload.version != 1u ||
        (semantic_payload.flags & OIR_SECTION_FLAG_REQUIRED) == 0u ||
        semantic_payload.length > (uint64_t)SIZE_MAX ||
        oir_ast_node_table_open(semantic_payload.data,
            (size_t)semantic_payload.length, &ast) != OIR_STATUS_OK ||
        ast.node_count == 0u || ast.node_count > OIR_VERIFY_MAX_RECORDS)
        return OIR_STATUS_INVALID_SECTION;

    node_count = ast.node_count;
    incoming = (uint32_t*)calloc(node_count, sizeof(*incoming));
    visited = (uint8_t*)calloc(node_count, sizeof(*visited));
    graph_stack = (OirAstGraphStackEntry*)calloc(node_count, sizeof(*graph_stack));
    owner_scope = (uint32_t*)calloc(node_count + 1u, sizeof(*owner_scope));
    if (!incoming || !visited || !graph_stack || !owner_scope) {
        status = OIR_STATUS_OUT_OF_MEMORY;
        goto done;
    }
    status = oir_semantic_ast_artifact_open(semantic_bytes, semantic_length,
        &semantic, incoming, node_count, visited, node_count,
        graph_stack, node_count, owner_scope, node_count + 1u);
    if (status != OIR_STATUS_OK || !semantic.has_source_map ||
        semantic.source_map.entity_count != 0u) {
        status = OIR_STATUS_INVALID_SECTION;
        goto done;
    }

    status = provenance_find_section(module_artifact, OIR_SECTION_SOURCE_MAP,
        &module_map_section, &found_module_map);
    if (status != OIR_STATUS_OK || !found_module_map ||
        module_map_section.version != OIR_SOURCE_MAP_VERSION ||
        (module_map_section.flags & OIR_SECTION_FLAG_REQUIRED) == 0u ||
        module_map_section.length > (uint64_t)SIZE_MAX ||
        oir_source_map_open(module_map_section.data,
            (size_t)module_map_section.length, &module_map) != OIR_STATUS_OK) {
        status = OIR_STATUS_INVALID_SECTION;
        goto done;
    }
    if (module_map.source_count != semantic.source_map.source_count ||
        module_map.span_count != semantic.source_map.span_count ||
        module_map.entity_count != module->instruction_count ||
        module_map.entity_count == 0u) {
        status = OIR_STATUS_INVALID_SECTION;
        goto done;
    }

    for (i = 0u; i < module_map.source_count; ++i) {
        OirSourceMapSource actual, expected;
        if (oir_source_map_get_source(&module_map, (uint32_t)i, &actual) != OIR_STATUS_OK ||
            oir_source_map_get_source(&semantic.source_map, (uint32_t)i, &expected) != OIR_STATUS_OK ||
            actual.source_id != expected.source_id || actual.flags != expected.flags ||
            actual.source_length != expected.source_length ||
            actual.ast_node_count != expected.ast_node_count ||
            actual.ast_node_count != ast.node_count) {
            status = OIR_STATUS_INVALID_SECTION;
            goto done;
        }
    }
    for (i = 0u; i < module_map.span_count; ++i) {
        OirSourceMapSpan actual, expected;
        if (oir_source_map_get_span(&module_map, (uint32_t)i, &actual) != OIR_STATUS_OK ||
            oir_source_map_get_span(&semantic.source_map, (uint32_t)i, &expected) != OIR_STATUS_OK ||
            actual.source_id != expected.source_id ||
            actual.ast_node_id != expected.ast_node_id ||
            actual.start_offset != expected.start_offset ||
            actual.end_offset != expected.end_offset ||
            actual.start_line != expected.start_line ||
            actual.start_column != expected.start_column ||
            actual.end_line != expected.end_line ||
            actual.end_column != expected.end_column ||
            actual.ast_node_id > ast.node_count ||
            !provenance_span_matches_ast(&ast, actual.ast_node_id - 1u, &actual)) {
            status = OIR_STATUS_INVALID_SECTION;
            goto done;
        }
    }

    /* No AST node span may be silently omitted or fabricated. */
    {
        uint32_t observed_spans = 0u;
        for (i = 0u; i < ast.node_count; ++i) {
            OirAstNodeRecord node;
            OirAstTlvField start, end, end_line, end_column, source;
            int f0, f1, f2, f3, f4, present;
            OirSourceMapSpan span;
            uint32_t source_id;
            if (oir_ast_node_table_get(&ast, (uint32_t)i, &node) != OIR_STATUS_OK) {
                status = OIR_STATUS_INVALID_SECTION;
                goto done;
            }
            f0 = provenance_optional_field(&ast, (uint32_t)i, 0xFFF0u, OIR_AST_VALUE_U64, 8u, &start);
            f1 = provenance_optional_field(&ast, (uint32_t)i, 0xFFF1u, OIR_AST_VALUE_U64, 8u, &end);
            f2 = provenance_optional_field(&ast, (uint32_t)i, 0xFFF2u, OIR_AST_VALUE_U32, 4u, &end_line);
            f3 = provenance_optional_field(&ast, (uint32_t)i, 0xFFF3u, OIR_AST_VALUE_U32, 4u, &end_column);
            f4 = provenance_optional_field(&ast, (uint32_t)i, 0xFFF4u, OIR_AST_VALUE_U32, 4u, &source);
            if (f0 < 0 || f1 < 0 || f2 < 0 || f3 < 0 || f4 < 0) {
                status = OIR_STATUS_INVALID_SECTION;
                goto done;
            }
            present = f0 + f1 + f2 + f3 + f4;
            if (present == 0) continue;
            if (present != 5 || node.start_line == 0u || node.start_column == 0u) {
                status = OIR_STATUS_INVALID_SECTION;
                goto done;
            }
            source_id = provenance_read_u32(source.value);
            if (!provenance_find_span(&semantic.source_map, source_id,
                    node.node_id, &span) ||
                !provenance_span_matches_ast(&ast, (uint32_t)i, &span)) {
                status = OIR_STATUS_INVALID_SECTION;
                goto done;
            }
            ++observed_spans;
        }
        if (observed_spans != semantic.source_map.span_count) {
            status = OIR_STATUS_INVALID_SECTION;
            goto done;
        }
    }

    for (i = 0u; i < module_map.entity_count; ++i) {
        OirSourceMapEntity entity;
        OirModuleInstruction instruction;
        OirSourceMapSpan span;
        OirAstTlvField source;
        uint32_t source_id;
        if (oir_source_map_get_entity(&module_map, (uint32_t)i, &entity) != OIR_STATUS_OK ||
            entity.entity_kind != OIR_SOURCE_MAP_ENTITY_INSTRUCTION ||
            entity.entity_id != i + 1u ||
            oir_module_get_instruction(module, (uint32_t)i, &instruction) != OIR_STATUS_OK ||
            instruction.id != entity.entity_id ||
            entity.ast_node_id == 0u || entity.ast_node_id > ast.node_count ||
            !provenance_find_span(&semantic.source_map, entity.source_id,
                entity.ast_node_id, &span) ||
            oir_ast_node_table_get_field(&ast, entity.ast_node_id - 1u,
                0xFFF4u, &source) != OIR_STATUS_OK ||
            source.value_type != OIR_AST_VALUE_U32 || source.value_length != 4u) {
            status = OIR_STATUS_INVALID_SECTION;
            goto done;
        }
        source_id = provenance_read_u32(source.value);
        if (source_id != entity.source_id) {
            status = OIR_STATUS_INVALID_SECTION;
            goto done;
        }
    }

    status = provenance_find_section(module_artifact, OIR_SECTION_CONVERSION_MAP,
        &conversion_section, &found_conversion_map);
    if (status != OIR_STATUS_OK) goto done;
    if (found_conversion_map &&
        (conversion_section.version != OIR_CONVERSION_MAP_VERSION ||
         (conversion_section.flags & OIR_SECTION_FLAG_REQUIRED) == 0u ||
         conversion_section.length > (uint64_t)SIZE_MAX ||
         oir_conversion_map_open(conversion_section.data,
            (size_t)conversion_section.length,&conversion_map)!=OIR_STATUS_OK)) {
        status = OIR_STATUS_INVALID_SECTION;
        goto done;
    }
    status=verify_conversion_provenance(module,&semantic,&module_map,
        &conversion_map,found_conversion_map);
    if(status!=OIR_STATUS_OK) goto done;

    status = OIR_STATUS_OK;
done:
    free(incoming);
    free(visited);
    free(graph_stack);
    free(owner_scope);
    return status;
}


static uint32_t report_verify_error(const OccModuleInvocationV1* invocation,
    OccModuleResultV1* result, uint32_t code, const char* message,
    const OirVerifyFailure* failure) {
    OccModuleDiagnosticV1 d;
    char contextual_message[384];
    const char* reported_message = message;
    const char* hint = NULL;
    const char* remediation = NULL;
    char contextual_hint[768];
    switch (code) {
        case OIR_VERIFY_DIAG_MODULE_LIMIT: message = "OIR module exceeds verifier resource limits."; remediation = "Reduce the module's block, function, instruction or value counts; also check section/string-table sizes and size arithmetic."; break;
        case OIR_VERIFY_DIAG_INTERNAL_WORKSPACE: message = "OIR Verifier could not allocate its validation workspace."; remediation = "Retry with a smaller module or free memory; if reproducible on a small valid module, report it as a verifier allocation defect."; break;
        case OIR_VERIFY_DIAG_PAYLOAD_DECODE: message = "OIR_MODULE payload is malformed or violates the registered opcode wire contract."; remediation = "Regenerate the OIR payload with the canonical OIR writer and check its schema version, section layout and each opcode's registered operand encoding."; break;
        case OIR_VERIFY_DIAG_TYPE_RECORD: message = "OIR type record is invalid."; remediation = "Check the referenced type record's kind and bit width; use only schema-supported integer, float, boolean or function type forms."; break;
        case OIR_VERIFY_DIAG_TYPE_ERROR_LIMIT: message = "Additional invalid OIR type records were omitted from diagnostics."; remediation = "Fix the reported type records, then rerun verification to reveal any remaining invalid entries."; break;
        case OIR_VERIFY_DIAG_SSA_DEFINITION_ERROR_LIMIT: message = "Additional inconsistent OIR SSA definition relationships were omitted from diagnostics."; remediation = "Fix the reported SSA value records and instruction result links, then rerun verification to reveal any remaining invalid relationships."; break;
        case OIR_VERIFY_DIAG_OPCODE_TYPE_ERROR_LIMIT: message = "Additional invalid record-local opcode type contracts were omitted from diagnostics."; remediation = "Fix the reported constant and arithmetic result/operand type contracts, then rerun verification to reveal any remaining invalid instructions."; break;
        case OIR_VERIFY_DIAG_RUNTIME_CHECK: message = "OIR runtime-check obligation is missing, detached or inconsistent with its executable guard."; remediation = "Match the obligation to one CHECK, its true-success/false-failure COND_BRANCH, the exact protected operand and a matching terminal TRAP payload."; break;
        case OIR_VERIFY_DIAG_MEMORY_EFFECT: message = "OIR memory access or function effect contract is invalid."; remediation = "Match each LOAD/STORE pointer pointee and access type, enforce address-space capabilities and atomic ordering, and ensure every function summary includes all direct and transitive effects."; break;
        case OIR_VERIFY_DIAG_PROVENANCE: message = "OIR source or conversion provenance is missing, malformed or inconsistent with the originating Semantic AST."; remediation = "Pass the matching SEMANTIC_AST artifact with the OIR_MODULE and preserve the source registry, AST spans, instruction mappings and conversion records exactly."; break;
        case OIR_VERIFY_DIAG_BLOCK_OWNERSHIP: message = "OIR block ownership or instruction range is invalid."; remediation = "Assign each block to an existing function and ensure its non-empty instruction range stays within the instruction table."; break;
        case OIR_VERIFY_DIAG_INSTRUCTION_COVERAGE: message = "OIR instruction coverage is incomplete, overlapping or inconsistent."; remediation = "Make block instruction ranges cover every instruction exactly once, without overlap, and ensure each instruction's block_id matches its owning block."; break;
        case OIR_VERIFY_DIAG_FUNCTION_ENTRY: message = "OIR function entry block or function type is invalid."; remediation = "Give the function a valid function-type record and an entry_block_id that names a block owned by that same function."; break;
        case OIR_VERIFY_DIAG_SSA_DEFINITION: message = "OIR SSA value definition is missing, duplicated or inconsistent."; remediation = "Ensure every SSA value has one valid defining instruction, that the instruction's result_value_id points back to it, and that its type is valid."; break;
        case OIR_VERIFY_DIAG_OPCODE_SHAPE: message = "OIR opcode operand shape or result contract is invalid."; remediation = "Compare the opcode's operand count, operand kinds and result-presence flag with its registered opcode descriptor."; break;
        case OIR_VERIFY_DIAG_OPCODE_TYPE: message = "OIR opcode operand or result type is invalid."; remediation = "Make operand and result types satisfy the opcode contract; for arithmetic use matching numeric types, for bitwise operations use matching integer/bit/byte representation types, and for branch conditions use boolean values."; break;
        case OIR_VERIFY_DIAG_CFG_EDGE: message = "OIR control-flow edge is invalid or crosses function ownership."; remediation = "Check that each branch target exists, is a block in the same function, and that conditional branches use a boolean condition."; break;
        case OIR_VERIFY_DIAG_TERMINATOR: message = "OIR basic block has a missing or misplaced terminator."; remediation = "End every basic block with exactly one terminator and move any ordinary instruction before it."; break;
        case OIR_VERIFY_DIAG_DOMINANCE: message = "OIR control-flow dominance analysis failed."; remediation = "Check entry-block reachability and predecessor/branch relationships; ensure the CFG is consistent before relying on dominance."; break;
        case OIR_VERIFY_DIAG_SSA_USE: message = "OIR SSA use is undefined, precedes its definition or is not dominated."; remediation = "Define the value before its use in the same block, or move its definition to a block that dominates every use; values from sibling branches need an explicit merge once supported."; break;
        default:
            if (code >= 8601u && code <= 8606u)
                remediation = "Check the OIR container header, artifact kind, schema version, required sections, section bounds and job/producer metadata.";
            break;
    }
    if (code >= 8601u && code <= OIR_VERIFY_DIAG_PAYLOAD_DECODE) {
        hint = "OIR validation passes were skipped because the artifact envelope or payload could not be safely opened.";
    } else if (code >= OIR_VERIFY_DIAG_TYPE_RECORD &&
        code <= OIR_VERIFY_DIAG_SSA_DEFINITION) {
        hint = "Opcode, CFG, terminator, dominance and SSA-use passes were skipped because prerequisite structure or definitions failed.";
    } else if (code >= OIR_VERIFY_DIAG_OPCODE_SHAPE &&
        code <= OIR_VERIFY_DIAG_CFG_EDGE) {
        hint = "Terminator, dominance and SSA-use passes were skipped because instruction validation failed.";
    } else if (code == OIR_VERIFY_DIAG_OPCODE_TYPE_ERROR_LIMIT) {
        hint = "Structural, opcode, CFG, terminator, dominance and SSA-use passes were skipped because independent local opcode type contracts failed.";
    } else if (code == OIR_VERIFY_DIAG_TERMINATOR) {
        hint = "Dominance and SSA-use passes were skipped because terminator validation failed.";
    } else if (code == OIR_VERIFY_DIAG_DOMINANCE) {
        hint = "SSA-use validation was skipped because dominance analysis failed.";
    } else if (code == OIR_VERIFY_DIAG_RUNTIME_CHECK) {
        hint = "Runtime-check validation runs only after structural, CFG, dominance and SSA validation succeed.";
    } else if (code == OIR_VERIFY_DIAG_MEMORY_EFFECT) {
        hint = "Memory/effect validation runs only after structural, CFG, dominance, SSA and runtime-check prerequisites succeed.";
    }
    if (remediation) {
        if (hint) {
            (void)snprintf(contextual_hint, sizeof(contextual_hint),
                "%s Suggested fix: %s", hint, remediation);
        } else {
            (void)snprintf(contextual_hint, sizeof(contextual_hint),
                "Suggested fix: %s", remediation);
        }
        hint = contextual_hint;
    }
    reported_message = message;
    if (failure && (failure->function_id || failure->block_id ||
        failure->instruction_id || failure->value_id || failure->type_id)) {
        (void)snprintf(contextual_message, sizeof(contextual_message),
            "%s [function=%u, block=%u, instruction=%u, value=%u, type=%u]",
            message, failure->function_id, failure->block_id,
            failure->instruction_id, failure->value_id, failure->type_id);
        reported_message = contextual_message;
    }
    if (result->diagnostics_count == 0u) result->failure_code = code;
    if (!invocation->diagnostic_sink.report) return OCC_MODULE_STATUS_FAILED;
    memset(&d, 0, sizeof(d));
    d.struct_size = (uint32_t)sizeof(d);
    d.code = code; d.message_id = code; d.severity = OCC_DIAG_ERROR;
    d.message = reported_message; d.message_length = strlen(reported_message);
    d.hint = hint; d.hint_length = hint ? strlen(hint) : 0u;
    if (invocation->diagnostic_sink.report(invocation->diagnostic_sink.user_context, &d) &&
        result->diagnostics_count != UINT32_MAX)
        result->diagnostics_count++;
    return OCC_MODULE_STATUS_FAILED;
}

static int report_unused_value_warnings(
    const OccModuleInvocationV1* invocation, OccModuleResultV1* result,
    const OirModuleView* module, const uint32_t* use_count) {
    uint32_t i, emitted = 0u, omitted = 0u;
    /* Unused-value diagnostics are advisory. Verification and artifact
       publication must not depend on the optional diagnostic sink. */
    if (!invocation || !result || !module || !use_count) return 1;
    if (!invocation->diagnostic_sink.report) return 1;
    for (i = 0u; i < module->value_count; ++i) {
        OirModuleValue value;
        OccModuleDiagnosticV1 diagnostic;
        char message[192];
        char hint[256];
        int message_length, hint_length;
        if (use_count[i + 1u] != 0u) continue;
        if (emitted >= OIR_VERIFY_MAX_UNUSED_WARNINGS) {
            omitted++;
            continue;
        }
        if (oir_module_get_value(module, i, &value) != OIR_STATUS_OK) continue;
        message_length = snprintf(message, sizeof(message),
            "OIR SSA value is defined but never used. [value=%u]", value.id);
        hint_length = snprintf(hint, sizeof(hint),
            "Warning only; output remains valid. If this value represents an unused source variable, remove its declaration; otherwise remove the dead computation or keep it if a later pass will consume it.");
        if (message_length < 0 || (size_t)message_length >= sizeof(message) ||
            hint_length < 0 || (size_t)hint_length >= sizeof(hint)) continue;
        memset(&diagnostic, 0, sizeof(diagnostic));
        diagnostic.struct_size = (uint32_t)sizeof(diagnostic);
        diagnostic.code = OIR_VERIFY_WARN_UNUSED_VALUE;
        diagnostic.message_id = OIR_VERIFY_WARN_UNUSED_VALUE;
        diagnostic.severity = OCC_DIAG_WARNING;
        diagnostic.message = message;
        diagnostic.message_length = (uint64_t)message_length;
        diagnostic.hint = hint;
        diagnostic.hint_length = (uint64_t)hint_length;
        if (!invocation->diagnostic_sink.report(
                invocation->diagnostic_sink.user_context, &diagnostic)) continue;
        result->diagnostics_count++;
        emitted++;
    }
    if (omitted != 0u) {
        OccModuleDiagnosticV1 diagnostic;
        char message[160];
        int message_length = snprintf(message, sizeof(message),
            "OIR Verifier omitted %u additional unused-value warnings (limit %u).",
            omitted, OIR_VERIFY_MAX_UNUSED_WARNINGS);
        if (message_length < 0 || (size_t)message_length >= sizeof(message)) return 1;
        memset(&diagnostic, 0, sizeof(diagnostic));
        diagnostic.struct_size = (uint32_t)sizeof(diagnostic);
        diagnostic.code = OIR_VERIFY_NOTE_UNUSED_VALUE_LIMIT;
        diagnostic.message_id = OIR_VERIFY_NOTE_UNUSED_VALUE_LIMIT;
        diagnostic.severity = OCC_DIAG_NOTE;
        diagnostic.message = message;
        diagnostic.message_length = (uint64_t)message_length;
        if (!invocation->diagnostic_sink.report(
                invocation->diagnostic_sink.user_context, &diagnostic)) return 1;
        result->diagnostics_count++;
    }
    return 1;
}

static uint32_t OCC_MODULE_CALL oir_verify_process(
    const OccModuleInvocationV1* invocation, OccModuleResultV1* result) {
    OirArtifactView input;
    OirModuleView module;
    OirSectionInput* sections = NULL;
    OirArtifactHeader header;
    OirStatus status;
    size_t required = OIR_HEADER_SIZE, written = 0u;
    uint32_t i, payload_count = 0u;
    uint32_t* unused_value_counts = NULL;
    OirVerifyFailure failure;
    uint32_t rc = OCC_MODULE_STATUS_FAILED;

    memset(&failure, 0, sizeof(failure));
    result->bytes_written = 0u; result->required_output_capacity = 0u;
    result->output_validity = OIR_VALIDITY_NONE; result->failure_code = 0u;
    result->diagnostics_count = 0u;
    if (occ_module_validate_invocation_v1(&g_oir_verify_module.descriptor,
            invocation, result) != OCC_MODULE_STATUS_OK ||
        (invocation->input_count != 1u && invocation->input_count != 2u) || !invocation->inputs ||
        !invocation->inputs[0].bytes ||
        invocation->inputs[0].length > (uint64_t)SIZE_MAX ||
        invocation->output_capacity > (uint64_t)SIZE_MAX)
        return OCC_MODULE_STATUS_INVALID_INVOCATION;

    status = oir_artifact_open(invocation->inputs[0].bytes,
        (size_t)invocation->inputs[0].length, &input);
    if (status != OIR_STATUS_OK || input.header.artifact_kind != OIR_KIND_MODULE ||
        input.header.payload_schema_major != OIR_MODULE_SCHEMA_MAJOR ||
        input.header.payload_schema_minor < OIR_MODULE_SCHEMA_MINOR_LEGACY ||
        input.header.payload_schema_minor > 7u ||
        input.header.producer_stage_id != OCC_STAGE_OIR_LOWERING ||
        input.header.validity != OIR_VALIDITY_VALID ||
        input.header.job_id != invocation->job_id)
        return report_verify_error(invocation, result, 8601u,
            "OIR Verifier accepts OIR_MODULE schemas 1.2 through 1.7 from the lowering stage; schema 1.6 adds memory/effect proofs and schema 1.7 preserves binary/decimal float families plus CHAR/RUNE scalar identity.", NULL);

    for (i = 0u; i < input.section_count; ++i) {
        OirSectionView section;
        if (oir_artifact_get_section(&input, i, &section) != OIR_STATUS_OK) {
            free(unused_value_counts);
            return report_verify_error(invocation, result, 8602u,
                "OIR Verifier could not read an artifact section.", NULL);
        }
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (++payload_count != 1u || section.version != 1u ||
                section.length > (uint64_t)SIZE_MAX)
                return report_verify_error(invocation, result, 8603u,
                    "OIR_MODULE payload section metadata is invalid.", NULL);
            if (oir_module_open(section.data, (size_t)section.length, &module) != OIR_STATUS_OK ||
                module.schema_minor != input.header.payload_schema_minor)
                return report_verify_error(invocation, result, OIR_VERIFY_DIAG_PAYLOAD_DECODE,
                    "OIR_MODULE payload could not be decoded.", NULL);
            {
                OirVerifyFailure type_failures[OIR_VERIFY_MAX_TYPE_ERRORS];
                uint32_t omitted_type_errors = 0u;
                uint32_t type_error_count = validate_type_records(&module,
                    type_failures, OIR_VERIFY_MAX_TYPE_ERRORS, &omitted_type_errors);
                uint32_t type_error_index;
                if (type_error_count != 0u || omitted_type_errors != 0u) {
                    for (type_error_index = 0u; type_error_index < type_error_count;
                        ++type_error_index)
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_TYPE_RECORD, "OIR type record is invalid.",
                            &type_failures[type_error_index]);
                    if (omitted_type_errors != 0u) {
                        OirVerifyFailure overflow_failure;
                        memset(&overflow_failure, 0, sizeof(overflow_failure));
                        overflow_failure.type_id = omitted_type_errors;
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_TYPE_ERROR_LIMIT,
                            "Additional invalid OIR type records were omitted.", &overflow_failure);
                    }
                    return OCC_MODULE_STATUS_FAILED;
                }
            }
            {
                OirVerifyFailure ssa_failures[OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS];
                uint32_t omitted_ssa_errors = 0u;
                uint32_t ssa_error_count = validate_ssa_value_records(&module,
                    ssa_failures, OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS,
                    &omitted_ssa_errors);
                uint32_t ssa_error_index;
                if (ssa_error_count != 0u || omitted_ssa_errors != 0u) {
                    for (ssa_error_index = 0u; ssa_error_index < ssa_error_count;
                        ++ssa_error_index)
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_SSA_DEFINITION,
                            "OIR SSA value definition is invalid.",
                            &ssa_failures[ssa_error_index]);
                    if (omitted_ssa_errors != 0u) {
                        OirVerifyFailure overflow_failure;
                        memset(&overflow_failure, 0, sizeof(overflow_failure));
                        overflow_failure.value_id = omitted_ssa_errors;
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_SSA_DEFINITION_ERROR_LIMIT,
                            "Additional invalid SSA value definitions were omitted.",
                            &overflow_failure);
                    }
                    return OCC_MODULE_STATUS_FAILED;
                }
            }
            {
                OirVerifyFailure instruction_failures[OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS];
                uint32_t omitted_instruction_errors = 0u;
                uint32_t instruction_error_count = validate_instruction_result_records(
                    &module, instruction_failures,
                    OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS,
                    &omitted_instruction_errors);
                uint32_t instruction_error_index;
                if (instruction_error_count != 0u || omitted_instruction_errors != 0u) {
                    for (instruction_error_index = 0u;
                        instruction_error_index < instruction_error_count;
                        ++instruction_error_index)
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_SSA_DEFINITION,
                            "OIR instruction result has no matching SSA definition record.",
                            &instruction_failures[instruction_error_index]);
                    if (omitted_instruction_errors != 0u) {
                        OirVerifyFailure overflow_failure;
                        memset(&overflow_failure, 0, sizeof(overflow_failure));
                        overflow_failure.value_id = omitted_instruction_errors;
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_SSA_DEFINITION_ERROR_LIMIT,
                            "Additional inconsistent instruction result links were omitted.",
                            &overflow_failure);
                    }
                    return OCC_MODULE_STATUS_FAILED;
                }
            }
            {
                OirVerifyFailure type_failures[OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS];
                uint32_t omitted_instruction_type_errors = 0u;
                uint32_t instruction_type_error_count = validate_instruction_type_records(
                    &module, type_failures, OIR_VERIFY_MAX_SSA_DEFINITION_ERRORS,
                    &omitted_instruction_type_errors);
                uint32_t type_error_index;
                if (instruction_type_error_count != 0u ||
                    omitted_instruction_type_errors != 0u) {
                    for (type_error_index = 0u;
                        type_error_index < instruction_type_error_count;
                        ++type_error_index)
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_OPCODE_TYPE,
                            "OIR instruction has an invalid local type contract.",
                            &type_failures[type_error_index]);
                    if (omitted_instruction_type_errors != 0u) {
                        OirVerifyFailure overflow_failure;
                        memset(&overflow_failure, 0, sizeof(overflow_failure));
                        overflow_failure.instruction_id = omitted_instruction_type_errors;
                        (void)report_verify_error(invocation, result,
                            OIR_VERIFY_DIAG_OPCODE_TYPE_ERROR_LIMIT,
                            "Additional invalid instruction type contracts were omitted.",
                            &overflow_failure);
                    }
                    return OCC_MODULE_STATUS_FAILED;
                }
            }
            if (!validate_module(&module, &failure, &unused_value_counts)) {
                return report_verify_error(invocation, result,
                    failure.code ? failure.code : 8603u,
                    "OIR_MODULE validation failed.", &failure);
            }
        }
    }
    if (payload_count != 1u || !find_sections(&input, &sections)) {
        free(unused_value_counts);
        return report_verify_error(invocation, result, 8604u,
            "OIR_MODULE must contain exactly one required payload section.", NULL);
    }

    {
        OirSectionView source_map_section, conversion_section;
        int has_source_map = 0, has_conversion_map = 0;
        status = provenance_find_section(&input, OIR_SECTION_SOURCE_MAP,
            &source_map_section, &has_source_map);
        if (status == OIR_STATUS_OK)
            status = provenance_find_section(&input, OIR_SECTION_CONVERSION_MAP,
                &conversion_section, &has_conversion_map);
        if (status != OIR_STATUS_OK ||
            ((has_source_map || has_conversion_map) && invocation->input_count != 2u)) {
            free(unused_value_counts);
            free(sections);
            return report_verify_error(invocation, result,
                OIR_VERIFY_DIAG_PROVENANCE,
                "Provenance sidecars require the originating SEMANTIC_AST artifact as a second verifier input.",
                NULL);
        }
        if (invocation->input_count == 2u) {
            if (!has_source_map ||
                invocation->inputs[1].length > (uint64_t)SIZE_MAX ||
                verify_artifact_provenance(&input, &module,
                    invocation->inputs[1].bytes,
                    (size_t)invocation->inputs[1].length,
                    invocation->job_id) != OIR_STATUS_OK) {
                free(unused_value_counts);
                free(sections);
                return report_verify_error(invocation, result,
                    OIR_VERIFY_DIAG_PROVENANCE,
                    "SOURCE_MAP or CONVERSION_MAP failed cross-artifact validation against SEMANTIC_AST.",
                    NULL);
            }
        }
    }

    for (i = 0u; i < input.section_count; ++i) {
        if (sections[i].length > SIZE_MAX - required - OIR_SECTION_HEADER_SIZE) {
            free(unused_value_counts);
            free(sections);
            return report_verify_error(invocation, result, 8605u,
                "Verified OIR artifact size overflowed the host size range.", NULL);
        }
        required += OIR_SECTION_HEADER_SIZE + (size_t)sections[i].length;
    }
    if (required > (size_t)invocation->output_capacity) {
        result->required_output_capacity = (uint64_t)required;
        free(unused_value_counts);
        free(sections);
        return OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER;
    }

    /* Publish advisory diagnostics only after the output buffer is sufficient;
       NEED_OUTPUT_BUFFER retries must not duplicate or leak diagnostics. */
    if (!report_unused_value_warnings(invocation, result,
            &module, unused_value_counts)) {
        free(unused_value_counts);
        free(sections);
        return OCC_MODULE_STATUS_FAILED;
    }
    free(unused_value_counts);
    unused_value_counts = NULL;

    header = input.header;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    status = oir_artifact_write(invocation->output_buffer,
        (size_t)invocation->output_capacity, &header, sections,
        input.section_count, &written);
    free(sections);
    if (status != OIR_STATUS_OK || written != required)
        return report_verify_error(invocation, result, 8606u,
            "The verified OIR_MODULE artifact could not be serialized.", NULL);

    result->bytes_written = (uint64_t)written;
    result->output_validity = OIR_VALIDITY_VALID;
    rc = OCC_MODULE_STATUS_OK;
    return rc;
}

static const OccStageModuleV1 g_oir_verify_module = {
    (uint32_t)sizeof(OccStageModuleV1), 0u,
    {
        (uint32_t)sizeof(OccStageDescriptorV1),
        OCC_MODULE_ABI_MAJOR, OCC_MODULE_ABI_MINOR,
        0x00010006u, OCC_STAGE_OIR_VERIFY,
        1u, 0u, 0u, 0u,
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE) |
            OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_SEMANTIC_AST),
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE),
        OIR_KIND_MODULE, 1u, 2u, 0u,
        (uint64_t)OCC_MODULE_CAP_REENTRANT |
            (uint64_t)OCC_MODULE_CAP_DETERMINISTIC |
            (uint64_t)OCC_MODULE_CAP_STATELESS |
            (uint64_t)OCC_MODULE_CAP_DIAGNOSTIC_REPORTING,
        "occ-oir-module-verifier"
    },
    oir_verify_process
};

OCC_MODULE_EXPORT const OccStageModuleV1* OCC_MODULE_CALL
occ_get_stage_module_v1(void) {
    return &g_oir_verify_module;
}
