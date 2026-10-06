#include "json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p))
        p++;
    return p;
}

static Json *make_node(JsonType type)
{
    Json *node = calloc(1, sizeof(*node));
    if (node)
        node->type = type;
    return node;
}

static int append_child(Json *parent, Json *child)
{
    if (!parent->child) {
        parent->child = child;
        return 1;
    }
    Json *tail = parent->child;
    while (tail->next)
        tail = tail->next;
    tail->next = child;
    return 1;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int utf8_encode(unsigned int cp, char *dst)
{
    if (cp < 0x80) {
        dst[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        dst[0] = (char)(0xC0 | (cp >> 6));
        dst[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    dst[0] = (char)(0xE0 | (cp >> 12));
    dst[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    dst[2] = (char)(0x80 | (cp & 0x3F));
    return 3;
}

static char *parse_string(const char **cursor)
{
    const char *p = *cursor;
    if (*p != '"')
        return NULL;
    p++;

    size_t cap = 64;
    size_t len = 0;
    char *out = malloc(cap);
    if (!out)
        return NULL;

    while (*p && *p != '"') {
        unsigned char produced[4];
        int produced_len = 0;

        if (*p == '\\') {
            p++;
            switch (*p) {
            case '"':
            case '\\':
            case '/':
                produced[0] = (unsigned char)*p;
                produced_len = 1;
                p++;
                break;
            case 'b':
                produced[0] = '\b';
                produced_len = 1;
                p++;
                break;
            case 'f':
                produced[0] = '\f';
                produced_len = 1;
                p++;
                break;
            case 'n':
                produced[0] = '\n';
                produced_len = 1;
                p++;
                break;
            case 'r':
                produced[0] = '\r';
                produced_len = 1;
                p++;
                break;
            case 't':
                produced[0] = '\t';
                produced_len = 1;
                p++;
                break;
            case 'u': {
                unsigned int cp = 0;
                int i;
                p++;
                for (i = 0; i < 4; i++) {
                    int h = hex_value(p[i]);
                    if (h < 0) {
                        free(out);
                        return NULL;
                    }
                    cp = (cp << 4) | (unsigned int)h;
                }
                p += 4;
                produced_len = utf8_encode(cp, (char *)produced);
                break;
            }
            default:
                free(out);
                return NULL;
            }
        } else {
            produced[0] = (unsigned char)*p++;
            produced_len = 1;
        }

        if (len + (size_t)produced_len + 1 > cap) {
            cap = (cap + (size_t)produced_len) * 2;
            char *grown = realloc(out, cap);
            if (!grown) {
                free(out);
                return NULL;
            }
            out = grown;
        }
        memcpy(out + len, produced, (size_t)produced_len);
        len += (size_t)produced_len;
    }

    if (*p != '"') {
        free(out);
        return NULL;
    }
    out[len] = '\0';
    *cursor = p + 1;
    return out;
}

static Json *parse_value(const char **cursor);

static Json *parse_object(const char **cursor)
{
    const char *p = *cursor;
    if (*p != '{')
        return NULL;
    p++;
    Json *object = make_node(JSON_OBJECT);
    if (!object)
        return NULL;

    p = skip_ws(p);
    if (*p == '}') {
        *cursor = p + 1;
        return object;
    }

    while (*p) {
        p = skip_ws(p);
        char *key = parse_string(&p);
        if (!key) {
            json_free(object);
            return NULL;
        }
        p = skip_ws(p);
        if (*p != ':') {
            free(key);
            json_free(object);
            return NULL;
        }
        p++;
        Json *child = parse_value(&p);
        if (!child) {
            free(key);
            json_free(object);
            return NULL;
        }
        child->key = key;
        append_child(object, child);
        p = skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == '}') {
            *cursor = p + 1;
            return object;
        }
        json_free(object);
        return NULL;
    }

    json_free(object);
    return NULL;
}

static Json *parse_array(const char **cursor)
{
    const char *p = *cursor;
    if (*p != '[')
        return NULL;
    p++;
    Json *array = make_node(JSON_ARRAY);
    if (!array)
        return NULL;

    p = skip_ws(p);
    if (*p == ']') {
        *cursor = p + 1;
        return array;
    }

    while (*p) {
        Json *child = parse_value(&p);
        if (!child) {
            json_free(array);
            return NULL;
        }
        append_child(array, child);
        p = skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == ']') {
            *cursor = p + 1;
            return array;
        }
        json_free(array);
        return NULL;
    }

    json_free(array);
    return NULL;
}

static Json *parse_value(const char **cursor)
{
    const char *p = skip_ws(*cursor);
    *cursor = p;
    if (*p == '{')
        return parse_object(cursor);
    if (*p == '[')
        return parse_array(cursor);
    if (*p == '"') {
        char *str = parse_string(&p);
        if (!str)
            return NULL;
        Json *node = make_node(JSON_STRING);
        if (!node) {
            free(str);
            return NULL;
        }
        node->str = str;
        *cursor = p;
        return node;
    }
    if (!strncmp(p, "true", 4)) {
        Json *node = make_node(JSON_BOOL);
        if (!node)
            return NULL;
        node->boolean = 1;
        *cursor = p + 4;
        return node;
    }
    if (!strncmp(p, "false", 5)) {
        Json *node = make_node(JSON_BOOL);
        if (!node)
            return NULL;
        *cursor = p + 5;
        return node;
    }
    if (!strncmp(p, "null", 4)) {
        Json *node = make_node(JSON_NULL);
        if (!node)
            return NULL;
        *cursor = p + 4;
        return node;
    }
    if (*p == '-' || isdigit((unsigned char)*p)) {
        char *end = NULL;
        double num = strtod(p, &end);
        if (end == p)
            return NULL;
        Json *node = make_node(JSON_NUMBER);
        if (!node)
            return NULL;
        node->num = num;
        *cursor = end;
        return node;
    }
    return NULL;
}

Json *json_parse(const char *text)
{
    if (!text)
        return NULL;
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        text += 3;
    const char *cursor = text;
    Json *value = parse_value(&cursor);
    if (!value)
        return NULL;
    cursor = skip_ws(cursor);
    if (*cursor) {
        json_free(value);
        return NULL;
    }
    return value;
}

void json_free(Json *value)
{
    while (value) {
        Json *next = value->next;
        json_free(value->child);
        free(value->key);
        free(value->str);
        free(value);
        value = next;
    }
}

const Json *json_object_get(const Json *object, const char *key)
{
    const Json *child;
    if (!object || object->type != JSON_OBJECT || !key)
        return NULL;
    for (child = object->child; child; child = child->next) {
        if (child->key && strcmp(child->key, key) == 0)
            return child;
    }
    return NULL;
}

const char *json_as_string(const Json *value)
{
    if (!value || value->type != JSON_STRING)
        return NULL;
    return value->str;
}

int json_as_int(const Json *value, int fallback)
{
    if (!value)
        return fallback;
    if (value->type == JSON_NUMBER)
        return (int)value->num;
    if (value->type == JSON_STRING && value->str)
        return atoi(value->str);
    return fallback;
}

int json_as_bool(const Json *value, int fallback)
{
    if (!value)
        return fallback;
    if (value->type == JSON_BOOL)
        return value->boolean;
    return fallback;
}

int json_escape(char *dst, size_t dst_len, const char *src)
{
    size_t i = 0;
    if (!dst || dst_len == 0)
        return -1;
    if (!src)
        src = "";
    while (*src) {
        const char *esc = NULL;
        char tmp[8];
        unsigned char c = (unsigned char)*src++;
        if (c == '"' || c == '\\') {
            tmp[0] = '\\';
            tmp[1] = (char)c;
            tmp[2] = '\0';
            esc = tmp;
        } else if (c == '\n') {
            esc = "\\n";
        } else if (c == '\r') {
            esc = "\\r";
        } else if (c == '\t') {
            esc = "\\t";
        } else if (c < 0x20) {
            snprintf(tmp, sizeof(tmp), "\\u%04x", c);
            esc = tmp;
        }
        if (esc) {
            size_t n = strlen(esc);
            if (i + n >= dst_len)
                return -1;
            memcpy(dst + i, esc, n);
            i += n;
        } else {
            if (i + 1 >= dst_len)
                return -1;
            dst[i++] = (char)c;
        }
    }
    dst[i] = '\0';
    return 0;
}
