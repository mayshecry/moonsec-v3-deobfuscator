#include "rename.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *old_name;
    char **names;
    size_t count;
    size_t capacity;
} Binding;

typedef struct Scope Scope;

struct Scope {
    Binding *bindings;
    size_t count;
    size_t capacity;
    Scope *parent;
};

typedef struct {
    const StringMap *fixed;
    int counter;
    Scope *scope;
} RenameContext;

static Scope *scope_new(Scope *parent)
{
    Scope *scope = xmalloc(sizeof(*scope));
    memset(scope, 0, sizeof(*scope));
    scope->parent = parent;
    return scope;
}

static void scope_free(Scope *scope)
{
    size_t i;
    size_t j;
    for (i = 0; i < scope->count; i++) {
        free(scope->bindings[i].old_name);
        for (j = 0; j < scope->bindings[i].count; j++)
            free(scope->bindings[i].names[j]);
        free(scope->bindings[i].names);
    }
    free(scope->bindings);
    free(scope);
}

static Binding *find_binding(Scope *scope, const char *name)
{
    size_t i;
    for (i = 0; i < scope->count; i++)
        if (strcmp(scope->bindings[i].old_name, name) == 0)
            return &scope->bindings[i];
    return NULL;
}

static void define_name(RenameContext *context, Node *name)
{
    const char *old = name->text;
    const char *fixed = string_map_get(context->fixed, old);
    char generated[32];
    const char *new_name;
    Binding *binding;
    if (fixed) {
        new_name = fixed;
    } else {
        snprintf(generated, sizeof(generated), "_%d", context->counter++);
        new_name = generated;
    }
    binding = find_binding(context->scope, old);
    if (!binding) {
        if (context->scope->count == context->scope->capacity) {
            context->scope->capacity = context->scope->capacity ? context->scope->capacity * 2 : 8;
            context->scope->bindings = xrealloc(context->scope->bindings, context->scope->capacity * sizeof(*context->scope->bindings));
        }
        binding = &context->scope->bindings[context->scope->count++];
        memset(binding, 0, sizeof(*binding));
        binding->old_name = xstrdup(old);
    }
    if (binding->count == binding->capacity) {
        binding->capacity = binding->capacity ? binding->capacity * 2 : 2;
        binding->names = xrealloc(binding->names, binding->capacity * sizeof(*binding->names));
    }
    binding->names[binding->count++] = xstrdup(new_name);
    name->text = xstrdup(new_name);
}

static const char *lookup_name(RenameContext *context, const char *name)
{
    Scope *scope;
    for (scope = context->scope; scope; scope = scope->parent) {
        Binding *binding = find_binding(scope, name);
        if (binding && binding->count)
            return binding->names[binding->count - 1];
    }
    return NULL;
}

static void rename_node(Node *node, RenameContext *context);

static void scope_pop(RenameContext *context)
{
    Scope *parent = context->scope->parent;
    scope_free(context->scope);
    context->scope = parent;
}

static void rename_list(Node **items, size_t count, RenameContext *context)
{
    size_t i;
    for (i = 0; i < count; i++)
        rename_node(items[i], context);
}

static void rename_parameters(Node *parameters, RenameContext *context)
{
    size_t i;
    for (i = 0; i < parameters->count; i++)
        define_name(context, parameters->items[i]);
}

static void rename_clause(Node *clause, RenameContext *context)
{
    rename_node(clause->a, context);
    context->scope = scope_new(context->scope);
    rename_node(clause->b, context);
    scope_pop(context);
}

static void rename_generic(Node *node, RenameContext *context)
{
    size_t i;
    switch (node->type) {
    case N_NAME: {
        const char *replacement = lookup_name(context, node->text);
        if (replacement)
            node->text = xstrdup(replacement);
        break;
    }
    case N_BINARY:
    case N_MEMBER:
    case N_ELEMENT:
    case N_ENTRY:
        rename_node(node->a, context);
        rename_node(node->b, context);
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_GOTO:
    case N_LABEL:
        rename_node(node->a, context);
        break;
    case N_ANON_FUNC:
        context->scope = scope_new(context->scope);
        rename_parameters(node->a, context);
        rename_node(node->b, context);
        scope_pop(context);
        break;
    case N_WHILE:
        rename_node(node->a, context);
        context->scope = scope_new(context->scope);
        rename_node(node->b, context);
        scope_pop(context);
        break;
    case N_REPEAT:
        context->scope = scope_new(context->scope);
        rename_node(node->a, context);
        rename_node(node->b, context);
        scope_pop(context);
        break;
    case N_DO:
        context->scope = scope_new(context->scope);
        rename_node(node->a, context);
        scope_pop(context);
        break;
    case N_CLAUSE:
        rename_clause(node, context);
        break;
    case N_CALL:
        rename_node(node->a, context);
        rename_list(node->items, node->count, context);
        break;
    case N_METHOD_CALL:
        rename_node(node->a, context);
        rename_node(node->b, context);
        rename_list(node->items, node->count, context);
        break;
    case N_TABLE:
    case N_BLOCK:
    case N_RETURN:
    case N_PARAMETERS:
        rename_list(node->items, node->count, context);
        break;
    case N_LOCAL:
        rename_list(node->items2, node->count2, context);
        for (i = 0; i < node->count; i++)
            define_name(context, node->items[i]);
        break;
    case N_ASSIGN:
        rename_list(node->items2, node->count2, context);
        rename_list(node->items, node->count, context);
        break;
    case N_GEN_FOR:
        context->scope = scope_new(context->scope);
        for (i = 0; i < node->count; i++)
            define_name(context, node->items[i]);
        rename_node(node->b, context);
        scope_pop(context);
        break;
    case N_NUM_FOR:
        rename_node(node->b, context);
        rename_node(node->c, context);
        rename_node(node->d, context);
        context->scope = scope_new(context->scope);
        define_name(context, node->a);
        rename_node(node->e, context);
        scope_pop(context);
        break;
    case N_IF:
        rename_clause(node->a, context);
        rename_list(node->items, node->count, context);
        if (node->b) {
            context->scope = scope_new(context->scope);
            rename_node(node->b, context);
            scope_pop(context);
        }
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        define_name(context, node->a);
        context->scope = scope_new(context->scope);
        rename_parameters(node->b, context);
        rename_node(node->c, context);
        scope_pop(context);
        break;
    default:
        break;
    }
}

static void rename_node(Node *node, RenameContext *context)
{
    if (node)
        rename_generic(node, context);
}

Node *rename_ast(Node *root, const StringMap *fixed_names)
{
    RenameContext context;
    StringMap empty;
    memset(&context, 0, sizeof(context));
    if (!fixed_names) {
        string_map_init(&empty);
        fixed_names = &empty;
    }
    context.fixed = fixed_names;
    context.scope = scope_new(NULL);
    rename_node(root, &context);
    scope_free(context.scope);
    if (fixed_names == &empty)
        string_map_free(&empty);
    return root;
}
