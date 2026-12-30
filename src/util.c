#include "util.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

void *xmalloc(size_t size)
{
    void *p = malloc(size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

void *xrealloc(void *old, size_t size)
{
    void *p = realloc(old, size ? size : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

char *xstrdup(const char *value)
{
    return xstrndup(value, strlen(value));
}

char *xstrndup(const char *value, size_t length)
{
    char *p = xmalloc(length + 1);
    memcpy(p, value, length);
    p[length] = 0;
    return p;
}

void buffer_init(Buffer *buffer)
{
    memset(buffer, 0, sizeof(*buffer));
}

void buffer_reserve(Buffer *buffer, size_t extra)
{
    size_t needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity)
        return;
    if (!buffer->capacity)
        buffer->capacity = 256;
    while (buffer->capacity < needed)
        buffer->capacity *= 2;
    buffer->data = xrealloc(buffer->data, buffer->capacity);
}

void buffer_put(Buffer *buffer, const char *text, size_t length)
{
    buffer_reserve(buffer, length);
    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = 0;
}

void buffer_puts(Buffer *buffer, const char *text)
{
    buffer_put(buffer, text, strlen(text));
}

void buffer_printf(Buffer *buffer, const char *format, ...)
{
    va_list args;
    va_list copy;
    int needed;
    va_start(args, format);
    va_copy(copy, args);
    needed = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    if (needed > 0) {
        buffer_reserve(buffer, (size_t)needed);
        vsnprintf(buffer->data + buffer->length, buffer->capacity - buffer->length, format, args);
        buffer->length += (size_t)needed;
    }
    va_end(args);
}

char *buffer_take(Buffer *buffer)
{
    char *data;
    if (!buffer->data)
        return xstrdup("");
    data = buffer->data;
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
    return data;
}

void buffer_free(Buffer *buffer)
{
    free(buffer->data);
    memset(buffer, 0, sizeof(*buffer));
}

void string_map_init(StringMap *map)
{
    memset(map, 0, sizeof(*map));
}

static long string_map_index(const StringMap *map, const char *key)
{
    size_t i;
    for (i = 0; i < map->count; i++)
        if (strcmp(map->keys[i], key) == 0)
            return (long)i;
    return -1;
}

void string_map_set(StringMap *map, const char *key, const char *value)
{
    long index = string_map_index(map, key);
    if (index >= 0) {
        free(map->values[index]);
        map->values[index] = xstrdup(value);
        return;
    }
    if (map->count == map->capacity) {
        map->capacity = map->capacity ? map->capacity * 2 : 8;
        map->keys = xrealloc(map->keys, map->capacity * sizeof(*map->keys));
        map->values = xrealloc(map->values, map->capacity * sizeof(*map->values));
    }
    map->keys[map->count] = xstrdup(key);
    map->values[map->count] = xstrdup(value);
    map->count++;
}

const char *string_map_get(const StringMap *map, const char *key)
{
    long index = string_map_index(map, key);
    return index >= 0 ? map->values[index] : NULL;
}

int string_map_has(const StringMap *map, const char *key)
{
    return string_map_index(map, key) >= 0;
}

void string_map_free(StringMap *map)
{
    size_t i;
    for (i = 0; i < map->count; i++) {
        free(map->keys[i]);
        free(map->values[i]);
    }
    free(map->keys);
    free(map->values);
    memset(map, 0, sizeof(*map));
}

unsigned char *read_file(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long size;
    if (!file)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    size = ftell(file);
    if (size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = xmalloc((size_t)size + 1);
    if (size && fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    data[size] = 0;
    *length = (size_t)size;
    return data;
}

int write_file(const char *path, const void *data, size_t length)
{
    FILE *file = fopen(path, "wb");
    int ok;
    if (!file)
        return 0;
    ok = !length || fwrite(data, 1, length, file) == length;
    if (fclose(file) != 0)
        ok = 0;
    return ok;
}
