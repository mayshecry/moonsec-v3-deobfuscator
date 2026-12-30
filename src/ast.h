#ifndef MOONSEC_AST_H
#define MOONSEC_AST_H

#include <stddef.h>

typedef enum {
    N_BLOCK,
    N_NAME,
    N_NUMBER,
    N_STRING,
    N_BOOL,
    N_NIL,
    N_VARARG,
    N_BINARY,
    N_UNARY,
    N_CALL,
    N_METHOD_CALL,
    N_MEMBER,
    N_ELEMENT,
    N_TABLE,
    N_ENTRY,
    N_ANON_FUNC,
    N_PARAMETERS,
    N_EXPR_STMT,
    N_ASSIGN,
    N_LOCAL,
    N_LOCAL_FUNC,
    N_FUNCTION,
    N_IF,
    N_CLAUSE,
    N_WHILE,
    N_REPEAT,
    N_NUM_FOR,
    N_GEN_FOR,
    N_DO,
    N_RETURN,
    N_BREAK,
    N_GOTO,
    N_LABEL
} NodeType;

typedef enum {
    BO_ADD,
    BO_SUB,
    BO_MUL,
    BO_DIV,
    BO_MOD,
    BO_POW,
    BO_EQ,
    BO_NE,
    BO_LT,
    BO_GT,
    BO_LE,
    BO_GE,
    BO_AND,
    BO_OR,
    BO_CONCAT
} BinaryOp;

typedef enum {
    UO_NOT,
    UO_LEN,
    UO_NEG,
    UO_BIT_NOT
} UnaryOp;

typedef struct Node Node;

struct Node {
    NodeType type;
    int op;
    int flag;
    char *text;
    double number;
    Node *a;
    Node *b;
    Node *c;
    Node *d;
    Node *e;
    Node **items;
    size_t count;
    size_t capacity;
    Node **items2;
    size_t count2;
    size_t capacity2;
};

Node *n_new(NodeType type);
Node *n_name(const char *value);
Node *n_number(double value);
Node *n_string(const char *value);
Node *n_boolean(int value);
Node *n_nil(void);
Node *n_vararg(void);
Node *n_binary(int op, Node *left, Node *right);
Node *n_unary(int op, Node *operand);
Node *n_call(Node *function, Node *method);
void n_add(Node *node, Node *child);
void n_add2(Node *node, Node *child);
int n_name_is(const Node *node, const char *value);
int n_number_is(const Node *node, double value);
Node *n_clone(const Node *node);
const char *n_type_name(NodeType type);

#endif
