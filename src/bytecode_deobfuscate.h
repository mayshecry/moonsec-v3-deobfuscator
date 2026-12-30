#ifndef MOONSEC_BYTECODE_DEOBFUSCATE_H
#define MOONSEC_BYTECODE_DEOBFUSCATE_H

#include "bytecode.h"
#include "context.h"

Function *deobfuscate_bytecode(Function *function, Context *context, char *error, size_t error_size);

#endif
