#include "ast.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *xmalloc(size_t size)
{
    void *p = malloc(size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static void *xrealloc(void *old, size_t size)
{
    void *p = realloc(old, size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static char *xstrdup(const char *value)
{
    size_t n = strlen(value) + 1;
    char *p = xmalloc(n);
    memcpy(p, value, n);
    return p;
}

Node *n_new(NodeType type)
{
    Node *node = xmalloc(sizeof(*node));
    memset(node, 0, sizeof(*node));
    node->type = type;
    return node;
}

Node *n_name(const char *value)
{
    Node *node = n_new(N_NAME);
    node->text = xstrdup(value);
    return node;
}

Node *n_number(double value)
{
    Node *node = n_new(N_NUMBER);
    node->number = value;
    return node;
}

Node *n_string(const char *value)
{
    Node *node = n_new(N_STRING);
    node->text = xstrdup(value);
    return node;
}

Node *n_boolean(int value)
{
    Node *node = n_new(N_BOOL);
    node->flag = !!value;
    return node;
}

Node *n_nil(void)
{
    return n_new(N_NIL);
}

Node *n_vararg(void)
{
    return n_new(N_VARARG);
}

Node *n_binary(int op, Node *left, Node *right)
{
    Node *node = n_new(N_BINARY);
    node->op = op;
    node->a = left;
    node->b = right;
    return node;
}

Node *n_unary(int op, Node *operand)
{
    Node *node = n_new(N_UNARY);
    node->op = op;
    node->a = operand;
    return node;
}

Node *n_call(Node *function, Node *method)
{
    Node *node = n_new(method ? N_METHOD_CALL : N_CALL);
    node->a = function;
    node->b = method;
    return node;
}

void n_add(Node *node, Node *child)
{
    if (node->count == node->capacity) {
        node->capacity = node->capacity ? node->capacity * 2 : 4;
        node->items = xrealloc(node->items, node->capacity * sizeof(*node->items));
    }
    node->items[node->count++] = child;
}

void n_add2(Node *node, Node *child)
{
    if (node->count2 == node->capacity2) {
        node->capacity2 = node->capacity2 ? node->capacity2 * 2 : 4;
        node->items2 = xrealloc(node->items2, node->capacity2 * sizeof(*node->items2));
    }
    node->items2[node->count2++] = child;
}

int n_name_is(const Node *node, const char *value)
{
    return node && node->type == N_NAME && node->text && strcmp(node->text, value) == 0;
}

int n_number_is(const Node *node, double value)
{
    return node && node->type == N_NUMBER && node->number == value;
}

static Node *clone_node(const Node *node)
{
    Node *copy;
    size_t i;
    if (!node)
        return NULL;
    copy = n_new(node->type);
    copy->op = node->op;
    copy->flag = node->flag;
    copy->number = node->number;
    if (node->text)
        copy->text = xstrdup(node->text);
    copy->a = clone_node(node->a);
    copy->b = clone_node(node->b);
    copy->c = clone_node(node->c);
    copy->d = clone_node(node->d);
    copy->e = clone_node(node->e);
    for (i = 0; i < node->count; i++)
        n_add(copy, clone_node(node->items[i]));
    for (i = 0; i < node->count2; i++)
        n_add2(copy, clone_node(node->items2[i]));
    return copy;
}

Node *n_clone(const Node *node)
{
    return clone_node(node);
}

const char *n_type_name(NodeType type)
{
    static const char *names[] = {
        "block", "name", "number", "string", "boolean", "nil", "vararg",
        "binary", "unary", "call", "method_call", "member", "element", "table",
        "entry", "anonymous_function", "parameters", "expression_statement", "assign",
        "local", "local_function", "function", "if", "clause", "while", "repeat",
        "numeric_for", "generic_for", "do", "return", "break", "goto", "label"
    };
    if ((int)type < 0 || (size_t)type >= sizeof(names) / sizeof(names[0]))
        return "unknown";
    return names[type];
}
