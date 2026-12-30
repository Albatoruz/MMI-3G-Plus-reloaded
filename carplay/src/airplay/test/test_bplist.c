/*
 * Offline tests for the binary-plist codec and the /info reply.
 *  1) Round-trip: build a tree with every supported type (dict, nested dict, array, string, int,
 *     bool, data), write it as bplist00, read it back, and check every value survived.
 *  2) /info over RTSP: drive GET /info through cp_rtsp + the airplay handler, then parse the
 *     binary-plist body the iPhone would receive and confirm the screen size and name are there.
 * No car, no network.
 */
#include "cp_bplist.h"
#include "cp_plist.h"
#include "cp_rtsp.h"
#include "cp_airplay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int roundtrip(void)
{
    struct pl *root = pl_dict();
    struct pl *arr, *sub;
    unsigned char raw[3] = { 0xDE, 0xAD, 0xBF };
    unsigned char *buf; size_t blen = 0;
    struct pl *back;
    long long iv; const char *sv; size_t dlen = 0; const unsigned char *dv;
    const struct pl *node;
    int ok = 1;

    pl_set(root, "name", pl_string("Audi MMI"));
    pl_set(root, "cseq", pl_int(41));
    pl_set(root, "big", pl_int(300000));           /* forces a 4-byte int */
    pl_set(root, "on", pl_bool(1));
    pl_set(root, "blob", pl_data(raw, sizeof raw));
    arr = pl_array();
    pl_append(arr, pl_int(800));
    pl_append(arr, pl_int(480));
    pl_set(root, "size", arr);
    sub = pl_dict();
    pl_set(sub, "w", pl_int(800));
    pl_set(sub, "deep", pl_string("ok"));
    pl_set(root, "display", sub);

    buf = bp_write(root, &blen);
    pl_free(root);
    if (!buf) { printf("   bp_write failed\n"); return 0; }
    printf("   wrote %u-byte bplist00 (magic %.8s)\n", (unsigned)blen, buf);
    if (memcmp(buf, "bplist00", 8) != 0) { printf("   FAIL magic\n"); ok = 0; }

    back = bp_read(buf, blen);
    free(buf);
    if (!back) { printf("   bp_read failed\n"); return 0; }

    if (!(sv = pl_get_string(back, "name")) || strcmp(sv, "Audi MMI")) { printf("   FAIL name\n"); ok = 0; }
    if (pl_get_int(back, "cseq", &iv) || iv != 41) { printf("   FAIL cseq\n"); ok = 0; }
    if (pl_get_int(back, "big", &iv) || iv != 300000) { printf("   FAIL big\n"); ok = 0; }
    if (!pl_get_bool(back, "on")) { printf("   FAIL bool\n"); ok = 0; }
    dv = pl_get_data(back, "blob", &dlen);
    if (!dv || dlen != 3 || memcmp(dv, raw, 3)) { printf("   FAIL data\n"); ok = 0; }

    node = pl_get(back, "size");
    if (!node || pl_kind(node) != PLK_ARRAY || pl_count(node) != 2 ||
        pl_int_value(pl_child_at(node, 0)) != 800 || pl_int_value(pl_child_at(node, 1)) != 480) {
        printf("   FAIL array\n"); ok = 0;
    }
    node = pl_get(back, "display");
    if (!node || pl_kind(node) != PLK_DICT || pl_int_value(pl_get(node, "w")) != 800 ||
        !pl_string_value(pl_get(node, "deep")) || strcmp(pl_string_value(pl_get(node, "deep")), "ok")) {
        printf("   FAIL nested dict\n"); ok = 0;
    }
    pl_free(back);
    return ok;
}

/* fake transport carrying a staged request + capturing the reply (as in test_rtsp) */
struct fake { const uint8_t *in; size_t in_len, in_pos; uint8_t out[4096]; size_t out_len; };
static int fr(void *c, uint8_t *b, size_t m, int t)
{ struct fake *f = c; size_t n = f->in_len - f->in_pos; (void)t; if (!n) return 0; if (n > m) n = m; if (n > 11) n = 11; memcpy(b, f->in + f->in_pos, n); f->in_pos += n; return (int)n; }
static int fw(void *c, const uint8_t *b, size_t l)
{ struct fake *f = c; if (f->out_len + l > sizeof f->out) return -1; memcpy(f->out + f->out_len, b, l); f->out_len += l; return 0; }

static int info_flow(void)
{
    struct airplay ap;
    struct fake f;
    struct cp_rtsp_io io;
    const char *reqtxt = "GET /info RTSP/1.0\r\nCSeq: 7\r\nContent-Length: 0\r\n\r\n";
    const uint8_t *body; size_t hdr_end, body_len;
    struct pl *info; const struct pl *disp;
    int ok = 1, rc, i;

    airplay_init(&ap, "Audi MMI 3G+", 800, 480);
    memset(&f, 0, sizeof f);
    f.in = (const uint8_t *)reqtxt; f.in_len = strlen(reqtxt);
    io.read = fr; io.write = fw; io.ctx = &f;

    rc = cp_rtsp_serve_one(&io, airplay_rtsp_handler, &ap, 1000);
    if (rc != 0) { printf("   serve_one rc=%d\n", rc); airplay_free(&ap); return 0; }

    /* response = headers CRLFCRLF then the binary-plist body */
    f.out[f.out_len < sizeof f.out ? f.out_len : sizeof f.out - 1] = '\0';
    if (!strstr((char *)f.out, " 200 OK")) { printf("   FAIL status\n"); ok = 0; }
    hdr_end = 0;
    for (i = 0; i + 4 <= (int)f.out_len; i++)
        if (!memcmp(f.out + i, "\r\n\r\n", 4)) { hdr_end = (size_t)i + 4; break; }
    if (!hdr_end) { printf("   FAIL no body\n"); airplay_free(&ap); return 0; }
    body = f.out + hdr_end;
    body_len = f.out_len - hdr_end;
    printf("   /info reply: %u header bytes + %u-byte bplist body\n", (unsigned)hdr_end, (unsigned)body_len);

    info = bp_read(body, body_len);
    if (!info) { printf("   FAIL parse body\n"); airplay_free(&ap); return 0; }
    if (!pl_get_string(info, "name") || strcmp(pl_get_string(info, "name"), "Audi MMI 3G+")) { printf("   FAIL name\n"); ok = 0; }
    disp = pl_get(info, "displays");
    if (!disp || pl_kind(disp) != PLK_ARRAY || pl_count(disp) < 1) { printf("   FAIL displays\n"); ok = 0; }
    else {
        const struct pl *d0 = pl_child_at(disp, 0);
        if (pl_int_value(pl_get(d0, "widthPixels")) != 800 || pl_int_value(pl_get(d0, "heightPixels")) != 480) {
            printf("   FAIL display size\n"); ok = 0;
        }
    }
    pl_free(info);
    airplay_free(&ap);
    return ok;
}

int main(void)
{
    int ok = 1;
    printf("-- binary plist round-trip\n");       ok &= roundtrip();
    printf("-- GET /info -> bplist over RTSP\n");  ok &= info_flow();
    printf("\nRESULT: %s\n", ok ? "PASS (binary plists round-trip; /info returns a parseable receiver-info plist)" : "FAIL");
    return ok ? 0 : 1;
}
