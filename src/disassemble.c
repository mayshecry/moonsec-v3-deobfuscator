#include "bytecode.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

static void constant_text(Buffer *buffer, const Function *function, int index)
{
    const Constant *constant;
    if (index < 0 || (size_t)index >= function->constant_count)
        return;
    constant = &function->constants[index];
    if (constant->type == CT_STRING)
        buffer_printf(buffer, "\"%s\"", constant->string ? constant->string : "");
    else if (constant->type == CT_NUMBER)
        buffer_printf(buffer, "%.17g", constant->number);
    else if (constant->type == CT_BOOLEAN)
        buffer_puts(buffer, constant->boolean ? "true" : "false");
    else
        buffer_puts(buffer, "nil");
}

static void register_or_constant(Buffer *buffer, int value, const Function *function)
{
    if (value > 255)
        constant_text(buffer, function, value - 256);
    else
        buffer_printf(buffer, "R%d", value);
}

static void registers(Buffer *buffer, int first, int count)
{
    int i;
    for (i = 0; i < count; i++) {
        if (i)
            buffer_puts(buffer, ", ");
        buffer_printf(buffer, "R%d", first + i);
    }
}

static void annotation(Buffer *buffer, const Instruction *instruction)
{
    const Function *function = instruction->function;
    int a = instruction->a;
    int b = instruction->b;
    int c = instruction->c;
    switch (instruction->opcode) {
    case OP_GETGLOBAL:
        buffer_puts(buffer, "R");
        buffer_printf(buffer, "%d = ", a);
        if (b >= 0 && (size_t)b < function->constant_count && function->constants[b].type == CT_STRING)
            buffer_puts(buffer, function->constants[b].string ? function->constants[b].string : "");
        break;
    case OP_SETGLOBAL:
        if (b >= 0 && (size_t)b < function->constant_count && function->constants[b].type == CT_STRING)
            buffer_puts(buffer, function->constants[b].string ? function->constants[b].string : "");
        buffer_printf(buffer, " = R%d", a);
        break;
    case OP_LOADK:
        buffer_printf(buffer, "R%d = ", a);
        constant_text(buffer, function, b);
        break;
    case OP_LOADNIL:
        if (b - a == 0)
            buffer_printf(buffer, "R%d = nil", a);
        else
            buffer_printf(buffer, "R%d->R%d = nil", a, b);
        break;
    case OP_LOADBOOL:
        buffer_printf(buffer, "R%d = %s", a, b ? "true" : "false");
        if (c)
            buffer_puts(buffer, "; PC += 1");
        break;
    case OP_MOVE:
        buffer_printf(buffer, "R%d = R%d", a, b);
        break;
    case OP_JMP:
        buffer_printf(buffer, "PC += %d", b);
        break;
    case OP_GETUPVAL:
        buffer_printf(buffer, "R%d = UPVALUE_%d", a, b);
        break;
    case OP_SETUPVAL:
        buffer_printf(buffer, "UPVALUE_%d = R%d", b, a);
        break;
    case OP_GETTABLE:
        buffer_printf(buffer, "R%d = R%d[", a, b);
        register_or_constant(buffer, c, function);
        buffer_puts(buffer, "]");
        break;
    case OP_SETTABLE:
        buffer_printf(buffer, "R%d[", a);
        register_or_constant(buffer, b, function);
        buffer_puts(buffer, "] = ");
        register_or_constant(buffer, c, function);
        break;
    case OP_NEWTABLE:
        buffer_printf(buffer, "R%d = {}", a);
        break;
    case OP_SELF:
        buffer_printf(buffer, "R%d = R%d; R%d = R%d[", a + 1, b, a, b);
        register_or_constant(buffer, c, function);
        buffer_puts(buffer, "]");
        break;
    case OP_ADD:
    case OP_SUB:
    case OP_MUL:
    case OP_DIV:
    case OP_MOD:
    case OP_POW: {
        const char *op = instruction->opcode == OP_ADD ? "+" : instruction->opcode == OP_SUB ? "-" : instruction->opcode == OP_MUL ? "*" : instruction->opcode == OP_DIV ? "/" : instruction->opcode == OP_MOD ? "%" : "^";
        buffer_printf(buffer, "R%d = ", a);
        register_or_constant(buffer, b, function);
        buffer_printf(buffer, " %s ", op);
        register_or_constant(buffer, c, function);
        break;
    }
    case OP_UNM:
        buffer_printf(buffer, "R%d = -R%d", a, b);
        break;
    case OP_NOT:
        buffer_printf(buffer, "R%d = not R%d", a, b);
        break;
    case OP_LEN:
        buffer_printf(buffer, "R%d = #R%d", a, b);
        break;
    case OP_CONCAT:
        buffer_printf(buffer, "R%d = ", a);
        {
            int i;
            for (i = b; i <= c; i++) {
                if (i != b)
                    buffer_puts(buffer, " .. ");
                buffer_printf(buffer, "R%d", i);
            }
        }
        break;
    case OP_EQ:
    case OP_LT:
    case OP_LE: {
        const char *op;
        if (instruction->opcode == OP_EQ)
            op = a == 0 ? "==" : "~=";
        else if (instruction->opcode == OP_LT)
            op = a == 0 ? "<" : ">";
        else
            op = a == 0 ? "<=" : ">=";
        buffer_puts(buffer, "if ");
        register_or_constant(buffer, b, function);
        buffer_printf(buffer, " %s ", op);
        register_or_constant(buffer, c, function);
        buffer_puts(buffer, " then PC += 1");
        break;
    }
    case OP_TEST:
        buffer_printf(buffer, "if %sR%d then PC += 1", c == 0 ? "not " : "", a);
        break;
    case OP_TESTSET:
        buffer_printf(buffer, "if %sR%d then R%d = R%d else PC += 1", c == 0 ? "not " : "", b, a, b);
        break;
    case OP_CALL:
        if (c == 0)
            buffer_printf(buffer, "R%d->top = ", a);
        else if (c > 1) {
            registers(buffer, a, c - 1);
            buffer_puts(buffer, " = ");
        }
        buffer_printf(buffer, "R%d(", a);
        if (b == 0)
            buffer_printf(buffer, "R%d->top", a + 1);
        else if (b > 1)
            registers(buffer, a + 1, b - 1);
        buffer_puts(buffer, ")");
        break;
    case OP_TAILCALL:
        buffer_puts(buffer, "return ");
        buffer_printf(buffer, "R%d(", a);
        if (b == 0)
            buffer_puts(buffer, ")");
        else if (b == 1)
            buffer_printf(buffer, "R%d)", a + 1);
        else
            registers(buffer, a + 1, b - 1);
        if (b > 1)
            buffer_puts(buffer, ")");
        break;
    case OP_RETURN:
        if (b == 0) {
            buffer_printf(buffer, "return R%d->top", a);
        } else if (b == 1) {
            buffer_puts(buffer, "return");
        } else {
            buffer_puts(buffer, "return ");
            registers(buffer, a, b - 1);
        }
        break;
    case OP_FORLOOP:
        buffer_printf(buffer, "R%d += R%d; if loop continues then PC += %d; R%d = R%d;", a, a + 2, b, a + 3, a);
        break;
    case OP_FORPREP:
        buffer_printf(buffer, "R%d -= R%d; PC += %d", a, a + 2, b);
        break;
    case OP_TFORLOOP:
        registers(buffer, a + 3, c);
        buffer_printf(buffer, " = R%d(R%d, R%d); if R%d ~= nil then R%d = R%d else PC += 1 end", a, a + 1, a + 2, a + 3, a + 2, a + 3);
        break;
    case OP_CLOSURE:
        buffer_printf(buffer, "R%d = ", a);
        if (b >= 0 && (size_t)b < function->function_count)
            buffer_puts(buffer, function->functions[b]->name);
        break;
    case OP_VARARG:
        if (b == 0)
            buffer_printf(buffer, "R%d->top", a);
        else if (b > 1)
            registers(buffer, a, b - 1);
        buffer_puts(buffer, " = ...");
        break;
    default:
        break;
    }
}

static void disassemble_instruction(Buffer *buffer, const Instruction *instruction, size_t index)
{
    buffer_printf(buffer, "\t[%4zu]\t", index);
    if (instruction->opcode != OP_UNKNOWN)
        buffer_printf(buffer, "%12s\t| %4d | %4d | %4d |", opcode_name(instruction->opcode), instruction->a, instruction->b, instruction->c);
    else if (instruction->is_dead)
        buffer_printf(buffer, "%12s\t| %4s | %4s | %4s |", "DEAD", "-", "-", "-");
    else
        buffer_printf(buffer, "%12d\t| %4d | %4d | %4d |", instruction->op_num, instruction->a, instruction->b, instruction->c);
    if (instruction->opcode != OP_UNKNOWN) {
        buffer_puts(buffer, "\t");
        annotation(buffer, instruction);
    }
    buffer_puts(buffer, "\n");
}

static void disassemble_function(Buffer *buffer, const Function *function)
{
    size_t i;
    buffer_printf(buffer, "function %s(", function->name);
    for (i = 0; i < function->num_params; i++) {
        if (i)
            buffer_puts(buffer, ", ");
        buffer_printf(buffer, "R%zu", i);
    }
    if (function->is_vararg_flag == 2)
        buffer_puts(buffer, function->num_params ? ", ..." : "...");
    buffer_puts(buffer, ")\n");
    buffer_printf(buffer, "\t[Slots: %u, Upvalues: %u, Constants: %zu]\n", function->max_stack_size, function->num_upvalues, function->constant_count);
    for (i = 0; i < function->instruction_count; i++)
        disassemble_instruction(buffer, function->instructions[i], i);
    buffer_puts(buffer, "end\n");
    for (i = 0; i < function->function_count; i++)
        disassemble_function(buffer, function->functions[i]);
}

char *bytecode_disassemble(Function *function)
{
    Buffer buffer;
    buffer_init(&buffer);
    buffer_puts(&buffer, "-- Disassembled with MoonSec V3 deobfuscator\n");
    disassemble_function(&buffer, function);
    return buffer_take(&buffer);
}
