#include "lexer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *xmalloc(size_t size)
{
    void *p = malloc(size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static void *xrealloc(void *old, size_t size)
{
    void *p = realloc(old, size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static char *copy_range(const char *source, size_t start, size_t end)
{
    size_t n = end - start;
    char *p = xmalloc(n + 1);
    memcpy(p, source + start, n);
    p[n] = 0;
    return p;
}

static void add_token(LexResult *result, TokenType type, const char *source, size_t start, size_t end, size_t line)
{
    Token *token;
    if (result->count == result->capacity) {
        result->capacity = result->capacity ? result->capacity * 2 : 128;
        result->tokens = xrealloc(result->tokens, result->capacity * sizeof(*result->tokens));
    }
    token = &result->tokens[result->count++];
    token->type = type;
    token->text = copy_range(source, start, end);
    token->start = start;
    token->end = end;
    token->line = line;
}

static void set_error(LexResult *result, size_t at, const char *message)
{
    if (!result->error_at) {
        result->error_at = at + 1;
        snprintf(result->error, sizeof(result->error), "%s at byte %zu", message, at);
    }
}

static size_t long_bracket(const char *source, size_t length, size_t at, size_t *equals)
{
    size_t i = at + 1;
    size_t n = 0;
    if (at >= length || source[at] != '[')
        return 0;
    while (i < length && source[i] == '=') {
        n++;
        i++;
    }
    if (i >= length || source[i] != '[')
        return 0;
    *equals = n;
    return i + 1;
}

static size_t skip_long_bracket(const char *source, size_t length, size_t at, size_t equals, size_t content)
{
    size_t i = content;
    (void)at;
    while (i < length) {
        if (source[i] == ']') {
            size_t j = i + 1;
            size_t n = 0;
            while (j < length && source[j] == '=') {
                n++;
                j++;
            }
            if (n == equals && j < length && source[j] == ']')
                return j + 1;
        }
        i++;
    }
    return length;
}

static int is_name_start(unsigned char c)
{
    return isalpha(c) || c == '_';
}

static int is_name_part(unsigned char c)
{
    return isalnum(c) || c == '_';
}

static size_t scan_quoted(const char *source, size_t length, size_t at)
{
    char quote = source[at++];
    while (at < length) {
        if (source[at] == '\\') {
            at++;
            if (at < length) {
                if (source[at] == '\r' && at + 1 < length && source[at + 1] == '\n')
                    at += 2;
                else
                    at++;
            }
            continue;
        }
        if (source[at] == quote)
            return at + 1;
        at++;
    }
    return length;
}

static size_t scan_number(const char *source, size_t length, size_t at)
{
    size_t i = at;
    int hex = 0;
    if (i + 1 < length && source[i] == '0' && (source[i + 1] == 'x' || source[i + 1] == 'X')) {
        hex = 1;
        i += 2;
        while (i < length && isxdigit((unsigned char)source[i]))
            i++;
        if (i < length && source[i] == '.' && !(i + 1 < length && source[i + 1] == '.')) {
            i++;
            while (i < length && isxdigit((unsigned char)source[i]))
                i++;
        }
        if (i < length && (source[i] == 'p' || source[i] == 'P')) {
            i++;
            if (i < length && (source[i] == '+' || source[i] == '-'))
                i++;
            while (i < length && isdigit((unsigned char)source[i]))
                i++;
        }
        return i;
    }
    while (i < length && isdigit((unsigned char)source[i]))
        i++;
    if (i < length && source[i] == '.' && !(i + 1 < length && source[i + 1] == '.')) {
        i++;
        while (i < length && isdigit((unsigned char)source[i]))
            i++;
    }
    if (i < length && (source[i] == 'e' || source[i] == 'E')) {
        i++;
        if (i < length && (source[i] == '+' || source[i] == '-'))
            i++;
        while (i < length && isdigit((unsigned char)source[i]))
            i++;
    }
    (void)hex;
    return i;
}

int lua_lex(const char *source, LexResult *result)
{
    size_t length = strlen(source);
    size_t at = 0;
    size_t line = 1;
    memset(result, 0, sizeof(*result));
    if (length >= 2 && source[0] == '#' && source[1] == '!') {
        while (at < length && source[at] != '\n' && source[at] != '\r')
            at++;
    }
    while (at < length && !result->error_at) {
        size_t start;
        size_t end;
        size_t equals;
        size_t content;
        unsigned char c = (unsigned char)source[at];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v') {
            if (c == '\n')
                line++;
            at++;
            continue;
        }
        if (c == '-' && at + 1 < length && source[at + 1] == '-') {
            at += 2;
            if (at < length && source[at] == '[') {
                content = long_bracket(source, length, at, &equals);
                if (content) {
                    end = skip_long_bracket(source, length, at, equals, content);
                    for (start = at; start < end; start++)
                        if (source[start] == '\n')
                            line++;
                    at = end;
                    continue;
                }
            }
            while (at < length && source[at] != '\n' && source[at] != '\r')
                at++;
            continue;
        }
        start = at;
        if (is_name_start(c)) {
            at++;
            while (at < length && is_name_part((unsigned char)source[at]))
                at++;
            add_token(result, T_NAME, source, start, at, line);
            continue;
        }
        if (isdigit(c) || (c == '.' && at + 1 < length && isdigit((unsigned char)source[at + 1]))) {
            end = scan_number(source, length, at);
            if (end == at)
                end = at + 1;
            add_token(result, T_NUMBER, source, start, end, line);
            at = end;
            continue;
        }
        if (c == '\'' || c == '"') {
            end = scan_quoted(source, length, at);
            if (end == length && source[end - 1] != c)
                set_error(result, start, "unterminated string literal");
            add_token(result, T_STRING, source, start, end, line);
            at = end;
            continue;
        }
        content = long_bracket(source, length, at, &equals);
        if (content) {
            end = skip_long_bracket(source, length, at, equals, content);
            if (end == length && source[end - 1] != ']')
                set_error(result, start, "unterminated long string");
            add_token(result, T_STRING, source, start, end, line);
            at = end;
            continue;
        }
        if (at + 2 < length && source[at] == '.' && source[at + 1] == '.' && source[at + 2] == '.') {
            add_token(result, T_SYMBOL, source, at, at + 3, line);
            at += 3;
            continue;
        }
        if (at + 1 < length) {
            char a = source[at];
            char b = source[at + 1];
            if ((a == ':' && b == ':') || (a == '.' && b == '.') ||
                (a == '=' && b == '=') || (a == '~' && b == '=') ||
                (a == '<' && b == '=') || (a == '>' && b == '=') ||
                (a == '/' && b == '/') || (a == '<' && b == '<') ||
                (a == '>' && b == '>')) {
                add_token(result, T_SYMBOL, source, at, at + 2, line);
                at += 2;
                continue;
            }
        }
        if (strchr("+-*/%^#&~|<>=(){}[];,:.", c)) {
            add_token(result, T_SYMBOL, source, at, at + 1, line);
            at++;
            continue;
        }
        set_error(result, at, "unexpected character in Lua source");
    }
    add_token(result, T_EOF, source, length, length, line);
    return result->error_at ? 0 : 1;
}

void lua_lex_free(LexResult *result)
{
    size_t i;
    for (i = 0; i < result->count; i++)
        free(result->tokens[i].text);
    free(result->tokens);
    memset(result, 0, sizeof(*result));
}
