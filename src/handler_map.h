#ifndef MOONSEC_HANDLER_MAP_H
#define MOONSEC_HANDLER_MAP_H

#include "ast.h"
#include "tree.h"

typedef struct {
    Node *body;
    char *fingerprint;
} Handler;

typedef struct {
    int opcode;
    Handler *items;
    size_t count;
    size_t capacity;
} HandlerGroup;

typedef struct {
    HandlerGroup *items;
    size_t count;
    size_t capacity;
} HandlerMap;

int handler_map_create(const SolvedHandlers *solved, HandlerMap *map, char *error, size_t error_size);
HandlerGroup *handler_map_get(HandlerMap *map, int opcode);
void handler_map_free(HandlerMap *map);

#endif
