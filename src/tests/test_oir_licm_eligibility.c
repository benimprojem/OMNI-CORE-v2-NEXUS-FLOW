#include "oir_licm_eligibility.h"
#include "oir_module_opcode.h"

#include <stdio.h>

static int expect(uint16_t opcode, int expected) {
    int actual = oir_licm_opcode_has_safe_effects(opcode);
    if (actual != expected) {
        fprintf(stderr, "opcode %u: expected %d, got %d\n",
            (unsigned)opcode, expected, actual);
        return 0;
    }
    return 1;
}

int main(void) {
    static const uint16_t safe[] = {
        OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT, OIR_OP_CONST_BOOL,
        OIR_OP_ADD, OIR_OP_SUB, OIR_OP_MUL, OIR_OP_NEG,
        OIR_OP_BIT_AND, OIR_OP_BIT_OR, OIR_OP_BIT_XOR, OIR_OP_BIT_NOT,
        OIR_OP_CMP_EQ, OIR_OP_CMP_NE, OIR_OP_CMP_LT,
        OIR_OP_CMP_LE, OIR_OP_CMP_GT, OIR_OP_CMP_GE, OIR_OP_CAST
    };
    static const uint16_t rejected[] = {
        OIR_OP_DIV, OIR_OP_REM, OIR_OP_BIT_SHL, OIR_OP_BIT_SHR,
        OIR_OP_CALL, OIR_OP_LOAD, OIR_OP_STORE, OIR_OP_BRANCH,
        OIR_OP_COND_BRANCH, OIR_OP_RETURN, OIR_OP_UNREACHABLE,
        OIR_OP_CHECK, OIR_OP_TRAP, 65535u
    };
    unsigned i;
    for (i = 0u; i < sizeof(safe) / sizeof(safe[0]); ++i)
        if (!expect(safe[i], 1)) return 1;
    for (i = 0u; i < sizeof(rejected) / sizeof(rejected[0]); ++i)
        if (!expect(rejected[i], 0)) return 1;
    return 0;
}
