#include "walk.h"

#include <string.h>

static void visit_children(Node *node, NodeVisitor visitor, void *context, int postorder)
{
    size_t i;
    if (!node)
        return;
    switch (node->type) {
    case N_BINARY:
    case N_MEMBER:
    case N_ELEMENT:
    case N_WHILE:
    case N_CLAUSE:
    case N_REPEAT:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_DO:
        ast_walk(node->a, visitor, context, postorder);
        break;
    case N_CALL:
        ast_walk(node->a, visitor, context, postorder);
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        break;
    case N_METHOD_CALL:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        break;
    case N_TABLE:
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        break;
    case N_ENTRY:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        break;
    case N_ANON_FUNC:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        break;
    case N_PARAMETERS:
    case N_BLOCK:
    case N_RETURN:
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        break;
    case N_LOCAL:
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        for (i = 0; i < node->count2; i++)
            ast_walk(node->items2[i], visitor, context, postorder);
        break;
    case N_ASSIGN:
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        for (i = 0; i < node->count2; i++)
            ast_walk(node->items2[i], visitor, context, postorder);
        break;
    case N_GEN_FOR:
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        for (i = 0; i < node->count2; i++)
            ast_walk(node->items2[i], visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        break;
    case N_NUM_FOR:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        ast_walk(node->c, visitor, context, postorder);
        ast_walk(node->d, visitor, context, postorder);
        ast_walk(node->e, visitor, context, postorder);
        break;
    case N_IF:
        ast_walk(node->a, visitor, context, postorder);
        for (i = 0; i < node->count; i++)
            ast_walk(node->items[i], visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        ast_walk(node->a, visitor, context, postorder);
        ast_walk(node->b, visitor, context, postorder);
        ast_walk(node->c, visitor, context, postorder);
        break;
    case N_GOTO:
    case N_LABEL:
        ast_walk(node->a, visitor, context, postorder);
        break;
    default:
        break;
    }
}

void ast_walk(Node *node, NodeVisitor visitor, void *context, int postorder)
{
    if (!node)
        return;
    if (!postorder)
        visitor(node, context);
    visit_children(node, visitor, context, postorder);
    if (postorder)
        visitor(node, context);
}

static int is_state_if(Node *node, const char *state_name)
{
    Node *condition;
    if (!node || node->type != N_IF || !node->a)
        return 0;
    condition = node->a->a;
    return condition && condition->type == N_BINARY && n_name_is(condition->a, state_name);
}

Node *ast_find_if(Node *node, const char *state_name)
{
    Node *found;
    size_t i;
    if (!node)
        return NULL;
    if (is_state_if(node, state_name))
        return node;
    switch (node->type) {
    case N_BLOCK:
    case N_RETURN:
    case N_PARAMETERS:
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        break;
    case N_LOCAL:
    case N_ASSIGN:
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        for (i = 0; i < node->count2; i++) {
            found = ast_find_if(node->items2[i], state_name);
            if (found)
                return found;
        }
        break;
    case N_BINARY:
    case N_MEMBER:
    case N_ELEMENT:
    case N_WHILE:
    case N_CLAUSE:
    case N_REPEAT:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_DO:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        break;
    case N_CALL:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        break;
    case N_METHOD_CALL:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        break;
    case N_TABLE:
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        break;
    case N_ENTRY:
    case N_ANON_FUNC:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        break;
    case N_GEN_FOR:
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        for (i = 0; i < node->count2; i++) {
            found = ast_find_if(node->items2[i], state_name);
            if (found)
                return found;
        }
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        break;
    case N_NUM_FOR:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        found = ast_find_if(node->c, state_name);
        if (found)
            return found;
        found = ast_find_if(node->d, state_name);
        if (found)
            return found;
        found = ast_find_if(node->e, state_name);
        if (found)
            return found;
        break;
    case N_IF:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        for (i = 0; i < node->count; i++) {
            found = ast_find_if(node->items[i], state_name);
            if (found)
                return found;
        }
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        found = ast_find_if(node->b, state_name);
        if (found)
            return found;
        found = ast_find_if(node->c, state_name);
        if (found)
            return found;
        break;
    case N_GOTO:
    case N_LABEL:
        found = ast_find_if(node->a, state_name);
        if (found)
            return found;
        break;
    default:
        break;
    }
    return NULL;
}
