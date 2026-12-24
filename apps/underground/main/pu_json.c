/*
 * Pocket Underground - a small JSON reader (see pu_json.h)
 */
#include "pu_json.h"

#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 32

typedef struct {
    pu_json_t *d;
    size_t     pos;
    int        line;
} ps_t;

static bool fail(ps_t *p, const char *why)
{
    if (!p->d->err) {
        p->d->err = why;
        p->d->err_line = p->line;
    }
    return false;
}

static void skip_ws(ps_t *p)
{
    while (p->pos < p->d->len) {
        char c = p->d->src[p->pos];
        if (c == '\n') p->line++;
        else if (c != ' ' && c != '\t' && c != '\r') break;
        p->pos++;
    }
}

static int new_tok(ps_t *p, pu_json_type_t type, int parent)
{
    if (p->d->ntok >= p->d->cap) {
        fail(p, "too many tokens");
        return -1;
    }
    int i = p->d->ntok++;
    pu_json_tok_t *t = &p->d->tok[i];
    t->type = (uint8_t)type;
    t->start = (int32_t)p->pos;
    t->end = (int32_t)p->pos;
    t->children = 0;
    t->span = 1;
    t->parent = parent;
    if (parent >= 0) p->d->tok[parent].children++;
    return i;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

static bool hex4(const char *s)
{
    for (int i = 0; i < 4; i++) {
        char c = s[i];
        if (!(is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

static bool parse_string(ps_t *p, int parent)
{
    /* at the opening quote */
    p->pos++;
    int t = new_tok(p, PU_JSON_STRING, parent);
    if (t < 0) return false;
    p->d->tok[t].start = (int32_t)p->pos;
    while (p->pos < p->d->len) {
        unsigned char c = (unsigned char)p->d->src[p->pos];
        if (c == '"') {
            p->d->tok[t].end = (int32_t)p->pos;
            p->pos++;
            return true;
        }
        if (c < 0x20) return fail(p, "control character in a string");
        if (c == '\\') {
            if (p->pos + 1 >= p->d->len) break;
            char e = p->d->src[p->pos + 1];
            if (e == 'u') {
                if (p->pos + 6 > p->d->len || !hex4(p->d->src + p->pos + 2)) return fail(p, "bad \\u escape");
                p->pos += 6;
                continue;
            }
            if (!strchr("\"\\/bfnrt", e)) return fail(p, "bad escape");
            p->pos += 2;
            continue;
        }
        p->pos++;
    }
    return fail(p, "unterminated string");
}

static bool parse_number(ps_t *p, int parent)
{
    const char *s = p->d->src;
    size_t n = p->d->len, i = p->pos;
    if (i < n && s[i] == '-') i++;
    if (i >= n || !is_digit(s[i])) return fail(p, "bad number");
    if (s[i] == '0') i++;
    else while (i < n && is_digit(s[i])) i++;
    if (i < n && s[i] == '.') {
        i++;
        if (i >= n || !is_digit(s[i])) return fail(p, "bad number");
        while (i < n && is_digit(s[i])) i++;
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        if (i >= n || !is_digit(s[i])) return fail(p, "bad number");
        while (i < n && is_digit(s[i])) i++;
    }
    int t = new_tok(p, PU_JSON_NUMBER, parent);
    if (t < 0) return false;
    p->d->tok[t].end = (int32_t)i;
    p->pos = i;
    return true;
}

static bool parse_word(ps_t *p, int parent, const char *w, pu_json_type_t type)
{
    size_t l = strlen(w);
    if (p->pos + l > p->d->len || memcmp(p->d->src + p->pos, w, l) != 0) return fail(p, "unexpected word");
    int t = new_tok(p, type, parent);
    if (t < 0) return false;
    p->pos += l;
    p->d->tok[t].end = (int32_t)p->pos;
    return true;
}

static bool parse_value(ps_t *p, int parent, int depth);

static bool parse_container(ps_t *p, int parent, int depth, bool object)
{
    if (depth > MAX_DEPTH) return fail(p, "nested too deep");
    int t = new_tok(p, object ? PU_JSON_OBJECT : PU_JSON_ARRAY, parent);
    if (t < 0) return false;
    char close = object ? '}' : ']';
    p->pos++;
    skip_ws(p);
    if (p->pos < p->d->len && p->d->src[p->pos] == close) {
        p->pos++;
    } else {
        for (;;) {
            skip_ws(p);
            if (object) {
                if (p->pos >= p->d->len || p->d->src[p->pos] != '"') return fail(p, "expected a key");
                if (!parse_string(p, t)) return false;
                skip_ws(p);
                if (p->pos >= p->d->len || p->d->src[p->pos] != ':') return fail(p, "expected ':'");
                p->pos++;
            }
            if (!parse_value(p, t, depth + 1)) return false;
            skip_ws(p);
            if (p->pos >= p->d->len) return fail(p, "unterminated container");
            char c = p->d->src[p->pos];
            if (c == ',') {
                p->pos++;
                skip_ws(p);
                if (p->pos < p->d->len && p->d->src[p->pos] == close) return fail(p, "trailing comma");
                continue;
            }
            if (c == close) {
                p->pos++;
                break;
            }
            return fail(p, object ? "expected ',' or '}'" : "expected ',' or ']'");
        }
    }
    p->d->tok[t].end = (int32_t)p->pos;
    p->d->tok[t].span = p->d->ntok - t;
    return true;
}

static bool parse_value(ps_t *p, int parent, int depth)
{
    skip_ws(p);
    if (p->pos >= p->d->len) return fail(p, "expected a value");
    char c = p->d->src[p->pos];
    switch (c) {
    case '{': return parse_container(p, parent, depth, true);
    case '[': return parse_container(p, parent, depth, false);
    case '"': return parse_string(p, parent);
    case 't': return parse_word(p, parent, "true", PU_JSON_TRUE);
    case 'f': return parse_word(p, parent, "false", PU_JSON_FALSE);
    case 'n': return parse_word(p, parent, "null", PU_JSON_NULL);
    default:
        if (c == '-' || is_digit(c)) return parse_number(p, parent);
        return fail(p, "unexpected character");
    }
}

int pu_json_parse(pu_json_t *doc, const char *src, size_t len, pu_json_tok_t *tok, int cap)
{
    memset(doc, 0, sizeof *doc);
    doc->src = src;
    doc->len = len;
    doc->tok = tok;
    doc->cap = cap;
    ps_t p = { doc, 0, 1 };
    /* a UTF-8 byte order mark is tolerated */
    if (len >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) p.pos = 3;
    if (!parse_value(&p, -1, 0)) return -1;
    skip_ws(&p);
    if (p.pos != len) {
        fail(&p, "text after the document");
        return -1;
    }
    return doc->ntok;
}

int pu_json_next(const pu_json_t *doc, int t)
{
    if (t < 0 || t >= doc->ntok) return -1;
    int n = t + doc->tok[t].span;
    return n < doc->ntok ? n : -1;
}

int pu_json_get(const pu_json_t *doc, int obj, const char *key)
{
    if (obj < 0 || obj >= doc->ntok || doc->tok[obj].type != PU_JSON_OBJECT) return -1;
    int k = obj + 1;
    for (int m = 0; m < doc->tok[obj].children / 2; m++) {
        int v = k + 1;
        if (pu_json_streq(doc, k, key)) return v;
        k = v + doc->tok[v].span;
    }
    return -1;
}

int pu_json_at(const pu_json_t *doc, int arr, int i)
{
    if (arr < 0 || arr >= doc->ntok || doc->tok[arr].type != PU_JSON_ARRAY) return -1;
    if (i < 0 || i >= doc->tok[arr].children) return -1;
    int e = arr + 1;
    while (i-- > 0) e += doc->tok[e].span;
    return e;
}

bool pu_json_is(const pu_json_t *doc, int t, pu_json_type_t type)
{
    return t >= 0 && t < doc->ntok && doc->tok[t].type == type;
}

bool pu_json_streq(const pu_json_t *doc, int t, const char *s)
{
    if (!pu_json_is(doc, t, PU_JSON_STRING)) return false;
    size_t l = strlen(s);
    const pu_json_tok_t *k = &doc->tok[t];
    /* keys with escapes are compared unescaped only by pu_json_str */
    return (size_t)(k->end - k->start) == l && memcmp(doc->src + k->start, s, l) == 0;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

bool pu_json_str(const pu_json_t *doc, int t, char *out, size_t cap)
{
    if (!cap) return false;
    out[0] = '\0';
    if (!pu_json_is(doc, t, PU_JSON_STRING)) return false;
    const char *s = doc->src + doc->tok[t].start, *e = doc->src + doc->tok[t].end;
    size_t o = 0;
    bool fit = true;
    while (s < e) {
        char buf[4];
        int n = 1;
        if (*s == '\\') {
            char c = s[1];
            s += 2;
            switch (c) {
            case 'b': buf[0] = '\b'; break;
            case 'f': buf[0] = '\f'; break;
            case 'n': buf[0] = '\n'; break;
            case 'r': buf[0] = '\r'; break;
            case 't': buf[0] = '\t'; break;
            case 'u': {
                unsigned cp = (unsigned)(hexval(s[0]) << 12 | hexval(s[1]) << 8 | hexval(s[2]) << 4 | hexval(s[3]));
                s += 4;
                if (cp < 0x80) {
                    buf[0] = (char)cp;
                } else if (cp < 0x800) {
                    buf[0] = (char)(0xC0 | (cp >> 6));
                    buf[1] = (char)(0x80 | (cp & 0x3F));
                    n = 2;
                } else {
                    /* surrogate pairs are not combined: game text is the BMP */
                    buf[0] = (char)(0xE0 | (cp >> 12));
                    buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    buf[2] = (char)(0x80 | (cp & 0x3F));
                    n = 3;
                }
                break;
            }
            default: buf[0] = c; break;
            }
        } else {
            buf[0] = *s++;
        }
        if (o + (size_t)n >= cap) {
            fit = false;
            break;
        }
        memcpy(out + o, buf, (size_t)n);
        o += (size_t)n;
    }
    out[o] = '\0';
    return fit;
}

float pu_json_num(const pu_json_t *doc, int t, float dflt)
{
    if (!pu_json_is(doc, t, PU_JSON_NUMBER)) return dflt;
    char buf[40];
    int l = doc->tok[t].end - doc->tok[t].start;
    if (l <= 0 || l >= (int)sizeof buf) return dflt;
    memcpy(buf, doc->src + doc->tok[t].start, (size_t)l);
    buf[l] = '\0';
    return strtof(buf, NULL);
}

long pu_json_int(const pu_json_t *doc, int t, long dflt)
{
    if (!pu_json_is(doc, t, PU_JSON_NUMBER)) return dflt;
    char buf[40];
    int l = doc->tok[t].end - doc->tok[t].start;
    if (l <= 0 || l >= (int)sizeof buf) return dflt;
    memcpy(buf, doc->src + doc->tok[t].start, (size_t)l);
    buf[l] = '\0';
    /* "3.0" or "1e3" in an integer field: take the integral part of the float */
    if (strpbrk(buf, ".eE")) {
        float f = strtof(buf, NULL);
        if (f > 2147483520.0f || f < -2147483520.0f) return dflt;
        return (long)f;
    }
    return strtol(buf, NULL, 10);
}

bool pu_json_bool(const pu_json_t *doc, int t, bool dflt)
{
    if (pu_json_is(doc, t, PU_JSON_TRUE)) return true;
    if (pu_json_is(doc, t, PU_JSON_FALSE)) return false;
    return dflt;
}

float pu_json_get_num(const pu_json_t *doc, int obj, const char *key, float dflt)
{
    return pu_json_num(doc, pu_json_get(doc, obj, key), dflt);
}

long pu_json_get_int(const pu_json_t *doc, int obj, const char *key, long dflt)
{
    return pu_json_int(doc, pu_json_get(doc, obj, key), dflt);
}

bool pu_json_get_bool(const pu_json_t *doc, int obj, const char *key, bool dflt)
{
    return pu_json_bool(doc, pu_json_get(doc, obj, key), dflt);
}

bool pu_json_get_str(const pu_json_t *doc, int obj, const char *key, char *out, size_t cap)
{
    return pu_json_str(doc, pu_json_get(doc, obj, key), out, cap);
}
