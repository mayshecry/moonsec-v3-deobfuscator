#ifndef MOONSEC_RENAME_H
#define MOONSEC_RENAME_H

#include "ast.h"
#include "util.h"

Node *rename_ast(Node *root, const StringMap *fixed_names);

#endif
