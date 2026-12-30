#ifndef MOONSEC_WALK_H
#define MOONSEC_WALK_H

#include "ast.h"

typedef void (*NodeVisitor)(Node *node, void *context);

void ast_walk(Node *node, NodeVisitor visitor, void *context, int postorder);
Node *ast_find_if(Node *node, const char *state_name);

#endif
