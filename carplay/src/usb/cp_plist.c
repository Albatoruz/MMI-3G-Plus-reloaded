/* Small XML plist builder/parser. See cp_plist.h. Our own code. */
#include "cp_plist.h"

#include <stdio.h>

#include <stdlib.h>
#include <string.h>

enum pl_t { PL_DICT, PL_ARRAY, PL_STRING, PL_BOOL, PL_INT, PL_DATA };

struct pl {
    enum pl_t t;
    char *str;              /* string text / raw data bytes */
    size_t dlen;            /* byte count for PL_DATA */
    long long i;            /* int / bool */
    char **keys;            /* dict keys (NULL for array) */
    struct pl **kids;       /* dict values / array items */
    int n, cap;
};

static struct pl *node(enum pl_t t) { struct pl *p = calloc(1, sizeof *p); if (p) p->t = t; return p; }
struct pl *pl_dict(void) { return node(PL_DICT); }
struct pl *pl_array(void) { return node(PL_ARRAY); }
struct pl *pl_string(const char *s) { struct pl *p = node(PL_STRING); if (p) p->str = strdup(s ? s : ""); return p; }
struct pl *pl_bool(int b) { struct pl *p = node(PL_BOOL); if (p) p->i = !!b; return p; }
struct pl *pl_int(long long v) { struct pl *p = node(PL_INT); if (p) p->i = v; return p; }
struct pl *pl_data(const unsigned char *bytes, size_t len)
{
    struct pl *p = node(PL_DATA);
    if (!p) return NULL;
    p->str = malloc(len + 1);
    if (!p->str) { free(p); return NULL; }
    if (len) memcpy(p->str, bytes, len);
    p->str[len] = 0;                       /* the PEM readers want a zero after the text */
    p->dlen = len;
    return p;
}

/* base64 */
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static int b64val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int grow(struct pl *d)
{
    int nc;
    struct pl **v;
    if (d->n < d->cap) return 0;
    nc = d->cap ? d->cap * 2 : 8;
    /* keys only for dicts; arrays keep keys == NULL so pl_free never frees stale key slots */
    if (d->t == PL_DICT) {
        char **k = realloc(d->keys, (size_t)nc * sizeof *k);
        if (!k) return -1;
        d->keys = k;
    }
    v = realloc(d->kids, (size_t)nc * sizeof *v);
    if (!v) return -1;
    d->kids = v;
    d->cap = nc;
    return 0;
}

int pl_set(struct pl *d, const char *key, struct pl *val)
{
    int i;
    if (!d || d->t != PL_DICT || !key || !val) { pl_free(val); return -1; }
    for (i = 0; i < d->n; i++)
        if (strcmp(d->keys[i], key) == 0) { pl_free(d->kids[i]); d->kids[i] = val; return 0; }
    if (grow(d)) { pl_free(val); return -1; }
    d->keys[d->n] = strdup(key);
    d->kids[d->n] = val;
    d->n++;
    return 0;
}

int pl_append(struct pl *a, struct pl *val)
{
    if (!a || a->t != PL_ARRAY || !val) { pl_free(val); return -1; }
    if (grow(a)) { pl_free(val); return -1; }
    a->kids[a->n++] = val;
    return 0;
}

const struct pl *pl_get(const struct pl *d, const char *key)
{
    int i;
    if (!d || d->t != PL_DICT || !key) return NULL;
    for (i = 0; i < d->n; i++)
        if (strcmp(d->keys[i], key) == 0) return d->kids[i];
    return NULL;
}
const char *pl_string_value(const struct pl *p)
{ return p && p->t == PL_STRING ? p->str : NULL; }
const char *pl_get_string(const struct pl *d, const char *key) { return pl_string_value(pl_get(d, key)); }
const unsigned char *pl_get_data(const struct pl *d, const char *key, size_t *len)
{
    const struct pl *p = pl_get(d, key);
    if (!p || p->t != PL_DATA) return NULL;
    if (len) *len = p->dlen;
    return (const unsigned char *)p->str;
}
int pl_get_bool(const struct pl *d, const char *key)
{ const struct pl *p = pl_get(d, key); return p && p->t == PL_BOOL ? (int)p->i : 0; }
int pl_get_int(const struct pl *d, const char *key, long long *out)
{ const struct pl *p = pl_get(d, key); if (!p || p->t != PL_INT) return -1; if (out) *out = p->i; return 0; }

/* ---- introspection ---- */
int pl_kind(const struct pl *p) { return p ? (int)p->t : -1; }
int pl_count(const struct pl *p) { return (p && (p->t == PL_DICT || p->t == PL_ARRAY)) ? p->n : 0; }
const char *pl_key_at(const struct pl *p, int i)
{ return (p && p->t == PL_DICT && i >= 0 && i < p->n) ? p->keys[i] : NULL; }
const struct pl *pl_child_at(const struct pl *p, int i)
{ return (p && (p->t == PL_DICT || p->t == PL_ARRAY) && i >= 0 && i < p->n) ? p->kids[i] : NULL; }
long long pl_int_value(const struct pl *p) { return (p && (p->t == PL_INT || p->t == PL_BOOL)) ? p->i : 0; }
int pl_bool_value(const struct pl *p) { return (p && p->t == PL_BOOL) ? (int)p->i : 0; }
const unsigned char *pl_data_value(const struct pl *p, size_t *len)
{ if (!p || p->t != PL_DATA) return NULL; if (len) *len = p->dlen; return (const unsigned char *)p->str; }

/* ---- serialise ---- */
struct buf { char *p; size_t len, cap; };
static int add(struct buf *b, const char *s, size_t n)
{
    if (b->len + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap : 256;
        char *np;
        while (b->len + n + 1 > nc) nc *= 2;
        np = realloc(b->p, nc);
        if (!np) return -1;
        b->p = np; b->cap = nc;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
    return 0;
}
static int adds(struct buf *b, const char *s) { return add(b, s, strlen(s)); }
static int add_esc(struct buf *b, const char *s)
{
    for (; *s; s++) {
        switch (*s) {
        case '&': if (adds(b, "&amp;")) return -1; break;
        case '<': if (adds(b, "&lt;")) return -1; break;
        case '>': if (adds(b, "&gt;")) return -1; break;
        default: if (add(b, s, 1)) return -1;
        }
    }
    return 0;
}
static int emit(struct buf *b, const struct pl *p)
{
    char num[32];
    int i;
    if (!p) return -1;
    switch (p->t) {
    case PL_DICT:
        if (adds(b, "<dict>")) return -1;
        for (i = 0; i < p->n; i++) {
            if (adds(b, "<key>") || add_esc(b, p->keys[i]) || adds(b, "</key>") || emit(b, p->kids[i])) return -1;
        }
        return adds(b, "</dict>");
    case PL_ARRAY:
        if (adds(b, "<array>")) return -1;
        for (i = 0; i < p->n; i++) if (emit(b, p->kids[i])) return -1;
        return adds(b, "</array>");
    case PL_STRING:
        return adds(b, "<string>") || add_esc(b, p->str) || adds(b, "</string>") ? -1 : 0;
    case PL_DATA: {
        size_t j;
        const unsigned char *s = (const unsigned char *)p->str;
        if (adds(b, "<data>")) return -1;
        for (j = 0; j < p->dlen; j += 3) {
            unsigned char e[4];
            size_t rem = p->dlen - j;
            unsigned v = (unsigned)s[j] << 16 | (rem > 1 ? (unsigned)s[j + 1] << 8 : 0) | (rem > 2 ? s[j + 2] : 0);
            e[0] = (unsigned char)B64[(v >> 18) & 63];
            e[1] = (unsigned char)B64[(v >> 12) & 63];
            e[2] = rem > 1 ? (unsigned char)B64[(v >> 6) & 63] : '=';
            e[3] = rem > 2 ? (unsigned char)B64[v & 63] : '=';
            if (add(b, (char *)e, 4)) return -1;
        }
        return adds(b, "</data>");
    }
    case PL_BOOL:
        return adds(b, p->i ? "<true/>" : "<false/>");
    case PL_INT:
        snprintf(num, sizeof num, "%lld", p->i);
        return adds(b, "<integer>") || adds(b, num) || adds(b, "</integer>") ? -1 : 0;
    }
    return -1;
}
char *pl_to_xml(const struct pl *root, size_t *len)
{
    struct buf b = { 0, 0, 0 };
    if (adds(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                 "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                 "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">")
        || emit(&b, root) || adds(&b, "</plist>")) { free(b.p); return NULL; }
    if (len) *len = b.len;
    return b.p;
}

/* ---- parse ---- */
struct cur { const char *p, *end; };
static void skip_ws(struct cur *c) { while (c->p < c->end && (*c->p==' '||*c->p=='\t'||*c->p=='\n'||*c->p=='\r')) c->p++; }
/* copies text until '<', unescaping &amp; &lt; &gt; &quot; &apos;; returns malloc'd string */
static char *take_text(struct cur *c)
{
    const char *s = c->p;
    struct buf b = { 0, 0, 0 };
    while (c->p < c->end && *c->p != '<') c->p++;
    { const char *q = s; while (q < c->p) {
        if (*q == '&') {
            if (c->p - q >= 5 && !strncmp(q, "&amp;", 5)) { add(&b, "&", 1); q += 5; continue; }
            if (c->p - q >= 4 && !strncmp(q, "&lt;", 4)) { add(&b, "<", 1); q += 4; continue; }
            if (c->p - q >= 4 && !strncmp(q, "&gt;", 4)) { add(&b, ">", 1); q += 4; continue; }
            if (c->p - q >= 6 && !strncmp(q, "&quot;", 6)) { add(&b, "\"", 1); q += 6; continue; }
            if (c->p - q >= 6 && !strncmp(q, "&apos;", 6)) { add(&b, "'", 1); q += 6; continue; }
        }
        add(&b, q, 1); q++;
    } }
    if (!b.p) return strdup("");
    return b.p;
}
/* reads a tag like "dict", "/dict", "true/"; advances past '>'. Returns 0 on error, else fills name. */
static int take_tag(struct cur *c, char *name, size_t cap, int *selfclose, int *closing)
{
    size_t i = 0;
    *selfclose = *closing = 0;
    skip_ws(c);
    if (c->p >= c->end || *c->p != '<') return 0;
    c->p++;
    if (c->p < c->end && *c->p == '?') { while (c->p < c->end && *c->p != '>') c->p++; if (c->p<c->end) c->p++; return take_tag(c, name, cap, selfclose, closing); }
    if (c->p < c->end && *c->p == '!') { while (c->p < c->end && *c->p != '>') c->p++; if (c->p<c->end) c->p++; return take_tag(c, name, cap, selfclose, closing); }
    if (c->p < c->end && *c->p == '/') { *closing = 1; c->p++; }
    while (c->p < c->end && *c->p != '>' && *c->p != '/' && *c->p!=' ') { if (i+1 < cap) name[i++] = *c->p; c->p++; }
    name[i] = 0;
    while (c->p < c->end && *c->p != '>') { if (*c->p == '/') *selfclose = 1; c->p++; }
    if (c->p < c->end) c->p++;         /* past '>' */
    return 1;
}
static struct pl *parse_value(struct cur *c);
static struct pl *parse_after(struct cur *c, const char *tag, int selfclose)
{
    struct pl *v = NULL;
    char name[32]; int sc, cl;
    if (!strcmp(tag, "true")) return pl_bool(1);
    if (!strcmp(tag, "false")) return pl_bool(0);
    if (selfclose) {                    /* e.g. <string/> or <dict/> empty */
        if (!strcmp(tag, "dict")) return pl_dict();
        if (!strcmp(tag, "array")) return pl_array();
        if (!strcmp(tag, "string")) return pl_string("");
        return pl_string("");
    }
    if (!strcmp(tag, "string")) { char *t = take_text(c); v = pl_string(t); free(t); take_tag(c,name,sizeof name,&sc,&cl); return v; }
    if (!strcmp(tag, "data")) {
        char *t = take_text(c);
        unsigned char *out = NULL;
        size_t olen = 0;
        int bits = 0, acc = 0;
        const char *q;
        if (t) {
            out = malloc(strlen(t) + 1);
            for (q = t; out && *q; q++) {
                int d = b64val((unsigned char)*q);
                if (d < 0) continue;              /* skip newlines/whitespace/'=' */
                acc = (acc << 6) | d;
                bits += 6;
                if (bits >= 8) { bits -= 8; out[olen++] = (unsigned char)(acc >> bits); }
            }
        }
        v = out ? pl_data(out, olen) : pl_data((const unsigned char *)"", 0);
        free(out);
        free(t);
        take_tag(c, name, sizeof name, &sc, &cl);  /* </data> */
        return v;
    }
    if (!strcmp(tag, "integer")){ char *t = take_text(c); v = pl_int(strtoll(t,0,10)); free(t); take_tag(c,name,sizeof name,&sc,&cl); return v; }
    if (!strcmp(tag, "dict")) {
        v = pl_dict();
        for (;;) {
            if (!take_tag(c, name, sizeof name, &sc, &cl)) break;
            if (cl && !strcmp(name, "dict")) break;
            if (strcmp(name, "key")) break;
            char *key = take_text(c);
            take_tag(c, name, sizeof name, &sc, &cl);   /* </key> */
            struct pl *val = parse_value(c);
            if (val) pl_set(v, key, val);
            free(key);
            if (!val) break;
        }
        return v;
    }
    if (!strcmp(tag, "array")) {
        v = pl_array();
        for (;;) {
            struct cur save = *c;
            if (!take_tag(c, name, sizeof name, &sc, &cl)) break;
            if (cl && !strcmp(name, "array")) break;
            *c = save;                  /* rewind: parse_value reads the tag itself */
            struct pl *item = parse_value(c);
            if (!item) break;
            pl_append(v, item);
        }
        return v;
    }
    return NULL;
}
static struct pl *parse_value(struct cur *c)
{
    char tag[32]; int sc, cl;
    if (!take_tag(c, tag, sizeof tag, &sc, &cl) || cl) return NULL;
    return parse_after(c, tag, sc);
}
struct pl *pl_from_xml(const char *buf, size_t len)
{
    struct cur c = { buf, buf + len };
    char tag[32]; int sc, cl;
    /* advance to <plist>, then parse its single child */
    for (;;) {
        if (!take_tag(&c, tag, sizeof tag, &sc, &cl)) return NULL;
        if (!strcmp(tag, "plist")) { if (sc) return pl_dict(); break; }
    }
    return parse_value(&c);
}

void pl_free(struct pl *p)
{
    int i;
    if (!p) return;
    for (i = 0; i < p->n; i++) { if (p->keys) free(p->keys[i]); pl_free(p->kids[i]); }
    free(p->keys);
    free(p->kids);
    free(p->str);
    free(p);
}
