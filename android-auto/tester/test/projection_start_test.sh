#!/bin/bash
# Exercise the real launcher with temporary programs only. No USB access.
set -eu
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
export AADIR=$root/aa AASTATE=$root/state AARAM=$root/ram
mkdir -p "$AADIR" "$AASTATE/carplay/lockdown" "$AASTATE/MFI" "$root/carplay"
printf '#!/bin/sh\necho " /fs/tmpfs "\n' > "$root/mount"
printf '#!/bin/sh\necho "$@" > "$AARAM/args"\ntouch "$AARAM/stop"\n' > "$AADIR/aa-hu"
touch "$root/carplay/mmi-wired" "$AASTATE/MFI/certificate.p7b" "$AASTATE/MFI/identity.pk8"
chmod +x "$root/mount" "$AADIR/aa-hu" "$root/carplay/mmi-wired"
export PATH="$root:$PATH"
run() {
    rm -f "$AARAM/args"
    bash "$(dirname "$0")/../../car/install-src/aa-start.sh"
    test -s "$AARAM/args"
    grep -q -- '--screen' "$AARAM/args"
}
run
if grep -q -- '--carplay' "$AARAM/args"; then exit 1; fi
touch "$AASTATE/aa-carplay"
run
grep -Fq -- "--carplay $AADIR/../carplay/mmi-wired $AASTATE/MFI $AASTATE/carplay" "$AARAM/args"
rm "$AASTATE/MFI/identity.pk8"
run
if grep -q -- '--carplay' "$AARAM/args"; then exit 1; fi
echo 'Launcher selection passed'
