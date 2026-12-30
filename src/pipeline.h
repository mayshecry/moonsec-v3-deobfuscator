#ifndef MOONSEC_PIPELINE_H
#define MOONSEC_PIPELINE_H

#include "bytecode.h"

Function *deobfuscate_lua(const char *code, char *error, size_t error_size);

#endif
