#ifndef SOS_JSON_H
#define SOS_JSON_H

#include <stddef.h>

typedef enum {
    JSON_NULL = 0,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} JsonType;

typedef struct JsonValue JsonValue;

typedef struct {
    char *key;
    JsonValue *value;
} JsonPair;

struct JsonValue {
    JsonType type;
    union {
        int bool_val;
        double num_val;
        char *str_val;
        struct {
            JsonValue **items;
            size_t count;
        } array;
        struct {
            JsonPair *pairs;
            size_t count;
        } object;
    } u;
};

JsonValue *json_parse(const char *text);
void json_free(JsonValue *v);

const JsonValue *json_obj_get(const JsonValue *obj, const char *key);
const char *json_obj_str(const JsonValue *obj, const char *key, const char *fallback);
double json_obj_num(const JsonValue *obj, const char *key, double fallback, int *found);
int json_obj_int(const JsonValue *obj, const char *key, int fallback, int *found);

#endif
