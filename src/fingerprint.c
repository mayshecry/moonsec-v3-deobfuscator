#include "fingerprint.h"
#include "util.h"
#include "walk.h"

#include <string.h>

static void operation(Buffer *buffer, int value)
{
    buffer_printf(buffer, "%d", value);
}

static int binary_operation(int op)
{
    switch (op) {
    case BO_ADD: return 15;
    case BO_SUB: return 16;
    case BO_MUL: return 17;
    case BO_DIV: return 18;
    case BO_MOD: return 19;
    case BO_POW: return 20;
    case BO_LT: return 21;
    case BO_GT: return 22;
    case BO_LE: return 23;
    case BO_GE: return 24;
    case BO_EQ: return 25;
    case BO_NE: return 26;
    case BO_CONCAT: return 32;
    case BO_AND: return 35;
    case BO_OR: return 36;
    default: return -1;
    }
}

static void fingerprint_visitor(Node *node, void *context)
{
    Buffer *buffer = context;
    int value = -1;
    if (node->type == N_NAME && node->text) {
        if (strcmp(node->text, "inst") == 0) value = 0;
        else if (strcmp(node->text, "stk") == 0) value = 1;
        else if (strcmp(node->text, "upv") == 0) value = 2;
        else if (strcmp(node->text, "env") == 0) value = 3;
        else if (strcmp(node->text, "vararg") == 0) value = 4;
        else if (strcmp(node->text, "unpack") == 0) value = 5;
        else if (strcmp(node->text, "setmetatable") == 0) value = 7;
        else if (strcmp(node->text, "wrap_proto") == 0) value = 8;
        else if (strcmp(node->text, "pc") == 0) value = 29;
        else if (strcmp(node->text, "top") == 0) value = 30;
    } else if (node->type == N_MEMBER) {
        if (n_name_is(node->a, "table") && n_name_is(node->b, "insert"))
            value = 6;
        else
            value = 9;
    } else if (node->type == N_ELEMENT) {
        value = 9;
    } else if (node->type == N_IF) {
        operation(buffer, 10);
        {
            size_t i;
            for (i = 0; i < node->count; i++)
                operation(buffer, 11);
        }
        if (node->b)
            operation(buffer, 12);
    } else if (node->type == N_NUM_FOR) {
        value = 13;
    } else if (node->type == N_CALL) {
        value = 14;
    } else if (node->type == N_BINARY) {
        value = binary_operation(node->op);
    } else if (node->type == N_UNARY) {
        if (node->op == UO_LEN) value = 28;
        else if (node->op == UO_NEG) value = 31;
        else if (node->op == UO_NOT) value = 34;
    } else if (node->type == N_RETURN) {
        value = 27;
    } else if (node->type == N_TABLE) {
        value = 33;
    }
    if (value >= 0)
        operation(buffer, value);
}

char *fingerprint_generate(Node *node)
{
    Buffer buffer;
    buffer_init(&buffer);
    ast_walk(node, fingerprint_visitor, &buffer, 0);
    return buffer_take(&buffer);
}
