#ifndef MOONSEC_BYTECODE_H
#define MOONSEC_BYTECODE_H

#include <stddef.h>
#include <stdio.h>

typedef enum {
    PS_INSTRUCTIONS,
    PS_CONSTANTS,
    PS_FUNCTIONS,
    PS_NUM_PARAMS,
    PS_STRING_CONSTANT,
    PS_NUMBER_CONSTANT,
    PS_BOOLEAN_CONSTANT
} ProtoStep;

typedef struct {
    ProtoStep format[64];
    size_t format_count;
    int constant_format[256];
    int constant_key;
} BytecodeInfo;

typedef enum {
    CT_NIL,
    CT_STRING,
    CT_NUMBER,
    CT_BOOLEAN
} ConstantType;

typedef struct {
    ConstantType type;
    char *string;
    double number;
    int boolean;
} Constant;

typedef enum {
    OP_MOVE,
    OP_LOADK,
    OP_LOADBOOL,
    OP_LOADNIL,
    OP_GETUPVAL,
    OP_GETGLOBAL,
    OP_GETTABLE,
    OP_SETGLOBAL,
    OP_SETUPVAL,
    OP_SETTABLE,
    OP_NEWTABLE,
    OP_SELF,
    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_MOD,
    OP_POW,
    OP_UNM,
    OP_NOT,
    OP_LEN,
    OP_CONCAT,
    OP_JMP,
    OP_EQ,
    OP_LT,
    OP_LE,
    OP_TEST,
    OP_TESTSET,
    OP_CALL,
    OP_TAILCALL,
    OP_RETURN,
    OP_FORLOOP,
    OP_FORPREP,
    OP_TFORLOOP,
    OP_SETLIST,
    OP_CLOSE,
    OP_CLOSURE,
    OP_VARARG,
    OP_UNKNOWN
} OpCode;

typedef enum {
    OT_AB,
    OT_ABX,
    OT_ABC,
    OT_SBX,
    OT_AC,
    OT_ASBX,
    OT_A,
    OT_NONE
} OpType;

typedef struct Function Function;

typedef struct {
    int a;
    int b;
    int c;
    int op_num;
    int pc;
    int is_ka;
    int is_kb;
    int is_kc;
    int is_dead;
    int opcode;
    Function *function;
} Instruction;

struct Function {
    Instruction **instructions;
    size_t instruction_count;
    size_t instruction_capacity;
    Constant *constants;
    size_t constant_count;
    size_t constant_capacity;
    Function **functions;
    size_t function_count;
    size_t function_capacity;
    unsigned char max_stack_size;
    unsigned char num_params;
    unsigned char num_upvalues;
    unsigned char is_vararg_flag;
    char name[32];
};

Function *function_new(void);
Instruction *instruction_new(Function *function);
void function_add_instruction(Function *function, Instruction *instruction);
void function_add_constant(Function *function, Constant constant);
void function_add_function(Function *function, Function *child);
OpType instruction_op_type(const Instruction *instruction);
const char *opcode_name(int opcode);
Function *bytecode_deserialize(const unsigned char *bytes, size_t length, BytecodeInfo *info, char *error, size_t error_size);
int bytecode_serialize(Function *function, const char *path, char *error, size_t error_size);
char *bytecode_disassemble(Function *function);
void bytecode_free(Function *function);

#endif
