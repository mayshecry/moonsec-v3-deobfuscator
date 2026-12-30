#include "parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Node *parse_block(Parser *p);
static Node *parse_expr(Parser *p);
static Node *parse_statement(Parser *p);

static Token *cur(Parser *p)
{
    if (p->at >= p->count)
        return &p->tokens[p->count - 1];
    return &p->tokens[p->at];
}

static int is_cur(Parser *p, const char *text)
{
    Token *t = cur(p);
    return t && t->text && strcmp(t->text, text) == 0;
}

static int is_type(Parser *p, TokenType type)
{
    return cur(p)->type == type;
}

static void fail(Parser *p, const char *message)
{
    if (!p->failed) {
        p->failed = 1;
        snprintf(p->error, sizeof(p->error), "%s at line %zu byte %zu near '%s'", message, cur(p)->line, cur(p)->start, cur(p)->text ? cur(p)->text : "end");
    }
}

static Token *take(Parser *p)
{
    Token *t = cur(p);
    if (p->at < p->count)
        p->at++;
    return t;
}

static int accept(Parser *p, const char *text)
{
    if (!is_cur(p, text))
        return 0;
    take(p);
    return 1;
}

static int expect(Parser *p, const char *text)
{
    char message[128];
    if (accept(p, text))
        return 1;
    snprintf(message, sizeof(message), "expected '%s'", text);
    fail(p, message);
    return 0;
}

static Node *expect_name(Parser *p)
{
    if (!is_type(p, T_NAME) || is_cur(p, "end") || is_cur(p, "then") || is_cur(p, "do")) {
        fail(p, "expected name");
        return n_name("");
    }
    return n_name(take(p)->text);
}

static int block_end(Parser *p)
{
    return is_type(p, T_EOF) || is_cur(p, "end") || is_cur(p, "else") || is_cur(p, "elseif") || is_cur(p, "until");
}

static Node *parse_name_list(Parser *p, Node *list, int second)
{
    Node *name = expect_name(p);
    if (second)
        n_add2(list, name);
    else
        n_add(list, name);
    while (accept(p, ",")) {
        name = expect_name(p);
        if (second)
            n_add2(list, name);
        else
            n_add(list, name);
    }
    return list;
}

static Node *parse_expr_list(Parser *p, Node *list, int second)
{
    Node *expr = parse_expr(p);
    if (second)
        n_add2(list, expr);
    else
        n_add(list, expr);
    while (!p->failed && accept(p, ",")) {
        expr = parse_expr(p);
        if (second)
            n_add2(list, expr);
        else
            n_add(list, expr);
    }
    return list;
}

static Node *parse_parameters(Parser *p)
{
    Node *params = n_new(N_PARAMETERS);
    if (!expect(p, "("))
        return params;
    if (!is_cur(p, ")")) {
        if (accept(p, "...")) {
            params->flag = 1;
        } else {
            n_add(params, expect_name(p));
            while (is_cur(p, ",") && p->at + 1 < p->count && p->tokens[p->at + 1].type == T_NAME) {
                take(p);
                n_add(params, expect_name(p));
            }
            if (accept(p, ",")) {
                if (!expect(p, "..."))
                    return params;
                params->flag = 1;
            }
        }
    }
    expect(p, ")");
    return params;
}

static Node *parse_function_body(Parser *p)
{
    Node *body = n_new(N_BLOCK);
    Node *params = parse_parameters(p);
    body->a = params;
    if (!p->failed) {
        body->b = parse_block(p);
        expect(p, "end");
    }
    return body;
}

static Node *parse_function_statement(Parser *p, int local_function)
{
    Node *node = n_new(local_function ? N_LOCAL_FUNC : N_FUNCTION);
    Node *name;
    if (local_function) {
        expect(p, "function");
        name = expect_name(p);
    } else {
        char full[256] = "";
        size_t used = 0;
        expect(p, "function");
        if (!is_type(p, T_NAME)) {
            fail(p, "expected function name");
            return node;
        }
        while (is_type(p, T_NAME)) {
            const char *part = take(p)->text;
            size_t n = strlen(part);
            if (used + n + 1 < sizeof(full)) {
                memcpy(full + used, part, n);
                used += n;
                full[used] = 0;
            }
            if (!is_cur(p, ".") && !is_cur(p, ":"))
                break;
            if (used + 1 < sizeof(full)) {
                full[used++] = cur(p)->text[0];
                full[used] = 0;
            }
            take(p);
        }
        name = n_name(full);
    }
    node->a = name;
    {
        Node *body = parse_function_body(p);
        node->b = body->a;
        node->c = body->b;
    }
    return node;
}

static Node *parse_local(Parser *p)
{
    Node *node;
    expect(p, "local");
    if (is_cur(p, "function"))
        return parse_function_statement(p, 1);
    node = n_new(N_LOCAL);
    parse_name_list(p, node, 0);
    if (accept(p, "="))
        parse_expr_list(p, node, 1);
    return node;
}

static Node *parse_if(Parser *p)
{
    Node *node = n_new(N_IF);
    Node *clause = n_new(N_CLAUSE);
    expect(p, "if");
    clause->a = parse_expr(p);
    expect(p, "then");
    clause->b = parse_block(p);
    node->a = clause;
    while (accept(p, "elseif")) {
        clause = n_new(N_CLAUSE);
        clause->a = parse_expr(p);
        expect(p, "then");
        clause->b = parse_block(p);
        n_add(node, clause);
    }
    if (accept(p, "else"))
        node->b = parse_block(p);
    expect(p, "end");
    return node;
}

static Node *parse_for(Parser *p)
{
    Node *node;
    Node *name;
    expect(p, "for");
    name = expect_name(p);
    if (accept(p, "=")) {
        node = n_new(N_NUM_FOR);
        node->a = name;
        node->b = parse_expr(p);
        expect(p, ",");
        node->c = parse_expr(p);
        if (accept(p, ","))
            node->d = parse_expr(p);
        expect(p, "do");
        node->e = parse_block(p);
        expect(p, "end");
        return node;
    }
    node = n_new(N_GEN_FOR);
    n_add(node, name);
    while (accept(p, ","))
        n_add(node, expect_name(p));
    expect(p, "in");
    parse_expr_list(p, node, 1);
    expect(p, "do");
    node->b = parse_block(p);
    expect(p, "end");
    return node;
}

static Node *parse_statement(Parser *p)
{
    Node *node;
    if (is_cur(p, "local"))
        return parse_local(p);
    if (is_cur(p, "function"))
        return parse_function_statement(p, 0);
    if (is_cur(p, "if"))
        return parse_if(p);
    if (is_cur(p, "for"))
        return parse_for(p);
    if (accept(p, "while")) {
        node = n_new(N_WHILE);
        node->a = parse_expr(p);
        expect(p, "do");
        node->b = parse_block(p);
        expect(p, "end");
        return node;
    }
    if (accept(p, "repeat")) {
        node = n_new(N_REPEAT);
        node->a = parse_block(p);
        expect(p, "until");
        node->b = parse_expr(p);
        return node;
    }
    if (accept(p, "do")) {
        node = n_new(N_DO);
        node->a = parse_block(p);
        expect(p, "end");
        return node;
    }
    if (accept(p, "return")) {
        node = n_new(N_RETURN);
        if (!block_end(p) && !is_cur(p, ";"))
            parse_expr_list(p, node, 0);
        accept(p, ";");
        return node;
    }
    if (accept(p, "break"))
        return n_new(N_BREAK);
    if (accept(p, "goto")) {
        node = n_new(N_GOTO);
        node->a = expect_name(p);
        return node;
    }
    if (accept(p, "::")) {
        node = n_new(N_LABEL);
        node->a = expect_name(p);
        expect(p, "::");
        return node;
    }
    node = parse_expr(p);
    if (is_cur(p, ",") || is_cur(p, "=")) {
        Node *assign = n_new(N_ASSIGN);
        n_add(assign, node);
        while (accept(p, ","))
            n_add(assign, parse_expr(p));
        expect(p, "=");
        parse_expr_list(p, assign, 1);
        return assign;
    }
    {
        Node *stmt = n_new(N_EXPR_STMT);
        stmt->a = node;
        return stmt;
    }
}

static Node *parse_block(Parser *p)
{
    Node *block = n_new(N_BLOCK);
    while (!p->failed && !block_end(p)) {
        if (accept(p, ";"))
            continue;
        n_add(block, parse_statement(p));
        accept(p, ";");
        if (block->count && block->items[block->count - 1]->type == N_RETURN)
            break;
    }
    return block;
}

static Node *parse_primary(Parser *p)
{
    Token *t = cur(p);
    Node *node = NULL;
    if (is_type(p, T_NUMBER)) {
        char *end = NULL;
        double value;
        take(p);
        if (t->text[0] == '0' && (t->text[1] == 'x' || t->text[1] == 'X'))
            value = (double)strtoull(t->text + 2, &end, 16);
        else
            value = strtod(t->text, &end);
        node = n_number(value);
    } else if (is_type(p, T_STRING)) {
        node = n_string(take(p)->text);
    } else if (is_type(p, T_NAME)) {
        if (accept(p, "nil"))
            node = n_nil();
        else if (accept(p, "true"))
            node = n_boolean(1);
        else if (accept(p, "false"))
            node = n_boolean(0);
        else if (accept(p, "function")) {
            node = n_new(N_ANON_FUNC);
            {
                Node *body = parse_function_body(p);
                node->a = body->a;
                node->b = body->b;
            }
        } else {
            node = n_name(take(p)->text);
        }
    } else if (accept(p, "...")) {
        node = n_vararg();
    } else if (accept(p, "(")) {
        node = parse_expr(p);
        expect(p, ")");
    } else if (is_cur(p, "{")) {
        node = n_new(N_TABLE);
        take(p);
        while (!p->failed && !is_cur(p, "}") && !is_type(p, T_EOF)) {
            Node *entry = n_new(N_ENTRY);
            if (accept(p, "[")) {
                entry->a = parse_expr(p);
                expect(p, "]");
                expect(p, "=");
                entry->b = parse_expr(p);
            } else if (is_type(p, T_NAME) && p->at + 1 < p->count && strcmp(p->tokens[p->at + 1].text, "=") == 0) {
                entry->a = n_name(take(p)->text);
                take(p);
                entry->b = parse_expr(p);
            } else {
                entry->b = parse_expr(p);
            }
            n_add(node, entry);
            if (!accept(p, ",") && !accept(p, ";") && !is_cur(p, "}"))
                fail(p, "expected table field separator");
        }
        expect(p, "}");
    } else {
        fail(p, "expected expression");
        if (!is_type(p, T_EOF))
            take(p);
        node = n_nil();
    }
    return node;
}

static Node *parse_args(Parser *p)
{
    Node *args = n_new(N_BLOCK);
    if (accept(p, "(")) {
        if (!is_cur(p, ")"))
            parse_expr_list(p, args, 0);
        expect(p, ")");
    } else if (is_type(p, T_STRING)) {
        n_add(args, n_string(take(p)->text));
    } else if (is_cur(p, "{")) {
        Parser fake = *p;
        Node *table = parse_primary(&fake);
        if (!fake.failed) {
            p->at = fake.at;
            n_add(args, table);
        } else {
            fail(p, fake.error);
        }
    } else {
        fail(p, "expected function arguments");
    }
    return args;
}

static Node *parse_prefix(Parser *p)
{
    Node *node = parse_primary(p);
    while (!p->failed) {
        if (accept(p, ".")) {
            Node *member = n_new(N_MEMBER);
            member->a = node;
            member->b = expect_name(p);
            node = member;
        } else if (accept(p, "[")) {
            Node *element = n_new(N_ELEMENT);
            element->a = node;
            element->b = parse_expr(p);
            expect(p, "]");
            node = element;
        } else if (is_cur(p, "(") || is_cur(p, "{") || is_type(p, T_STRING)) {
            Node *call = n_call(node, NULL);
            Node *args = parse_args(p);
            size_t i;
            for (i = 0; i < args->count; i++)
                n_add(call, args->items[i]);
            node = call;
        } else if (accept(p, ":")) {
            Node *method = expect_name(p);
            Node *call = n_call(node, method);
            Node *args = parse_args(p);
            size_t i;
            for (i = 0; i < args->count; i++)
                n_add(call, args->items[i]);
            node = call;
        } else {
            break;
        }
    }
    return node;
}

static Node *parse_unary(Parser *p);

static Node *parse_pow(Parser *p)
{
    Node *left = parse_prefix(p);
    if (accept(p, "^"))
        return n_binary(BO_POW, left, parse_unary(p));
    return left;
}

static Node *parse_unary(Parser *p)
{
    if (accept(p, "not"))
        return n_unary(UO_NOT, parse_unary(p));
    if (accept(p, "#"))
        return n_unary(UO_LEN, parse_unary(p));
    if (accept(p, "-"))
        return n_unary(UO_NEG, parse_unary(p));
    if (accept(p, "~"))
        return n_unary(UO_BIT_NOT, parse_unary(p));
    return parse_pow(p);
}

static Node *parse_mul(Parser *p)
{
    Node *left = parse_unary(p);
    while (!p->failed) {
        int op;
        if (accept(p, "*"))
            op = BO_MUL;
        else if (accept(p, "/"))
            op = BO_DIV;
        else if (accept(p, "%"))
            op = BO_MOD;
        else if (accept(p, "//"))
            op = BO_DIV;
        else
            break;
        left = n_binary(op, left, parse_unary(p));
    }
    return left;
}

static Node *parse_add(Parser *p)
{
    Node *left = parse_mul(p);
    while (!p->failed) {
        int op;
        if (accept(p, "+"))
            op = BO_ADD;
        else if (accept(p, "-"))
            op = BO_SUB;
        else
            break;
        left = n_binary(op, left, parse_mul(p));
    }
    return left;
}

static Node *parse_concat(Parser *p)
{
    Node *left = parse_add(p);
    if (accept(p, ".."))
        return n_binary(BO_CONCAT, left, parse_concat(p));
    return left;
}

static Node *parse_compare(Parser *p)
{
    Node *left = parse_concat(p);
    int op = -1;
    if (accept(p, "=="))
        op = BO_EQ;
    else if (accept(p, "~="))
        op = BO_NE;
    else if (accept(p, "<"))
        op = BO_LT;
    else if (accept(p, ">"))
        op = BO_GT;
    else if (accept(p, "<="))
        op = BO_LE;
    else if (accept(p, ">="))
        op = BO_GE;
    if (op >= 0)
        return n_binary(op, left, parse_concat(p));
    return left;
}

static Node *parse_and(Parser *p)
{
    Node *left = parse_compare(p);
    while (accept(p, "and"))
        left = n_binary(BO_AND, left, parse_compare(p));
    return left;
}

static Node *parse_expr(Parser *p)
{
    Node *left = parse_and(p);
    while (accept(p, "or"))
        left = n_binary(BO_OR, left, parse_and(p));
    return left;
}

Node *lua_parse(const char *source, char *error, size_t error_size)
{
    LexResult lexed;
    Parser parser;
    Node *root;
    if (!lua_lex(source, &lexed)) {
        snprintf(error, error_size, "%s", lexed.error);
        lua_lex_free(&lexed);
        return NULL;
    }
    memset(&parser, 0, sizeof(parser));
    parser.tokens = lexed.tokens;
    parser.count = lexed.count;
    root = parse_block(&parser);
    if (!parser.failed && !is_type(&parser, T_EOF))
        fail(&parser, "unexpected trailing input");
    if (parser.failed) {
        snprintf(error, error_size, "%s", parser.error);
        lua_lex_free(&lexed);
        return NULL;
    }
    lua_lex_free(&lexed);
    return root;
}
