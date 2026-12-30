/*
 * Apple binary property list (bplist00) read/write, over the same value tree as cp_plist.
 * AirPlay's /info reply and SETUP request/response bodies are binary plists, so we need to build
 * them (for our replies) and read them (for the iPhone's requests). The XML cp_plist stays for
 * lockdown; this is the binary wire form. Clean-room from the public bplist format. Our own code.
 *
 * Supported object types: dict, array, ASCII/UTF-16 string, int, bool, data (reals are read as 0;
 * CarPlay control plists do not rely on them). No object deduplication on write (trees are small).
 */
#ifndef CP_BPLIST_H
#define CP_BPLIST_H

#include <stddef.h>
#include "cp_plist.h"

/* Serialise a value tree as a bplist00 document. malloc'd; caller frees. NULL on error. */
unsigned char *bp_write(const struct pl *root, size_t *len);

/* Parse a bplist00 document into a value tree. NULL on error. Caller pl_free()s the result. */
struct pl *bp_read(const unsigned char *buf, size_t len);

#endif /* CP_BPLIST_H */
