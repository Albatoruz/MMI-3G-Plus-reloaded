/*
 * mbed TLS 3.6.7 configuration for the CarPlay program (separate from Android Auto's
 * aa_mbedtls_config.h, which is a TLS-1.2 RSA/ECDHE client and does NOT enable ECDSA).
 *
 * This first cut enables only what MFi authentication needs: parse a P-256 private key
 * from an unencrypted PKCS#8 file, and make a raw ECDSA signature. The AirPlay layer
 * will later add AES/GCM, ChaCha20-Poly1305, SHA-512, CTR_DRBG + entropy and X.509.
 * Kept minimal on purpose so the early PC tests build in seconds.
 */
#ifndef CP_MBEDTLS_CONFIG_H
#define CP_MBEDTLS_CONFIG_H

/* Big numbers and the P-256 curve. */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED

/* ECDSA signing (what the MFi challenge needs). */
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECDH_C                 /* pulled in by the ECC key plumbing */

/* ASN.1 + OID + the public-key layer, to read identity.pk8 (PKCS#8 DER). */
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C

/* Hashing: the challenge is a SHA-256 digest. */
#define MBEDTLS_MD_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA1_C      /* the certificate subjectKeyIdentifier is a SHA-1 of the public key */

/* RSA + X.509, for the lockdown pairing record ("Trust this computer"): two RSA keys and
 * three certificates (root CA, host, device), written and re-parsed as PEM. */
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_GENPRIME
#define MBEDTLS_PK_WRITE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_PEM_WRITE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CREATE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_CRT_WRITE_C

/* Deterministic random bit generator for key generation and certificate signing. Seeded by a
 * caller-supplied source (jitterentropy on the MMI, like Android Auto). */
#define MBEDTLS_AES_C
#define MBEDTLS_CTR_DRBG_C

/* TLS 1.2 for the lockdown session (StartSession EnableSessionSSL). Same shape as Android Auto's
 * client config: ECDHE-RSA / RSA, AES-GCM and AES-CBC, SHA-256/384. Server side too, only so the
 * PC loopback test can stand in for the iPhone; the MMI uses the client. The peer is already
 * pinned by pairing, so cp_tls authenticates with the pair record's root identity and does not
 * verify a CA. */
#define MBEDTLS_CIPHER_C
#define MBEDTLS_GCM_C
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_CIPHER_PADDING_PKCS7
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C
/* AirPlay pairing (cp_apcrypto) */
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_CHACHA20_C
#define MBEDTLS_POLY1305_C
#define MBEDTLS_CHACHAPOLY_C
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_SRV_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_ENCRYPT_THEN_MAC
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE

/* Readable error strings while we develop. */
#define MBEDTLS_ERROR_C

/* Platform abstraction for calloc/free etc. (required on Windows; harmless on QNX). */
#define MBEDTLS_PLATFORM_C

/* No platform entropy here: the caller supplies the random source (the test uses a
 * simple one; on the MMI it will be the jitterentropy DRBG that Android Auto already uses). */
#define MBEDTLS_NO_PLATFORM_ENTROPY

/* check_config.h is run by build_info.h after this file; do not include it here. */

#endif /* CP_MBEDTLS_CONFIG_H */
