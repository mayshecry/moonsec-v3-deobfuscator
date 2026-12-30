#ifndef MOONSEC_SYMBOL_H
#define MOONSEC_SYMBOL_H

#include "ast.h"

typedef struct {
    char *name;
    Node *declaration;
    Node *value;
    int assignment_count;
    int read_count;
} SymbolInfo;

typedef struct {
    SymbolInfo *items;
    size_t count;
    size_t capacity;
} SymbolTable;

void symbol_init(SymbolTable *table);
void symbol_free(SymbolTable *table);
void symbol_build(Node *root, SymbolTable *table);
SymbolInfo *symbol_get(SymbolTable *table, const char *name);

#endif
