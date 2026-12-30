#include "context.h"

#include <stdlib.h>
#include <string.h>

void context_init(Context *context)
{
    size_t i;
    memset(context, 0, sizeof(*context));
    string_map_init(&context->identified_names);
    for (i = 0; i < 256; i++)
        context->constant_format[i] = -1;
}

void context_free(Context *context)
{
    string_map_free(&context->identified_names);
    free(context->key_expressions);
    free(context->bytecode_string);
    memset(context, 0, sizeof(*context));
}

void context_identify(Context *context, const char *old_name, const char *new_name)
{
    if (old_name && new_name)
        string_map_set(&context->identified_names, old_name, new_name);
}

void context_add_key(Context *context, Node *expression)
{
    if (context->key_count == context->key_capacity) {
        context->key_capacity = context->key_capacity ? context->key_capacity * 2 : 4;
        context->key_expressions = xrealloc(context->key_expressions, context->key_capacity * sizeof(*context->key_expressions));
    }
    context->key_expressions[context->key_count++] = expression;
}
