/* The iPhone's trust, kept in a file so that Trust is tapped only once. It holds our private keys: readable by the owner only, never in a log. */
#ifndef CP_PAIRFILE_H
#define CP_PAIRFILE_H
#include "cp_plist.h"
struct pl *cp_pairfile_load(const char *path);                  /* NULL: none, or not usable */
int cp_pairfile_save(const char *path, const struct pl *rec);   /* 0 = saved; whole or not at all */
#endif
