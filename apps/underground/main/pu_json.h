/*
 * Pocket Underground - a small JSON reader for the card's data files
 *
 * Parses a document in place into a flat array of tokens (no allocation:
 * the caller gives the array), in document order, each with its parent and
 * the number of tokens it spans, so walking an object's members is a jump.
 * Strings are not unescaped in place; pu_json_str() copies one out with the
 * escapes resolved (\uXXXX becomes UTF-8). Strict: trailing commas, comments
 * and bare words other than true/false/null are errors, reported with the
 * line, so a mistake in a hand-edited file says where it is.
 */
#ifndef PU_JSON_H
#define PU_JSON_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PU_JSON_OBJECT = 1,
    PU_JSON_ARRAY,
    PU_JSON_STRING,
    PU_JSON_NUMBER,
    PU_JSON_TRUE,
    PU_JSON_FALSE,
    PU_JSON_NULL,
} pu_json_type_t;

typedef struct {
    uint8_t  type;
    int32_t  start, end;     /* byte offsets; a string's are inside the quotes */
    int32_t  children;       /* direct children: members x2 for an object */
    int32_t  span;           /* this token and all its descendants */
    int32_t  parent;         /* -1 for the root */
} pu_json_tok_t;

typedef struct {
    const char    *src;
    size_t         len;
    pu_json_tok_t *tok;
    int            ntok, cap;
    int            err_line;      /* 0 = no error */
    const char    *err;
} pu_json_t;

/* Returns the number of tokens, or -1 (see doc->err and doc->err_line). */
int pu_json_parse(pu_json_t *doc, const char *src, size_t len, pu_json_tok_t *tok, int cap);

/* The value of key in the object at index obj, or -1. */
int  pu_json_get(const pu_json_t *doc, int obj, const char *key);
/* The i-th element of the array at index arr, or -1. */
int  pu_json_at(const pu_json_t *doc, int arr, int i);
/* Walking: the next sibling after token t (skips its descendants). */
int  pu_json_next(const pu_json_t *doc, int t);

bool  pu_json_is(const pu_json_t *doc, int t, pu_json_type_t type);
bool  pu_json_streq(const pu_json_t *doc, int t, const char *s);
/* Copies a string out with escapes resolved; returns false if t is not a
 * string or it did not fit (it is still terminated). */
bool  pu_json_str(const pu_json_t *doc, int t, char *out, size_t cap);
float  pu_json_num(const pu_json_t *doc, int t, float dflt);
long  pu_json_int(const pu_json_t *doc, int t, long dflt);
bool  pu_json_bool(const pu_json_t *doc, int t, bool dflt);

/* Shortcuts: a member of an object, with a default when absent or wrong. */
float  pu_json_get_num(const pu_json_t *doc, int obj, const char *key, float dflt);
long   pu_json_get_int(const pu_json_t *doc, int obj, const char *key, long dflt);
bool   pu_json_get_bool(const pu_json_t *doc, int obj, const char *key, bool dflt);
bool   pu_json_get_str(const pu_json_t *doc, int obj, const char *key, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
