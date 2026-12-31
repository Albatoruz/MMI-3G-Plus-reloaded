/*
 * The lockdown pairing identity ("Trust this computer"). Generates what the accessory keeps
 * per phone: two RSA-2048 keys (a private root CA and a host key) and three PEM certificates —
 * a self-signed root, a host certificate, and a device certificate built from the iPhone's own
 * public key, both signed by the root. These go into the PairRecord that the Pair request sends;
 * the phone then shows the "Trust This Computer?" prompt.
 *
 * The record is a plist dict with RootCertificate, HostCertificate, DeviceCertificate,
 * RootPrivateKey, HostPrivateKey (all <data> PEM), HostID and SystemBUID (strings).
 *
 * Built on mbed TLS (same library as src/mfi/). The identity is generated fresh and kept local;
 * nothing here is shared or published.
 */
#ifndef CP_PAIR_H
#define CP_PAIR_H

#include <stddef.h>
#include "cp_plist.h"

/* Generates a pair record from the iPhone's public key (PEM, as lockdown GetValue
 * "DevicePublicKey" returns it). On success returns 0 and sets *out to a new dict (free with
 * pl_free). system_buid is a stable per-head-unit UUID string. */
int cp_pair_generate(struct pl **out, const unsigned char *device_pubkey_pem, size_t len,
                     const char *system_buid);

/* Starts making the keys for cp_pair_generate in the background; call it early. Not needed, only faster. One pairing at a time. */
void cp_pair_prepare(void);
int cp_pair_prepared(void);      /* 1: finished (or never started) */

#endif /* CP_PAIR_H */
