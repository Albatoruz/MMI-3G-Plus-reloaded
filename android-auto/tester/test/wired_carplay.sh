#!/bin/sh
# Linux, no USB. Optional argument is the absolute receiver build directory.
set -eu
cd "$(dirname "$0")/../.."
cpl=${CPL_DIR:-"$PWD/../../bmw-cic-mmi/cpl"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# A QNX COMPILER_PATH can cause host GCC to invoke the SH4 assembler.
unset COMPILER_PATH
export SIM="$tmp/receiver"
python3 -c 'from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey; Ed25519PrivateKey.generate().public_key().public_bytes_raw()'
if [ "$#" -gt 0 ]; then
    python3 "$cpl/tools/verify_sh4_chacha.py" \
        --chacha "$1/airplay_ap_chacha20_sh4.S.o" --poly "$1/airplay_ap_poly1305_sh4.S.o"
else
    echo "Host only. Pass the QNX receiver build directory to verify SH4 objects."
fi
python3 tester/test/notice_test.py
bash tester/test/projection_start_test.sh
(cd "$cpl" && gcc -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -Isrc -Isrc/common -Isrc/cic -pthread mmi/test_source.c -o "$tmp/source")
gcc -g -fsanitize=address,undefined -fno-sanitize-recover=all -Inative ../carplay/native/test/projection_test.c \
    native/avilive.c native/narrow.c -o "$tmp/test"
timeout 20 "$tmp/test" "$tmp/source"
echo "PASS projection pipes and Audi video setup"
sh "$cpl/mmi/tests/build_host.sh"
timeout 180 python3 -B "$cpl/mmi/tests/phone.py" "$SIM"
echo "PASS wired receiver and reconnect suite"
