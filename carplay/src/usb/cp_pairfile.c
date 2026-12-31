/* See cp_pairfile.h. Our own code. */
#include "cp_pairfile.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef O_BINARY
#define O_BINARY 0
#endif
struct pl *cp_pairfile_load(const char *path)
{
    FILE *f = path && *path ? fopen(path, "rb") : 0; char *b; size_t n; struct pl *r = 0; const char *need[] = { "RootCertificate", "RootPrivateKey" }; int i;
    if (!f) return 0;
    if ((b = malloc(65537)) != 0) { n = fread(b, 1, 65536, f); b[n] = 0; r = n ? pl_from_xml(b, n) : 0; memset(b, 0, n); free(b); }
    fclose(f);
    if (r) { size_t k; int ok = pl_get_string(r, "HostID") && pl_get_string(r, "SystemBUID"); for (i = 0; i < 2; i++) ok = ok && pl_get_data(r, need[i], &k); if (!ok) { pl_free(r); r = 0; } }
    return r;
}
int cp_pairfile_save(const char *path, const struct pl *rec)
{
    char t[300]; size_t n; char *x; int fd, ok;
    if (!path || !*path || strlen(path) > 280 || !(x = pl_to_xml(rec, &n))) return -1;
    snprintf(t, sizeof t, "%s.new", path); remove(t);
    fd = open(t, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, 0600);
    ok = fd >= 0 && write(fd, x, n) == (int)n; if (fd >= 0) ok = close(fd) == 0 && ok;
    memset(x, 0, n); free(x);
#ifdef _WIN32
    remove(path);
#endif
    if (ok && rename(t, path) == 0) return 0;
    remove(t); return -1;
}
