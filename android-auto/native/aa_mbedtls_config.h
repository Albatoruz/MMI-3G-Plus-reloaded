/* mbed TLS 3.6.7 configuration for aa-hu: TLS 1.2 client only, ECDHE-RSA / RSA, AES-GCM/CBC,
 * SHA-256/384, RSA-2048, P-256/384/521, X.509 + PEM parsing from files. Based on the BMW CIC project's
 * cicaa_config.h. No certificate date checks (the MMI clock may be unset; the phone certificate is
 * logged, not verified). On QNX (no /dev/random) the entropy comes from jitterentropy (AA_OWN_ENTROPY). */
#ifndef AA_MBEDTLS_CONFIG_H
#define AA_MBEDTLS_CONFIG_H

/* Legacy head-unit certificates (JVC Kenwood, DHU) encode UTCTime as YYMMDDhhmmss+/-HHMM:
 * enables the CIC's patch in library/x509.c (applied to a copy at build time). */
#define CICAA_X509_UTC_OFFSET

#define MBEDTLS_HAVE_TIME           /* time for TLS; no HAVE_TIME_DATE = no certificate expiry checks */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_FS_IO
#if defined(AA_OWN_ENTROPY)
#define MBEDTLS_NO_PLATFORM_ENTROPY
#endif
#if defined(__GNUC__) && __GNUC__ * 100 + __GNUC_MINOR__ < 304
#define MBEDTLS_CHECK_RETURN        /* gcc 3.3.5 does not know __warn_unused_result__ */
#endif
#define MBEDTLS_ERROR_C
#define MBEDTLS_VERSION_C

#define MBEDTLS_AES_C
#define MBEDTLS_GCM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_CIPHER_PADDING_PKCS7
#define MBEDTLS_MD_C
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C

#define MBEDTLS_BIGNUM_C
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_SECP521R1_ENABLED
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_ECDH_C

#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C

#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C

#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_ENCRYPT_THEN_MAC
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE
#define MBEDTLS_SSL_SERVER_NAME_INDICATION

#endif
