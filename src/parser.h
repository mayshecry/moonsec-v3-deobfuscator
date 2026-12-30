#ifndef MOONSEC_PARSER_H
#define MOONSEC_PARSER_H

#include "ast.h"
#include "lexer.h"

typedef struct {
    Token *tokens;
    size_t count;
    size_t at;
    int failed;
    char error[256];
} Parser;

Node *lua_parse(const char *source, char *error, size_t error_size);

#endif
