/* TLS random seed on the MMI (no /dev/random): Jitterentropy 3.7.0 with the SSH project's QNX SH timer
 * adapter (same flags as their jitter-egd, which runs on an MMI 3G+). Compiled -O0 like upstream requires
 * for the noise code. mbed TLS calls aa_entropy() as a strong entropy source. */
#include <stddef.h>
#include "jitterentropy.h"

static struct rand_data *collector;

int aa_entropy(void *data, unsigned char *out, size_t len, size_t *olen)
{
    const unsigned flags = JENT_FORCE_FIPS | JENT_DISABLE_INTERNAL_TIMER;
    ssize_t r;
    (void)data;
    *olen = 0;
    if (!collector) {
        if (jent_entropy_init_ex(3, flags)) return -1;
        collector = jent_entropy_collector_alloc(3, flags);
        if (!collector) return -1;
    }
    r = jent_read_entropy(collector, (char *)out, len);
    if (r < 0) return -1;
    *olen = (size_t)r;
    return 0;
}
