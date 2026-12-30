/* Apple binary plist (bplist00) read/write. See cp_bplist.h. Clean-room; our own code. */
#include "cp_bplist.h"

#include <stdlib.h>
#include <string.h>

/* ============================ writer ============================ */

/* One output object: either a value node, or a string standing in for a dict key. */
struct obj {
    const struct pl *node;   /* value node, or NULL for a key-string */
    const char *key;         /* key text when node == NULL */
    int *refs;               /* child object indices (dict: keys then values; array: items) */
    int nref;
};

struct wctx {
    struct obj *o;
    int n, cap;
};

static int wc_add(struct wctx *w)
{
    if (w->n == w->cap) {
        int nc = w->cap ? w->cap * 2 : 16;
        struct obj *no = realloc(w->o, (size_t)nc * sizeof *no);
        if (!no) return -1;
        w->o = no; w->cap = nc;
    }
    memset(&w->o[w->n], 0, sizeof w->o[w->n]);
    return w->n++;
}

static int intern(struct wctx *w, const struct pl *node);

static int intern_key(struct wctx *w, const char *key)
{
    int i = wc_add(w);
    if (i < 0) return -1;
    w->o[i].key = key;
    return i;
}

/* Appends node (and its subtree) to the object table; returns its index, or <0 on error. */
static int intern(struct wctx *w, const struct pl *node)
{
    int self = wc_add(w);
    int kind = pl_kind(node);
    if (self < 0) return -1;
    w->o[self].node = node;

    if (kind == PLK_DICT) {
        int cnt = pl_count(node), e;
        int *refs = malloc((size_t)(cnt ? cnt * 2 : 1) * sizeof(int));
        if (!refs) return -1;
        for (e = 0; e < cnt; e++) {                 /* key objects first */
            int ki = intern_key(w, pl_key_at(node, e));
            if (ki < 0) { free(refs); return -1; }
            refs[e] = ki;
        }
        for (e = 0; e < cnt; e++) {                 /* then value objects */
            int vi = intern(w, pl_child_at(node, e));
            if (vi < 0) { free(refs); return -1; }
            refs[cnt + e] = vi;
        }
        w->o[self].refs = refs;                     /* w->o may have moved; re-index by self */
        w->o[self].nref = cnt * 2;
    } else if (kind == PLK_ARRAY) {
        int cnt = pl_count(node), e;
        int *refs = malloc((size_t)(cnt ? cnt : 1) * sizeof(int));
        if (!refs) return -1;
        for (e = 0; e < cnt; e++) {
            int vi = intern(w, pl_child_at(node, e));
            if (vi < 0) { free(refs); return -1; }
            refs[e] = vi;
        }
        w->o[self].refs = refs;
        w->o[self].nref = cnt;
    }
    return self;
}

/* Growable byte buffer. */
struct bb { unsigned char *p; size_t len, cap; };
static int bb_put(struct bb *b, const unsigned char *s, size_t n)
{
    if (b->len + n > b->cap) {
        size_t nc = b->cap ? b->cap : 256;
        unsigned char *np;
        while (b->len + n > nc) nc *= 2;
        np = realloc(b->p, nc);
        if (!np) return -1;
        b->p = np; b->cap = nc;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    return 0;
}
static int bb_byte(struct bb *b, unsigned char c) { return bb_put(b, &c, 1); }

/* Write an unsigned integer big-endian in `size` bytes. */
static int bb_uint(struct bb *b, unsigned long long v, int size)
{
    unsigned char t[8];
    int i;
    for (i = size - 1; i >= 0; i--) { t[i] = (unsigned char)(v & 0xFF); v >>= 8; }
    return bb_put(b, t, (size_t)size);
}

/* Marker with a count in the low nibble, extended by a separate int object when count >= 15. */
static int bb_marker(struct bb *b, unsigned char hi, size_t count)
{
    if (count < 15) return bb_byte(b, (unsigned char)(hi | count));
    if (bb_byte(b, (unsigned char)(hi | 0x0F))) return -1;
    /* extended count as an int object: 0x1<log2 size> then the value */
    if (count <= 0xFF)   { return bb_byte(b, 0x10) || bb_uint(b, count, 1) ? -1 : 0; }
    if (count <= 0xFFFF) { return bb_byte(b, 0x11) || bb_uint(b, count, 2) ? -1 : 0; }
    return bb_byte(b, 0x12) || bb_uint(b, count, 4) ? -1 : 0;
}

static int int_size(long long v)
{
    unsigned long long u = (unsigned long long)v;
    if (v < 0) return 8;                 /* negatives: full 8-byte two's complement */
    if (u <= 0xFF) return 1;
    if (u <= 0xFFFF) return 2;
    if (u <= 0xFFFFFFFFULL) return 4;
    return 8;
}

static int write_obj(struct bb *b, const struct obj *o, int ref_size)
{
    int i;
    if (o->node == NULL) {                           /* key string (ASCII) */
        size_t len = strlen(o->key);
        if (bb_marker(b, 0x50, len)) return -1;
        return bb_put(b, (const unsigned char *)o->key, len);
    }
    switch (pl_kind(o->node)) {
    case PLK_BOOL:
        return bb_byte(b, pl_bool_value(o->node) ? 0x09 : 0x08);
    case PLK_INT: {
        long long v = pl_int_value(o->node);
        int sz = int_size(v);
        int log = sz == 1 ? 0 : sz == 2 ? 1 : sz == 4 ? 2 : 3;
        if (bb_byte(b, (unsigned char)(0x10 | log))) return -1;
        return bb_uint(b, (unsigned long long)v, sz);
    }
    case PLK_STRING: {
        const char *s = pl_string_value(o->node);
        size_t len = s ? strlen(s) : 0;
        if (bb_marker(b, 0x50, len)) return -1;      /* ASCII (our control strings are ASCII) */
        return bb_put(b, (const unsigned char *)s, len);
    }
    case PLK_DATA: {
        size_t len = 0;
        const unsigned char *d = pl_data_value(o->node, &len);
        if (bb_marker(b, 0x40, len)) return -1;
        return bb_put(b, d, len);
    }
    case PLK_ARRAY:
        if (bb_marker(b, 0xA0, (size_t)o->nref)) return -1;
        for (i = 0; i < o->nref; i++) if (bb_uint(b, (unsigned long long)o->refs[i], ref_size)) return -1;
        return 0;
    case PLK_DICT:
        if (bb_marker(b, 0xD0, (size_t)(o->nref / 2))) return -1;
        for (i = 0; i < o->nref; i++) if (bb_uint(b, (unsigned long long)o->refs[i], ref_size)) return -1;
        return 0;
    }
    return -1;
}

static int ref_bytes_for(int n)
{
    if (n <= 0xFF) return 1;
    if (n <= 0xFFFF) return 2;
    return 4;
}

unsigned char *bp_write(const struct pl *root, size_t *len)
{
    struct wctx w; struct bb b;
    size_t *offsets = NULL;
    int ref_size, off_size, i;
    size_t table_off;

    memset(&w, 0, sizeof w);
    memset(&b, 0, sizeof b);
    if (!root || intern(&w, root) < 0) goto fail;

    ref_size = ref_bytes_for(w.n - 1);
    offsets = malloc((size_t)w.n * sizeof *offsets);
    if (!offsets) goto fail;

    if (bb_put(&b, (const unsigned char *)"bplist00", 8)) goto fail;
    for (i = 0; i < w.n; i++) {
        offsets[i] = b.len;
        if (write_obj(&b, &w.o[i], ref_size)) goto fail;
    }

    table_off = b.len;
    off_size = (table_off <= 0xFF) ? 1 : (table_off <= 0xFFFF) ? 2 : 4;
    for (i = 0; i < w.n; i++) if (bb_uint(&b, offsets[i], off_size)) goto fail;

    {   /* 32-byte trailer */
        unsigned char tr[32];
        memset(tr, 0, sizeof tr);
        tr[6] = (unsigned char)off_size;
        tr[7] = (unsigned char)ref_size;
        /* numObjects (8), topObject (8) = 0, offsetTableOffset (8), all big-endian */
        { unsigned long long v = (unsigned long long)w.n; int k; for (k = 0; k < 8; k++) tr[15 - k] = (unsigned char)((v >> (8*k)) & 0xFF); }
        { unsigned long long v = (unsigned long long)table_off; int k; for (k = 0; k < 8; k++) tr[31 - k] = (unsigned char)((v >> (8*k)) & 0xFF); }
        if (bb_put(&b, tr, sizeof tr)) goto fail;
    }

    for (i = 0; i < w.n; i++) free(w.o[i].refs);
    free(w.o);
    free(offsets);
    if (len) *len = b.len;
    return b.p;

fail:
    for (i = 0; i < w.n; i++) free(w.o[i].refs);
    free(w.o);
    free(offsets);
    free(b.p);
    return NULL;
}

/* ============================ reader ============================ */

struct rctx {
    const unsigned char *buf;
    size_t len;
    const size_t *offsets;
    int nobj, ref_size, depth;
};

static unsigned long long rd_uint(const unsigned char *p, int size)
{
    unsigned long long v = 0;
    int i;
    for (i = 0; i < size; i++) v = (v << 8) | p[i];
    return v;
}

static struct pl *parse_obj(struct rctx *r, int idx);

/* Reads an object's element count: low nibble, or an int object inline if it is 0x0F.
 * *pp points at the marker; on return it points just past the count. */
static size_t read_count(const unsigned char **pp, const unsigned char *end, unsigned char lownib)
{
    const unsigned char *p = *pp;
    if (lownib != 0x0F) { *pp = p + 1; return lownib; }
    p++;                                 /* past marker */
    if (p >= end) { *pp = p; return 0; }
    {
        int sz = 1 << (p[0] & 0x0F);     /* an int object: 0x1<log size> */
        size_t v;
        p++;
        if (p + sz > end) { *pp = p; return 0; }
        v = (size_t)rd_uint(p, sz);
        *pp = p + sz;
        return v;
    }
}

static struct pl *parse_obj(struct rctx *r, int idx)
{
    const unsigned char *p, *end = r->buf + r->len;
    unsigned char m, hi, lo;
    if (idx < 0 || idx >= r->nobj || r->offsets[idx] >= r->len) return NULL;
    if (++r->depth > 32) { r->depth--; return NULL; }
    p = r->buf + r->offsets[idx];
    m = *p; hi = m & 0xF0; lo = m & 0x0F;

    switch (hi) {
    case 0x00: {
        struct pl *v = (m == 0x09) ? pl_bool(1) : (m == 0x08) ? pl_bool(0) : NULL;
        r->depth--; return v;
    }
    case 0x10: {                         /* int: 2^lo bytes */
        int sz = 1 << lo;
        struct pl *v;
        if (p + 1 + sz > end) { r->depth--; return NULL; }
        v = pl_int((long long)rd_uint(p + 1, sz));
        r->depth--; return v;
    }
    case 0x20: {                         /* real: not used by control plists — represent as 0 */
        r->depth--; return pl_int(0);
    }
    case 0x40: {                         /* data */
        size_t n = read_count(&p, end, lo);
        struct pl *v;
        if (p + n > end) { r->depth--; return NULL; }
        v = pl_data(p, n);
        r->depth--; return v;
    }
    case 0x50: {                         /* ASCII string */
        size_t n = read_count(&p, end, lo);
        char *s; struct pl *v;
        if (p + n > end) { r->depth--; return NULL; }
        s = malloc(n + 1);
        if (!s) { r->depth--; return NULL; }
        memcpy(s, p, n); s[n] = '\0';
        v = pl_string(s); free(s);
        r->depth--; return v;
    }
    case 0x60: {                         /* UTF-16BE string: keep the low byte of each unit (ASCII-ish) */
        size_t n = read_count(&p, end, lo), i;
        char *s; struct pl *v;
        if (p + n * 2 > end) { r->depth--; return NULL; }
        s = malloc(n + 1);
        if (!s) { r->depth--; return NULL; }
        for (i = 0; i < n; i++) s[i] = (char)p[i * 2 + 1];
        s[n] = '\0';
        v = pl_string(s); free(s);
        r->depth--; return v;
    }
    case 0xA0: {                         /* array */
        size_t n = read_count(&p, end, lo), i;
        struct pl *a = pl_array();
        if (!a) { r->depth--; return NULL; }
        if (p + n * (size_t)r->ref_size > end) { pl_free(a); r->depth--; return NULL; }
        for (i = 0; i < n; i++) {
            int ref = (int)rd_uint(p + i * r->ref_size, r->ref_size);
            struct pl *item = parse_obj(r, ref);
            if (!item) { pl_free(a); r->depth--; return NULL; }
            pl_append(a, item);
        }
        r->depth--; return a;
    }
    case 0xD0: {                         /* dict */
        size_t n = read_count(&p, end, lo), i;
        const unsigned char *vals;
        struct pl *d = pl_dict();
        if (!d) { r->depth--; return NULL; }
        if (p + n * 2 * (size_t)r->ref_size > end) { pl_free(d); r->depth--; return NULL; }
        vals = p + n * r->ref_size;
        for (i = 0; i < n; i++) {
            int kref = (int)rd_uint(p + i * r->ref_size, r->ref_size);
            int vref = (int)rd_uint(vals + i * r->ref_size, r->ref_size);
            struct pl *k = parse_obj(r, kref);
            struct pl *v;
            const char *ks;
            if (!k || pl_kind(k) != PLK_STRING) { pl_free(k); pl_free(d); r->depth--; return NULL; }
            ks = pl_string_value(k);
            v = parse_obj(r, vref);
            if (!v) { pl_free(k); pl_free(d); r->depth--; return NULL; }
            pl_set(d, ks, v);
            pl_free(k);
        }
        r->depth--; return d;
    }
    }
    r->depth--;
    return NULL;
}

struct pl *bp_read(const unsigned char *buf, size_t len)
{
    struct rctx r;
    const unsigned char *tr;
    int off_size, ref_size;
    unsigned long long nobj, top, table_off;
    size_t *offsets;
    struct pl *root;
    int i;

    if (!buf || len < 8 + 32 || memcmp(buf, "bplist00", 8) != 0) return NULL;
    tr = buf + len - 32;
    off_size = tr[6];
    ref_size = tr[7];
    nobj = rd_uint(tr + 8, 8);
    top = rd_uint(tr + 16, 8);
    table_off = rd_uint(tr + 24, 8);
    if (off_size < 1 || off_size > 4 || ref_size < 1 || ref_size > 4) return NULL;
    if (nobj == 0 || nobj > 1000000 || top >= nobj) return NULL;
    if (table_off + nobj * (unsigned long long)off_size > len - 32) return NULL;

    offsets = malloc((size_t)nobj * sizeof *offsets);
    if (!offsets) return NULL;
    for (i = 0; i < (int)nobj; i++)
        offsets[i] = (size_t)rd_uint(buf + table_off + (size_t)i * off_size, off_size);

    r.buf = buf; r.len = len - 32; r.offsets = offsets; r.nobj = (int)nobj; r.ref_size = ref_size; r.depth = 0;
    root = parse_obj(&r, (int)top);
    free(offsets);
    return root;
}
