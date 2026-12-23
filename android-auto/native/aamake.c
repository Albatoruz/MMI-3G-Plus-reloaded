/* Puts the changed menu files together ON the MMI: aamake lsd.jxe PATCH OUTDIR
 * The card holds no Audi file, only our bytes and places in the MMI's own lsd.jxe (tester/patch/delta.py writes PATCH and explains it).
 * Writes OUTDIR/<last part of the name>. The install card compares the results before it uses them. Exit 0 = all written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static FILE *src, *pat, *out;
static unsigned char buf[65536], ch[3];
static int bad(const char *s) { printf("aamake: %s\n", s); return 1; }
static int u32(unsigned long *v)
{
    unsigned char b[4];
    if (fread(b, 1, 4, pat) != 4) return -1;
    *v = b[0] | b[1] << 8 | (unsigned long)b[2] << 16 | (unsigned long)b[3] << 24;
    return 0;
}
int main(int c, char **v)
{
    unsigned long size, files, total, pieces, q, l, n, done, at, i; char name[41], path[360], *b; long jxe;
    if (c != 4) return bad("usage: aamake lsd.jxe PATCH OUTDIR");
    if (!(src = fopen(v[1], "rb"))) return bad("cannot open the menu software");
    if (!(pat = fopen(v[2], "rb"))) return bad("cannot open the patch");
    if (fread(buf, 1, 4, pat) != 4 || memcmp(buf, "AAP1", 4) || u32(&size) || u32(&files) || files > 16) return bad("this is not a patch");
    if (fseek(src, 0, SEEK_END) || (jxe = ftell(src)) < 0 || (unsigned long)jxe != size) return bad("the menu software is another version");
    while (files--) {
        if (fread(name, 1, 40, pat) != 40 || u32(&total) || u32(&pieces)) return bad("patch cut off");
        name[40] = 0; b = strrchr(name, '/'); b = b ? b + 1 : name;
        if (!*b || *b == '.' || strlen(v[3]) > 290 || total > 4000000) return bad("bad name or size in the patch");
        sprintf(path, "%s/%s", v[3], b);
        if (!(out = fopen(path, "wb"))) return bad("cannot write");
        for (done = 0; pieces--; done += l) {
            if (u32(&q) || u32(&l) || !l || l > sizeof buf || l > total - done) return bad("bad piece");
            if (q == 0xffffffffUL) { if (fread(buf, 1, l, pat) != l) return bad("patch cut off"); }
            else {
                if (q > size || l > size - q || u32(&n) || n > l) return bad("bad piece");
                if (fseek(src, (long)q, SEEK_SET) || fread(buf, 1, l, src) != l) return bad("cannot read the menu software");
                for (at = i = 0; i < n; i++) {
                    if (fread(ch, 1, 3, pat) != 3 || (at += ch[0] | ch[1] << 8) >= l) return bad("bad change");
                    buf[at] = ch[2];
                }
            }
            if (fwrite(buf, 1, l, out) != l) return bad("cannot write: full?");
        }
        if (done != total) return bad("wrong size");
        if (fclose(out)) return bad("cannot write: full?");
        printf("aamake: %s, %lu bytes\n", b, total);
    }
    return 0;
}
