#!/bin/sh
# PC (Windows / MinGW-w64) build of the CarPlay components we can test without a car.
# Self-contained inside carplay/: mbed TLS is the vendored copy in carplay/third_party, the
# Android Auto tree is never read directly. First target: the MFi signer and its offline test.
set -eu
cd "$(dirname "$0")"                                  # carplay/src
GCC=/c/QNX632-work/winlibs/mingw64/bin/gcc.exe
MB=../third_party/mbedtls-3.6.7
OUT=out/pc
[ -d "$MB/library" ] || { echo "mbed TLS not vendored yet: see third_party/README"; exit 1; }
CF="-O1 -Wall -Wno-misleading-indentation -Wno-parentheses -I. -Inet -I$MB/include -I$MB/library -DMBEDTLS_CONFIG_FILE=<cp_mbedtls_config.h>"
# Shared entropy/RNG source (PC: weak dev fallback; the MMI build adds jitterentropy). Any target that
# links cp_pair.c or cp_tls.c must also link $ENT.
ENT="net/cp_entropy.c"
mkdir -p "$OUT/mbedtls"

# mbed TLS subset: ECDSA (MFi) + RSA/X.509/PEM/DRBG (lockdown pairing). Cached.
MBFILES="bignum bignum_core constant_time ecp ecp_curves ecdh ecdsa \
         pk pk_wrap pk_ecc pkparse pkwrite asn1parse asn1write oid \
         md sha1 sha256 platform platform_util error \
         rsa rsa_alt_helpers pem base64 ctr_drbg aes \
         x509 x509_create x509write x509write_crt x509_crt \
         ssl_tls ssl_msg ssl_ciphersuites ssl_client ssl_tls12_client ssl_tls12_server cipher cipher_wrap gcm sha512 chacha20 poly1305 chachapoly"
if [ ! -f "$OUT/mbedtls/.done3" ]; then
    for b in $MBFILES; do
        $GCC $CF -w -c "$MB/library/$b.c" -o "$OUT/mbedtls/$b.o"
    done
    touch "$OUT/mbedtls/.done3"
fi

$GCC $CF -std=gnu99 -c mfi/mfi_local.c -o "$OUT/mfi_local.o"
$GCC $CF -std=gnu99 -c mfi/test_mfi.c  -o "$OUT/test_mfi.o"
$GCC -o "$OUT/test_mfi.exe" "$OUT/test_mfi.o" "$OUT/mfi_local.o" "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_mfi.exe"

# CarPlay USB role switch, against the fake stack.
$GCC -O1 -Wall -Iusb -Iusb/test -o "$OUT/test_roleswitch.exe" \
    usb/cp_usb_qnx.c usb/cp_usb_mux.c usb/cp_usb_ncm.c usb/cp_usb_rx.c usb/cp_ehci_look_qnx.c usb/cp_ncm.c usb/test/fake_usbd.c usb/test/test_roleswitch.c -static -lpthread -lwinmm
echo "built $OUT/test_roleswitch.exe"

# usbmux layer, against the fake iPhone.
$GCC -O1 -Wall -Iusb -o "$OUT/test_mux.exe" usb/cp_mux.c usb/test/fake_phone_mux.c usb/test/test_mux.c -static
echo "built $OUT/test_mux.exe"

# cp_lockdown now pulls in cp_pair (RSA/X.509) and the cp_tls seam, so its tests link mbed TLS
# and the pass-through TLS stub (src/usb/test/cp_tls_stub.c; real TLS is a separate file).
LOCKDOWN_SRC="usb/cp_mux.c usb/cp_plist.c usb/cp_lockdown.c usb/cp_pair.c usb/cp_pairfile.c usb/test/cp_tls_stub.c usb/test/fake_phone_mux.c $ENT"

# lockdown messages (QueryType/GetValue) over usbmux, against a fake lockdown service.
$GCC $CF -Iusb -o "$OUT/test_lockdown.exe" \
    $LOCKDOWN_SRC usb/test/test_lockdown.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_lockdown.exe"

# lockdown pairing identity (RSA keys + root/host/device certificates).
$GCC $CF -Iusb -o "$OUT/test_pair.exe" \
    usb/cp_pair.c usb/cp_pairfile.c usb/cp_plist.c $ENT usb/test/test_pair.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_pair.exe"

# lockdown pairing flow: Pair ("Trust this computer") / StartSession / StartService.
$GCC $CF -Iusb -o "$OUT/test_pairflow.exe" \
    $LOCKDOWN_SRC usb/test/test_pairflow.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_pairflow.exe"

# real TLS session (cp_tls.c): our client vs an mbed TLS server over an in-memory pipe.
$GCC $CF -Iusb -o "$OUT/test_tls.exe" \
    usb/cp_tls.c usb/cp_pair.c usb/cp_pairfile.c usb/cp_plist.c $ENT usb/test/test_tls.c "$OUT/mbedtls"/*.o -static -lws2_32 -lpthread
echo "built $OUT/test_tls.exe"

# CarKit service channel (cp_carkit): second-connection connect + byte round-trip over the fake.
$GCC $CF -Iusb -o "$OUT/test_carkit.exe" \
    usb/cp_carkit.c usb/cp_mux.c usb/cp_plist.c usb/cp_tls.c $ENT usb/test/fake_phone_mux.c \
    usb/test/test_carkit.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_carkit.exe"

# iAP2 link layer (cp_iap2): link sync + control-session round-trip over a fake iPhone. No TLS/crypto.
$GCC $CF -Iusb -o "$OUT/test_iap2.exe" \
    usb/cp_iap2.c usb/test/fake_iap2.c usb/test/test_iap2.c -static
echo "built $OUT/test_iap2.exe"

# iAP2 identification + authentication with the REAL MFi identity (src/mfi); the fake iPhone
# verifies our signature. This exercises the supplied Certs end to end.
$GCC $CF -std=gnu99 -Iusb -Imfi -o "$OUT/test_iap2auth.exe" \
    usb/cp_iap2.c usb/cp_iap2_auth.c usb/cp_iap2_msg.c mfi/mfi_local.c \
    usb/test/fake_iap2_device.c usb/test/test_iap2auth.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_iap2auth.exe"

# CarPlay session bootstrap (iAP2 CarPlayAvailability -> CarPlayStartSession).
$GCC $CF -std=gnu99 -Iusb -Imfi -o "$OUT/test_carplay_session.exe" \
    usb/cp_iap2.c usb/cp_iap2_auth.c usb/cp_iap2_msg.c usb/cp_carplay_session.c mfi/mfi_local.c \
    usb/test/fake_iap2_device.c usb/test/test_carplay_session.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_carplay_session.exe"

# CDC-NCM framing (cp_ncm): NTB wrap/unwrap + frame round-trip over a fake peer. No TLS/crypto.
$GCC $CF -Iusb -o "$OUT/test_ncm.exe" \
    usb/cp_ncm.c usb/test/fake_ncm.c usb/test/test_ncm.c -static
echo "built $OUT/test_ncm.exe"

# lwIP (vendored, BSD): NO_SYS, IPv6-only raw API. Our config is net/lwipopts.h + net/arch/cc.h. Cached.
LW=../third_party/lwip
LWINC="-I$LW/src/include -Inet"
LWFILES="core/init core/def core/mem core/memp core/netif core/pbuf core/ip core/inet_chksum \
         core/timeouts core/stats core/sys core/tcp core/tcp_in core/tcp_out core/udp core/raw \
         core/ipv6/ip6 core/ipv6/ip6_addr core/ipv6/ip6_frag core/ipv6/icmp6 core/ipv6/nd6 \
         core/ipv6/mld6 core/ipv6/ethip6 core/ipv6/inet6 netif/ethernet"
mkdir -p "$OUT/lwip"
if [ ! -f "$OUT/lwip/.done4" ]; then
    for f in $LWFILES; do $GCC -O1 -w $LWINC -c "$LW/src/$f.c" -o "$OUT/lwip/$(basename "$f").o"; done
    touch "$OUT/lwip/.done4"
fi

# lwIP over the NCM link: init, netif bound to cp_ncm, IPv6 bring-up.
$GCC -O1 -Wall $LWINC -Iusb -o "$OUT/test_netif.exe" \
    net/cp_netif.c net/cp_lwip_port.c usb/cp_ncm.c usb/test/fake_ncm.c net/test_netif.c \
    "$OUT/lwip"/*.o -static
echo "built $OUT/test_netif.exe"

# AirPlay control server over a real lwIP TCP connection (loopback ::1 round-trip).
$GCC $CF $LWINC -Imfi -Iairplay -Iusb -o "$OUT/test_apserver.exe" \
    airplay/cp_apserver.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c \
    usb/cp_plist.c net/cp_lwip_port.c airplay/test/test_apserver.c "$OUT/lwip"/*.o $ENT "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_apserver.exe"

# CarPlay video sink over the Android Auto DM642 pipeline (avilive + narrow). Linkage/behaviour test.
$GCC -O1 -Wall -Ivideo -o "$OUT/test_video.exe" \
    video/cp_video.c video/cp_h264.c video/cplive.c dsp/cp_dress.c video/test/test_video.c -static
echo "built $OUT/test_video.exe"

# AirPlay RTSP/HTTP control codec (cp_rtsp): request parse + response build over a fake transport.
$GCC $CF -Iairplay -o "$OUT/test_rtsp.exe" \
    airplay/cp_rtsp.c airplay/test/test_rtsp.c -static
echo "built $OUT/test_rtsp.exe"

# Binary plists (cp_bplist) + the /info reply (cp_airplay) over the RTSP codec.
$GCC $CF -Imfi -Iairplay -Iusb -o "$OUT/test_bplist.exe" \
    airplay/cp_bplist.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_fairplay.c usb/cp_plist.c airplay/test/test_bplist.c $ENT "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_bplist.exe"

# FairPlay /fp-setup framing (cp_fairplay) + its path through cp_airplay. Stub provider only.
$GCC $CF -Imfi -Iairplay -Iusb -o "$OUT/test_fairplay.exe" \
    airplay/cp_fairplay.c airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c usb/cp_plist.c airplay/test/test_fairplay.c $ENT "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_fairplay.exe"

# AirPlay SETUP / RECORD / TEARDOWN control flow (cp_airplay) over RTSP, bplist bodies.
$GCC $CF -Imfi -Iairplay -Iusb -o "$OUT/test_setup.exe" \
    airplay/cp_airplay.c airplay/cp_appair.c airplay/cp_apcrypto.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c usb/cp_plist.c airplay/test/test_setup.c $ENT "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_setup.exe"

# Our High profile decoder (libavc, plain C), for the video chip later. Compared with FFmpeg by src/dsp/test/run.sh.
AV=../third_party/libavc; mkdir -p "$OUT/avc"
for f in $AV/common/*.c $AV/decoder/*.c dsp/cp_avc.c dsp/cp_avc_port.c dsp/cp_avc_cabac.c; do
    o="$OUT/avc/$(basename "$f" .c).o"
    [ "$o" -nt "$f" ] && [ "$o" -nt dsp/ih264_platform_macros.h ] && continue
    $GCC -O2 -w -Idsp -I$AV/common -I$AV/decoder -c "$f" -o "$o" || exit 1
done
$GCC -O2 -Wall -Idsp -o "$OUT/avc_compare.exe" dsp/test/test_avc.c "$OUT"/avc/*.o -static || exit 1
echo "built $OUT/avc_compare.exe"
$GCC -O2 -Wall -Idsp -o "$OUT/dress.exe" dsp/test/test_dress.c dsp/cp_dress.c video/cp_h264.c -static || exit 1
echo "built $OUT/dress.exe"

# The loader for the video chip (needs src/out/dsp/cpdsp.bin from dsp/link-hook.sh to run).
$GCC -O2 -Wall -Ivideo -o "$OUT/test_cpdsp.exe" video/test/test_cpdsp.c video/cpdsp.c -static || exit 1
echo "built $OUT/test_cpdsp.exe"

# AirPlay pairing: the cryptography against other implementations' answers (airplay/test/vectors.py)
$GCC $CF -Iairplay -o "$OUT/test_apcrypto.exe" airplay/cp_apcrypto.c $ENT airplay/test/test_apcrypto.c "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_apcrypto.exe"

# A whole AirPlay session with a stand-in iPhone
$GCC $CF $LWINC -Iairplay -Iusb -Imfi -Ivideo -Wno-misleading-indentation -Wno-unused-variable -o "$OUT/test_session.exe" airplay/cp_apserver.c airplay/cp_apmedia.c airplay/cp_apcrypto.c airplay/cp_appair.c \
    airplay/cp_airplay.c airplay/cp_rtsp.c airplay/cp_bplist.c airplay/cp_fairplay.c usb/cp_plist.c mfi/mfi_local.c $ENT net/cp_lwip_port.c video/cp_video.c video/cp_h264.c video/cplive.c dsp/cp_dress.c \
    airplay/test/test_session.c "$OUT/lwip"/*.o "$OUT/mbedtls"/*.o -static -lws2_32
echo "built $OUT/test_session.exe"
# The MMI's knob and buttons through App connect
$GCC -O1 -Wall -Wno-misleading-indentation -Ikeys -o "$OUT/test_keys.exe" keys/cp_keys.c keys/test/test_keys.c -static -lpthread -lws2_32
echo "built $OUT/test_keys.exe"
# The live film with iPhone-style pictures
$GCC -O1 -Wall -Wno-misleading-indentation -Ivideo -o "$OUT/test_live.exe" video/cp_video.c video/cp_h264.c video/cplive.c dsp/cp_dress.c video/test/test_live.c -static
echo "built $OUT/test_live.exe"
$GCC -O1 -Wall -Wno-misleading-indentation -Ivideo -o "$OUT/test_slow.exe" video/cplive.c dsp/cp_dress.c video/test/test_slow.c -static
echo "built $OUT/test_slow.exe"
