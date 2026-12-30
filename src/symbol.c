#include "symbol.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

void symbol_init(SymbolTable *table)
{
    memset(table, 0, sizeof(*table));
}

void symbol_free(SymbolTable *table)
{
    size_t i;
    for (i = 0; i < table->count; i++)
        free(table->items[i].name);
    free(table->items);
    memset(table, 0, sizeof(*table));
}

static SymbolInfo *find_symbol(SymbolTable *table, const char *name)
{
    size_t i;
    for (i = 0; i < table->count; i++)
        if (strcmp(table->items[i].name, name) == 0)
            return &table->items[i];
    return NULL;
}

SymbolInfo *symbol_get(SymbolTable *table, const char *name)
{
    return find_symbol(table, name);
}

static void define_symbol(SymbolTable *table, const char *name, Node *declaration, Node *value)
{
    SymbolInfo *info = find_symbol(table, name);
    if (!info) {
        if (table->count == table->capacity) {
            table->capacity = table->capacity ? table->capacity * 2 : 16;
            table->items = xrealloc(table->items, table->capacity * sizeof(*table->items));
        }
        info = &table->items[table->count++];
        memset(info, 0, sizeof(*info));
        info->name = xstrdup(name);
    }
    info->declaration = declaration;
    info->value = value;
    info->assignment_count = 0;
    info->read_count = 0;
}

static void symbol_walk(Node *node, SymbolTable *table);

static void symbol_list(Node **items, size_t count, SymbolTable *table)
{
    size_t i;
    for (i = 0; i < count; i++)
        symbol_walk(items[i], table);
}

static void symbol_walk(Node *node, SymbolTable *table)
{
    size_t i;
    if (!node)
        return;
    switch (node->type) {
    case N_NAME: {
        SymbolInfo *info = find_symbol(table, node->text);
        if (info)
            info->read_count++;
        break;
    }
    case N_LOCAL: {
        symbol_list(node->items2, node->count2, table);
        for (i = 0; i < node->count; i++) {
            Node *value = i < node->count2 ? node->items2[i] : node->count2 ? node->items2[node->count2 - 1] : NULL;
            define_symbol(table, node->items[i]->text, node, value);
        }
        break;
    }
    case N_ASSIGN: {
        symbol_list(node->items2, node->count2, table);
        for (i = 0; i < node->count; i++) {
            Node *variable = node->items[i];
            if (variable->type != N_NAME) {
                symbol_walk(variable, table);
                continue;
            }
            {
                Node *value = i < node->count2 ? node->items2[i] : node->count2 ? node->items2[node->count2 - 1] : NULL;
                SymbolInfo *info = find_symbol(table, variable->text);
                if (info) {
                    info->value = NULL;
                    info->assignment_count++;
                } else {
                    define_symbol(table, variable->text, node, value);
                }
            }
        }
        break;
    }
    case N_PARAMETERS:
        for (i = 0; i < node->count; i++)
            define_symbol(table, node->items[i]->text, node, NULL);
        break;
    case N_FUNCTION:
    case N_LOCAL_FUNC:
        define_symbol(table, node->a->text, node, NULL);
        symbol_walk(node->b, table);
        symbol_walk(node->c, table);
        break;
    case N_NUM_FOR:
        symbol_walk(node->b, table);
        symbol_walk(node->c, table);
        symbol_walk(node->d, table);
        define_symbol(table, node->a->text, node, NULL);
        symbol_walk(node->e, table);
        break;
    case N_GEN_FOR:
        symbol_list(node->items2, node->count2, table);
        for (i = 0; i < node->count; i++)
            define_symbol(table, node->items[i]->text, node, NULL);
        symbol_walk(node->b, table);
        break;
    case N_BINARY:
    case N_MEMBER:
    case N_ELEMENT:
    case N_WHILE:
    case N_CLAUSE:
    case N_REPEAT:
    case N_ANON_FUNC:
    case N_ENTRY:
        symbol_walk(node->a, table);
        symbol_walk(node->b, table);
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_DO:
    case N_GOTO:
    case N_LABEL:
        symbol_walk(node->a, table);
        break;
    case N_CALL:
        symbol_walk(node->a, table);
        symbol_list(node->items, node->count, table);
        break;
    case N_METHOD_CALL:
        symbol_walk(node->a, table);
        symbol_walk(node->b, table);
        symbol_list(node->items, node->count, table);
        break;
    case N_TABLE:
    case N_BLOCK:
    case N_RETURN:
        symbol_list(node->items, node->count, table);
        break;
    case N_IF:
        symbol_walk(node->a, table);
        symbol_list(node->items, node->count, table);
        symbol_walk(node->b, table);
        break;
    default:
        break;
    }
}

void symbol_build(Node *root, SymbolTable *table)
{
    symbol_free(table);
    symbol_init(table);
    symbol_walk(root, table);
}
