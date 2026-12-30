#include "transform.h"
#include "rewrite.h"
#include "util.h"
#include "walk.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *strip_quotes(const char *value)
{
    size_t length = strlen(value);
    if (length >= 2)
        return xstrndup(value + 1, length - 2);
    return xstrdup(value);
}

static void add_decoded(ConstantMap *map, const unsigned char *bytes, size_t length, char *error, size_t error_size, int *ok)
{
    ConstantMap decoded;
    if (!decode_constants(bytes, length, &decoded, error, error_size)) {
        *ok = 0;
        return;
    }
    constant_map_merge(map, &decoded);
    constant_map_free(&decoded);
}

typedef struct {
    ConstantMap *map;
    char *error;
    size_t error_size;
    int ok;
} Collector;

static void collect_visitor(Node *node, void *context)
{
    Collector *collector = context;
    if (!collector->ok)
        return;
    if (node->type == N_CALL && node->count == 2 && node->items[0]->type == N_NUMBER && node->items[1]->type == N_STRING) {
        char *body = strip_quotes(node->items[1]->text);
        size_t length;
        unsigned char *bytes = decode_string(body, (int)node->items[0]->number, &length);
        add_decoded(collector->map, bytes, length, collector->error, collector->error_size, &collector->ok);
        free(bytes);
        free(body);
    }
    if (node->type == N_STRING && node->text && strncmp(node->text, "\"\\4\\8", 5) == 0) {
        char *body = strip_quotes(node->text);
        size_t length;
        unsigned char *bytes = decode_escape(body, &length);
        add_decoded(collector->map, bytes, length, collector->error, collector->error_size, &collector->ok);
        free(bytes);
        free(body);
    }
}

int collect_constants(Node *root, ConstantMap *map, char *error, size_t error_size)
{
    Collector collector;
    memset(map, 0, sizeof(*map));
    collector.map = map;
    collector.error = error;
    collector.error_size = error_size;
    collector.ok = 1;
    ast_walk(root, collect_visitor, &collector, 0);
    if (!collector.ok)
        constant_map_free(map);
    return collector.ok;
}

static int parse_integer(const char *text, int *value)
{
    char *end = NULL;
    long parsed;
    errno = 0;
    parsed = strtol(text, &end, 10);
    if (end == text || !end || *end || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
        return 0;
    *value = (int)parsed;
    return 1;
}

static Node *replacement_node(const DecodedConstant *constant)
{
    int value;
    Node *result;
    size_t i;
    if (!constant->value_count)
        return NULL;
    if (parse_integer(constant->values[0], &value))
        return n_number(value);
    result = n_name(constant->values[0]);
    for (i = 1; i < constant->value_count; i++) {
        Node *member = n_new(N_MEMBER);
        member->a = result;
        member->b = n_name(constant->values[i]);
        result = member;
    }
    return result;
}

static Node *replace_callback(Node *node, RewriteContext *context)
{
    const ConstantMap *map = context->data;
    if (node->type == N_MEMBER && node->b && node->b->type == N_NAME) {
        const DecodedConstant *constant = constant_map_get(map, node->b->text);
        if (constant) {
            Node *replacement = replacement_node(constant);
            if (replacement)
                return replacement;
        }
    }
    return node;
}

Node *replace_constants(Node *root, const ConstantMap *map)
{
    RewriteContext context;
    memset(&context, 0, sizeof(context));
    context.data = (void *)map;
    return rewrite_tree(root, replace_callback, &context, 0, 0);
}

static int foldable_table(const Node *table)
{
    size_t i;
    for (i = 0; i < table->count; i++) {
        const Node *entry = table->items[i];
        if (entry->a || !entry->b)
            return 0;
        if (entry->b->type == N_NIL || entry->b->type == N_VARARG || entry->b->type == N_TABLE || entry->b->type == N_ANON_FUNC || entry->b->type == N_CALL || entry->b->type == N_METHOD_CALL || entry->b->type == N_BINARY || entry->b->type == N_UNARY || entry->b->type == N_MEMBER || entry->b->type == N_ELEMENT || entry->b->type == N_NAME)
            return 0;
    }
    return 1;
}

static Node *fold_callback(Node *node, RewriteContext *context)
{
    (void)context;
    if (node->type == N_UNARY && node->a) {
        if (node->op == UO_LEN && node->a->type == N_TABLE && foldable_table(node->a))
            return n_number((double)node->a->count);
        if (node->op == UO_NEG && node->a->type == N_NUMBER)
            return n_number(-node->a->number);
    }
    if (node->type == N_BINARY && node->a && node->b && node->a->type == N_NUMBER && node->b->type != N_NUMBER) {
        Node *temporary;
        switch (node->op) {
        case BO_EQ:
        case BO_NE:
            temporary = node->a;
            node->a = node->b;
            node->b = temporary;
            break;
        case BO_LT:
            node->op = BO_GT;
            temporary = node->a;
            node->a = node->b;
            node->b = temporary;
            break;
        case BO_GT:
            node->op = BO_LT;
            temporary = node->a;
            node->a = node->b;
            node->b = temporary;
            break;
        case BO_LE:
            node->op = BO_GE;
            temporary = node->a;
            node->a = node->b;
            node->b = temporary;
            break;
        case BO_GE:
            node->op = BO_LE;
            temporary = node->a;
            node->a = node->b;
            node->b = temporary;
            break;
        default:
            break;
        }
    }
    return node;
}

Node *fold_constants(Node *root)
{
    RewriteContext context;
    memset(&context, 0, sizeof(context));
    return rewrite_tree(root, fold_callback, &context, 1, 0);
}
