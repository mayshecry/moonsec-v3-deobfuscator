#ifndef MOONSEC_ANALYZE_H
#define MOONSEC_ANALYZE_H

#include "context.h"

int analyze_ast(Node *root, Context *context, char *error, size_t error_size);

#endif
