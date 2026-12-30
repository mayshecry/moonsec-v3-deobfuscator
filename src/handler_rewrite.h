#ifndef MOONSEC_HANDLER_REWRITE_H
#define MOONSEC_HANDLER_REWRITE_H

#include "ast.h"
#include "symbol.h"

Node *rewrite_handler(Node *root, SymbolTable *symbols);

#endif
