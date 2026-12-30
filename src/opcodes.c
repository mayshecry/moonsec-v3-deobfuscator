#include "opcodes.h"

#include <string.h>

typedef struct {
    const char *fingerprint;
    int opcode;
    int action;
} OpcodeMapping;

#include "opcodes.inc"

int lookup_opcode(const char *fingerprint, Instruction *instruction)
{
    size_t i;
    for (i = 0; i < sizeof(opcode_mappings) / sizeof(opcode_mappings[0]); i++) {
        if (strcmp(opcode_mappings[i].fingerprint, fingerprint) == 0) {
            instruction->opcode = opcode_mappings[i].opcode;
            apply_opcode_action(instruction, opcode_mappings[i].action);
            return 1;
        }
    }
    return 0;
}
