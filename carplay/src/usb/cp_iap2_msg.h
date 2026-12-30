/*
 * iAP2 control-session messages: the codec and the message/parameter IDs. An iAP2 message is
 *   40 40 | length(2) | message-id(2) | parameters...
 * and each parameter is
 *   length(2, incl this 4-byte header) | parameter-id(2) | data.
 * All big-endian. Messages travel as the payload of an iAP2 link data packet (see cp_iap2).
 *
 * The IDs below are from the public iAP2 description; they are grouped here so one place is
 * corrected if a real-iPhone log disagrees. Our own code.
 */
#ifndef CP_IAP2_MSG_H
#define CP_IAP2_MSG_H

#include <stddef.h>
#include <stdint.h>

/* Message IDs (control session). */
enum {
    IAP2_StartIdentification                     = 0x1D00, /* device -> accessory */
    IAP2_IdentificationInformation               = 0x1D01, /* accessory -> device */
    IAP2_IdentificationAccepted                  = 0x1D02, /* device -> accessory */
    IAP2_IdentificationRejected                  = 0x1D03, /* device -> accessory */
    IAP2_RequestAuthenticationCertificate        = 0xAA00, /* device -> accessory */
    IAP2_AuthenticationCertificate               = 0xAA01, /* accessory -> device */
    IAP2_RequestAuthenticationChallengeResponse  = 0xAA02, /* device -> accessory (challenge) */
    IAP2_AuthenticationResponse                  = 0xAA03, /* accessory -> device (signature) */
    IAP2_AuthenticationFailed                    = 0xAA04, /* device -> accessory */
    IAP2_AuthenticationSucceeded                 = 0xAA05, /* device -> accessory */
    /* CarPlay start (ids as used in cars by bmw-cic-mmi) */
    IAP2_CarPlayAvailability                     = 0x4300, /* device -> accessory */
    IAP2_CarPlayStartSession                     = 0x4301  /* accessory -> device */
};

/* Parameter IDs we use. Identification carries many; we send a small plausible subset. The
 * single-blob messages (certificate, challenge, response) carry their data as parameter 0. */
enum {
    IAP2_P_Name              = 0x0000,
    IAP2_P_ModelIdentifier   = 0x0001,
    IAP2_P_Manufacturer      = 0x0002,
    IAP2_P_SerialNumber      = 0x0003,
    IAP2_P_FirmwareVersion   = 0x0004,
    IAP2_P_Blob              = 0x0000   /* cert / challenge / signature payload */
};

struct iap2_param {
    uint16_t id;
    const uint8_t *data;
    size_t len;
};

/* Builds a message into out (cap bytes). Returns the message length, or 0 if it does not fit. */
size_t iap2_msg_build(uint8_t *out, size_t cap, uint16_t msgid,
                      const struct iap2_param *params, size_t nparams);

/* Reads the message id. Returns 0 on success, -1 if the bytes are not a valid message. */
int iap2_msg_id(const uint8_t *msg, size_t len, uint16_t *id);

/* Finds a parameter by id. Returns its data pointer (into msg) and sets *plen, or NULL. */
const uint8_t *iap2_msg_param(const uint8_t *msg, size_t len, uint16_t pid, size_t *plen);

#endif /* CP_IAP2_MSG_H */
