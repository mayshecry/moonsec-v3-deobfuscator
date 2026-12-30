#ifndef MOONSEC_OPCODES_H
#define MOONSEC_OPCODES_H

#include "bytecode.h"

int lookup_opcode(const char *fingerprint, Instruction *instruction);

#endif
