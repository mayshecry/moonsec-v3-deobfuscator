#ifndef MOONSEC_DECODE_H
#define MOONSEC_DECODE_H

#include <stddef.h>

typedef struct {
    char *key;
    char **values;
    size_t value_count;
} DecodedConstant;

typedef struct {
    DecodedConstant *items;
    size_t count;
    size_t capacity;
} ConstantMap;

unsigned char *decode_string(const char *data, int key, size_t *output_length);
unsigned char *decode_escape(const char *data, size_t *output_length);
char *decode_constant(int key, const unsigned char *bytes, size_t length, size_t *output_length);
int decode_constants(const unsigned char *data, size_t length, ConstantMap *map, char *error, size_t error_size);
const DecodedConstant *constant_map_get(const ConstantMap *map, const char *key);
void constant_map_merge(ConstantMap *destination, ConstantMap *source);
void constant_map_free(ConstantMap *map);

#endif
