#include "decode.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char *decode_string(const char *data, int key, size_t *output_length)
{
    size_t length = strlen(data);
    size_t i;
    size_t output_capacity = length > 16 ? (length - 16) / 2 + 1 : 1;
    unsigned char *output = xmalloc(output_capacity);
    int alphabet[256];
    int rolling = key;
    size_t count = 0;
    for (i = 0; i < 256; i++)
        alphabet[i] = 0;
    for (i = 0; i < 16 && i < length; i++)
        alphabet[(unsigned char)data[i]] = (int)i;
    for (i = 16; i < length; i += 2) {
        int first = alphabet[(unsigned char)data[i]];
        int second = i + 1 < length ? alphabet[(unsigned char)data[i + 1]] : 0;
        int value = (first * 16 + second + rolling) & 255;
        output[count++] = (unsigned char)value;
        rolling += key;
    }
    *output_length = count;
    return output;
}

unsigned char *decode_escape(const char *data, size_t *output_length)
{
    size_t length = strlen(data);
    size_t at = 0;
    size_t count = 0;
    unsigned char *output = xmalloc(length + 1);
    while (at < length) {
        char *end = NULL;
        long value;
        if (data[at] != '\\') {
            at++;
            continue;
        }
        at++;
        if (at >= length)
            break;
        value = strtol(data + at, &end, 10);
        if (end == data + at) {
            at++;
            continue;
        }
        output[count++] = (unsigned char)value;
        at = (size_t)(end - data);
    }
    *output_length = count;
    return output;
}

char *decode_constant(int key, const unsigned char *bytes, size_t length, size_t *output_length)
{
    size_t i;
    size_t start = 0;
    char *output;
    if (length > 1 && bytes[0] > 0x7f)
        start = 1;
    output = xmalloc(length - start + 1);
    for (i = start; i < length; i++) {
        int value = bytes[i];
        if (start)
            value = (value + key) & 255;
        output[i - start] = (char)value;
    }
    output[length - start] = 0;
    *output_length = length - start;
    return output;
}

static int read_byte(const unsigned char *data, size_t length, size_t *at, unsigned char *value)
{
    if (*at >= length)
        return 0;
    *value = data[(*at)++];
    return 1;
}

static int read_bytes(const unsigned char *data, size_t length, size_t *at, size_t count, const unsigned char **value)
{
    if (count > length - *at)
        return 0;
    *value = data + *at;
    *at += count;
    return 1;
}

static void add_constant(ConstantMap *map, const unsigned char *key, size_t key_length, char **values, size_t value_count)
{
    DecodedConstant *item;
    size_t i;
    if (map->count == map->capacity) {
        map->capacity = map->capacity ? map->capacity * 2 : 8;
        map->items = xrealloc(map->items, map->capacity * sizeof(*map->items));
    }
    item = &map->items[map->count++];
    item->key = xstrndup((const char *)key, key_length);
    item->values = xmalloc((value_count ? value_count : 1) * sizeof(*item->values));
    item->value_count = value_count;
    for (i = 0; i < value_count; i++)
        item->values[i] = xstrdup(values[i]);
}

int decode_constants(const unsigned char *data, size_t length, ConstantMap *map, char *error, size_t error_size)
{
    size_t at = 0;
    memset(map, 0, sizeof(*map));
    for (;;) {
        unsigned char control;
        unsigned char size;
        const unsigned char *first;
        const unsigned char *second = NULL;
        const unsigned char *key;
        unsigned char second_size;
        char *first_string;
        char *second_string = NULL;
        char *values[2];
        size_t value_count = 0;
        if (!read_byte(data, length, &at, &control)) {
            snprintf(error, error_size, "truncated constant stream");
            return 0;
        }
        if (control == 5)
            break;
        if (control == 1)
            control++;
        if (!read_byte(data, length, &at, &size) || !read_bytes(data, length, &at, size, &first)) {
            snprintf(error, error_size, "truncated constant name");
            return 0;
        }
        first_string = xstrndup((const char *)first, size);
        if (control == 0) {
            if (!read_byte(data, length, &at, &second_size) || !read_bytes(data, length, &at, second_size, &second)) {
                free(first_string);
                snprintf(error, error_size, "truncated constant value");
                return 0;
            }
            second_string = xstrndup((const char *)second, second_size);
            values[0] = first_string;
            values[1] = second_string;
            value_count = 2;
        } else if (control == 2 || control == 4 || control == 6) {
            values[0] = first_string;
            value_count = 1;
        } else {
            free(first_string);
            if (!read_bytes(data, length, &at, 8, &key)) {
                snprintf(error, error_size, "truncated constant key");
                return 0;
            }
            continue;
        }
        if (!read_bytes(data, length, &at, 8, &key)) {
            free(first_string);
            free(second_string);
            snprintf(error, error_size, "truncated constant key");
            return 0;
        }
        add_constant(map, key, 8, values, value_count);
        free(first_string);
        free(second_string);
    }
    return 1;
}

const DecodedConstant *constant_map_get(const ConstantMap *map, const char *key)
{
    size_t i;
    for (i = 0; i < map->count; i++)
        if (strcmp(map->items[i].key, key) == 0)
            return &map->items[i];
    return NULL;
}

void constant_map_merge(ConstantMap *destination, ConstantMap *source)
{
    size_t i;
    for (i = 0; i < source->count; i++) {
        DecodedConstant *item = &source->items[i];
        DecodedConstant *existing = NULL;
        size_t j;
        for (j = 0; j < destination->count; j++)
            if (strcmp(destination->items[j].key, item->key) == 0) {
                existing = &destination->items[j];
                break;
            }
        if (existing) {
            size_t k;
            for (k = 0; k < existing->value_count; k++)
                free(existing->values[k]);
            free(existing->values);
            existing->values = item->values;
            existing->value_count = item->value_count;
            item->values = NULL;
            item->value_count = 0;
        } else {
            if (destination->count == destination->capacity) {
                destination->capacity = destination->capacity ? destination->capacity * 2 : 8;
                destination->items = xrealloc(destination->items, destination->capacity * sizeof(*destination->items));
            }
            destination->items[destination->count++] = *item;
            item->key = NULL;
            item->values = NULL;
            item->value_count = 0;
        }
    }
}

void constant_map_free(ConstantMap *map)
{
    size_t i;
    size_t j;
    for (i = 0; i < map->count; i++) {
        free(map->items[i].key);
        for (j = 0; j < map->items[i].value_count; j++)
            free(map->items[i].values[j]);
        free(map->items[i].values);
    }
    free(map->items);
    memset(map, 0, sizeof(*map));
}
