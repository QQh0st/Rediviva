#ifndef ONION_JSON_H
#define ONION_JSON_H

#include <stddef.h>

typedef enum JsonType {
    JSON_NULL = 0,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_OBJECT,
    JSON_ARRAY
} JsonType;

typedef struct Json {
    JsonType type;
    char *key;
    char *str;
    double num;
    int boolean;
    struct Json *child;
    struct Json *next;
} Json;

Json *json_parse(const char *text);
void json_free(Json *value);
const Json *json_object_get(const Json *object, const char *key);
const char *json_as_string(const Json *value);
int json_as_int(const Json *value, int fallback);
int json_as_bool(const Json *value, int fallback);

/* Escape src into a JSON string body (no surrounding quotes). */
int json_escape(char *dst, size_t dst_len, const char *src);

#endif
