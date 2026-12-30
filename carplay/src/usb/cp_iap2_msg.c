/* iAP2 control-session message codec. See cp_iap2_msg.h. Our own code. */
#include "cp_iap2_msg.h"

#include <string.h>

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

size_t iap2_msg_build(uint8_t *out, size_t cap, uint16_t msgid,
                      const struct iap2_param *params, size_t nparams)
{
    size_t off = 6, i;
    if (cap < 6) return 0;
    out[0] = 0x40; out[1] = 0x40;
    put16(out + 4, msgid);
    for (i = 0; i < nparams; i++) {
        size_t plen = 4 + params[i].len;
        if (off + plen > cap || plen > 0xFFFF) return 0;
        put16(out + off, (uint16_t)plen);
        put16(out + off + 2, params[i].id);
        if (params[i].len) memcpy(out + off + 4, params[i].data, params[i].len);
        off += plen;
    }
    if (off > 0xFFFF) return 0;
    put16(out + 2, (uint16_t)off);
    return off;
}

int iap2_msg_id(const uint8_t *msg, size_t len, uint16_t *id)
{
    size_t total;
    if (len < 6 || msg[0] != 0x40 || msg[1] != 0x40) return -1;
    total = get16(msg + 2);
    if (total < 6 || total > len) return -1;
    if (id) *id = get16(msg + 4);
    return 0;
}

const uint8_t *iap2_msg_param(const uint8_t *msg, size_t len, uint16_t pid, size_t *plen)
{
    size_t total, off;
    if (len < 6 || msg[0] != 0x40 || msg[1] != 0x40) return NULL;
    total = get16(msg + 2);
    if (total < 6 || total > len) return NULL;
    for (off = 6; off + 4 <= total; ) {
        size_t l = get16(msg + off);
        uint16_t id = get16(msg + off + 2);
        if (l < 4 || off + l > total) return NULL;
        if (id == pid) { if (plen) *plen = l - 4; return msg + off + 4; }
        off += l;
    }
    return NULL;
}
