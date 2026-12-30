#include "handler_rewrite.h"
#include "rewrite.h"
#include "util.h"

#include <string.h>

static int temporary(const Node *node)
{
    return node && node->type == N_NAME && node->text && node->text[0] == '_';
}

static Node *replace_with_name(Node *node, RewriteContext *context)
{
    SymbolInfo *info;
    if (!temporary(node))
        return node;
    info = symbol_get(context->symbols, node->text);
    if (info && info->value && info->value->type == N_NAME)
        return n_clone(info->value);
    return node;
}

static Node *replace_with_element(Node *node, RewriteContext *context)
{
    SymbolInfo *info;
    if (!temporary(node))
        return node;
    info = symbol_get(context->symbols, node->text);
    if (info && info->value && info->value->type == N_ELEMENT && info->read_count == 1 && info->value->a && info->value->a->type == N_NAME && info->value->b && info->value->b->type == N_NAME)
        return n_clone(info->value);
    return node;
}

static Node *replace_with_binary(Node *node, RewriteContext *context)
{
    SymbolInfo *info;
    if (!temporary(node))
        return node;
    info = symbol_get(context->symbols, node->text);
    if (info && info->value && info->value->type == N_BINARY && info->read_count == 1 && info->assignment_count == 0)
        return n_clone(info->value);
    return node;
}

static Node *new_element(Node *table, Node *key)
{
    Node *node = n_new(N_ELEMENT);
    node->a = table;
    node->b = key;
    return node;
}

static Node *new_binary(int op, Node *left, Node *right)
{
    return n_binary(op, left, right);
}

static int should_remove_declaration(Node *node, RewriteContext *context)
{
    size_t i;
    if (node->count2 == 0)
        return 1;
    for (i = 0; i < node->count; i++) {
        SymbolInfo *info = symbol_get(context->symbols, node->items[i]->text);
        if (info && info->read_count > 0)
            return 0;
    }
    return 1;
}

static int should_localize(Node *node, RewriteContext *context)
{
    size_t i;
    for (i = 0; i < node->count; i++) {
        Node *variable = node->items[i];
        SymbolInfo *info;
        if (variable->type != N_NAME || !temporary(variable))
            return 0;
        info = symbol_get(context->symbols, variable->text);
        if (!info || info->declaration != node)
            return 0;
    }
    return node->count > 0;
}

static Node *handler_callback(Node *node, RewriteContext *context)
{
    size_t i;
    if (node->type == N_CALL && n_name_is(node->a, "stk") && node->count == 2 && node->items[0]->type == N_NAME && node->items[1]->type == N_NAME) {
        Node *first = replace_with_element(node->items[0], context);
        Node *second = replace_with_element(node->items[1], context);
        if (first != node->items[0] || second != node->items[1]) {
            Node *call = n_call(node->a, NULL);
            n_add(call, first);
            n_add(call, second);
            return call;
        }
    }
    if (node->type == N_ELEMENT) {
        Node *table = replace_with_name(node->a, context);
        Node *key = replace_with_name(node->b, context);
        if (table != node->a || key != node->b)
            return new_element(table, key);
        key = replace_with_element(node->b, context);
        if (key != node->b)
            return new_element(node->a, key);
    }
    if (node->type == N_BLOCK) {
        int remove = 0;
        Node *block;
        for (i = 0; i < node->count; i++) {
            Node *statement = node->items[i];
            if (statement->type == N_LOCAL && should_remove_declaration(statement, context)) {
                remove = 1;
                break;
            }
        }
        if (remove) {
            block = n_new(N_BLOCK);
            for (i = 0; i < node->count; i++) {
                Node *statement = node->items[i];
                if (statement->type != N_LOCAL || !should_remove_declaration(statement, context))
                    n_add(block, statement);
            }
            return block;
        }
    }
    if (node->type == N_ASSIGN) {
        if (should_localize(node, context)) {
            Node *local = n_new(N_LOCAL);
            for (i = 0; i < node->count; i++)
                n_add(local, node->items[i]);
            for (i = 0; i < node->count2; i++)
                n_add2(local, node->items2[i]);
            return local;
        }
        if (node->count == 1 && node->count2 == 1 && node->items[0]->type == N_ELEMENT && node->items2[0]->type == N_NAME) {
            Node *replacement = replace_with_element(node->items2[0], context);
            if (replacement != node->items2[0]) {
                Node *assign = n_new(N_ASSIGN);
                n_add(assign, node->items[0]);
                n_add2(assign, replacement);
                return assign;
            }
        }
        if (node->count == 1 && node->count2 == 1 && node->items[0]->type == N_NAME && node->items2[0]->type == N_NAME) {
            Node *replacement = replace_with_binary(node->items2[0], context);
            if (replacement != node->items2[0]) {
                Node *assign = n_new(N_ASSIGN);
                n_add(assign, node->items[0]);
                n_add2(assign, replacement);
                return assign;
            }
        }
    }
    if (node->type == N_BINARY) {
        Node *left = replace_with_element(node->a, context);
        Node *right = replace_with_element(node->b, context);
        if (left != node->a || right != node->b)
            return new_binary(node->op, left, right);
        left = replace_with_name(node->a, context);
        right = replace_with_name(node->b, context);
        if (left != node->a || right != node->b)
            return new_binary(node->op, left, right);
    }
    return node;
}

Node *rewrite_handler(Node *root, SymbolTable *symbols)
{
    RewriteContext context;
    memset(&context, 0, sizeof(context));
    context.symbols = symbols;
    return rewrite_tree(root, handler_callback, &context, 1, 1);
}
