#include "handler_map.h"
#include "fingerprint.h"
#include "handler_rewrite.h"
#include "symbol.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int pc_increment(Node *node)
{
    Node *value;
    if (!node || node->type != N_ASSIGN || node->count != 1 || node->count2 != 1 || !n_name_is(node->items[0], "pc"))
        return 0;
    value = node->items2[0];
    if (!value || value->type != N_BINARY || value->op != BO_ADD || !value->a || !value->b)
        return 0;
    return (n_name_is(value->a, "pc") || value->a->type == N_NUMBER) && (n_name_is(value->b, "pc") || value->b->type == N_NUMBER);
}

static int inst_assign(Node *node)
{
    Node *value;
    if (!node || node->type != N_ASSIGN || node->count != 1 || node->count2 != 1 || !n_name_is(node->items[0], "inst"))
        return 0;
    value = node->items2[0];
    return value && value->type == N_ELEMENT && n_name_is(value->a, "insts");
}

static int discarded_pair(Node *first, Node *second)
{
    return first && pc_increment(first) && inst_assign(second);
}

static HandlerGroup *map_group(HandlerMap *map, int opcode)
{
    size_t i;
    for (i = 0; i < map->count; i++)
        if (map->items[i].opcode == opcode)
            return &map->items[i];
    if (map->count == map->capacity) {
        map->capacity = map->capacity ? map->capacity * 2 : 16;
        map->items = xrealloc(map->items, map->capacity * sizeof(*map->items));
    }
    memset(&map->items[map->count], 0, sizeof(map->items[map->count]));
    map->items[map->count].opcode = opcode;
    return &map->items[map->count++];
}

static void add_handler(HandlerGroup *group, Node **statements, size_t count)
{
    Node *block = n_new(N_BLOCK);
    Node *copy;
    SymbolTable symbols;
    size_t i;
    Handler *handler;
    for (i = 0; i < count; i++)
        n_add(block, statements[i]);
    copy = n_clone(block);
    symbol_init(&symbols);
    copy = rewrite_handler(copy, &symbols);
    symbol_free(&symbols);
    if (group->count == group->capacity) {
        group->capacity = group->capacity ? group->capacity * 2 : 4;
        group->items = xrealloc(group->items, group->capacity * sizeof(*group->items));
    }
    handler = &group->items[group->count++];
    handler->body = copy;
    handler->fingerprint = fingerprint_generate(copy);
}

static void split_block(HandlerGroup *group, Node *body)
{
    Node **window = NULL;
    size_t count = 0;
    size_t capacity = 0;
    Node *previous = NULL;
    size_t i;
    if (!body)
        return;
    for (i = 0; i < body->count; i++) {
        Node *current = body->items[i];
        if (i == 0) {
            window = xrealloc(window, sizeof(*window));
            capacity = 1;
            window[count++] = current;
            previous = current;
            continue;
        }
        if (discarded_pair(previous, current)) {
            size_t kept = count > 1 ? count - 1 : 0;
            add_handler(group, window, kept);
            count = 0;
            previous = NULL;
            continue;
        }
        if (count == capacity) {
            capacity = capacity ? capacity * 2 : 4;
            window = xrealloc(window, capacity * sizeof(*window));
        }
        window[count++] = current;
        previous = current;
    }
    if (count)
        add_handler(group, window, count);
    free(window);
}

int handler_map_create(const SolvedHandlers *solved, HandlerMap *map, char *error, size_t error_size)
{
    size_t i;
    (void)error;
    (void)error_size;
    memset(map, 0, sizeof(*map));
    for (i = 0; i < solved->count; i++)
        split_block(map_group(map, solved->items[i].opcode), solved->items[i].body);
    return 1;
}

HandlerGroup *handler_map_get(HandlerMap *map, int opcode)
{
    size_t i;
    for (i = 0; i < map->count; i++)
        if (map->items[i].opcode == opcode)
            return &map->items[i];
    return NULL;
}

void handler_map_free(HandlerMap *map)
{
    size_t i;
    size_t j;
    for (i = 0; i < map->count; i++) {
        for (j = 0; j < map->items[i].count; j++) {
            free(map->items[i].items[j].fingerprint);
        }
        free(map->items[i].items);
    }
    free(map->items);
    memset(map, 0, sizeof(*map));
}
