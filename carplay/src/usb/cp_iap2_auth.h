/*
 * iAP2 identification + authentication, the control-session exchange that proves the car is an
 * approved Apple accessory. This is where the MFi identity (src/mfi) is finally used against a
 * real iPhone:
 *
 *   iPhone -> StartIdentification
 *   car    -> IdentificationInformation (who we are)
 *   iPhone -> IdentificationAccepted
 *   iPhone -> RequestAuthenticationCertificate
 *   car    -> AuthenticationCertificate (our MFi certificate, sent as-is)
 *   iPhone -> RequestAuthenticationChallengeResponse (a 32-byte challenge)
 *   car    -> AuthenticationResponse (challenge signed by src/mfi: raw r||s)
 *   iPhone -> AuthenticationSucceeded | AuthenticationFailed
 *
 * Runs over an open iAP2 link (cp_iap2). Our own code; the message/parameter IDs live in
 * cp_iap2_msg.h. Whether Apple accepts the software identity is answered only on the car.
 */
#ifndef CP_IAP2_AUTH_H
#define CP_IAP2_AUTH_H

#include "cp_iap2.h"
#include "cp_mfi.h"

/* Drives identification then authentication to completion. Returns 0 on AuthenticationSucceeded,
 * -1 on rejection/failure/timeout/error. */
int cp_iap2_authenticate(struct cp_iap2 *link, struct cp_mfi *mfi, int usb_iface, int timeout_ms);

#endif /* CP_IAP2_AUTH_H */
