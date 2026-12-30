#include "bytecode_deobfuscate.h"
#include "handler_map.h"
#include "opcodes.h"
#include "print.h"
#include "tree.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int *items;
    size_t count;
    size_t capacity;
} IntSet;

static void int_set_add(IntSet *set, int value)
{
    size_t i;
    for (i = 0; i < set->count; i++)
        if (set->items[i] == value)
            return;
    if (set->count == set->capacity) {
        set->capacity = set->capacity ? set->capacity * 2 : 16;
        set->items = xrealloc(set->items, set->capacity * sizeof(*set->items));
    }
    set->items[set->count++] = value;
}

static int int_set_has(const IntSet *set, int value)
{
    size_t i;
    for (i = 0; i < set->count; i++)
        if (set->items[i] == value)
            return 1;
    return 0;
}

static void skip_dead_code(Function *function, size_t *index, const IntSet *jumps)
{
    while (++*index < function->instruction_count) {
        if (int_set_has(jumps, (int)*index)) {
            --*index;
            break;
        }
        function->instructions[*index]->is_dead = 1;
    }
}

static void deobfuscate_opcodes(Function *function, HandlerMap *map, char *error, size_t error_size)
{
    IntSet jumps;
    size_t i;
    memset(&jumps, 0, sizeof(jumps));
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        HandlerGroup *group = handler_map_get(map, instruction->op_num);
        size_t h;
        if (!group) {
            snprintf(error, error_size, "no VM handler for opcode %d", instruction->op_num);
            continue;
        }
        for (h = 0; h < group->count; h++) {
            Handler *handler = &group->items[h];
            if (!lookup_opcode(handler->fingerprint, instruction)) {
                char *text = ast_to_string(handler->body);
                fprintf(stderr, "Could not identify handler: %s\n%s\n", handler->fingerprint, text);
                free(text);
            }
            if (instruction->opcode == OP_JMP)
                int_set_add(&jumps, (int)i + instruction->b + 1);
            if (instruction->opcode == OP_RETURN || instruction->opcode == OP_TAILCALL) {
                skip_dead_code(function, &i, &jumps);
                break;
            }
            if (h + 1 < group->count && i + 1 < function->instruction_count)
                instruction = function->instructions[++i];
        }
    }
    free(jumps.items);
    {
        size_t j;
        for (j = 0; j < function->function_count; j++)
            deobfuscate_opcodes(function->functions[j], map, error, error_size);
    }
}

typedef struct {
    Instruction *from;
    Instruction *target;
} JumpReference;

typedef struct {
    JumpReference *items;
    size_t count;
    size_t capacity;
} JumpReferences;

static void add_jump_reference(JumpReferences *references, Instruction *from, Instruction *target)
{
    if (references->count == references->capacity) {
        references->capacity = references->capacity ? references->capacity * 2 : 16;
        references->items = xrealloc(references->items, references->capacity * sizeof(*references->items));
    }
    references->items[references->count].from = from;
    references->items[references->count].target = target;
    references->count++;
}

static JumpReferences compute_jump_references(Function *function)
{
    JumpReferences references;
    size_t i;
    memset(&references, 0, sizeof(references));
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        long target;
        if (instruction->opcode != OP_JMP && instruction->opcode != OP_FORLOOP && instruction->opcode != OP_FORPREP)
            continue;
        target = (long)i + instruction->b + 1;
        if (target >= 0 && (size_t)target < function->instruction_count)
            add_jump_reference(&references, instruction, function->instructions[target]);
    }
    return references;
}

static void remove_dead_code(Function *function)
{
    size_t i;
    size_t output = 0;
    for (i = 0; i < function->instruction_count; i++) {
        if (!function->instructions[i]->is_dead)
            function->instructions[output++] = function->instructions[i];
    }
    function->instruction_count = output;
}

static void remove_test_flip(Function *function)
{
    size_t i = 0;
    while (i < function->instruction_count) {
        Instruction *instruction = function->instructions[i];
        if ((instruction->opcode == OP_EQ || instruction->opcode == OP_LT || instruction->opcode == OP_LE || instruction->opcode == OP_TEST) && i + 2 < function->instruction_count) {
            Instruction *next1 = function->instructions[i + 1];
            Instruction *next2 = function->instructions[i + 2];
            if (next1->opcode == OP_JMP && next2->opcode == OP_JMP) {
                if (instruction->opcode == OP_TEST)
                    instruction->c = instruction->c == 1 ? 0 : 1;
                else
                    instruction->a = instruction->a == 1 ? 0 : 1;
                memmove(function->instructions + i + 1, function->instructions + i + 2, (function->instruction_count - i - 2) * sizeof(*function->instructions));
                function->instruction_count--;
            }
        }
        i++;
    }
}

static void fix_tail_call(Function *function)
{
    size_t i;
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        Instruction *return_instruction;
        if (instruction->opcode != OP_TAILCALL)
            continue;
        if (i + 1 < function->instruction_count && function->instructions[i + 1]->opcode == OP_RETURN)
            continue;
        if (function->instruction_count == function->instruction_capacity) {
            function->instruction_capacity = function->instruction_capacity ? function->instruction_capacity * 2 : 8;
            function->instructions = xrealloc(function->instructions, function->instruction_capacity * sizeof(*function->instructions));
        }
        memmove(function->instructions + i + 2, function->instructions + i + 1, (function->instruction_count - i - 1) * sizeof(*function->instructions));
        return_instruction = instruction_new(function);
        return_instruction->opcode = OP_RETURN;
        return_instruction->a = instruction->a;
        function->instructions[i + 1] = return_instruction;
        function->instruction_count++;
    }
}

static long instruction_position(Function *function, Instruction *needle)
{
    size_t i;
    for (i = 0; i < function->instruction_count; i++)
        if (function->instructions[i] == needle)
            return (long)i;
    return -1;
}

static void fix_jump_offsets(Function *function, JumpReferences *references)
{
    size_t i;
    for (i = 0; i < references->count; i++) {
        long from = instruction_position(function, references->items[i].from);
        long target = instruction_position(function, references->items[i].target);
        if (from >= 0 && target >= 0)
            references->items[i].from->b = (int)target - (int)from - 1;
    }
}

static void deobfuscate_control_flow(Function *function)
{
    JumpReferences references = compute_jump_references(function);
    size_t i;
    remove_dead_code(function);
    remove_test_flip(function);
    fix_tail_call(function);
    fix_jump_offsets(function, &references);
    free(references.items);
    for (i = 0; i < function->function_count; i++)
        deobfuscate_control_flow(function->functions[i]);
}

static int protected_string(const char *value)
{
    const char *prefix = "This file was protected with MoonSec V3";
    return value && strncmp(value, prefix, strlen(prefix)) == 0;
}

static void remove_unused_functions(Function *root)
{
    Function **references = NULL;
    Function **old_functions = NULL;
    size_t old_count = root->function_count;
    size_t reference_count = 0;
    size_t i;
    size_t output = 0;
    if (old_count) {
        old_functions = xmalloc(old_count * sizeof(*old_functions));
        memcpy(old_functions, root->functions, old_count * sizeof(*old_functions));
    }
    for (i = 0; i < root->instruction_count; i++) {
        Instruction *instruction = root->instructions[i];
        if (instruction->opcode == OP_CLOSURE && instruction->b >= 0 && (size_t)instruction->b < old_count) {
            Function *child = old_functions[instruction->b];
            size_t j;
            int found = 0;
            for (j = 0; j < reference_count; j++)
                if (references[j] == child)
                    found = 1;
            if (!found) {
                references = xrealloc(references, (reference_count + 1) * sizeof(*references));
                references[reference_count++] = child;
            }
        }
    }
    for (i = 0; i < old_count; i++) {
        size_t j;
        int found = 0;
        for (j = 0; j < reference_count; j++)
            if (references[j] == old_functions[i])
                found = 1;
        if (found)
            root->functions[output++] = old_functions[i];
    }
    root->function_count = output;
    for (i = 0; i < root->instruction_count; i++) {
        Instruction *instruction = root->instructions[i];
        if (instruction->opcode == OP_CLOSURE && instruction->b >= 0 && (size_t)instruction->b < old_count) {
            Function *child = old_functions[instruction->b];
            size_t j;
            for (j = 0; j < root->function_count; j++) {
                if (root->functions[j] == child) {
                    instruction->b = (int)j;
                    break;
                }
            }
        }
    }
    free(old_functions);
    free(references);
}

static void fix_program_entry(Function *root, char *error, size_t error_size)
{
    size_t i;
    size_t check = root->instruction_count;
    (void)error;
    (void)error_size;
    for (i = 0; i < root->instruction_count; i++) {
        Instruction *instruction = root->instructions[i];
        if (instruction->opcode == OP_EQ && instruction->c > 255 && (size_t)(instruction->c - 256) < root->constant_count && root->constants[instruction->c - 256].type == CT_STRING && protected_string(root->constants[instruction->c - 256].string)) {
            check = i;
            break;
        }
    }
    if (check == root->instruction_count)
        return;
    for (i = check; i < root->instruction_count; i++) {
        if (root->instructions[i]->opcode == OP_RETURN) {
            size_t remove = i + 1;
            memmove(root->instructions, root->instructions + remove, (root->instruction_count - remove) * sizeof(*root->instructions));
            root->instruction_count -= remove;
            break;
        }
    }
    remove_unused_functions(root);
}

typedef struct {
    Function *function;
    int *remapping;
    Constant *order;
    size_t count;
    size_t capacity;
    int failed;
} RemapContext;

static int remap_constant(RemapContext *context, int old_index)
{
    if (old_index < 0 || (size_t)old_index >= context->function->constant_count) {
        context->failed = 1;
        return 0;
    }
    if (context->remapping[old_index] < 0) {
        if (context->count == context->capacity) {
            context->capacity = context->capacity ? context->capacity * 2 : 8;
            context->order = xrealloc(context->order, context->capacity * sizeof(*context->order));
        }
        context->remapping[old_index] = (int)context->count;
        context->order[context->count++] = context->function->constants[old_index];
    }
    return context->remapping[old_index];
}

static int remap_rk(RemapContext *context, int operand)
{
    if (operand >= 256) {
        int mapped = remap_constant(context, operand - 256);
        return mapped < 0 ? operand : mapped + 256;
    }
    return operand;
}

static int rebuild_constant_pool(Function *function, char *error, size_t error_size)
{
    RemapContext context;
    size_t i;
    memset(&context, 0, sizeof(context));
    context.function = function;
    context.remapping = xmalloc((function->constant_count ? function->constant_count : 1) * sizeof(*context.remapping));
    for (i = 0; i < function->constant_count; i++)
        context.remapping[i] = -1;
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        switch (instruction->opcode) {
        case OP_LOADK:
        case OP_GETGLOBAL:
        case OP_SETGLOBAL:
            instruction->b = remap_constant(&context, instruction->b);
            break;
        case OP_SETTABLE:
        case OP_EQ:
        case OP_LT:
        case OP_LE:
        case OP_ADD:
        case OP_SUB:
        case OP_MUL:
        case OP_DIV:
        case OP_MOD:
        case OP_POW:
            instruction->b = remap_rk(&context, instruction->b);
            instruction->c = remap_rk(&context, instruction->c);
            break;
        case OP_GETTABLE:
        case OP_SELF:
            instruction->c = remap_rk(&context, instruction->c);
            break;
        default:
            break;
        }
    }
    if (context.failed) {
        snprintf(error, error_size, "constant pool reference out of range");
        free(context.remapping);
        free(context.order);
        return 0;
    }
    free(function->constants);
    function->constants = context.order;
    function->constant_count = context.count;
    function->constant_capacity = context.capacity;
    free(context.remapping);
    for (i = 0; i < function->function_count; i++)
        if (!rebuild_constant_pool(function->functions[i], error, error_size))
            return 0;
    return 1;
}

static void set_flags(Function *function)
{
    size_t i;
    int max_a = 0;
    function->is_vararg_flag = 0;
    for (i = 0; i < function->instruction_count; i++) {
        Instruction *instruction = function->instructions[i];
        if (instruction->a > max_a)
            max_a = instruction->a;
        if (instruction->opcode == OP_CLOSURE && instruction->b >= 0 && (size_t)instruction->b < function->function_count)
            function->functions[instruction->b]->num_upvalues = (unsigned char)instruction->c;
        else if (instruction->opcode == OP_VARARG)
            function->is_vararg_flag = 2;
    }
    function->max_stack_size = (unsigned char)(max_a + 1);
    for (i = 0; i < function->function_count; i++)
        set_flags(function->functions[i]);
}

Function *deobfuscate_bytecode(Function *function, Context *context, char *error, size_t error_size)
{
    SolvedHandlers solved;
    HandlerMap map;
    if (!solve_vm_tree(context->vm_tree, "enum", &solved, error, error_size))
        return NULL;
    handler_map_create(&solved, &map, error, error_size);
    deobfuscate_opcodes(function, &map, error, error_size);
    deobfuscate_control_flow(function);
    fix_program_entry(function, error, error_size);
    if (!rebuild_constant_pool(function, error, error_size)) {
        handler_map_free(&map);
        solved_handlers_free(&solved);
        return NULL;
    }
    set_flags(function);
    function->is_vararg_flag = 2;
    handler_map_free(&map);
    solved_handlers_free(&solved);
    return function;
}
