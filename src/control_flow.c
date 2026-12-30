#include "control_flow.h"
#include "rewrite.h"
#include "tree.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    char *error;
    size_t error_size;
    int failed;
} ControlFlowContext;

static int is_terminator(const Node *node)
{
    return node && (node->type == N_BREAK || node->type == N_LABEL || node->type == N_GOTO);
}

static int is_break_or_do(const Node *node)
{
    return node && (node->type == N_BREAK || node->type == N_DO);
}

static void append_until_terminator(Node *target, const Node *source)
{
    size_t i;
    if (!source)
        return;
    for (i = 0; i < source->count; i++) {
        if (is_terminator(source->items[i]))
            break;
        n_add(target, source->items[i]);
    }
}

static Node *create_replacement(const Node *body)
{
    Node *inner;
    Node *if_body;
    Node *else_body;
    Node *clause;
    Node *result;
    if (!body || body->count == 0 || body->items[0]->type != N_IF)
        return NULL;
    inner = body->items[0];
    if (!inner->a || !inner->a->b)
        return NULL;
    if_body = n_new(N_BLOCK);
    else_body = n_new(N_BLOCK);
    append_until_terminator(if_body, inner->a->b);
    if (body->count > 1) {
        Node *rest = n_new(N_BLOCK);
        size_t i;
        for (i = 1; i < body->count; i++)
            n_add(rest, body->items[i]);
        append_until_terminator(else_body, rest);
    }
    clause = n_new(N_CLAUSE);
    clause->a = inner->a->a;
    clause->b = if_body;
    result = n_new(N_IF);
    result->a = clause;
    result->b = else_body;
    return result;
}

static int numeric_for_match(const Node *node)
{
    const Node *body = node->e;
    size_t count;
    if (!body)
        return 0;
    count = body->count;
    if (count && is_break_or_do(body->items[count - 1]))
        return 1;
    if (count && body->items[0]->type == N_IF) {
        const Node *clause = body->items[0]->a;
        if (clause && clause->b && clause->b->count && is_break_or_do(clause->b->items[clause->b->count - 1]))
            return 1;
    }
    return 0;
}

static int if_match(const Node *node)
{
    const Node *body = node->a ? node->a->b : NULL;
    return body && body->count >= 2 && body->items[0]->type == N_IF && body->items[body->count - 1]->type == N_LABEL;
}

static int state_machine(const Node *node)
{
    if (!node)
        return 0;
    if (node->type == N_WHILE && node->a && node->a->type == N_BINARY && node->a->b && node->a->b->type == N_NUMBER && node->a->b->number == -1)
        return 1;
    if (node->type == N_NUM_FOR && node->b && node->b->type == N_NUMBER && node->c && node->c->type == N_NUMBER && node->e && node->e->count == 1 && node->e->items[0]->type == N_IF)
        return 1;
    return 0;
}

static const char *state_name(const Node *node)
{
    if (node->type == N_WHILE && node->a && node->a->a && node->a->a->type == N_NAME)
        return node->a->a->text;
    if (node->type == N_NUM_FOR && node->a && node->a->type == N_NAME)
        return node->a->text;
    return NULL;
}

static Node *state_tree(const Node *node)
{
    const Node *body = node->type == N_WHILE ? node->b : node->e;
    if (!body || body->count == 0 || body->items[0]->type != N_IF)
        return NULL;
    return body->items[0];
}

static void sort_handlers(SolvedHandlers *handlers)
{
    size_t i;
    for (i = 1; i < handlers->count; i++) {
        SolvedHandler current = handlers->items[i];
        size_t j = i;
        while (j > 0 && handlers->items[j - 1].opcode > current.opcode) {
            handlers->items[j] = handlers->items[j - 1];
            j--;
        }
        handlers->items[j] = current;
    }
}

static void replace_state_machine(Node *block, size_t index, const SolvedHandlers *handlers)
{
    size_t total = block->count - 1;
    size_t i;
    size_t output = 0;
    Node **items;
    for (i = 0; i < handlers->count; i++) {
        if (handlers->items[i].body)
            total += handlers->items[i].body->count;
    }
    items = xmalloc((total ? total : 1) * sizeof(*items));
    for (i = 0; i < index; i++)
        items[output++] = block->items[i];
    for (i = 0; i < handlers->count; i++) {
        const Node *body = handlers->items[i].body;
        size_t j;
        if (!body)
            continue;
        for (j = 0; j < body->count; j++)
            items[output++] = body->items[j];
    }
    for (i = index + 1; i < block->count; i++)
        items[output++] = block->items[i];
    free(block->items);
    block->items = items;
    block->count = output;
    block->capacity = output ? output : 1;
}

static void remove_state_machines(Node *block, ControlFlowContext *context)
{
    Node **machines = NULL;
    size_t machine_count = 0;
    size_t i;
    for (i = 0; i < block->count; i++) {
        if (state_machine(block->items[i])) {
            machines = xrealloc(machines, (machine_count + 1) * sizeof(*machines));
            machines[machine_count++] = block->items[i];
        }
    }
    for (i = 0; i < machine_count && !context->failed; i++) {
        Node *machine = machines[i];
        size_t index = block->count;
        size_t j;
        const char *name = state_name(machine);
        Node *tree = state_tree(machine);
        SolvedHandlers solved;
        for (j = 0; j < block->count; j++) {
            if (block->items[j] == machine) {
                index = j;
                break;
            }
        }
        if (index == block->count || !name || !tree) {
            context->failed = 1;
            snprintf(context->error, context->error_size, "invalid state machine");
            break;
        }
        if (!solve_vm_tree(tree, name, &solved, context->error, context->error_size)) {
            context->failed = 1;
            break;
        }
        sort_handlers(&solved);
        replace_state_machine(block, index, &solved);
        solved_handlers_free(&solved);
    }
    free(machines);
}

static void remove_unreachable(Node *block)
{
    size_t i;
    for (i = 0; i < block->count; i++) {
        if (block->items[i]->type == N_DO || block->items[i]->type == N_RETURN || block->items[i]->type == N_BREAK) {
            if (i + 1 < block->count)
                block->count = i + 1;
            return;
        }
    }
}

static Node *control_flow_callback(Node *node, RewriteContext *rewrite_context)
{
    ControlFlowContext *context = rewrite_context->data;
    if (context->failed)
        return node;
    if (node->type == N_REPEAT) {
        if (node->b && node->b->type == N_BOOL && node->b->flag) {
            Node *replacement = create_replacement(node->a);
            if (!replacement) {
                context->failed = 1;
                snprintf(context->error, context->error_size, "invalid repeat state machine");
            }
            return replacement ? replacement : node;
        }
    } else if (node->type == N_NUM_FOR) {
        if (numeric_for_match(node)) {
            Node *replacement = create_replacement(node->e);
            if (!replacement) {
                context->failed = 1;
                snprintf(context->error, context->error_size, "invalid numeric for replacement");
            }
            return replacement ? replacement : node;
        }
    } else if (node->type == N_IF) {
        if (if_match(node)) {
            Node *replacement = create_replacement(node->a->b);
            if (!replacement) {
                context->failed = 1;
                snprintf(context->error, context->error_size, "invalid if replacement");
            }
            return replacement ? replacement : node;
        }
    } else if (node->type == N_BLOCK) {
        remove_state_machines(node, context);
        remove_unreachable(node);
    }
    return node;
}

Node *control_flow_rewrite(Node *root, char *error, size_t error_size)
{
    ControlFlowContext context;
    RewriteContext rewrite_context;
    context.error = error;
    context.error_size = error_size;
    context.failed = 0;
    rewrite_context.data = &context;
    rewrite_context.symbols = NULL;
    root = rewrite_tree(root, control_flow_callback, &rewrite_context, 1, 0);
    return context.failed ? NULL : root;
}
