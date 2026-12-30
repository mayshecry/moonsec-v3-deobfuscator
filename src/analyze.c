#include "analyze.h"
#include "bytecode.h"
#include "symbol.h"
#include "util.h"
#include "walk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Context *context;
    SymbolTable symbols;
    int function_counter;
    char *error;
    size_t error_size;
    int failed;
} Analyzer;

static void analyze_node(Node *node, Analyzer *analyzer);

static void set_bytecode_string(Context *context, const char *value)
{
    size_t start = 0;
    size_t end = strlen(value);
    char *copy;
    while (start < end && value[start] == '"')
        start++;
    while (end > start && value[end - 1] == '"')
        end--;
    copy = xstrndup(value + start, end - start);
    free(context->bytecode_string);
    context->bytecode_string = copy;
}

static void identify(Context *context, const char *old_name, const char *new_name)
{
    context_identify(context, old_name, new_name);
}

typedef struct {
    int values[3];
    size_t count;
} ConstantCollector;

static void constant_visitor(Node *node, void *opaque)
{
    ConstantCollector *collector = opaque;
    if (node->type == N_BINARY && node->op == BO_EQ && node->b && node->b->type == N_NUMBER && collector->count < 3)
        collector->values[collector->count++] = (int)(unsigned char)node->b->number;
}

static void get_constant_format(Node *for_node, Context *context)
{
    ConstantCollector collector;
    memset(&collector, 0, sizeof(collector));
    ast_walk(for_node->e, constant_visitor, &collector, 0);
    if (collector.count >= 3) {
        context->constant_format[collector.values[0]] = PS_BOOLEAN_CONSTANT;
        context->constant_format[collector.values[1]] = PS_NUMBER_CONSTANT;
        context->constant_format[collector.values[2]] = PS_STRING_CONSTANT;
    }
}

static void get_proto_format(Node *function, Context *context)
{
    Node *body = function->c;
    size_t i;
    if (!body)
        return;
    for (i = 0; i < body->count; i++) {
        Node *statement = body->items[i];
        if (statement->type == N_ASSIGN) {
            if (context->proto_count < 64)
                context->proto_format[context->proto_count++] = PS_NUM_PARAMS;
        } else if (statement->type == N_NUM_FOR && statement->e) {
            if (statement->e->count == 1) {
                if (context->proto_count < 64)
                    context->proto_format[context->proto_count++] = PS_FUNCTIONS;
            } else if (statement->e->count == 2) {
                if (context->proto_count < 64)
                    context->proto_format[context->proto_count++] = PS_INSTRUCTIONS;
            } else if (statement->e->count == 4) {
                get_constant_format(statement, context);
                if (context->proto_count < 64)
                    context->proto_format[context->proto_count++] = PS_CONSTANTS;
            }
        }
    }
}

static void identify_wrap_proto(Node *function, Context *context)
{
    static const char *names[] = {"wrap_proto", "proto", "upv", "env"};
    size_t i;
    identify(context, function->a->text, names[0]);
    if (function->b) {
        for (i = 0; i < function->b->count && i < 3; i++)
            identify(context, function->b->items[i]->text, names[i + 1]);
    }
}

static void identify_wrapper(Node *function, Context *context, Analyzer *analyzer)
{
    Node **names = NULL;
    size_t count = 0;
    size_t capacity = 0;
    size_t i;
    size_t j;
    static const int indices[] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15};
    static const char *identified[] = {"insts", "protos", "params", "_R", "pc", "top", "vararg", "args", "pcount", "lupv", "stk", "varargz", "inst", "enum"};
    Node *body = function->c;
    if (!body)
        return;
    for (i = 0; i < body->count; i++) {
        Node *statement = body->items[i];
        if (statement->type != N_LOCAL)
            continue;
        for (j = 0; j < statement->count; j++) {
            if (count == capacity) {
                capacity = capacity ? capacity * 2 : 16;
                names = xrealloc(names, capacity * sizeof(*names));
            }
            names[count++] = statement->items[j];
        }
    }
    for (i = 0; i < sizeof(indices) / sizeof(indices[0]); i++) {
        if ((size_t)indices[i] < count)
            identify(context, names[indices[i]]->text, identified[i]);
    }
    if (count > 15) {
        context->wrapper = function;
        context->vm_tree = ast_find_if(body, names[15]->text);
    }
    free(names);
    (void)analyzer;
}

static void analyze_local_function(Node *node, Analyzer *analyzer)
{
    int index = analyzer->function_counter++;
    if (index == 8)
        get_proto_format(node, analyzer->context);
    else if (index == 10)
        identify_wrap_proto(node, analyzer->context);
    else if (index == 11)
        identify_wrapper(node, analyzer->context, analyzer);
}

static void analyze_visitor(Node *node, Analyzer *analyzer)
{
    Context *context = analyzer->context;
    if (node->type == N_LOCAL_FUNC) {
        analyze_local_function(node, analyzer);
        return;
    }
    if (node->type == N_CALL && node->count == 2 && node->items[0]->type == N_NAME && node->items[1]->type == N_STRING) {
        set_bytecode_string(context, node->items[1]->text);
    }
    if (node->type == N_LOCAL && node->count == 1 && node->count2 == 1) {
        Node *name = node->items[0];
        Node *expression = node->items2[0];
        SymbolInfo *info = symbol_get(&analyzer->symbols, name->text);
        if (info && info->assignment_count == 0) {
            if (expression->type == N_NUMBER) {
                int value = (int)expression->number;
                if (value >= 1 && value <= 4) {
                    static const char *names[] = {"OP_ENUM", "OP_A", "OP_B", "OP_C"};
                    identify(context, name->text, names[value - 1]);
                }
            } else if (expression->type == N_BINARY && n_name_is(expression->a, "unpack")) {
                identify(context, name->text, "unpack");
            }
        }
    }
}

static void analyze_children(Node *node, Analyzer *analyzer)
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
        analyze_node(node->a, analyzer);
        analyze_node(node->b, analyzer);
        break;
    case N_UNARY:
    case N_EXPR_STMT:
    case N_DO:
    case N_GOTO:
    case N_LABEL:
        analyze_node(node->a, analyzer);
        break;
    case N_CALL:
        analyze_node(node->a, analyzer);
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        break;
    case N_METHOD_CALL:
        analyze_node(node->a, analyzer);
        analyze_node(node->b, analyzer);
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        break;
    case N_TABLE:
    case N_BLOCK:
    case N_RETURN:
    case N_PARAMETERS:
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        break;
    case N_LOCAL:
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        for (i = 0; i < node->count2; i++)
            analyze_node(node->items2[i], analyzer);
        break;
    case N_ASSIGN:
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        for (i = 0; i < node->count2; i++)
            analyze_node(node->items2[i], analyzer);
        break;
    case N_GEN_FOR:
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        for (i = 0; i < node->count2; i++)
            analyze_node(node->items2[i], analyzer);
        analyze_node(node->b, analyzer);
        break;
    case N_NUM_FOR:
        analyze_node(node->a, analyzer);
        analyze_node(node->b, analyzer);
        analyze_node(node->c, analyzer);
        analyze_node(node->d, analyzer);
        analyze_node(node->e, analyzer);
        break;
    case N_IF:
        analyze_node(node->a, analyzer);
        for (i = 0; i < node->count; i++)
            analyze_node(node->items[i], analyzer);
        analyze_node(node->b, analyzer);
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        analyze_node(node->a, analyzer);
        analyze_node(node->b, analyzer);
        analyze_node(node->c, analyzer);
        break;
    default:
        break;
    }
}

static void analyze_node(Node *node, Analyzer *analyzer)
{
    if (!node || analyzer->failed)
        return;
    if (node->type == N_BINARY && node->op == BO_ADD && node->b && node->b->type == N_CALL) {
        context_add_key(analyzer->context, node);
        return;
    }
    analyze_visitor(node, analyzer);
    analyze_children(node, analyzer);
}

int analyze_ast(Node *root, Context *context, char *error, size_t error_size)
{
    Analyzer analyzer;
    memset(&analyzer, 0, sizeof(analyzer));
    analyzer.context = context;
    analyzer.error = error;
    analyzer.error_size = error_size;
    symbol_init(&analyzer.symbols);
    symbol_build(root, &analyzer.symbols);
    analyze_node(root, &analyzer);
    symbol_free(&analyzer.symbols);
    if (!context->wrapper || !context->vm_tree || !context->bytecode_string || context->proto_count == 0) {
        snprintf(error, error_size, "input does not match the expected MoonSec V3 wrapper");
        return 0;
    }
    return 1;
}
