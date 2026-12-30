/*
 * A small XML property-list (plist) builder and parser: just the subset lockdown and iAP2
 * need — dict, string, bool, integer, data (kept as base64 text), array. Not a general plist
 * library. Our own code.
 */
#ifndef CP_PLIST_H
#define CP_PLIST_H

#include <stddef.h>

struct pl;

struct pl *pl_dict(void);
struct pl *pl_array(void);
struct pl *pl_string(const char *s);
struct pl *pl_bool(int b);
struct pl *pl_int(long long v);
struct pl *pl_data(const unsigned char *bytes, size_t len);   /* a <data> element (base64 on the wire) */

/* Adds key -> val to a dict (takes ownership of val). Replaces an existing key. 0 on success. */
int pl_set(struct pl *dict, const char *key, struct pl *val);
/* Appends val to an array (takes ownership). 0 on success. */
int pl_append(struct pl *arr, struct pl *val);

/* Readers. Return NULL / 0 when absent or the wrong type. */
const struct pl *pl_get(const struct pl *dict, const char *key);
const char *pl_get_string(const struct pl *dict, const char *key);
int pl_get_bool(const struct pl *dict, const char *key);
/* Reads an <integer> value under key into *out. 0 on success, -1 if absent or not an integer. */
int pl_get_int(const struct pl *dict, const char *key, long long *out);
const char *pl_string_value(const struct pl *node);   /* for a string node */
/* Returns the raw bytes of a <data> value under key (and its length), or NULL. */
const unsigned char *pl_get_data(const struct pl *dict, const char *key, size_t *len);

/* Introspection — lets a walker (e.g. the binary-plist codec) traverse any tree without the internals. */
enum pl_kind { PLK_DICT = 0, PLK_ARRAY, PLK_STRING, PLK_BOOL, PLK_INT, PLK_DATA };
int pl_kind(const struct pl *node);                          /* an enum pl_kind value, or -1 */
int pl_count(const struct pl *node);                         /* dict/array entry count, else 0 */
const char *pl_key_at(const struct pl *node, int i);         /* dict key i, or NULL */
const struct pl *pl_child_at(const struct pl *node, int i);  /* dict value / array item i, or NULL */
long long pl_int_value(const struct pl *node);               /* int/bool node value, else 0 */
int pl_bool_value(const struct pl *node);                    /* bool node value, else 0 */
const unsigned char *pl_data_value(const struct pl *node, size_t *len);  /* data node bytes, or NULL */

/* Serialises node as a full XML plist document (malloc'd, NUL-terminated; *len excludes NUL). */
char *pl_to_xml(const struct pl *node, size_t *len);
/* Parses an XML plist document. NULL on error. */
struct pl *pl_from_xml(const char *buf, size_t len);

void pl_free(struct pl *node);

#endif /* CP_PLIST_H */
