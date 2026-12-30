#include "bytecode.h"
#include "decode.h"
#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const unsigned char *data;
    size_t length;
    size_t at;
    char *error;
    size_t error_size;
    int failed;
} Reader;

static unsigned int name_counter = 1;

static void reader_error(Reader *reader, const char *message)
{
    if (!reader->failed) {
        reader->failed = 1;
        snprintf(reader->error, reader->error_size, "%s at byte %zu", message, reader->at);
    }
}

static int read_u8(Reader *reader, unsigned char *value)
{
    if (reader->at >= reader->length) {
        reader_error(reader, "unexpected end of bytecode");
        return 0;
    }
    *value = reader->data[reader->at++];
    return 1;
}

static int read_u16(Reader *reader, uint16_t *value)
{
    unsigned char a;
    unsigned char b;
    if (!read_u8(reader, &a) || !read_u8(reader, &b))
        return 0;
    *value = (uint16_t)(a | ((uint16_t)b << 8));
    return 1;
}

static int read_u32(Reader *reader, uint32_t *value)
{
    uint16_t a;
    uint16_t b;
    if (!read_u16(reader, &a) || !read_u16(reader, &b))
        return 0;
    *value = (uint32_t)a | ((uint32_t)b << 16);
    return 1;
}

static int read_i32(Reader *reader, int32_t *value)
{
    uint32_t data;
    if (!read_u32(reader, &data))
        return 0;
    *value = (int32_t)data;
    return 1;
}

static int read_double(Reader *reader, double *value)
{
    uint64_t bits = 0;
    unsigned char bytes[8];
    size_t i;
    if (reader->length - reader->at < 8) {
        reader_error(reader, "truncated numeric constant");
        return 0;
    }
    for (i = 0; i < 8; i++)
        bytes[i] = reader->data[reader->at + i];
    reader->at += 8;
    for (i = 0; i < 8; i++)
        bits |= (uint64_t)bytes[i] << (i * 8);
    memcpy(value, &bits, sizeof(bits));
    return 1;
}

Function *function_new(void)
{
    Function *function = xmalloc(sizeof(*function));
    memset(function, 0, sizeof(*function));
    snprintf(function->name, sizeof(function->name), "func_%08x", name_counter++ * 0x9e3779b9u);
    return function;
}

Instruction *instruction_new(Function *function)
{
    Instruction *instruction = xmalloc(sizeof(*instruction));
    memset(instruction, 0, sizeof(*instruction));
    instruction->opcode = OP_UNKNOWN;
    instruction->function = function;
    return instruction;
}

void function_add_instruction(Function *function, Instruction *instruction)
{
    if (function->instruction_count == function->instruction_capacity) {
        function->instruction_capacity = function->instruction_capacity ? function->instruction_capacity * 2 : 8;
        function->instructions = xrealloc(function->instructions, function->instruction_capacity * sizeof(*function->instructions));
    }
    function->instructions[function->instruction_count++] = instruction;
}

void function_add_constant(Function *function, Constant constant)
{
    if (function->constant_count == function->constant_capacity) {
        function->constant_capacity = function->constant_capacity ? function->constant_capacity * 2 : 8;
        function->constants = xrealloc(function->constants, function->constant_capacity * sizeof(*function->constants));
    }
    function->constants[function->constant_count++] = constant;
}

void function_add_function(Function *function, Function *child)
{
    if (function->function_count == function->function_capacity) {
        function->function_capacity = function->function_capacity ? function->function_capacity * 2 : 4;
        function->functions = xrealloc(function->functions, function->function_capacity * sizeof(*function->functions));
    }
    function->functions[function->function_count++] = child;
}

OpType instruction_op_type(const Instruction *instruction)
{
    switch (instruction->opcode) {
    case OP_MOVE:
    case OP_LOADNIL:
    case OP_GETUPVAL:
    case OP_SETUPVAL:
    case OP_UNM:
    case OP_NOT:
    case OP_LEN:
    case OP_RETURN:
    case OP_VARARG:
        return OT_AB;
    case OP_LOADK:
    case OP_GETGLOBAL:
    case OP_SETGLOBAL:
    case OP_CLOSURE:
        return OT_ABX;
    case OP_LOADBOOL:
    case OP_GETTABLE:
    case OP_SETTABLE:
    case OP_ADD:
    case OP_SUB:
    case OP_MUL:
    case OP_DIV:
    case OP_MOD:
    case OP_POW:
    case OP_CONCAT:
    case OP_CALL:
    case OP_TAILCALL:
    case OP_SELF:
    case OP_EQ:
    case OP_LT:
    case OP_LE:
    case OP_TESTSET:
    case OP_NEWTABLE:
    case OP_SETLIST:
        return OT_ABC;
    case OP_JMP:
        return OT_SBX;
    case OP_TEST:
    case OP_TFORLOOP:
        return OT_AC;
    case OP_FORPREP:
    case OP_FORLOOP:
        return OT_ASBX;
    case OP_CLOSE:
        return OT_A;
    default:
        return OT_NONE;
    }
}

const char *opcode_name(int opcode)
{
    static const char *names[] = {
        "Move", "LoadK", "LoadBool", "LoadNil", "GetUpval", "GetGlobal", "GetTable",
        "SetGlobal", "SetUpval", "SetTable", "NewTable", "Self", "Add", "Sub", "Mul",
        "Div", "Mod", "Pow", "Unm", "Not", "Len", "Concat", "Jmp", "Eq", "Lt", "Le",
        "Test", "TestSet", "Call", "TailCall", "Return", "ForLoop", "ForPrep", "TForLoop",
        "SetList", "Close", "Closure", "VarArg", "Unknown"
    };
    if (opcode < 0 || (size_t)opcode >= sizeof(names) / sizeof(names[0]))
        return "Unknown";
    return names[opcode];
}

static int get_bits(int source, int start, int end)
{
    return (source >> (start - 1)) & ((1 << (end - start + 1)) - 1);
}

static int read_instructions(Reader *reader, Function *function)
{
    int32_t size;
    int32_t i;
    if (!read_i32(reader, &size))
        return 0;
    if (size < 0 || (size_t)size > reader->length) {
        reader_error(reader, "invalid instruction count");
        return 0;
    }
    for (i = 0; i < size; i++) {
        unsigned char descriptor;
        uint16_t op_num;
        uint16_t a;
        int type;
        int mask;
        Instruction *instruction;
        if (!read_u8(reader, &descriptor))
            return 0;
        if (get_bits(descriptor, 1, 1) != 0)
            continue;
        type = get_bits(descriptor, 2, 3);
        mask = get_bits(descriptor, 4, 6);
        if (!read_u16(reader, &op_num) || !read_u16(reader, &a))
            return 0;
        instruction = instruction_new(function);
        instruction->op_num = (int16_t)op_num;
        instruction->a = (int16_t)a;
        instruction->pc = i;
        if (type == 0) {
            uint16_t b;
            uint16_t c;
            if (!read_u16(reader, &b) || !read_u16(reader, &c))
                return 0;
            instruction->b = (int16_t)b;
            instruction->c = (int16_t)c;
        } else if (type == 1) {
            int32_t b;
            if (!read_i32(reader, &b))
                return 0;
            instruction->b = b;
        } else if (type == 2) {
            int32_t b;
            if (!read_i32(reader, &b))
                return 0;
            instruction->b = b - (1 << 16);
        } else {
            int32_t b;
            uint16_t c;
            if (!read_i32(reader, &b) || !read_u16(reader, &c))
                return 0;
            instruction->b = b - (1 << 16);
            instruction->c = (int16_t)c;
        }
        instruction->is_ka = get_bits(mask, 1, 1) == 1;
        instruction->is_kb = get_bits(mask, 2, 2) == 1;
        instruction->is_kc = get_bits(mask, 3, 3) == 1;
        function_add_instruction(function, instruction);
    }
    return 1;
}

static int read_constants(Reader *reader, Function *function, BytecodeInfo *info)
{
    int32_t size;
    int32_t i;
    if (!read_i32(reader, &size))
        return 0;
    if (size < 0 || (size_t)size > reader->length) {
        reader_error(reader, "invalid constant count");
        return 0;
    }
    for (i = 0; i < size; i++) {
        unsigned char flag;
        int step;
        Constant constant;
        memset(&constant, 0, sizeof(constant));
        constant.type = CT_NIL;
        if (!read_u8(reader, &flag))
            return 0;
        step = info->constant_format[flag];
        if (step == PS_BOOLEAN_CONSTANT) {
            unsigned char value;
            if (!read_u8(reader, &value))
                return 0;
            constant.type = CT_BOOLEAN;
            constant.boolean = value != 0;
        } else if (step == PS_NUMBER_CONSTANT) {
            if (!read_double(reader, &constant.number))
                return 0;
            constant.type = CT_NUMBER;
        } else if (step == PS_STRING_CONSTANT) {
            int32_t string_size;
            const unsigned char *bytes;
            size_t output_size;
            if (!read_i32(reader, &string_size) || string_size < 0 || (size_t)string_size > reader->length - reader->at) {
                reader_error(reader, "invalid string constant size");
                return 0;
            }
            bytes = reader->data + reader->at;
            reader->at += (size_t)string_size;
            constant.type = CT_STRING;
            constant.string = decode_constant(info->constant_key, bytes, (size_t)string_size, &output_size);
            (void)output_size;
        }
        function_add_constant(function, constant);
    }
    return 1;
}

static Function *read_function(Reader *reader, BytecodeInfo *info)
{
    Function *function = function_new();
    size_t i;
    for (i = 0; i < info->format_count && !reader->failed; i++) {
        switch (info->format[i]) {
        case PS_CONSTANTS:
            read_constants(reader, function, info);
            break;
        case PS_INSTRUCTIONS:
            read_instructions(reader, function);
            break;
        case PS_NUM_PARAMS: {
            unsigned char value;
            if (read_u8(reader, &value))
                function->num_params = value;
            break;
        }
        case PS_FUNCTIONS: {
            int32_t size;
            int32_t j;
            if (!read_i32(reader, &size))
                break;
            if (size < 0 || (size_t)size > reader->length) {
                reader_error(reader, "invalid prototype count");
                break;
            }
            for (j = 0; j < size && !reader->failed; j++) {
                Function *child = read_function(reader, info);
                if (child)
                    function_add_function(function, child);
            }
            break;
        }
        default:
            reader_error(reader, "invalid prototype format");
            break;
        }
    }
    if (reader->failed) {
        bytecode_free(function);
        return NULL;
    }
    return function;
}

Function *bytecode_deserialize(const unsigned char *bytes, size_t length, BytecodeInfo *info, char *error, size_t error_size)
{
    Reader reader;
    Function *function;
    memset(&reader, 0, sizeof(reader));
    reader.data = bytes;
    reader.length = length;
    reader.error = error;
    reader.error_size = error_size;
    function = read_function(&reader, info);
    if (!function && !reader.failed)
        snprintf(error, error_size, "could not read bytecode");
    return function;
}

void bytecode_free(Function *function)
{
    size_t i;
    if (!function)
        return;
    for (i = 0; i < function->instruction_count; i++)
        free(function->instructions[i]);
    free(function->instructions);
    for (i = 0; i < function->constant_count; i++)
        free(function->constants[i].string);
    free(function->constants);
    for (i = 0; i < function->function_count; i++)
        bytecode_free(function->functions[i]);
    free(function->functions);
    free(function);
}
