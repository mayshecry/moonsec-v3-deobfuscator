#ifndef MOONSEC_TRANSFORM_H
#define MOONSEC_TRANSFORM_H

#include "ast.h"
#include "decode.h"

int collect_constants(Node *root, ConstantMap *map, char *error, size_t error_size);
Node *replace_constants(Node *root, const ConstantMap *map);
Node *fold_constants(Node *root);

#endif
