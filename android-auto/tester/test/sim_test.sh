#!/usr/bin/env bash
# The real cards against a pretend MMI in a temp folder. sim_test.sh CARDS_FOLDER
# (made by make_card.py). sim_test.sh CARDS_FOLDER a|b|c|d runs one part only, so that they can run side by side. Nothing outside the temp folder is touched.
# INSTALL=FOLDER tests another install card (the public one), AAMAKE=FILE is aamake built for this PC, JXE=FILE your lsd.jxe.
set -u
INSTALL="${INSTALL:-$1/install-card}"; INSTALL="$(cd "$INSTALL" && pwd)"; B="-----BEGIN"; PUB=no; [ -f "$INSTALL/files/menu.aap" ] && PUB=yes
CARDS="$(cd "$1" && pwd)"; HERE="$(cd "$(dirname "$0")/.." && pwd)"; SIM="$(mktemp -d)"; : "${SIM:?}"; U="$SIM/u"; STOCK="$CARDS/undo-card/audi-backup/lsd.sh"; PASS=0; FAIL=0
check() { if eval "$2"; then PASS=$((PASS+1)); echo "  ok   $1"; else FAIL=$((FAIL+1)); echo "  FAIL $1"; fi; }
sum() { cksum < "$1" | cut -d' ' -f1,2; }
export MP_LSD_DIR="$U/efs/lsd" MP_FLASH_MOUNT="$U/efs" MP_PERSIST_MOUNT="$U/persist" MP_ROOT="$U/efs/mmi3gplus" MP_STATE="$U/persist/mmi3gplus" MP_HDD="$U/hdd" MP_RUN="$U/run" MP_TMP="$U/tmp" MP_TRAIN_FILE="$U/train" MP_MU_CFG="$U/9411.cfg" MP_JXE="$JXE" MP_KSH=bash MP_HOLD=0.1 MP_KILL=0 MP_LATE=300
fresh() {
    rm -rf "${SIM:?}/u" "${SIM:?}/sd" "${SIM:?}/undo"; mkdir -p "$U/efs/lsd/images/HMIMediaD4" "$U/persist" "$U/hdd/music" "$U/tmp" "$U/bin"; touch "$U/9411.cfg"; echo song > "$U/hdd/music/a.mp3"
    cp "$STOCK" "$U/efs/lsd/lsd.sh"; cp "$STOCK" "$U/efs/lsd/lsd_production.sh"; echo "HN+R_EU_AU_K0942_4" > "$U/train"
    for c in mount waitfor renice; do printf '#!/bin/sh\nexit 0\n' > "$U/bin/$c"; done; printf '#!/bin/sh\necho "$*" > "%s/j9.args"\n' "$U" > "$U/bin/j9"; chmod +x "$U/bin/"*
    ( cd "$U" && find . -type f -not -path './bin/*' | sort | xargs cksum ) > "$SIM/before"
    rm -rf "${SIM:?}/rescue"; cp -r "$CARDS/rescue-card" "$SIM/rescue"
    cp -r "$INSTALL" "$SIM/sd"; cp -r "$CARDS/undo-card" "$SIM/undo"
    for c in sd undo; do for p in showScreen aa-show; do [ -f "$SIM/$c/bin/$p" ] && printf '#!/bin/sh\necho "${1##*/}" > "%s/shown"\n' "$SIM" > "$SIM/$c/bin/$p"; done; done
    [ $PUB = yes ] && { cp "$AAMAKE" "$SIM/sd/bin/aamake"; echo "$B CERTIFICATE-----" > "$SIM/sd/certificate/hu.crt"; echo "$B PRIVATE KEY-----" > "$SIM/sd/certificate/hu.key"; }
    return 0
}
OLDPATH="$PATH"; export PATH="$U/bin:$PATH"
card() { bash "$SIM/$1/run.sh" "$SIM/$1" >/dev/null 2>&1; R="$(grep RESULT: "$SIM/$1/log.txt" | tail -1)"; }
boot() { rm -f "$U/j9.args"; bash "$U/efs/lsd/lsd.sh" >/dev/null 2>&1; for _ in 1 2 3 4 5 6 7 8 9 10; do [ -f "$U/j9.args" ] && break; sleep 0.1; done; }
ours() { grep -q "Xbootclasspath:$MP_ROOT/mmi3gplus.jar" "$U/j9.args" && grep -q "lsd.bundles=$MP_ROOT" "$U/j9.args" && grep -q de.dreisoft.lsd.LSD "$U/j9.args"; }
audi() { grep -q -- "-jxe /lsd/lsd.jxe" "$U/j9.args" && ! grep -q mmi3gplus "$U/j9.args"; }
stock() { [ "$(sum "$U/efs/lsd/lsd.sh")" = "$(sum "$STOCK")" ]; }
same_as_before() { ( cd "$U" && find . -type f -not -path './bin/*' -not -path './tmp/*' -not -name j9.args | sort | xargs cksum ) | diff - "$SIM/before" >/dev/null; }

PART="${2:-abcd}"; part() { case "$PART" in *$1*) return 0 ;; esac; return 1; }
if part a; then
echo "0. the scripts"
for f in "$HERE"/mmi/*.sh "$INSTALL"/run.sh "$INSTALL"/common.sh "$CARDS"/*/run.sh "$CARDS"/*/common.sh; do
    bash -n "$f" || check "$f parses" false
    # commands the MMI does not have, and names its shell replaces by itself (found in the car)
    grep -v '^ *#' "$f" | grep -nE '(^|[;&|(`]|then|do|else) *(wc|head|tail|cut|sort|uniq|awk|find|xargs|tr|seq|stat|tee|dd|nohup)( |$)|(^|[;&|] *)(stop|history|local|type|r|hash|login|suspend) *\(\)' && check "${f##*/} uses only what the MMI has" false
    grep -v '^ *#' "$f" | grep -E '\brm(dir)? ' | grep -oE '"\$\{?[A-Z_0-9]+[}/"]' | grep -q . && check "${f##*/}: deletes only with checked paths" false
done; check "no carriage returns" '! grep -lq $'"'\\r'"' "$CARDS"/*/*.sh "$CARDS"/install-card/files/wrapper.sh'
python - "$CARDS/install-card/copie_scr.sh" "$HERE" <<'PY' && check "card starts by itself: autorun decodes to the launcher" true || check "autorun decodes" false
import sys; sys.dont_write_bytecode=True; sys.path.insert(0,sys.argv[2]); import make_card
sys.exit(make_card.autorun(open(sys.argv[1],"rb").read())!=open(sys.argv[2]+"/mmi/launcher.sh","rb").read().replace(b"\r\n",b"\n"))
PY
fi
if part b; then
echo "1. install on an untouched MMI"; fresh; card sd; check "installed ($R)" '[[ "$R" == *INSTALLED:* ]]'; check "picture shown" 'grep -q "^ok\." "$SIM/shown"'
check "Audi's file kept on the MMI and the card" '[ "$(sum "$U/efs/lsd/lsd.sh.mmi3gplus-factory")" = "$(sum "$STOCK")" ] && [ "$(sum "$SIM/sd/audi-backup/lsd.sh")" = "$(sum "$STOCK")" ]'
check "every file arrived" '[ "$(ls "$U"/hdd/mmi3gplus/aa | wc -l)" = 11 ] && cmp -s "$SIM/sd/files/program/aa-hu" "$U/hdd/mmi3gplus/aa/aa-hu" && cmp -s "$SIM/sd/files/program/aa-bt" "$U/hdd/mmi3gplus/aa/aa-bt" && [ -f "$MP_ROOT/appconnect/icon-3.png" ]'
boot; check "menu starts with App connect" ours; echo ok > "$MP_STATE/boot.ok"; boot; check "and again" ours; check "no failed start counted" '[ ! -f "$MP_STATE/fails" ]'
card sd; check "second time: $R" '[[ "$R" == *"ALREADY INSTALLED"* ]]'
echo "2. menu does not come up"; late() { rm -f "$MP_STATE/boot.ok"; echo late > "$MP_STATE/late"; }; late; boot; check "1st failure: tries again" ours; late; boot; check "2nd: tries again" ours; check "messages kept" '[ -f "$MP_STATE/j9-boot.log" ]'; late; boot; check "3rd: Audi's own start" audi; boot; check "stays Audi's" audi
card sd; check "card: $R" '[[ "$R" == *"SWITCHED OFF"* ]]'; boot; check "still Audi's" audi; card sd; check "once more: $R" '[[ "$R" == *"ON AGAIN"* ]]'; boot; check "App connect again" ours
echo "2b. switched off early"; for _ in 1 2 3 4 5 6; do rm -f "$MP_STATE/boot.ok"; boot; done; check "six short starts: still App connect" ours; echo ok > "$MP_STATE/boot.ok"; boot; check "one good start clears the count" '[ ! -f "$MP_STATE/short" ]'; for _ in 1 2 3 4 5 6 7 8 9 10; do rm -f "$MP_STATE/boot.ok"; boot; done; check "ten in a row: Audi's own start" audi; card sd; card sd; boot; check "card switches it on again" ours
echo "3. undo"; card undo; check "$R" '[[ "$R" == *UNDONE:* ]]'; check "the MMI is byte for byte as before, the music too" same_as_before; boot; check "Audi's own start" audi; card undo; check "$R" '[[ "$R" == *"NOTHING TO DO"* ]]'
echo "3b. rescue card, the one without Audi files"; fresh; card sd; card rescue; check "$R" '[[ "$R" == *UNDONE:* ]]'; check "the MMI is byte for byte as before" same_as_before; boot; check "Audi's own start" audi
fresh; card sd; : > "$U/efs/lsd/lsd.sh.mmi3gplus-factory"; card rescue; check "our copy damaged: Audi's second one is used: $R" '[[ "$R" == *UNDONE:* ]] && stock'
fresh; card sd; : > "$U/efs/lsd/lsd.sh.mmi3gplus-factory"; echo x > "$U/efs/lsd/lsd_production.sh"; card rescue; check "every copy on the MMI damaged: says what helps (nothing can start then): $R" '[[ "$R" == *"SWITCHED OFF ONLY"*"your own install card"* ]]'
fresh; card sd; check "install card: its rescue folder has this MMI's start file" '[ "$(sum "$SIM/sd/rescue-card/audi-backup/lsd.sh")" = "$(sum "$STOCK")" ]'
if command -v powershell.exe >/dev/null; then
    ps() { ( cd "$1" && ./MAKE-RESCUE-CARD.bat -To "$(cygpath -w "$2")" ) > "$SIM/ps.txt" 2>&1; }
    mkdir -p "$SIM/new"; ps "$SIM/sd/rescue-card" "$SIM/new"; check "PC script: empty card made" 'grep -q DONE "$SIM/ps.txt" && [ -f "$SIM/new/run.sh" ] && [ -f "$SIM/new/audi-backup/lsd.sh" ] && [ ! -d "$SIM/new/install-card-old" ]'
    cp "$SIM/sd/run.sh" "$SIM/install-run"; ps "$SIM/sd/rescue-card" "$SIM/sd"; check "  the install card becomes a rescue card, its own files are kept" 'cmp -s "$SIM/sd/run.sh" "$SIM/sd/rescue-card/run.sh" && cmp -s "$SIM/install-run" "$SIM/sd/install-card-old/run.sh"'
    : > "$U/efs/lsd/lsd.sh.mmi3gplus-factory"; echo x > "$U/efs/lsd/lsd_production.sh"; card sd; check "  it works even without a good copy on the MMI: $R" '[[ "$R" == *UNDONE:* ]] && stock'
    mkdir -p "$SIM/half"; cp "$SIM/sd/rescue-card/"*.bat "$SIM/sd/rescue-card/"*.ps1 "$SIM/half"; mkdir -p "$SIM/new2"; ps "$SIM/half" "$SIM/new2"; check "  incomplete folder: refused" 'grep -q STOPPED "$SIM/ps.txt" && [ -z "$(ls "$SIM/new2")" ]'
fi
check "no Audi file on it" '! find "$CARDS/rescue-card" -name "showScreen" -o -name "lsd*" -o -name "audi-backup" | grep -q . && ! grep -rl "$(sed -n 20p "$STOCK")" "$CARDS/rescue-card" | grep -q .'
fi
if part c; then
echo "4. must refuse and change nothing"
no() { check "$1: $R" '[[ "$R" == *"NOTHING CHANGED"* ]] && same_as_before'; }
again() { ( cd "$U" && find . -type f -not -path './bin/*' -not -path './tmp/*' | sort | xargs cksum ) > "$SIM/before"; }
fresh; echo "another menu" > "$SIM/other.jxe"; MP_JXE="$SIM/other.jxe"; card sd; no "other menu software"; MP_JXE="$SIM/none.jxe"; card sd; no "menu software not found"; MP_JXE="$JXE"
fresh; echo "HN+R_US_AU_P0999_1" > "$U/train"; card sd; check "other version name, same menu: $R" '[[ "$R" == *INSTALLED:* ]]'; boot; check "  App connect" ours; card undo; check "  undone: $R" '[[ "$R" == *UNDONE:* ]] && stock'
fresh; : > "$U/train"; card sd; check "version name not known: $R" '[[ "$R" == *INSTALLED:* ]]'
fresh; echo "# another version" >> "$U/efs/lsd/lsd.sh"; cp "$U/efs/lsd/lsd.sh" "$SIM/other-start"; cp "$SIM/other-start" "$U/efs/lsd/lsd_production.sh"; OLD="$(sum "$STOCK")"; NEW="$(sum "$SIM/other-start")"; W="$SIM/sd/files/wrapper.sh"; WAS="$(sum "$W")"
sed -i "s/$OLD/$NEW/" "$SIM/sd/common.sh" "$W"; sed -i "s/^$WAS /$(sum "$W") /" "$SIM/sd/files/manifest.txt"
card sd; check "card made for another version: $R" '[[ "$R" == *INSTALLED:* ]]'; boot; check "  App connect" ours; card rescue; check "  the common rescue card puts THAT start file back: $R" '[[ "$R" == *UNDONE:* ]] && cmp -s "$U/efs/lsd/lsd.sh" "$SIM/other-start"'
if [ $PUB = yes ]; then
    fresh; rm "$SIM/sd/certificate/hu.key"; card sd; no "no certificate"
    fresh; echo hello > "$SIM/sd/certificate/hu.crt"; card sd; no "not a certificate"
    fresh; printf x >> "$SIM/sd/files/menu.aap"; head -c 90000 "$INSTALL/files/menu.aap" > "$SIM/sd/files/menu.aap"; card sd; no "differences cut off"
    fresh; python - "$SIM/sd/files/menu.aap" <<'PY'
import sys; b=bytearray(open(sys.argv[1],'rb').read()); b[len(b)//2]^=1; open(sys.argv[1],'wb').write(b)
PY
    card sd; no "one bit wrong in the differences"
    fresh; rm "$SIM/sd/bin/aamake"; card sd; no "patch program missing"
    fresh; card sd; check "certificate arrived" 'cmp -s "$SIM/sd/certificate/hu.key" "$U/hdd/mmi3gplus/aa/certs/jvc/hu.key"'; check "  nothing left in the MMI's memory" '[ -z "$(ls "$U/tmp" | grep -E "jar|bundles|aa-make")" ]'
    rm "$SIM/sd/certificate/"hu.*; card sd; check "  certificate only on the MMI: $R" '[[ "$R" == *"ALREADY INSTALLED"* ]]'
    echo "$B CERTIFICATE----- new" > "$SIM/sd/certificate/hu.crt"; card sd; check "  new certificate: $R" '[[ "$R" == *" INSTALLED:"* ]] && grep -q new "$U/hdd/mmi3gplus/aa/certs/jvc/hu.crt"'
    check "no Audi file and no certificate on it" '! find "$INSTALL" -name "showScreen" -o -name "*.jar" -o -name "bundles*" -o -name "lsd*" -o -name "hu.crt" -o -name "hu.key" -o -name "audi-backup" | grep -q . && ! grep -rlE "BEGIN [A-Z ]*(KEY|CERT)[A-Z ]*-----.?.[A-Za-z0-9+/]{20}|de/audi/tghu" "$INSTALL" | grep -q .'
fi
fresh; echo "# x" >> "$U/efs/lsd/lsd.sh"; again; card sd; no "changed start file"; card undo; no "undo there"
fresh; printf '#!/bin/ksh\n# MMI3GPLUS-WRAPPER v2\n' > "$U/efs/lsd/lsd.sh"; again; card sd; no "another modification"; card undo; no "undo there"
fresh; card sd; echo garbage > "$U/efs/lsd/lsd.sh"; card undo; check "undo repairs a damaged start file: $R" '[[ "$R" == *UNDONE:* ]] && stock'
fresh; card sd; printf '#!/bin/ksh\n# MMI3GPLUS-WRAPPER v2\n' > "$U/efs/lsd/lsd.sh"; again; card undo; no "another modification installed over ours"
fresh; rm "$U/9411.cfg"; again; card sd; no "not a 3G+"
fresh; printf x >> "$SIM/sd/files/program/aa-hu"; card sd; no "damaged card"
fresh; sed -i '$d' "$SIM/sd/files/manifest.txt"; card sd; no "cut file list"
fresh; echo "1 1 ../../evil" >> "$SIM/sd/files/manifest.txt"; card sd; no "foreign file in the list"
fi
if part d; then
echo "5. interrupted"
fresh; printf '#!/bin/sh\ncase "$1" in *mmi3gplus.jar) exit 1;; esac\nexec /usr/bin/cp "$@"\n' > "$U/bin/cp"; chmod +x "$U/bin/cp"; card sd; check "copy fails half way: $R" '[[ "$R" == *"NOT INSTALLED"* ]] && stock'; boot; check "Audi's own start" audi
rm "$U/bin/cp"; card sd; check "then it works: $R" '[[ "$R" == *INSTALLED:* ]]'; boot; check "App connect" ours
printf broken > "$MP_ROOT/mmi3gplus.jar"; card sd; check "repairs a damaged file: $R" '[[ "$R" == *INSTALLED:* ]] && grep -q "^$(sum "$MP_ROOT/mmi3gplus.jar") flash/mmi3gplus.jar" "$SIM/sd/files/manifest.txt"'
: > "$MP_ROOT/mmi3gplus.jar"; boot; check "empty jar: Audi's own start" audi; : > "$U/efs/lsd/lsd.sh.mmi3gplus-factory"; card undo; check "undo with a damaged copy uses Audi's second one: $R" '[[ "$R" == *UNDONE:* ]] && stock'
fresh; card sd; echo mine > "$U/hdd/mmi3gplus/aa/mine.txt"; card undo; check "undo leaves foreign files alone: $R" '[ -f "$U/hdd/mmi3gplus/aa/mine.txt" ] && stock'
fi
PATH="$OLDPATH"; rm -rf "${SIM:?}"; echo; echo "passed $PASS, failed $FAIL"; [ "$FAIL" = 0 ]
