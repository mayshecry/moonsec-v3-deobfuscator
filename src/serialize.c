#include "bytecode.h"
#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    Buffer buffer;
    int failed;
} Writer;

static void write_bytes(Writer *writer, const void *data, size_t length)
{
    buffer_put(&writer->buffer, data, length);
}

static void write_u8(Writer *writer, unsigned char value)
{
    write_bytes(writer, &value, 1);
}

static void write_u32(Writer *writer, uint32_t value)
{
    unsigned char bytes[4];
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8);
    bytes[2] = (unsigned char)(value >> 16);
    bytes[3] = (unsigned char)(value >> 24);
    write_bytes(writer, bytes, 4);
}

static void write_i32(Writer *writer, int32_t value)
{
    write_u32(writer, (uint32_t)value);
}

static void write_u64(Writer *writer, uint64_t value)
{
    unsigned char bytes[8];
    size_t i;
    for (i = 0; i < 8; i++)
        bytes[i] = (unsigned char)(value >> (i * 8));
    write_bytes(writer, bytes, 8);
}

static void write_double(Writer *writer, double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    write_u64(writer, bits);
}

static void write_string(Writer *writer, const char *value)
{
    size_t length = value ? strlen(value) : 0;
    write_u64(writer, (uint64_t)(length + 1));
    if (length)
        write_bytes(writer, value, length);
    write_u8(writer, 0);
}

static uint32_t mask(int value, int bits)
{
    return (uint32_t)value & ((1u << bits) - 1u);
}

static void write_instruction(Writer *writer, const Instruction *instruction)
{
    uint32_t data = (uint32_t)instruction->opcode;
    OpType type = instruction_op_type(instruction);
    switch (type) {
    case OT_A:
        data |= mask(instruction->a, 8) << 6;
        break;
    case OT_AB:
        data |= mask(instruction->a, 8) << 6;
        data |= mask(instruction->b, 9) << 23;
        break;
    case OT_AC:
        data |= mask(instruction->a, 8) << 6;
        data |= mask(instruction->c, 9) << 14;
        break;
    case OT_ABC:
        data |= mask(instruction->a, 8) << 6;
        data |= mask(instruction->b, 9) << 23;
        data |= mask(instruction->c, 9) << 14;
        break;
    case OT_ABX:
        data |= mask(instruction->a, 8) << 6;
        data |= mask(instruction->b, 18) << 14;
        break;
    case OT_ASBX:
        data |= mask(instruction->b + 131071, 18) << 14;
        data |= mask(instruction->a, 8) << 6;
        break;
    case OT_SBX:
        data |= mask(instruction->b + 131071, 18) << 14;
        break;
    default:
        break;
    }
    write_u32(writer, data);
}

static void write_function(Writer *writer, const Function *function)
{
    size_t i;
    write_string(writer, "");
    write_i32(writer, 0);
    write_i32(writer, 0);
    write_u8(writer, function->num_upvalues);
    write_u8(writer, function->num_params);
    write_u8(writer, function->is_vararg_flag);
    write_u8(writer, function->max_stack_size);
    write_i32(writer, (int32_t)function->instruction_count);
    for (i = 0; i < function->instruction_count; i++)
        write_instruction(writer, function->instructions[i]);
    write_i32(writer, (int32_t)function->constant_count);
    for (i = 0; i < function->constant_count; i++) {
        const Constant *constant = &function->constants[i];
        if (constant->type == CT_STRING) {
            write_u8(writer, 4);
            write_string(writer, constant->string ? constant->string : "");
        } else if (constant->type == CT_NUMBER) {
            write_u8(writer, 3);
            write_double(writer, constant->number);
        } else if (constant->type == CT_BOOLEAN) {
            write_u8(writer, 1);
            write_u8(writer, constant->boolean ? 1 : 0);
        } else {
            write_u8(writer, 0);
        }
    }
    write_i32(writer, (int32_t)function->function_count);
    for (i = 0; i < function->function_count; i++)
        write_function(writer, function->functions[i]);
    write_i32(writer, 0);
    write_i32(writer, 0);
    write_i32(writer, 0);
}

int bytecode_serialize(Function *function, const char *path, char *error, size_t error_size)
{
    static const unsigned char header[] = {
        0x1b, 0x4c, 0x75, 0x61, 0x51, 0x00, 0x01, 0x04, 0x08, 0x04, 0x08, 0x00
    };
    Writer writer;
    int ok;
    memset(&writer, 0, sizeof(writer));
    buffer_init(&writer.buffer);
    write_bytes(&writer, header, sizeof(header));
    write_function(&writer, function);
    ok = write_file(path, writer.buffer.data, writer.buffer.length);
    if (!ok)
        snprintf(error, error_size, "could not write output file '%s'", path);
    buffer_free(&writer.buffer);
    return ok;
}
