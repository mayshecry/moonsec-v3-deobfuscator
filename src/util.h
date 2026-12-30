#ifndef MOONSEC_UTIL_H
#define MOONSEC_UTIL_H

#include <stddef.h>
#include <stdio.h>

void *xmalloc(size_t size);
void *xrealloc(void *old, size_t size);
char *xstrdup(const char *value);
char *xstrndup(const char *value, size_t length);

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} Buffer;

void buffer_init(Buffer *buffer);
void buffer_reserve(Buffer *buffer, size_t extra);
void buffer_put(Buffer *buffer, const char *text, size_t length);
void buffer_puts(Buffer *buffer, const char *text);
void buffer_printf(Buffer *buffer, const char *format, ...);
char *buffer_take(Buffer *buffer);
void buffer_free(Buffer *buffer);

typedef struct {
    char **keys;
    char **values;
    size_t count;
    size_t capacity;
} StringMap;

void string_map_init(StringMap *map);
void string_map_set(StringMap *map, const char *key, const char *value);
const char *string_map_get(const StringMap *map, const char *key);
int string_map_has(const StringMap *map, const char *key);
void string_map_free(StringMap *map);

unsigned char *read_file(const char *path, size_t *length);
int write_file(const char *path, const void *data, size_t length);

#endif
