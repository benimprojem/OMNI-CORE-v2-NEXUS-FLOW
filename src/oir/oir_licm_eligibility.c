#include "oir_licm_eligibility.h"

#include "oir_module_opcode.h"

int oir_licm_opcode_has_safe_effects(uint16_t opcode_id) {
    const OirOpcodeDescriptor* descriptor = oir_opcode_lookup(opcode_id);
    const uint32_t forbidden = OIR_OPCODE_FLAG_MAY_TRAP |
        OIR_OPCODE_FLAG_READS_MEMORY |
        OIR_OPCODE_FLAG_WRITES_MEMORY |
        OIR_OPCODE_FLAG_TERMINATOR;

    if (!descriptor ||
        (descriptor->flags & OIR_OPCODE_FLAG_PURE) == 0u ||
        (descriptor->flags & forbidden) != 0u ||
        descriptor->result_rule != OIR_OPCODE_RESULT_REQUIRED) {
        return 0;
    }
    return 1;
}
