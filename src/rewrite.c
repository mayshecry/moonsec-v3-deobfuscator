#include "rewrite.h"

static Node *rewrite_node(Node *node, RewriteCallback callback, RewriteContext *context, int postorder, int *changed);

static Node *rewrite_ptr(Node **pointer, RewriteCallback callback, RewriteContext *context, int postorder, int *changed)
{
    if (!pointer || !*pointer)
        return *pointer;
    *pointer = rewrite_node(*pointer, callback, context, postorder, changed);
    return *pointer;
}

static void rewrite_list(Node **items, size_t count, RewriteCallback callback, RewriteContext *context, int postorder, int *changed)
{
    size_t i;
    for (i = 0; i < count; i++)
        items[i] = rewrite_node(items[i], callback, context, postorder, changed);
}

static void rewrite_children(Node *node, RewriteCallback callback, RewriteContext *context, int postorder, int *changed)
{
    size_t i;
    switch (node->type) {
    case N_BINARY:
    case N_MEMBER:
    case N_ELEMENT:
    case N_WHILE:
    case N_CLAUSE:
    case N_REPEAT:
    case N_ANON_FUNC:
    case N_ENTRY:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_DO:
    case N_GOTO:
    case N_LABEL:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        break;
    case N_CALL:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        break;
    case N_METHOD_CALL:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        break;
    case N_TABLE:
    case N_BLOCK:
    case N_RETURN:
    case N_PARAMETERS:
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        break;
    case N_LOCAL:
    case N_ASSIGN:
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        rewrite_list(node->items2, node->count2, callback, context, postorder, changed);
        break;
    case N_GEN_FOR:
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        rewrite_list(node->items2, node->count2, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        break;
    case N_NUM_FOR:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        rewrite_ptr(&node->c, callback, context, postorder, changed);
        rewrite_ptr(&node->d, callback, context, postorder, changed);
        rewrite_ptr(&node->e, callback, context, postorder, changed);
        break;
    case N_IF:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_list(node->items, node->count, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        rewrite_ptr(&node->a, callback, context, postorder, changed);
        rewrite_ptr(&node->b, callback, context, postorder, changed);
        rewrite_ptr(&node->c, callback, context, postorder, changed);
        break;
    default:
        break;
    }
    (void)i;
}

static Node *rewrite_node(Node *node, RewriteCallback callback, RewriteContext *context, int postorder, int *changed)
{
    Node *replacement;
    if (!node)
        return NULL;
    if (!postorder) {
        replacement = callback(node, context);
        if (replacement != node) {
            *changed = 1;
            return replacement;
        }
        rewrite_children(node, callback, context, postorder, changed);
        return node;
    }
    rewrite_children(node, callback, context, postorder, changed);
    replacement = callback(node, context);
    if (replacement != node) {
        *changed = 1;
        return replacement;
    }
    return node;
}

Node *rewrite_tree(Node *root, RewriteCallback callback, RewriteContext *context, int postorder, int fixed_point)
{
    int changed;
    do {
        if (context->symbols)
            symbol_build(root, context->symbols);
        changed = 0;
        root = rewrite_node(root, callback, context, postorder, &changed);
    } while (changed && fixed_point);
    return root;
}
