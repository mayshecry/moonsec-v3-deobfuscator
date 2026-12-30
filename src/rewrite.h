#ifndef MOONSEC_REWRITE_H
#define MOONSEC_REWRITE_H

#include "ast.h"
#include "symbol.h"

typedef struct {
    void *data;
    SymbolTable *symbols;
} RewriteContext;

typedef Node *(*RewriteCallback)(Node *node, RewriteContext *context);

Node *rewrite_tree(Node *root, RewriteCallback callback, RewriteContext *context, int postorder, int fixed_point);

#endif
