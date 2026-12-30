#!/usr/bin/env bash
# MAKE-CARPLAY-CARD.bat on a folder instead of an SD card: maker_test.sh PACKAGE_FOLDER. Made-up identity files, nothing real.
set -u; P="$(cd "$1" && pwd)"; T="$(mktemp -d)"; bad=0; n=0; mkdir "$T/none" "$T/id" "$T/pem"
ok() { n=$((n+1)); if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; bad=$((bad+1)); fi; }
{ printf '\x30'; for i in $(seq 100); do printf x; done; } > "$T/id/certificate.p7b"; cp "$T/id/certificate.p7b" "$T/id/identity.pk8"
cp "$T/id/certificate.p7b" "$T/pem"; echo "-----BEGIN something, long enough to be a text file" > "$T/pem/identity.pk8"
mk() { mkdir -p "$T/$1"; powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$P/make-carplay-card.ps1")" -To "$(cygpath -w "$T/$1")" -Identity "$(cygpath -w "$T/$2")" > "$T/$1.txt" 2>&1; r=$?; }
mk a none; ok "no identity: stops, card empty" '[ $r = 1 ] && [ -z "$(ls "$T/a")" ] && grep -q "certificate.p7b is missing" "$T/a.txt"'
mk b pem; ok "text instead of binary: stops, card empty" '[ $r = 1 ] && [ -z "$(ls "$T/b")" ] && grep -q "identity.pk8 is not in the format" "$T/b.txt"'
mkdir "$T/c"; echo other > "$T/c/copie_scr.sh"; mk c id; ok "another project's card: stops, untouched" '[ $r = 1 ] && [ "$(ls "$T/c")" = copie_scr.sh ] && [ "$(cat "$T/c/copie_scr.sh")" = other ]'
mk d id; ok "good card" '[ $r = 0 ] && grep -q DONE "$T/d.txt"'
ok "card = the folder card and the two files" 'cmp "$T/d/carplay/mfi/identity.pk8" "$T/id/identity.pk8" && cmp "$T/d/carplay/mfi/certificate.p7b" "$T/id/certificate.p7b" && rm "$T/d/carplay/mfi/"*.p*[78]* && diff -r "$P/card" "$T/d"'
mkdir "$T/d/logs"; echo keep > "$T/d/logs/x"; mk d id; ok "again on the same card: fine, logs stay" '[ $r = 0 ] && [ "$(cat "$T/d/logs/x")" = keep ]'
ok "the package itself holds no identity" '[ -z "$(find "$P" -name "*.p7b" -o -name "*.pk8")" ]'
rm -rf "${T:?}"; echo "maker: $((n-bad)) of $n passed"; [ $bad = 0 ]
