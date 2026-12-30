#ifndef MOONSEC_EVAL_H
#define MOONSEC_EVAL_H

#include "ast.h"

int evaluate_key(Node *expression, int *result, char *error, size_t error_size);

#endif
