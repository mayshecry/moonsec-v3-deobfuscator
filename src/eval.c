#include "eval.h"
#include "util.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Env Env;
typedef struct Table Table;

typedef enum {
    V_NIL,
    V_NUMBER,
    V_STRING,
    V_BOOL,
    V_FUNCTION,
    V_TABLE,
    V_BUILTIN
} ValueType;

typedef struct {
    ValueType type;
    double number;
    int boolean;
    char *text;
    Node *function;
    Env *closure;
    Table *table;
} Value;

typedef struct {
    Value *items;
    size_t count;
    size_t capacity;
} ValueList;

typedef struct {
    char *name;
    Value value;
} Binding;

struct Env {
    Env *parent;
    Binding *bindings;
    size_t count;
    size_t capacity;
    ValueList varargs;
};

typedef struct {
    Value key;
    Value value;
} TableEntry;

struct Table {
    TableEntry *entries;
    size_t count;
    size_t capacity;
};

typedef struct {
    Env *global;
    Env **envs;
    size_t env_count;
    size_t env_capacity;
    int failed;
    int steps;
    char error[256];
} Eval;

static Value eval_expr(Eval *eval, Node *node, Env *env);
static ValueList eval_multi(Eval *eval, Node *node, Env *env);
static ValueList eval_expr_list(Eval *eval, Node **nodes, size_t count, Env *env);
static ValueList call_value(Eval *eval, Value function, ValueList arguments, Env *env);
static ValueList exec_block(Eval *eval, Node *block, Env *env, int *kind);

static Value nil_value(void)
{
    Value value;
    memset(&value, 0, sizeof(value));
    value.type = V_NIL;
    return value;
}

static Value number_value(double number)
{
    Value value = nil_value();
    value.type = V_NUMBER;
    value.number = number;
    return value;
}

static Value bool_value(int boolean)
{
    Value value = nil_value();
    value.type = V_BOOL;
    value.boolean = !!boolean;
    return value;
}

static Value string_value(const char *text)
{
    Value value = nil_value();
    value.type = V_STRING;
    value.text = xstrdup(text ? text : "");
    return value;
}

static Value string_owned_value(char *text)
{
    Value value = nil_value();
    value.type = V_STRING;
    value.text = text;
    return value;
}

static Value function_value(Node *function, Env *closure)
{
    Value value = nil_value();
    value.type = V_FUNCTION;
    value.function = function;
    value.closure = closure;
    return value;
}

static Value builtin_value(const char *name)
{
    Value value = nil_value();
    value.type = V_BUILTIN;
    value.text = xstrdup(name);
    return value;
}

static Value table_value(Table *table)
{
    Value value = nil_value();
    value.type = V_TABLE;
    value.table = table;
    return value;
}

static void fail(Eval *eval, const char *message)
{
    if (!eval->failed) {
        eval->failed = 1;
        snprintf(eval->error, sizeof(eval->error), "%s", message);
    }
}

static void check_steps(Eval *eval)
{
    if (++eval->steps > 10000000)
        fail(eval, "key expression evaluation limit exceeded");
}

static Env *env_new(Eval *eval, Env *parent)
{
    Env *env = xmalloc(sizeof(*env));
    memset(env, 0, sizeof(*env));
    env->parent = parent;
    if (eval->env_count == eval->env_capacity) {
        eval->env_capacity = eval->env_capacity ? eval->env_capacity * 2 : 32;
        eval->envs = xrealloc(eval->envs, eval->env_capacity * sizeof(*eval->envs));
    }
    eval->envs[eval->env_count++] = env;
    return env;
}

static Binding *env_find(Env *env, const char *name)
{
    Env *current;
    for (current = env; current; current = current->parent) {
        size_t i;
        for (i = 0; i < current->count; i++)
            if (strcmp(current->bindings[i].name, name) == 0)
                return &current->bindings[i];
    }
    return NULL;
}

static void env_define(Env *env, const char *name, Value value)
{
    size_t i;
    for (i = 0; i < env->count; i++) {
        if (strcmp(env->bindings[i].name, name) == 0) {
            env->bindings[i].value = value;
            return;
        }
    }
    if (env->count == env->capacity) {
        env->capacity = env->capacity ? env->capacity * 2 : 8;
        env->bindings = xrealloc(env->bindings, env->capacity * sizeof(*env->bindings));
    }
    env->bindings[env->count].name = xstrdup(name);
    env->bindings[env->count].value = value;
    env->count++;
}

static void env_assign(Eval *eval, Env *env, const char *name, Value value)
{
    Binding *binding = env_find(env, name);
    if (binding) {
        binding->value = value;
    } else {
        env_define(eval->global, name, value);
    }
}

static void list_init(ValueList *list)
{
    memset(list, 0, sizeof(*list));
}

static void list_add(ValueList *list, Value value)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity ? list->capacity * 2 : 4;
        list->items = xrealloc(list->items, list->capacity * sizeof(*list->items));
    }
    list->items[list->count++] = value;
}

static void list_free(ValueList *list)
{
    free(list->items);
    list_init(list);
}

static int truthy(Value value)
{
    return value.type != V_NIL && !(value.type == V_BOOL && !value.boolean);
}

static int value_number(Value value, double *number)
{
    char *end = NULL;
    if (value.type == V_NUMBER) {
        *number = value.number;
        return 1;
    }
    if (value.type == V_STRING && value.text) {
        *number = strtod(value.text, &end);
        if (end != value.text && end && *end == 0)
            return 1;
    }
    return 0;
}

static int value_equal(Value left, Value right)
{
    if (left.type != right.type)
        return 0;
    switch (left.type) {
    case V_NIL:
        return 1;
    case V_NUMBER:
        return left.number == right.number;
    case V_STRING:
        return left.text && right.text && strcmp(left.text, right.text) == 0;
    case V_BOOL:
        return left.boolean == right.boolean;
    case V_FUNCTION:
        return left.function == right.function && left.closure == right.closure;
    case V_TABLE:
        return left.table == right.table;
    case V_BUILTIN:
        return left.text && right.text && strcmp(left.text, right.text) == 0;
    default:
        return 0;
    }
}

static char *value_text(Value value)
{
    Buffer buffer;
    buffer_init(&buffer);
    if (value.type == V_STRING && value.text)
        buffer_puts(&buffer, value.text);
    else if (value.type == V_NUMBER)
        buffer_printf(&buffer, "%.14g", value.number);
    else if (value.type == V_BOOL)
        buffer_puts(&buffer, value.boolean ? "true" : "false");
    else if (value.type == V_NIL)
        buffer_puts(&buffer, "nil");
    else
        buffer_puts(&buffer, "value");
    return buffer_take(&buffer);
}

static Table *table_new(void)
{
    Table *table = xmalloc(sizeof(*table));
    memset(table, 0, sizeof(*table));
    return table;
}

static void table_set(Table *table, Value key, Value value)
{
    size_t i;
    for (i = 0; i < table->count; i++) {
        if (value_equal(table->entries[i].key, key)) {
            table->entries[i].value = value;
            return;
        }
    }
    if (table->count == table->capacity) {
        table->capacity = table->capacity ? table->capacity * 2 : 8;
        table->entries = xrealloc(table->entries, table->capacity * sizeof(*table->entries));
    }
    table->entries[table->count].key = key;
    table->entries[table->count].value = value;
    table->count++;
}

static Value table_get(Table *table, Value key)
{
    size_t i;
    if (!table)
        return nil_value();
    for (i = 0; i < table->count; i++)
        if (value_equal(table->entries[i].key, key))
            return table->entries[i].value;
    return nil_value();
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char *decode_lua_string(const char *raw)
{
    size_t length = strlen(raw);
    Buffer output;
    size_t i;
    buffer_init(&output);
    if (length >= 2 && raw[0] == '[') {
        size_t equals = 0;
        size_t start = 1;
        size_t end = length;
        while (start < length && raw[start] == '=') {
            equals++;
            start++;
        }
        if (start < length && raw[start] == '[') {
            start++;
            end = length;
            while (end > start) {
                if (raw[end - 1] == ']') {
                    size_t p = end - 1;
                    size_t n = 0;
                    while (p > start && raw[p - 1] == '=') {
                        n++;
                        p--;
                    }
                    if (n == equals && p > start && raw[p - 1] == ']') {
                        end = p - 1;
                        break;
                    }
                }
                end--;
            }
            if (start < end && raw[start] == '\n')
                start++;
            buffer_put(&output, raw + start, end - start);
            return buffer_take(&output);
        }
    }
    if (length >= 2 && (raw[0] == '\'' || raw[0] == '"')) {
        char quote = raw[0];
        i = 1;
        while (i + 1 < length && raw[i] != quote) {
            unsigned char c = (unsigned char)raw[i++];
            if (c != '\\') {
                buffer_put(&output, (char *)&c, 1);
                continue;
            }
            if (i + 1 > length)
                break;
            c = (unsigned char)raw[i++];
            switch (c) {
            case 'a': c = '\a'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'v': c = '\v'; break;
            case '\\': c = '\\'; break;
            case '\"': c = '\"'; break;
            case '\'': c = '\''; break;
            case '\n': continue;
            case '\r':
                if (i < length && raw[i] == '\n')
                    i++;
                continue;
            case 'z':
                while (i < length && isspace((unsigned char)raw[i]))
                    i++;
                continue;
            case 'x': {
                int high = i + 1 < length ? hex_digit(raw[i]) : -1;
                int low = i + 2 < length ? hex_digit(raw[i + 1]) : -1;
                if (high >= 0 && low >= 0) {
                    c = (unsigned char)(high * 16 + low);
                    i += 2;
                }
                break;
            }
            default:
                if (isdigit(c)) {
                    int value = c - '0';
                    int digits = 1;
                    while (digits < 3 && i < length && isdigit((unsigned char)raw[i]) && value <= 25) {
                        value = value * 10 + (raw[i++] - '0');
                        digits++;
                    }
                    c = (unsigned char)value;
                }
                break;
            }
            buffer_put(&output, (char *)&c, 1);
        }
        return buffer_take(&output);
    }
    buffer_puts(&output, raw);
    return buffer_take(&output);
}

static Value eval_name(Eval *eval, Node *node, Env *env)
{
    Binding *binding = env_find(env, node->text);
    (void)eval;
    if (binding)
        return binding->value;
    if (strcmp(node->text, "string") == 0 || strcmp(node->text, "math") == 0)
        return builtin_value(node->text);
    if (strcmp(node->text, "tonumber") == 0 || strcmp(node->text, "tostring") == 0 ||
        strcmp(node->text, "type") == 0 || strcmp(node->text, "unpack") == 0 ||
        strcmp(node->text, "assert") == 0)
        return builtin_value(node->text);
    return nil_value();
}

static Value eval_table(Eval *eval, Node *node, Env *env)
{
    Table *table = table_new();
    size_t i;
    double array_index = 1;
    for (i = 0; i < node->count; i++) {
        Node *entry = node->items[i];
        Value key;
        Value value = eval_expr(eval, entry->b, env);
        if (entry->a) {
            if (entry->a->type == N_NAME)
                key = string_value(entry->a->text);
            else
                key = eval_expr(eval, entry->a, env);
        } else {
            key = number_value(array_index++);
        }
        table_set(table, key, value);
    }
    return table_value(table);
}

static Value eval_member(Eval *eval, Node *node, Env *env)
{
    Value base = eval_expr(eval, node->a, env);
    const char *key = node->b && node->b->type == N_NAME ? node->b->text : "";
    if (base.type == V_TABLE)
        return table_get(base.table, string_value(key));
    if (base.type == V_STRING || (base.type == V_BUILTIN && base.text && (strcmp(base.text, "string") == 0 || strcmp(base.text, "math") == 0))) {
        Buffer name;
        buffer_init(&name);
        if (base.type == V_STRING)
            buffer_puts(&name, "string");
        else
            buffer_puts(&name, base.text);
        buffer_puts(&name, ".");
        buffer_puts(&name, key);
        return builtin_value(name.data ? name.data : "");
    }
    return nil_value();
}

static Value eval_element(Eval *eval, Node *node, Env *env)
{
    Value base = eval_expr(eval, node->a, env);
    Value key = eval_expr(eval, node->b, env);
    if (base.type == V_TABLE)
        return table_get(base.table, key);
    if (base.type == V_STRING && base.text && key.type == V_NUMBER) {
        size_t length = strlen(base.text);
        size_t index = (size_t)key.number;
        if (index >= 1 && index <= length) {
            char text[2];
            text[0] = base.text[index - 1];
            text[1] = 0;
            return string_value(text);
        }
    }
    return nil_value();
}

static Value arithmetic(Eval *eval, int op, Value left, Value right)
{
    double a;
    double b;
    if (op == BO_CONCAT) {
        char *left_text = value_text(left);
        char *right_text = value_text(right);
        Buffer result;
        Value value;
        buffer_init(&result);
        buffer_puts(&result, left_text);
        buffer_puts(&result, right_text);
        value = string_owned_value(buffer_take(&result));
        free(left_text);
        free(right_text);
        return value;
    }
    if (op == BO_EQ || op == BO_NE) {
        int equal = value_equal(left, right);
        return bool_value(op == BO_EQ ? equal : !equal);
    }
    if (op == BO_LT || op == BO_GT || op == BO_LE || op == BO_GE) {
        int result = 0;
        if (left.type == V_NUMBER && right.type == V_NUMBER) {
            if (op == BO_LT) result = left.number < right.number;
            if (op == BO_GT) result = left.number > right.number;
            if (op == BO_LE) result = left.number <= right.number;
            if (op == BO_GE) result = left.number >= right.number;
        } else if (left.type == V_STRING && right.type == V_STRING && left.text && right.text) {
            int comparison = strcmp(left.text, right.text);
            if (op == BO_LT) result = comparison < 0;
            if (op == BO_GT) result = comparison > 0;
            if (op == BO_LE) result = comparison <= 0;
            if (op == BO_GE) result = comparison >= 0;
        } else {
            fail(eval, "attempt to compare incompatible values");
        }
        return bool_value(result);
    }
    if (!value_number(left, &a) || !value_number(right, &b)) {
        fail(eval, "attempt to perform arithmetic on a non-number");
        return nil_value();
    }
    switch (op) {
    case BO_ADD: return number_value(a + b);
    case BO_SUB: return number_value(a - b);
    case BO_MUL: return number_value(a * b);
    case BO_DIV: return number_value(a / b);
    case BO_MOD: return number_value(b == 0 ? NAN : a - floor(a / b) * b);
    case BO_POW: return number_value(pow(a, b));
    default:
        fail(eval, "unknown binary operator");
        return nil_value();
    }
}

static ValueList call_builtin(Eval *eval, const char *name, ValueList arguments)
{
    ValueList result;
    list_init(&result);
    if (strcmp(name, "tonumber") == 0) {
        double number;
        if (arguments.count && value_number(arguments.items[0], &number))
            list_add(&result, number_value(number));
        else
            list_add(&result, nil_value());
    } else if (strcmp(name, "tostring") == 0) {
        char *text = arguments.count ? value_text(arguments.items[0]) : xstrdup("nil");
        list_add(&result, string_owned_value(text));
    } else if (strcmp(name, "type") == 0) {
        const char *type = arguments.count ? arguments.items[0].type == V_NIL ? "nil" : arguments.items[0].type == V_NUMBER ? "number" : arguments.items[0].type == V_STRING ? "string" : arguments.items[0].type == V_BOOL ? "boolean" : arguments.items[0].type == V_FUNCTION ? "function" : arguments.items[0].type == V_TABLE ? "table" : "userdata" : "nil";
        list_add(&result, string_value(type));
    } else if (strcmp(name, "assert") == 0) {
        if (!arguments.count || !truthy(arguments.items[0])) {
            fail(eval, "assertion failed");
        } else {
            list_add(&result, arguments.items[0]);
        }
    } else if (strcmp(name, "string.len") == 0) {
        if (arguments.count && arguments.items[0].type == V_STRING && arguments.items[0].text)
            list_add(&result, number_value((double)strlen(arguments.items[0].text)));
        else
            fail(eval, "string.len expects a string");
    } else if (strcmp(name, "string.char") == 0) {
        Buffer bytes;
        size_t i;
        buffer_init(&bytes);
        for (i = 0; i < arguments.count; i++) {
            double number;
            unsigned char byte;
            if (!value_number(arguments.items[i], &number)) {
                fail(eval, "string.char expects numbers");
                break;
            }
            byte = (unsigned char)((int64_t)number & 255);
            buffer_put(&bytes, (char *)&byte, 1);
        }
        list_add(&result, string_owned_value(buffer_take(&bytes)));
    } else if (strcmp(name, "string.byte") == 0) {
        if (!arguments.count || arguments.items[0].type != V_STRING || !arguments.items[0].text) {
            fail(eval, "string.byte expects a string");
        } else {
            const char *text = arguments.items[0].text;
            size_t length = strlen(text);
            int first = arguments.count > 1 ? (int)arguments.items[1].number : 1;
            int last = arguments.count > 2 ? (int)arguments.items[2].number : first;
            int i;
            if (first < 1) first = 1;
            if (last > (int)length) last = (int)length;
            for (i = first; i <= last; i++)
                list_add(&result, number_value((unsigned char)text[i - 1]));
        }
    } else if (strcmp(name, "string.sub") == 0) {
        if (!arguments.count || arguments.items[0].type != V_STRING || !arguments.items[0].text) {
            fail(eval, "string.sub expects a string");
        } else {
            const char *text = arguments.items[0].text;
            int length = (int)strlen(text);
            int first = arguments.count > 1 ? (int)arguments.items[1].number : 1;
            int last = arguments.count > 2 ? (int)arguments.items[2].number : -1;
            int i;
            Buffer part;
            if (first < 0) first = length + first + 1;
            if (last < 0) last = length + last + 1;
            if (first < 1) first = 1;
            if (last > length) last = length;
            buffer_init(&part);
            for (i = first; i <= last; i++)
                buffer_put(&part, text + i - 1, 1);
            list_add(&result, string_owned_value(buffer_take(&part)));
        }
    } else if (strcmp(name, "math.floor") == 0 || strcmp(name, "math.ceil") == 0 || strcmp(name, "math.abs") == 0) {
        double number;
        if (!arguments.count || !value_number(arguments.items[0], &number)) {
            fail(eval, "math function expects a number");
        } else {
            if (strstr(name, "floor")) number = floor(number);
            else if (strstr(name, "ceil")) number = ceil(number);
            else number = fabs(number);
            list_add(&result, number_value(number));
        }
    } else if (strcmp(name, "math.min") == 0 || strcmp(name, "math.max") == 0) {
        double number = 0;
        size_t i;
        if (!arguments.count) {
            fail(eval, "math.minmax expects arguments");
        } else {
            for (i = 0; i < arguments.count; i++) {
                double current;
                if (!value_number(arguments.items[i], &current)) {
                    fail(eval, "math.minmax expects numbers");
                    break;
                }
                if (!i || (strcmp(name, "math.min") == 0 ? current < number : current > number))
                    number = current;
            }
            if (!eval->failed)
                list_add(&result, number_value(number));
        }
    } else if (strcmp(name, "unpack") == 0) {
        if (arguments.count && arguments.items[0].type == V_TABLE) {
            Table *table = arguments.items[0].table;
            size_t i;
            for (i = 0; i < table->count; i++)
                list_add(&result, table->entries[i].value);
        }
    } else {
        fail(eval, "unknown function in key expression");
    }
    return result;
}

static ValueList call_lua(Eval *eval, Value function, ValueList arguments, Env *env)
{
    Node *params;
    Node *body;
    Env *call_env;
    ValueList result;
    size_t i;
    int kind = 0;
    (void)env;
    if (function.function->type == N_ANON_FUNC) {
        params = function.function->a;
        body = function.function->b;
    } else {
        params = function.function->b;
        body = function.function->c;
    }
    call_env = env_new(eval, function.closure);
    if (params) {
        for (i = 0; i < params->count; i++)
            env_define(call_env, params->items[i]->text, i < arguments.count ? arguments.items[i] : nil_value());
        if (params->flag && arguments.count > params->count) {
            size_t j;
            for (j = params->count; j < arguments.count; j++)
                list_add(&call_env->varargs, arguments.items[j]);
        }
    }
    result = exec_block(eval, body, call_env, &kind);
    if (kind == 2)
        fail(eval, "break outside loop");
    if (kind != 1)
        list_init(&result);
    return result;
}

static ValueList call_value(Eval *eval, Value function, ValueList arguments, Env *env)
{
    check_steps(eval);
    if (eval->failed) {
        list_init(&(ValueList){0});
        return (ValueList){0};
    }
    if (function.type == V_BUILTIN)
        return call_builtin(eval, function.text, arguments);
    if (function.type == V_FUNCTION)
        return call_lua(eval, function, arguments, env);
    fail(eval, "attempt to call a non-function value");
    return (ValueList){0};
}

static Value eval_call(Eval *eval, Node *node, Env *env)
{
    Value function;
    ValueList arguments;
    ValueList result;
    Value value = nil_value();
    if (node->type == N_METHOD_CALL) {
        Value base = eval_expr(eval, node->a, env);
        const char *method = node->b && node->b->type == N_NAME ? node->b->text : "";
        if (base.type == V_STRING || (base.type == V_BUILTIN && base.text && strcmp(base.text, "string") == 0)) {
            Buffer name;
            buffer_init(&name);
            buffer_puts(&name, "string.");
            buffer_puts(&name, method);
            function = builtin_value(name.data ? name.data : "");
        } else {
            Node fake;
            memset(&fake, 0, sizeof(fake));
            fake.type = N_MEMBER;
            fake.a = node->a;
            fake.b = node->b;
            function = eval_member(eval, &fake, env);
            if (base.type != V_NIL) {
                arguments = (ValueList){0};
                list_add(&arguments, base);
                {
                    ValueList rest = eval_expr_list(eval, node->items, node->count, env);
                    size_t i;
                    for (i = 0; i < rest.count; i++)
                        list_add(&arguments, rest.items[i]);
                    list_free(&rest);
                }
                result = call_value(eval, function, arguments, env);
                list_free(&arguments);
                if (result.count)
                    value = result.items[0];
                list_free(&result);
                return value;
            }
        }
    } else {
        function = eval_expr(eval, node->a, env);
    }
    arguments = eval_expr_list(eval, node->items, node->count, env);
    result = call_value(eval, function, arguments, env);
    list_free(&arguments);
    if (result.count)
        value = result.items[0];
    list_free(&result);
    return value;
}

static ValueList eval_multi(Eval *eval, Node *node, Env *env)
{
    ValueList result;
    Value value;
    list_init(&result);
    if (!node || eval->failed)
        return result;
    check_steps(eval);
    switch (node->type) {
    case N_NIL:
        list_add(&result, nil_value());
        break;
    case N_NUMBER:
        list_add(&result, number_value(node->number));
        break;
    case N_STRING:
        list_add(&result, string_owned_value(decode_lua_string(node->text)));
        break;
    case N_BOOL:
        list_add(&result, bool_value(node->flag));
        break;
    case N_NAME:
        list_add(&result, eval_name(eval, node, env));
        break;
    case N_ANON_FUNC:
        list_add(&result, function_value(node, env));
        break;
    case N_VARARG:
        if (env->varargs.count) {
            size_t i;
            for (i = 0; i < env->varargs.count; i++)
                list_add(&result, env->varargs.items[i]);
        } else {
            list_add(&result, nil_value());
        }
        break;
    case N_TABLE:
        list_add(&result, eval_table(eval, node, env));
        break;
    case N_MEMBER:
        list_add(&result, eval_member(eval, node, env));
        break;
    case N_ELEMENT:
        list_add(&result, eval_element(eval, node, env));
        break;
    case N_CALL:
    case N_METHOD_CALL: {
        ValueList call_result;
        if (node->type == N_METHOD_CALL) {
            list_add(&result, eval_call(eval, node, env));
            break;
        }
        value = eval_expr(eval, node->a, env);
        {
            ValueList arguments = eval_expr_list(eval, node->items, node->count, env);
            call_result = call_value(eval, value, arguments, env);
            list_free(&arguments);
        }
        if (eval->failed) {
            list_free(&call_result);
            list_init(&result);
        } else {
            size_t i;
            for (i = 0; i < call_result.count; i++)
                list_add(&result, call_result.items[i]);
            list_free(&call_result);
        }
        break;
    }
    case N_BINARY:
        if (node->op == BO_AND) {
            value = eval_expr(eval, node->a, env);
            if (!truthy(value))
                list_add(&result, value);
            else
                list_add(&result, eval_expr(eval, node->b, env));
        } else if (node->op == BO_OR) {
            value = eval_expr(eval, node->a, env);
            if (truthy(value))
                list_add(&result, value);
            else
                list_add(&result, eval_expr(eval, node->b, env));
        } else {
            Value left = eval_expr(eval, node->a, env);
            Value right = eval_expr(eval, node->b, env);
            list_add(&result, arithmetic(eval, node->op, left, right));
        }
        break;
    case N_UNARY:
        value = eval_expr(eval, node->a, env);
        if (node->op == UO_NOT) {
            list_add(&result, bool_value(!truthy(value)));
        } else if (node->op == UO_NEG) {
            double number;
            if (value_number(value, &number))
                list_add(&result, number_value(-number));
            else
                fail(eval, "attempt to negate a non-number");
        } else if (node->op == UO_LEN) {
            if (value.type == V_STRING && value.text)
                list_add(&result, number_value((double)strlen(value.text)));
            else if (value.type == V_TABLE)
                list_add(&result, number_value((double)value.table->count));
            else
                fail(eval, "attempt to get length of a value");
        } else {
            double number;
            if (value_number(value, &number))
                list_add(&result, number_value((double)~(int64_t)number));
            else
                fail(eval, "attempt to perform bitwise operation on a non-number");
        }
        break;
    default:
        fail(eval, "unsupported expression in key evaluator");
        break;
    }
    return result;
}

static Value eval_expr(Eval *eval, Node *node, Env *env)
{
    ValueList result = eval_multi(eval, node, env);
    Value value = result.count ? result.items[0] : nil_value();
    list_free(&result);
    return value;
}

static ValueList eval_expr_list(Eval *eval, Node **nodes, size_t count, Env *env)
{
    ValueList result;
    size_t i;
    list_init(&result);
    for (i = 0; i < count; i++) {
        if (i + 1 == count && (nodes[i]->type == N_CALL || nodes[i]->type == N_METHOD_CALL)) {
            ValueList last = eval_multi(eval, nodes[i], env);
            size_t j;
            for (j = 0; j < last.count; j++)
                list_add(&result, last.items[j]);
            list_free(&last);
        } else {
            list_add(&result, eval_expr(eval, nodes[i], env));
        }
        if (eval->failed)
            break;
    }
    return result;
}

static void assign_variable(Eval *eval, Node *variable, Value value, Env *env)
{
    if (variable->type == N_NAME) {
        env_assign(eval, env, variable->text, value);
    } else if (variable->type == N_ELEMENT || variable->type == N_MEMBER) {
        Value base = eval_expr(eval, variable->a, env);
        Value key = variable->type == N_ELEMENT ? eval_expr(eval, variable->b, env) : string_value(variable->b->text);
        if (base.type == V_TABLE)
            table_set(base.table, key, value);
        else
            fail(eval, "attempt to index a non-table value");
    } else {
        fail(eval, "invalid assignment target");
    }
}

static ValueList exec_statement(Eval *eval, Node *node, Env *env, int *kind)
{
    ValueList result;
    list_init(&result);
    *kind = 0;
    if (!node || eval->failed)
        return result;
    check_steps(eval);
    switch (node->type) {
    case N_BLOCK: {
        size_t i;
        for (i = 0; i < node->count; i++) {
            result = exec_statement(eval, node->items[i], env, kind);
            if (*kind)
                return result;
            list_free(&result);
            list_init(&result);
        }
        break;
    }
    case N_LOCAL: {
        ValueList values = eval_expr_list(eval, node->items2, node->count2, env);
        size_t i;
        for (i = 0; i < node->count; i++)
            env_define(env, node->items[i]->text, i < values.count ? values.items[i] : nil_value());
        list_free(&values);
        break;
    }
    case N_ASSIGN: {
        ValueList values = eval_expr_list(eval, node->items2, node->count2, env);
        size_t i;
        for (i = 0; i < node->count; i++)
            assign_variable(eval, node->items[i], i < values.count ? values.items[i] : nil_value(), env);
        list_free(&values);
        break;
    }
    case N_EXPR_STMT: {
        Value value = eval_expr(eval, node->a, env);
        (void)value;
        break;
    }
    case N_RETURN:
        *kind = 1;
        result = eval_expr_list(eval, node->items, node->count, env);
        break;
    case N_IF: {
        Node *selected = NULL;
        size_t i;
        if (truthy(eval_expr(eval, node->a->a, env)))
            selected = node->a;
        for (i = 0; i < node->count && !selected; i++)
            if (truthy(eval_expr(eval, node->items[i]->a, env)))
                selected = node->items[i];
        if (!selected && node->b) {
            Env *branch = env_new(eval, env);
            result = exec_block(eval, node->b, branch, kind);
        } else if (selected) {
            Env *branch = env_new(eval, env);
            result = exec_block(eval, selected->b, branch, kind);
        }
        break;
    }
    case N_WHILE: {
        int guard = 0;
        while (truthy(eval_expr(eval, node->a, env)) && !eval->failed) {
            Env *body = env_new(eval, env);
            result = exec_block(eval, node->b, body, kind);
            if (*kind == 1)
                return result;
            if (*kind == 2) {
                *kind = 0;
                list_free(&result);
                list_init(&result);
                break;
            }
            if (++guard > 1000000) {
                fail(eval, "loop limit exceeded");
                break;
            }
        }
        break;
    }
    case N_REPEAT: {
        Env *loop = env_new(eval, env);
        int guard = 0;
        do {
            result = exec_block(eval, node->a, loop, kind);
            if (*kind == 1)
                return result;
            if (*kind == 2) {
                *kind = 0;
                list_free(&result);
                list_init(&result);
            }
            if (!truthy(eval_expr(eval, node->b, loop)) || *kind == 2)
                continue;
            if (++guard > 1000000)
                fail(eval, "loop limit exceeded");
        } while (!truthy(eval_expr(eval, node->b, loop)) && !eval->failed);
        *kind = 0;
        break;
    }
    case N_NUM_FOR: {
        double initial = 0;
        double final = 0;
        double step = 1;
        double current;
        Env *loop = env_new(eval, env);
        int guard = 0;
        Value initial_value = eval_expr(eval, node->b, env);
        Value final_value = eval_expr(eval, node->c, env);
        Value step_value = node->d ? eval_expr(eval, node->d, env) : number_value(1);
        if (!value_number(initial_value, &initial) || !value_number(final_value, &final) || !value_number(step_value, &step)) {
            fail(eval, "numeric for bounds must be numbers");
            break;
        }
        current = initial;
        while ((step >= 0 ? current <= final : current >= final) && !eval->failed) {
            env_define(loop, node->a->text, number_value(current));
            result = exec_block(eval, node->e, loop, kind);
            if (*kind == 1)
                return result;
            if (*kind == 2) {
                *kind = 0;
                list_free(&result);
                list_init(&result);
                break;
            }
            current += step;
            if (++guard > 1000000) {
                fail(eval, "loop limit exceeded");
                break;
            }
        }
        break;
    }
    case N_DO: {
        Env *body = env_new(eval, env);
        result = exec_block(eval, node->a, body, kind);
        break;
    }
    case N_LOCAL_FUNC:
    case N_FUNCTION: {
        Value function = function_value(node, env);
        env_define(env, node->a->text, function);
        break;
    }
    case N_BREAK:
        *kind = 2;
        break;
    default:
        fail(eval, "unsupported statement in key evaluator");
        break;
    }
    return result;
}

static ValueList exec_block(Eval *eval, Node *block, Env *env, int *kind)
{
    if (!block) {
        *kind = 0;
        return (ValueList){0};
    }
    return exec_statement(eval, block, env, kind);
}

static void eval_free(Eval *eval)
{
    size_t i;
    size_t j;
    for (i = 0; i < eval->env_count; i++) {
        Env *env = eval->envs[i];
        for (j = 0; j < env->count; j++)
            free(env->bindings[j].name);
        free(env->bindings);
        free(env->varargs.items);
        free(env);
    }
    free(eval->envs);
}

int evaluate_key(Node *expression, int *result, char *error, size_t error_size)
{
    Eval eval;
    Env *global;
    ValueList values;
    double number;
    memset(&eval, 0, sizeof(eval));
    if (error_size)
        error[0] = 0;
    global = env_new(&eval, NULL);
    eval.global = global;
    values = eval_multi(&eval, expression, global);
    if (eval.failed || values.count == 0 || !value_number(values.items[0], &number)) {
        if (!eval.failed)
            fail(&eval, "key expression did not produce a number");
        snprintf(error, error_size, "%s", eval.error);
        list_free(&values);
        eval_free(&eval);
        return 0;
    }
    *result = (int)nearbyint(number);
    list_free(&values);
    eval_free(&eval);
    return 1;
}
