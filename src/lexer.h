#ifndef MOONSEC_LEXER_H
#define MOONSEC_LEXER_H

#include <stddef.h>

typedef enum {
    T_EOF,
    T_NAME,
    T_NUMBER,
    T_STRING,
    T_SYMBOL
} TokenType;

typedef struct {
    TokenType type;
    char *text;
    size_t start;
    size_t end;
    size_t line;
} Token;

typedef struct {
    Token *tokens;
    size_t count;
    size_t capacity;
    size_t error_at;
    char error[256];
} LexResult;

int lua_lex(const char *source, LexResult *result);
void lua_lex_free(LexResult *result);

#endif
