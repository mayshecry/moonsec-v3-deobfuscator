#ifndef MOONSEC_CONTEXT_H
#define MOONSEC_CONTEXT_H

#include "ast.h"
#include "util.h"

typedef struct {
    StringMap identified_names;
    Node **key_expressions;
    size_t key_count;
    size_t key_capacity;
    int proto_format[64];
    size_t proto_count;
    int constant_format[256];
    Node *wrapper;
    Node *vm_tree;
    char *bytecode_string;
    int bytecode_key;
    int constant_key;
} Context;

void context_init(Context *context);
void context_free(Context *context);
void context_identify(Context *context, const char *old_name, const char *new_name);
void context_add_key(Context *context, Node *expression);

#endif
