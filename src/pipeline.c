#include "pipeline.h"
#include "analyze.h"
#include "bytecode_deobfuscate.h"
#include "context.h"
#include "control_flow.h"
#include "decode.h"
#include "eval.h"
#include "parser.h"
#include "rename.h"
#include "transform.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void make_info(Context *context, BytecodeInfo *info)
{
    size_t i;
    memset(info, 0, sizeof(*info));
    for (i = 0; i < context->proto_count && i < 64; i++)
        info->format[i] = (ProtoStep)context->proto_format[i];
    info->format_count = context->proto_count;
    memcpy(info->constant_format, context->constant_format, sizeof(info->constant_format));
    info->constant_key = context->constant_key;
}

static int solve_keys(Context *context, char *error, size_t error_size)
{
    size_t i;
    if (!context->key_count) {
        snprintf(error, error_size, "no key expressions found");
        return 0;
    }
    if (context->key_count == 2) {
        error[0] = 0;
        if (!evaluate_key(context->key_expressions[0], &context->constant_key, error, error_size))
            return 0;
    }
    i = context->key_count - 1;
    error[0] = 0;
    if (!evaluate_key(context->key_expressions[i], &context->bytecode_key, error, error_size))
        return 0;
    return 1;
}

static Function *deserialize_current(Context *context, char *error, size_t error_size)
{
    BytecodeInfo info;
    unsigned char *bytes;
    size_t length;
    Function *function;
    if (!context->bytecode_string) {
        snprintf(error, error_size, "bytecode string was not identified");
        return NULL;
    }
    if (!solve_keys(context, error, error_size))
        return NULL;
    make_info(context, &info);
    bytes = decode_string(context->bytecode_string, context->bytecode_key, &length);
    function = bytecode_deserialize(bytes, length, &info, error, error_size);
    free(bytes);
    return function;
}

static char *statement_string(Node *statement)
{
    Node *value;
    size_t length;
    if (!statement || statement->type != N_ASSIGN || statement->count2 < 1)
        return NULL;
    value = statement->items2[0];
    if (!value || value->type != N_STRING || !value->text)
        return NULL;
    length = strlen(value->text);
    if (length < 2)
        return xstrdup(value->text);
    return xstrndup(value->text + 1, length - 2);
}

static int anti_tamper(Node *root, Context *context, char **inner_code, char **next_bytecode, char *error, size_t error_size)
{
    Function *function;
    Instruction **matching = NULL;
    size_t count = 0;
    size_t i;
    Instruction *selected;
    int constant_index;
    int key;
    char *bytecode_string;
    char *script_string;
    unsigned char *decoded;
    size_t decoded_length;
    function = deserialize_current(context, error, error_size);
    if (!function)
        return 0;
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        if (!instruction->is_ka && instruction->is_kb && !instruction->is_kc) {
            matching = xrealloc(matching, (count + 1) * sizeof(*matching));
            matching[count++] = instruction;
        }
    }
    if (count < 2 || root->count < 4) {
        free(matching);
        bytecode_free(function);
        snprintf(error, error_size, "invalid anti-tamper metadata");
        return 0;
    }
    selected = matching[count - 2];
    constant_index = selected->b - 1;
    if (constant_index < 0 || (size_t)constant_index >= function->constant_count || function->constants[constant_index].type != CT_NUMBER) {
        free(matching);
        bytecode_free(function);
        snprintf(error, error_size, "invalid anti-tamper key constant");
        return 0;
    }
    key = (int)function->constants[constant_index].number;
    bytecode_string = statement_string(root->items[2]);
    script_string = statement_string(root->items[3]);
    if (!bytecode_string || !script_string) {
        free(bytecode_string);
        free(script_string);
        free(matching);
        bytecode_free(function);
        snprintf(error, error_size, "invalid anti-tamper strings");
        return 0;
    }
    decoded = decode_string(script_string, key, &decoded_length);
    *inner_code = xmalloc(decoded_length + 1);
    memcpy(*inner_code, decoded, decoded_length);
    (*inner_code)[decoded_length] = 0;
    *next_bytecode = bytecode_string;
    free(script_string);
    free(decoded);
    free(matching);
    bytecode_free(function);
    return 1;
}

static Function *process_code(const char *code, int anti_tamper_allowed, Context *context, char *error, size_t error_size)
{
    Node *root = lua_parse(code, error, error_size);
    ConstantMap constants;
    Function *function;
    if (!root)
        return NULL;
    rename_ast(root, NULL);
    if (!collect_constants(root, &constants, error, error_size))
        return NULL;
    root = replace_constants(root, &constants);
    root = fold_constants(root);
    constant_map_free(&constants);
    if (!analyze_ast(root, context, error, error_size))
        return NULL;
    if (anti_tamper_allowed && root->count > 3) {
        char *inner_code = NULL;
        char *next_bytecode = NULL;
        Context next;
        Function *result;
        if (!anti_tamper(root, context, &inner_code, &next_bytecode, error, error_size))
            return NULL;
        context_init(&next);
        next.bytecode_string = next_bytecode;
        result = process_code(inner_code, 0, &next, error, error_size);
        context_free(&next);
        free(inner_code);
        return result;
    }
    if (!control_flow_rewrite(context->wrapper, error, error_size))
        return NULL;
    rename_ast(root, &context->identified_names);
    if (!solve_keys(context, error, error_size))
        return NULL;
    function = deserialize_current(context, error, error_size);
    if (!function)
        return NULL;
    return deobfuscate_bytecode(function, context, error, error_size);
}

Function *deobfuscate_lua(const char *code, char *error, size_t error_size)
{
    Context context;
    Function *function;
    context_init(&context);
    error[0] = 0;
    function = process_code(code, 1, &context, error, error_size);
    context_free(&context);
    return function;
}
