#include "json.h"
#include "common.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *p;
} JsonParser;

static void skip_ws(JsonParser *jp) {
    while (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\r' || *jp->p == '\n') {
        jp->p++;
    }
}

static char *dup_range(const char *start, size_t len) {
    char *s = (char *)malloc(len + 1);
    if (!s) return NULL;
    memcpy(s, start, len);
    s[len] = '\0';
    return s;
}

static JsonValue *parse_value(JsonParser *jp);

static char *parse_raw_string(JsonParser *jp) {
    if (*jp->p != '"') return NULL;
    jp->p++;
    StrBuf sb;
    sb_init(&sb);
    while (*jp->p && *jp->p != '"') {
        char c = *jp->p++;
        if (c == '\\') {
            char esc = *jp->p++;
            if (!esc) {
                sb_free(&sb);
                return NULL;
            }
            switch (esc) {
                case '"':  sb_append_n(&sb, "\"", 1); break;
                case '\\': sb_append_n(&sb, "\\", 1); break;
                case '/':  sb_append_n(&sb, "/", 1); break;
                case 'b':  sb_append_n(&sb, "\b", 1); break;
                case 'f':  sb_append_n(&sb, "\f", 1); break;
                case 'n':  sb_append_n(&sb, "\n", 1); break;
                case 'r':  sb_append_n(&sb, "\r", 1); break;
                case 't':  sb_append_n(&sb, "\t", 1); break;
                case 'u': {
                    unsigned int code = 0;
                    for (int i = 0; i < 4; ++i) {
                        char h = jp->p[i];
                        if (!isxdigit((unsigned char)h)) {
                            sb_free(&sb);
                            return NULL;
                        }
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= (unsigned int)(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= (unsigned int)(h - 'a' + 10);
                        else code |= (unsigned int)(h - 'A' + 10);
                    }
                    jp->p += 4;
                    char ch = (code < 128) ? (char)code : '?';
                    sb_append_n(&sb, &ch, 1);
                    break;
                }
                default:
                    sb_free(&sb);
                    return NULL;
            }
        } else {
            sb_append_n(&sb, &c, 1);
        }
    }
    if (*jp->p != '"') {
        sb_free(&sb);
        return NULL;
    }
    jp->p++;
    return sb.data;
}

static JsonValue *parse_array(JsonParser *jp) {
    jp->p++; /* skip '[' */
    JsonValue *val = (JsonValue *)calloc(1, sizeof(JsonValue));
    if (!val) return NULL;
    val->type = JSON_ARRAY;

    skip_ws(jp);
    if (*jp->p == ']') {
        jp->p++;
        return val;
    }

    size_t cap = 4;
    val->u.array.items = (JsonValue **)malloc(cap * sizeof(JsonValue *));
    if (!val->u.array.items) {
        free(val);
        return NULL;
    }

    while (1) {
        skip_ws(jp);
        JsonValue *item = parse_value(jp);
        if (!item) {
            json_free(val);
            return NULL;
        }
        if (val->u.array.count == cap) {
            cap *= 2;
            JsonValue **tmp = (JsonValue **)realloc(val->u.array.items, cap * sizeof(JsonValue *));
            if (!tmp) {
                json_free(item);
                json_free(val);
                return NULL;
            }
            val->u.array.items = tmp;
        }
        val->u.array.items[val->u.array.count++] = item;

        skip_ws(jp);
        if (*jp->p == ',') {
            jp->p++;
        } else if (*jp->p == ']') {
            jp->p++;
            return val;
        } else {
            json_free(val);
            return NULL;
        }
    }
}

static JsonValue *parse_object(JsonParser *jp) {
    jp->p++; /* skip '{' */
    JsonValue *val = (JsonValue *)calloc(1, sizeof(JsonValue));
    if (!val) return NULL;
    val->type = JSON_OBJECT;

    skip_ws(jp);
    if (*jp->p == '}') {
        jp->p++;
        return val;
    }

    size_t cap = 8;
    val->u.object.pairs = (JsonPair *)malloc(cap * sizeof(JsonPair));
    if (!val->u.object.pairs) {
        free(val);
        return NULL;
    }

    while (1) {
        skip_ws(jp);
        char *key = parse_raw_string(jp);
        if (!key) {
            json_free(val);
            return NULL;
        }
        skip_ws(jp);
        if (*jp->p != ':') {
            free(key);
            json_free(val);
            return NULL;
        }
        jp->p++;
        skip_ws(jp);
        JsonValue *item = parse_value(jp);
        if (!item) {
            free(key);
            json_free(val);
            return NULL;
        }
        if (val->u.object.count == cap) {
            cap *= 2;
            JsonPair *tmp = (JsonPair *)realloc(val->u.object.pairs, cap * sizeof(JsonPair));
            if (!tmp) {
                free(key);
                json_free(item);
                json_free(val);
                return NULL;
            }
            val->u.object.pairs = tmp;
        }
        val->u.object.pairs[val->u.object.count].key = key;
        val->u.object.pairs[val->u.object.count].value = item;
        val->u.object.count++;

        skip_ws(jp);
        if (*jp->p == ',') {
            jp->p++;
        } else if (*jp->p == '}') {
            jp->p++;
            return val;
        } else {
            json_free(val);
            return NULL;
        }
    }
}

static JsonValue *parse_value(JsonParser *jp) {
    skip_ws(jp);
    char c = *jp->p;
    if (c == '\0') return NULL;
    if (c == '{') return parse_object(jp);
    if (c == '[') return parse_array(jp);
    if (c == '"') {
        char *s = parse_raw_string(jp);
        if (!s) return NULL;
        JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
        if (!v) { free(s); return NULL; }
        v->type = JSON_STRING;
        v->u.str_val = s;
        return v;
    }
    if (strncmp(jp->p, "true", 4) == 0) {
        jp->p += 4;
        JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
        if (v) { v->type = JSON_BOOL; v->u.bool_val = 1; }
        return v;
    }
    if (strncmp(jp->p, "false", 5) == 0) {
        jp->p += 5;
        JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
        if (v) { v->type = JSON_BOOL; v->u.bool_val = 0; }
        return v;
    }
    if (strncmp(jp->p, "null", 4) == 0) {
        jp->p += 4;
        JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
        if (v) { v->type = JSON_NULL; }
        return v;
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        char *end = NULL;
        double num = strtod(jp->p, &end);
        if (end == jp->p) return NULL;
        jp->p = end;
        JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
        if (v) { v->type = JSON_NUMBER; v->u.num_val = num; }
        return v;
    }
    (void)dup_range;
    return NULL;
}

JsonValue *json_parse(const char *text) {
    if (!text) return NULL;
    JsonParser jp;
    jp.p = text;
    JsonValue *root = parse_value(&jp);
    if (!root) return NULL;
    skip_ws(&jp);
    if (*jp.p != '\0') {
        json_free(root);
        return NULL;
    }
    return root;
}

void json_free(JsonValue *v) {
    if (!v) return;
    switch (v->type) {
        case JSON_STRING:
            free(v->u.str_val);
            break;
        case JSON_ARRAY:
            for (size_t i = 0; i < v->u.array.count; ++i) {
                json_free(v->u.array.items[i]);
            }
            free(v->u.array.items);
            break;
        case JSON_OBJECT:
            for (size_t i = 0; i < v->u.object.count; ++i) {
                free(v->u.object.pairs[i].key);
                json_free(v->u.object.pairs[i].value);
            }
            free(v->u.object.pairs);
            break;
        default:
            break;
    }
    free(v);
}

const JsonValue *json_obj_get(const JsonValue *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->u.object.count; ++i) {
        if (strcmp(obj->u.object.pairs[i].key, key) == 0) {
            return obj->u.object.pairs[i].value;
        }
    }
    return NULL;
}

const char *json_obj_str(const JsonValue *obj, const char *key, const char *fallback) {
    const JsonValue *v = json_obj_get(obj, key);
    if (v && v->type == JSON_STRING && v->u.str_val) {
        return v->u.str_val;
    }
    return fallback;
}

double json_obj_num(const JsonValue *obj, const char *key, double fallback, int *found) {
    const JsonValue *v = json_obj_get(obj, key);
    if (v && v->type == JSON_NUMBER) {
        if (found) *found = 1;
        return v->u.num_val;
    }
    if (found) *found = 0;
    return fallback;
}

int json_obj_int(const JsonValue *obj, const char *key, int fallback, int *found) {
    int ok = 0;
    double n = json_obj_num(obj, key, (double)fallback, &ok);
    if (found) *found = ok;
    return ok ? (int)n : fallback;
}
