#ifndef MOONSEC_TREE_H
#define MOONSEC_TREE_H

#include "ast.h"

typedef struct {
    int opcode;
    Node *body;
} SolvedHandler;

typedef struct {
    SolvedHandler *items;
    size_t count;
    size_t capacity;
} SolvedHandlers;

int solve_vm_tree(Node *tree, const char *state_name, SolvedHandlers *result, char *error, size_t error_size);
void solved_handlers_free(SolvedHandlers *handlers);

#endif
