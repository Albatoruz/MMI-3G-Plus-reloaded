/* Randomness for CarPlay crypto. See cp_entropy.h. */
#include "cp_entropy.h"

#include "mbedtls/ctr_drbg.h"

#include <string.h>

#if defined(__QNXNTO__)
/* On the MMI: Jitterentropy (see src/net/entropy_qnx.c, built from third_party/jitterentropy). */
int aa_entropy(void *data, unsigned char *out, size_t len, size_t *olen);

int cp_entropy(void *ctx, unsigned char *out, size_t len)
{
    size_t got = 0;
    (void)ctx;
    while (got < len) {
        size_t ol = 0;
        if (aa_entropy(0, out + got, len - got, &ol) != 0 || ol == 0) return -1;
        got += ol;
    }
    return 0;
}
#else
/* PC test fallback: timing jitter + clock + an address, whitened by hashing through CTR_DRBG's own
 * reseed. NOT cryptographically strong — for offline protocol tests only. The car build never uses this. */
#include <time.h>
int cp_entropy(void *ctx, unsigned char *out, size_t len)
{
    static unsigned long c = 0x12345678UL;
    size_t i;
    (void)ctx;
    for (i = 0; i < len; i++) {
        volatile unsigned long j = 0;
        unsigned k;
        for (k = 0; k < 17; k++) j += k * k;           /* a little loop jitter */
        c = c * 1103515245UL + 12345UL
          ^ (unsigned long)clock() ^ (unsigned long)time(NULL) ^ (unsigned long)(size_t)&j ^ j;
        out[i] = (unsigned char)(c >> 17);
    }
    return 0;
}
#endif

#include <pthread.h>
int cp_rng(void *ctx, unsigned char *out, size_t len)      /* cp-stack asks from two threads */
{
    static mbedtls_ctr_drbg_context drbg; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
    static int ready = 0; int r = 0;
    (void)ctx;
    pthread_mutex_lock(&mx);
    if (!ready) {
        mbedtls_ctr_drbg_init(&drbg);
        r = mbedtls_ctr_drbg_seed(&drbg, cp_entropy, NULL, (const unsigned char *)"cp-rng", 6);
        if (!r) ready = 1;
    }
    while (!r && len) { size_t k = len > MBEDTLS_CTR_DRBG_MAX_REQUEST ? MBEDTLS_CTR_DRBG_MAX_REQUEST : len; r = mbedtls_ctr_drbg_random(&drbg, out, k); out += k; len -= k; }
    pthread_mutex_unlock(&mx);
    return r ? -1 : 0;
}
