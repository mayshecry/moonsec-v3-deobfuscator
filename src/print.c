#include "print.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

static void print_node(Buffer *buffer, const Node *node, int depth);

static void indent(Buffer *buffer, int depth)
{
    int i;
    for (i = 0; i < depth * 4; i++)
        buffer_puts(buffer, " ");
}

static const char *binary_text(int op)
{
    switch (op) {
    case BO_ADD: return " + ";
    case BO_SUB: return " - ";
    case BO_MUL: return " * ";
    case BO_DIV: return " / ";
    case BO_MOD: return " % ";
    case BO_POW: return " ^ ";
    case BO_EQ: return " == ";
    case BO_NE: return " ~= ";
    case BO_LT: return " < ";
    case BO_GT: return " > ";
    case BO_LE: return " <= ";
    case BO_GE: return " >= ";
    case BO_AND: return " and ";
    case BO_OR: return " or ";
    case BO_CONCAT: return " .. ";
    default: return " ?? ";
    }
}

static void print_list(Buffer *buffer, Node **items, size_t count, int depth)
{
    size_t i;
    for (i = 0; i < count; i++) {
        if (i)
            buffer_puts(buffer, ", ");
        print_node(buffer, items[i], depth);
    }
}

static int is_variable(const Node *node)
{
    return node && (node->type == N_NAME || node->type == N_MEMBER || node->type == N_ELEMENT);
}

static void print_node(Buffer *buffer, const Node *node, int depth)
{
    size_t i;
    if (!node)
        return;
    switch (node->type) {
    case N_NAME:
        buffer_puts(buffer, node->text ? node->text : "");
        break;
    case N_NUMBER:
        buffer_printf(buffer, "%.17g", node->number);
        break;
    case N_STRING:
        buffer_puts(buffer, node->text ? node->text : "");
        break;
    case N_BOOL:
        buffer_puts(buffer, node->flag ? "true" : "false");
        break;
    case N_NIL:
        buffer_puts(buffer, "nil");
        break;
    case N_VARARG:
        buffer_puts(buffer, "...");
        break;
    case N_BINARY:
        buffer_puts(buffer, "(");
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, binary_text(node->op));
        print_node(buffer, node->b, depth);
        buffer_puts(buffer, ")");
        break;
    case N_UNARY:
        if (node->op == UO_NOT)
            buffer_puts(buffer, "not ");
        else if (node->op == UO_LEN)
            buffer_puts(buffer, "#");
        else if (node->op == UO_NEG)
            buffer_puts(buffer, "-");
        else
            buffer_puts(buffer, "~");
        print_node(buffer, node->a, depth);
        break;
    case N_CALL:
    case N_METHOD_CALL: {
        int parentheses = !is_variable(node->a);
        if (parentheses)
            buffer_puts(buffer, "(");
        print_node(buffer, node->a, depth);
        if (parentheses)
            buffer_puts(buffer, ")");
        if (node->type == N_METHOD_CALL) {
            buffer_puts(buffer, ":");
            print_node(buffer, node->b, depth);
        }
        buffer_puts(buffer, "(");
        print_list(buffer, node->items, node->count, depth);
        buffer_puts(buffer, ")");
        break;
    }
    case N_MEMBER:
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, ".");
        print_node(buffer, node->b, depth);
        break;
    case N_ELEMENT:
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, "[");
        print_node(buffer, node->b, depth);
        buffer_puts(buffer, "]");
        break;
    case N_TABLE:
        if (!node->count) {
            buffer_puts(buffer, "{}");
            break;
        }
        buffer_puts(buffer, "{\n");
        for (i = 0; i < node->count; i++) {
            indent(buffer, depth + 1);
            print_node(buffer, node->items[i], depth + 1);
            if (i + 1 < node->count)
                buffer_puts(buffer, ", ");
            buffer_puts(buffer, "\n");
        }
        indent(buffer, depth);
        buffer_puts(buffer, "}");
        break;
    case N_ENTRY:
        if (node->a) {
            if (node->a->type == N_NAME) {
                print_node(buffer, node->a, depth);
                buffer_puts(buffer, " = ");
            } else {
                buffer_puts(buffer, "[");
                print_node(buffer, node->a, depth);
                buffer_puts(buffer, "] = ");
            }
        }
        print_node(buffer, node->b, depth);
        break;
    case N_ANON_FUNC:
        buffer_puts(buffer, "function");
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, "\n");
        print_node(buffer, node->b, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_PARAMETERS:
        buffer_puts(buffer, "(");
        print_list(buffer, node->items, node->count, depth);
        if (node->flag)
            buffer_puts(buffer, node->count ? ", ..." : "...");
        buffer_puts(buffer, ")\n");
        break;
    case N_BLOCK:
        for (i = 0; i < node->count; i++) {
            indent(buffer, depth);
            print_node(buffer, node->items[i], depth);
            buffer_puts(buffer, "\n");
        }
        break;
    case N_EXPR_STMT:
        print_node(buffer, node->a, depth);
        break;
    case N_LOCAL:
        buffer_puts(buffer, "local ");
        print_list(buffer, node->items, node->count, depth);
        if (node->count2) {
            buffer_puts(buffer, " = ");
            print_list(buffer, node->items2, node->count2, depth);
        }
        break;
    case N_ASSIGN:
        print_list(buffer, node->items, node->count, depth);
        buffer_puts(buffer, " = ");
        print_list(buffer, node->items2, node->count2, depth);
        break;
    case N_LOCAL_FUNC:
    case N_FUNCTION:
        buffer_puts(buffer, node->type == N_LOCAL_FUNC ? "local function " : "function ");
        print_node(buffer, node->a, depth);
        print_node(buffer, node->b, depth);
        buffer_puts(buffer, "\n");
        print_node(buffer, node->c, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_IF:
        buffer_puts(buffer, "if ");
        print_node(buffer, node->a, depth);
        for (i = 0; i < node->count; i++) {
            buffer_puts(buffer, "\n");
            indent(buffer, depth);
            buffer_puts(buffer, "elseif ");
            print_node(buffer, node->items[i], depth);
        }
        if (node->b) {
            buffer_puts(buffer, "\n");
            indent(buffer, depth);
            buffer_puts(buffer, "else\n");
            print_node(buffer, node->b, depth + 1);
        }
        buffer_puts(buffer, "\n");
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_CLAUSE:
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, " then\n");
        print_node(buffer, node->b, depth + 1);
        break;
    case N_WHILE:
        buffer_puts(buffer, "while ");
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, " do\n");
        print_node(buffer, node->b, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_REPEAT:
        buffer_puts(buffer, "repeat\n");
        print_node(buffer, node->a, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "until ");
        print_node(buffer, node->b, depth);
        break;
    case N_NUM_FOR:
        buffer_puts(buffer, "for ");
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, " = ");
        print_node(buffer, node->b, depth);
        buffer_puts(buffer, ", ");
        print_node(buffer, node->c, depth);
        if (node->d) {
            buffer_puts(buffer, ", ");
            print_node(buffer, node->d, depth);
        }
        buffer_puts(buffer, " do\n");
        print_node(buffer, node->e, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_GEN_FOR:
        buffer_puts(buffer, "for ");
        print_list(buffer, node->items, node->count, depth);
        buffer_puts(buffer, " in ");
        print_list(buffer, node->items2, node->count2, depth);
        buffer_puts(buffer, " do\n");
        print_node(buffer, node->b, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_DO:
        buffer_puts(buffer, "do\n");
        print_node(buffer, node->a, depth + 1);
        indent(buffer, depth);
        buffer_puts(buffer, "end");
        break;
    case N_RETURN:
        buffer_puts(buffer, "return");
        if (node->count) {
            buffer_puts(buffer, " ");
            print_list(buffer, node->items, node->count, depth);
        }
        break;
    case N_BREAK:
        buffer_puts(buffer, "break");
        break;
    case N_GOTO:
        buffer_puts(buffer, "goto ");
        print_node(buffer, node->a, depth);
        break;
    case N_LABEL:
        buffer_puts(buffer, "::");
        print_node(buffer, node->a, depth);
        buffer_puts(buffer, "::");
        break;
    default:
        break;
    }
}

char *ast_to_string(const Node *node)
{
    Buffer buffer;
    buffer_init(&buffer);
    print_node(&buffer, node, 0);
    return buffer_take(&buffer);
}
