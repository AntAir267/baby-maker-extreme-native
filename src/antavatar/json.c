/* antavatar: a small JSON reader for glTF headers. Arena allocated; ASCII-safe \u decoding. */
#include "json.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  const char* p;
  const char* end;
  char* arena;
  size_t used, size;
  int failed;
} parser;

typedef struct block {
  struct block* next;
} block;

/* Every allocation is a separately malloc'ed block chained for js_free. */
typedef struct {
  js_value root;
  block* blocks;
} js_doc;

static js_doc* g_doc; /* single-threaded use within js_parse */

static void* alloc(size_t n) {
  block* b = malloc(sizeof(block) + n);
  if (!b) return NULL;
  b->next = g_doc->blocks;
  g_doc->blocks = b;
  return (char*)(b + 1);
}

static void skip_ws(parser* ps) {
  while (ps->p < ps->end && (*ps->p == ' ' || *ps->p == '\n' || *ps->p == '\r' || *ps->p == '\t'))
    ++ps->p;
}

static int parse_value(parser* ps, js_value* out);

static char* parse_string_raw(parser* ps) {
  if (ps->p >= ps->end || *ps->p != '"') {
    ps->failed = 1;
    return NULL;
  }
  ++ps->p;
  const char* start = ps->p;
  size_t cap = 0;
  while (ps->p < ps->end && *ps->p != '"') {
    if (*ps->p == '\\') ++ps->p;
    ++ps->p;
    ++cap;
  }
  if (ps->p >= ps->end) {
    ps->failed = 1;
    return NULL;
  }
  char* s = alloc(cap * 3 + 1);
  if (!s) {
    ps->failed = 1;
    return NULL;
  }
  size_t n = 0;
  for (const char* q = start; q < ps->p; ++q) {
    if (*q != '\\') {
      s[n++] = *q;
      continue;
    }
    ++q;
    switch (*q) {
      case 'n': s[n++] = '\n'; break;
      case 't': s[n++] = '\t'; break;
      case 'r': s[n++] = '\r'; break;
      case 'b': s[n++] = '\b'; break;
      case 'f': s[n++] = '\f'; break;
      case 'u': {
        unsigned code = 0;
        for (int k = 0; k < 4 && q + 1 < ps->p; ++k) {
          char c = *++q;
          code = code * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
        }
        if (code < 0x80) {
          s[n++] = (char)code;
        } else if (code < 0x800) {
          s[n++] = (char)(0xC0 | (code >> 6));
          s[n++] = (char)(0x80 | (code & 0x3F));
        } else {
          s[n++] = (char)(0xE0 | (code >> 12));
          s[n++] = (char)(0x80 | ((code >> 6) & 0x3F));
          s[n++] = (char)(0x80 | (code & 0x3F));
        }
        break;
      }
      default: s[n++] = *q; break;
    }
  }
  s[n] = '\0';
  ++ps->p;
  return s;
}

/* Collects children in a growable temporary array, then copies into the arena. */
static int parse_container(parser* ps, js_value* out, int object) {
  ++ps->p;
  size_t cap = 8, n = 0;
  js_value* tmp = malloc(sizeof(js_value) * cap);
  const char** ktmp = object ? malloc(sizeof(char*) * cap) : NULL;
  if (!tmp || (object && !ktmp)) {
    free(tmp);
    free(ktmp);
    return 0;
  }
  skip_ws(ps);
  if (ps->p < ps->end && *ps->p == (object ? '}' : ']')) {
    ++ps->p;
  } else {
    for (;;) {
      if (n == cap) {
        cap *= 2;
        js_value* t2 = realloc(tmp, sizeof(js_value) * cap);
        if (!t2) break;
        tmp = t2;
        if (object) {
          const char** k2 = realloc(ktmp, sizeof(char*) * cap);
          if (!k2) break;
          ktmp = k2;
        }
      }
      skip_ws(ps);
      if (object) {
        ktmp[n] = parse_string_raw(ps);
        skip_ws(ps);
        if (ps->failed || ps->p >= ps->end || *ps->p != ':') {
          ps->failed = 1;
          break;
        }
        ++ps->p;
      }
      if (!parse_value(ps, &tmp[n])) break;
      ++n;
      skip_ws(ps);
      if (ps->p < ps->end && *ps->p == ',') {
        ++ps->p;
        continue;
      }
      if (ps->p < ps->end && *ps->p == (object ? '}' : ']')) {
        ++ps->p;
        break;
      }
      ps->failed = 1;
      break;
    }
  }
  out->type = object ? JS_OBJECT : JS_ARRAY;
  out->count = n;
  out->items = n ? alloc(sizeof(js_value) * n) : NULL;
  if (n && out->items) memcpy(out->items, tmp, sizeof(js_value) * n);
  if (object) {
    out->keys = n ? alloc(sizeof(char*) * n) : NULL;
    if (n && out->keys) memcpy((void*)out->keys, ktmp, sizeof(char*) * n);
  }
  free(tmp);
  free(ktmp);
  return !ps->failed;
}

static int parse_value(parser* ps, js_value* out) {
  memset(out, 0, sizeof(*out));
  skip_ws(ps);
  if (ps->p >= ps->end) return ps->failed = 1, 0;
  char c = *ps->p;
  if (c == '{') return parse_container(ps, out, 1);
  if (c == '[') return parse_container(ps, out, 0);
  if (c == '"') {
    out->type = JS_STRING;
    out->str = parse_string_raw(ps);
    return !ps->failed;
  }
  if (c == 't' && ps->end - ps->p >= 4 && !strncmp(ps->p, "true", 4)) {
    out->type = JS_BOOL, out->number = 1, ps->p += 4;
    return 1;
  }
  if (c == 'f' && ps->end - ps->p >= 5 && !strncmp(ps->p, "false", 5)) {
    out->type = JS_BOOL, ps->p += 5;
    return 1;
  }
  if (c == 'n' && ps->end - ps->p >= 4 && !strncmp(ps->p, "null", 4)) {
    out->type = JS_NULL, ps->p += 4;
    return 1;
  }
  char buf[64];
  size_t n = 0;
  while (ps->p < ps->end && n < sizeof(buf) - 1 &&
         (strchr("+-.eE", *ps->p) || (*ps->p >= '0' && *ps->p <= '9')))
    buf[n++] = *ps->p++;
  if (!n) return ps->failed = 1, 0;
  buf[n] = '\0';
  out->type = JS_NUMBER;
  out->number = strtod(buf, NULL);
  return 1;
}

js_value* js_parse(const char* text, size_t length) {
  js_doc* doc = calloc(1, sizeof(js_doc));
  if (!doc) return NULL;
  g_doc = doc;
  parser ps = {text, text + length, NULL, 0, 0, 0};
  if (!parse_value(&ps, &doc->root) || ps.failed) {
    js_free(&doc->root);
    g_doc = NULL;
    return NULL;
  }
  g_doc = NULL;
  return &doc->root; /* root is the first member, so the doc's address */
}

void js_free(js_value* root) {
  if (!root) return;
  js_doc* doc = (js_doc*)root;
  block* b = doc->blocks;
  while (b) {
    block* next = b->next;
    free(b);
    b = next;
  }
  free(doc);
}

const js_value* js_get(const js_value* o, const char* key) {
  if (!o || o->type != JS_OBJECT) return NULL;
  for (size_t i = 0; i < o->count; ++i)
    if (o->keys[i] && !strcmp(o->keys[i], key)) return &o->items[i];
  return NULL;
}

const js_value* js_at(const js_value* a, size_t i) {
  if (!a || (a->type != JS_ARRAY && a->type != JS_OBJECT) || i >= a->count) return NULL;
  return &a->items[i];
}

double js_num(const js_value* v, double fallback) {
  return v && (v->type == JS_NUMBER || v->type == JS_BOOL) ? v->number : fallback;
}

const char* js_str(const js_value* v, const char* fallback) {
  return v && v->type == JS_STRING ? v->str : fallback;
}
