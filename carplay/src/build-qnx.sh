#!/bin/sh
# MMI (QNX 6.3.2, SH4 little endian) build of the CarPlay components, toolchain in C:\QNX632.
# Proves the code cross-compiles for the target; the binaries run on the MMI, not on the PC.
# (Randomness on the MMI comes from the jitterentropy DRBG that Android Auto already carries;
#  the bundled test uses a simple source and is for the build check only.)
set -eu
cd "$(dirname "$0")"                                  # carplay/src
export QNX_HOST='C:\QNX632\host\win32\x86' QNX_TARGET='C:\QNX632\target\qnx6'
export PATH="$PATH:/c/QNX632/host/win32/x86/usr/bin"
CC="sh-unknown-nto-qnx6.3.0-gcc -ml -m4"
STRIP=sh-unknown-nto-qnx6.3.0-strip
MB=../third_party/mbedtls-3.6.7
OUT=out/qnx
[ -d "$MB/library" ] || { echo "mbed TLS not vendored yet: see third_party/README"; exit 1; }
CF="-Os -Wall -std=gnu99 -D_QNX_SOURCE -I. -Inet -I$MB/include -I$MB/library -DMBEDTLS_CONFIG_FILE=<cp_mbedtls_config.h>"
mkdir -p "$OUT/mbedtls"

# Jitterentropy 3.7.0 (BSD) — strong entropy on the MMI (no /dev/random). Upstream requires -O0 for the
# noise collectors. Built cached. The SH timer adapter is third_party/jitterentropy/qnx-jitter-timer.h,
# pulled in by jitterentropy-base-user.h for __QNXNTO__ && __SH__.
JE=../third_party/jitterentropy
mkdir -p "$OUT/jent"
if [ ! -f "$OUT/jent/.done" ]; then
    for b in jitterentropy-base jitterentropy-gcd jitterentropy-health jitterentropy-noise \
             jitterentropy-sha3 jitterentropy-status jitterentropy-timer; do
        $CC -O0 -std=gnu99 -w -I"$JE" -c "$JE/src/$b.c" -o "$OUT/jent/$b.o"
    done
    # the mbed TLS entropy glue over jitterentropy (needs the jitterentropy include path, -O0 like upstream)
    $CC -O0 -std=gnu99 -D_QNX_SOURCE -w -I"$JE" -c net/entropy_qnx.c -o "$OUT/jent/entropy_qnx.o"
    touch "$OUT/jent/.done"
fi
# Entropy/RNG every cp_pair.c / cp_tls.c target links: cp_entropy.c (compiled per target with $CF) plus
# the prebuilt jitterentropy + glue objects. The MMI has no /dev/random, so this is the real source.
ENT="net/cp_entropy.c $OUT/jent/*.o"
ENTINC=""

MBFILES="bignum bignum_core constant_time ecp ecp_curves ecdh ecdsa \
         pk pk_wrap pk_ecc pkparse pkwrite asn1parse asn1write oid \
         md sha1 sha256 platform platform_util error \
         rsa rsa_alt_helpers pem base64 ctr_drbg aes \
         x509 x509_create x509write x509write_crt x509_crt \
         ssl_tls ssl_msg ssl_ciphersuites ssl_client ssl_tls12_client ssl_tls12_server cipher cipher_wrap gcm sha512 chacha20 poly1305 chachapoly"
if [ ! -f "$OUT/mbedtls/.done4" ]; then
    for b in $MBFILES; do
        $CC $CF -w -c "$MB/library/$b.c" -o "$OUT/mbedtls/$b.o"
    done
    $CC $CF -O2 -w -c "$MB/library/poly1305.c" -o "$OUT/mbedtls/poly1305.o"      # guards every picture: fast, not small
    touch "$OUT/mbedtls/.done4"
fi

$CC $CF -c mfi/mfi_local.c -o "$OUT/mfi_local.o"
$CC $CF -c mfi/test_mfi.c  -o "$OUT/test_mfi.o"
$CC -o "$OUT/test_mfi" "$OUT/test_mfi.o" "$OUT/mfi_local.o" "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/test_mfi"
echo "built $OUT/test_mfi (SH4 ELF for the MMI)"

# CarPlay USB role switch for the MMI: the real driver, linked against libusbdi (no fake).
$CC $CF -Iusb -o "$OUT/cp-roleswitch" usb/cp_usb_qnx.c usb/test/test_roleswitch.c -lusbdi
$STRIP "$OUT/cp-roleswitch"
echo "built $OUT/cp-roleswitch (SH4 ELF for the MMI)"

# usbmux layer: portable C, cross-compiled for the MMI (transport is plugged in separately).
$CC $CF -Iusb -o "$OUT/cp-mux-test" usb/cp_mux.c usb/test/fake_phone_mux.c usb/test/test_mux.c
$STRIP "$OUT/cp-mux-test"
echo "built $OUT/cp-mux-test (SH4 ELF for the MMI)"

# cp_lockdown pulls in cp_pair (RSA/X.509) and the cp_tls seam; its tests link mbed TLS and the
# pass-through TLS stub (test-only; the real TLS is a separate file).
LOCKDOWN_SRC="usb/cp_mux.c usb/cp_plist.c usb/cp_lockdown.c usb/cp_pair.c usb/cp_pairfile.c usb/test/cp_tls_stub.c usb/test/fake_phone_mux.c $ENT"

# lockdown messages, cross-compiled for the MMI.
$CC $CF -Iusb -o "$OUT/cp-lockdown-test" \
    $LOCKDOWN_SRC usb/test/test_lockdown.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-lockdown-test"
echo "built $OUT/cp-lockdown-test (SH4 ELF for the MMI)"

# lockdown pairing identity (RSA + X.509), cross-compiled for the MMI.
$CC $CF $ENTINC -Iusb -o "$OUT/cp-pair-test" usb/cp_pair.c usb/cp_pairfile.c usb/cp_plist.c $ENT usb/test/test_pair.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-pair-test"
echo "built $OUT/cp-pair-test (SH4 ELF for the MMI)"

# lockdown pairing flow (Pair / StartSession / StartService), cross-compiled for the MMI.
$CC $CF -Iusb -o "$OUT/cp-pairflow-test" \
    $LOCKDOWN_SRC usb/test/test_pairflow.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-pairflow-test"
echo "built $OUT/cp-pairflow-test (SH4 ELF for the MMI)"

# real TLS session (cp_tls.c), cross-compiled for the MMI.
$CC $CF $ENTINC -Iusb -o "$OUT/cp-tls-test" \
    usb/cp_tls.c usb/cp_pair.c usb/cp_pairfile.c usb/cp_plist.c $ENT usb/test/test_tls.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-tls-test"
echo "built $OUT/cp-tls-test (SH4 ELF for the MMI)"

# Whole-chain CarPlay bring-up skeleton: role switch -> usbmux bulk pipes -> mux -> lockdown ->
# Pair/StartSession(real TLS)/StartService. libusbdi + real cp_tls; runs on the car only.
# CarKit service channel (cp_carkit), cross-compiled for the MMI.
$CC $CF $ENTINC -Iusb -o "$OUT/cp-carkit-test" \
    usb/cp_carkit.c usb/cp_mux.c usb/cp_plist.c usb/cp_tls.c $ENT usb/test/fake_phone_mux.c \
    usb/test/test_carkit.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-carkit-test"
echo "built $OUT/cp-carkit-test (SH4 ELF for the MMI)"

# iAP2 link layer (cp_iap2), cross-compiled for the MMI. No TLS/crypto.
$CC $CF -Iusb -o "$OUT/cp-iap2-test" \
    usb/cp_iap2.c usb/test/fake_iap2.c usb/test/test_iap2.c -lm
$STRIP "$OUT/cp-iap2-test"
echo "built $OUT/cp-iap2-test (SH4 ELF for the MMI)"

# iAP2 identification + authentication with the real MFi identity, cross-compiled for the MMI.
$CC $CF -Iusb -Imfi -o "$OUT/cp-iap2auth-test" \
    usb/cp_iap2.c usb/cp_iap2_auth.c usb/cp_iap2_msg.c mfi/mfi_local.c \
    usb/test/fake_iap2_device.c usb/test/test_iap2auth.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-iap2auth-test"
echo "built $OUT/cp-iap2auth-test (SH4 ELF for the MMI)"

# CarPlay session bootstrap (CarPlayAvailability -> CarPlayStartSession), cross-compiled for the MMI.
$CC $CF -Iusb -Imfi -o "$OUT/cp-carplay-session-test" \
    usb/cp_iap2.c usb/cp_iap2_auth.c usb/cp_iap2_msg.c usb/cp_carplay_session.c mfi/mfi_local.c \
    usb/test/fake_iap2_device.c usb/test/test_carplay_session.c "$OUT/mbedtls"/*.o -lm -lsocket
$STRIP "$OUT/cp-carplay-session-test"
echo "built $OUT/cp-carplay-session-test (SH4 ELF for the MMI)"

# CDC-NCM framing (cp_ncm), cross-compiled for the MMI. No TLS/crypto.
$CC $CF -Iusb -o "$OUT/cp-ncm-test" \
    usb/cp_ncm.c usb/test/fake_ncm.c usb/test/test_ncm.c -lm
$STRIP "$OUT/cp-ncm-test"
echo "built $OUT/cp-ncm-test (SH4 ELF for the MMI)"

# lwIP (vendored, BSD): NO_SYS IPv6 raw API, our config in net/. Cached objects.
LW=../third_party/lwip
LWINC="-I$LW/src/include -Inet"
LWFILES="core/init core/def core/mem core/memp core/netif core/pbuf core/ip core/inet_chksum \
         core/timeouts core/stats core/sys core/tcp core/tcp_in core/tcp_out core/udp core/raw \
         core/ipv6/ip6 core/ipv6/ip6_addr core/ipv6/ip6_frag core/ipv6/icmp6 core/ipv6/nd6 \
         core/ipv6/mld6 core/ipv6/ethip6 core/ipv6/inet6 netif/ethernet"
mkdir -p "$OUT/lwip"
if [ ! -f "$OUT/lwip/.done5" ]; then
    for f in $LWFILES; do $CC -O2 -w $LWINC -c "$LW/src/$f.c" -o "$OUT/lwip/$(basename "$f").o"; done
    touch "$OUT/lwip/.done5"
fi

# lwIP over NCM (cp_netif), cross-compiled for the MMI.
$CC -Os -Wall -std=gnu99 -D_QNX_SOURCE $LWINC -Iusb -o "$OUT/cp-netif-test" \
    net/cp_netif.c net/cp_lwip_port.c usb/cp_ncm.c usb/test/fake_ncm.c net/test_netif.c \
    "$OUT/lwip"/*.o -lsocket -lm
$STRIP "$OUT/cp-netif-test"
echo "built $OUT/cp-netif-test (SH4 ELF for the MMI)"

# AirPlay control server over lwIP TCP (loopback round-trip).
$CC $CF $LWINC -Imfi -Iairplay -Iusb -o "$OUT/cp-apserver-test" \
    airplay/cp_apserver.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c \
    usb/cp_plist.c net/cp_lwip_port.c airplay/test/test_apserver.c "$OUT/lwip"/*.o $ENT "$OUT/mbedtls"/*.o -lsocket -lm
$STRIP "$OUT/cp-apserver-test"
echo "built $OUT/cp-apserver-test (SH4 ELF for the MMI)"

# CarPlay video sink (avilive + narrow) cross-compiled for the MMI.
$CC $CF -Ivideo -o "$OUT/cp-video-test" \
    video/cp_video.c video/cp_h264.c video/cplive.c dsp/cp_dress.c video/test/test_video.c -lm
$STRIP "$OUT/cp-video-test"
echo "built $OUT/cp-video-test (SH4 ELF for the MMI)"

# AirPlay RTSP/HTTP control codec (cp_rtsp), cross-compiled for the MMI.
$CC $CF -Iairplay -o "$OUT/cp-rtsp-test" \
    airplay/cp_rtsp.c airplay/test/test_rtsp.c -lm
$STRIP "$OUT/cp-rtsp-test"
echo "built $OUT/cp-rtsp-test (SH4 ELF for the MMI)"

# Binary plists (cp_bplist) + the /info reply (cp_airplay), cross-compiled for the MMI.
$CC $CF -Imfi -Iairplay -Iusb -o "$OUT/cp-bplist-test" \
    airplay/cp_bplist.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_fairplay.c usb/cp_plist.c airplay/test/test_bplist.c $ENT "$OUT/mbedtls"/*.o -lsocket -lm
$STRIP "$OUT/cp-bplist-test"
echo "built $OUT/cp-bplist-test (SH4 ELF for the MMI)"

# FairPlay /fp-setup framing (cp_fairplay) + cp_airplay path, cross-compiled for the MMI. Stub provider.
$CC $CF -Imfi -Iairplay -Iusb -o "$OUT/cp-fairplay-test" \
    airplay/cp_fairplay.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c usb/cp_plist.c airplay/test/test_fairplay.c $ENT "$OUT/mbedtls"/*.o -lsocket -lm
$STRIP "$OUT/cp-fairplay-test"
echo "built $OUT/cp-fairplay-test (SH4 ELF for the MMI)"

# AirPlay SETUP / RECORD / TEARDOWN control flow, cross-compiled for the MMI.
$CC $CF -Imfi -Iairplay -Iusb -o "$OUT/cp-setup-test" \
    airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c usb/cp_plist.c airplay/test/test_setup.c $ENT "$OUT/mbedtls"/*.o -lsocket -lm
$STRIP "$OUT/cp-setup-test"
echo "built $OUT/cp-setup-test (SH4 ELF for the MMI)"

$CC $CF -D_LARGEFILE64_SOURCE -O2 $LWINC $ENTINC -Iusb -Imfi -Iairplay -Ivideo -Ikeys -o "$OUT/cp-stack" keys/cp_keys.c \
    airplay/cp_apmedia.c video/cp_video_car.c video/cp_h264.c video/livefile_qnx.c video/cplive.c dsp/cp_dress.c video/chipctl.c video/proc.c video/cpdsp_qnx.c video/vchip.c \
    usb/cp_usb_qnx.c usb/cp_usb_mux.c usb/cp_usb_ncm.c usb/cp_usb_rx.c usb/cp_ehci_look_qnx.c usb/cp_mux.c usb/cp_ncm.c usb/cp_plist.c \
    usb/cp_lockdown.c usb/cp_pair.c usb/cp_pairfile.c usb/cp_tls.c \
    usb/cp_carkit.c usb/cp_iap2.c usb/cp_iap2_auth.c usb/cp_iap2_msg.c usb/cp_carplay_session.c mfi/mfi_local.c \
    airplay/cp_apserver.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c \
    net/cp_netif.c net/cp_lwip_port.c $ENT usb/test/test_stack.c \
    "$OUT/mbedtls"/*.o "$OUT/lwip"/*.o -lusbdi -lsocket -lm
$STRIP "$OUT/cp-stack"
echo "built $OUT/cp-stack (SH4 ELF for the MMI)"

# The chip player, exactly Android Auto's, and a tool that plays a recording through the CarPlay picture path.
$CC $CF -D_LARGEFILE64_SOURCE -O2 -Ivideo -o "$OUT/cp-chip" video/chipplay.c video/vchip.c video/vchip_qnx.c \
    video/iomplay_qnx.c video/lmshow_qnx.c video/camwatch.c video/camwatch_qnx.c
$CC $CF -D_LARGEFILE64_SOURCE -O2 -Ivideo -o "$OUT/cp-video-replay" video/test/video_replay.c video/cp_video_car.c \
    video/cp_h264.c video/livefile_qnx.c video/cplive.c dsp/cp_dress.c video/chipctl.c video/proc.c \
    video/cpdsp_qnx.c video/vchip.c -lm
$STRIP "$OUT/cp-chip" "$OUT/cp-video-replay"
echo "built $OUT/cp-chip and cp-video-replay"

# Our decoder on the video chip: the loader (cpdsp_qnx.c takes in vchip_qnx.c and cpdsp.c)
$CC $CF -D_LARGEFILE64_SOURCE -O2 -Ivideo -o "$OUT/cp-dsp" video/cpdsp_main.c video/cpdsp_qnx.c video/vchip.c video/iomplay_qnx.c
$STRIP "$OUT/cp-dsp"
echo "built $OUT/cp-dsp"

# AirPlay pairing's cryptography on the MMI itself: right answers, and how long they take
$CC $CF -O2 $ENTINC -Iairplay -o "$OUT/cp-crypto-test" airplay/cp_apcrypto.c $ENT airplay/test/test_apcrypto.c "$OUT/mbedtls"/*.o -lsocket -lm
$STRIP "$OUT/cp-crypto-test"
echo "built $OUT/cp-crypto-test"
