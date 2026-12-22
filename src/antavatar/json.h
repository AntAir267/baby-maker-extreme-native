/* antavatar: a small JSON reader for glTF headers (no dependencies). */
#ifndef ANTAVATAR_JSON_H
#define ANTAVATAR_JSON_H

#include <stddef.h>

typedef enum { JS_NULL, JS_BOOL, JS_NUMBER, JS_STRING, JS_ARRAY, JS_OBJECT } js_type;

typedef struct js_value js_value;
struct js_value {
  js_type type;
  double number;     /* JS_NUMBER, JS_BOOL (0/1) */
  const char* str;   /* JS_STRING (NUL-terminated, escapes decoded); object keys too */
  js_value* items;   /* JS_ARRAY / JS_OBJECT children */
  const char** keys; /* JS_OBJECT keys, parallel to items */
  size_t count;
};

/* Parses text; the result and every string live in one block freed by js_free. */
js_value* js_parse(const char* text, size_t length);
void js_free(js_value* root);

const js_value* js_get(const js_value* object, const char* key); /* NULL when missing */
const js_value* js_at(const js_value* array, size_t index);      /* NULL when out of range */
double js_num(const js_value* v, double fallback);
const char* js_str(const js_value* v, const char* fallback);

#endif
