#!/usr/bin/env bash
# CarPlay's install card, rescue card and cp-start.sh against a pretend MMI: install_test.sh PACKAGE_FOLDER (carplay-install). All parts side by side.
set -u; PK="$(cd "$1" && pwd)"; ME="$(cd "$(dirname "$0")" && pwd)/install_test.sh"
ALL="fresh noapp othersw noid damaged full again update cut undo undorunning opened quit nophone broke stuck gone early disabled noapple busychip twice scripts maker"
if [ $# = 1 ]; then T="$(mktemp -d)"; n=0; for p in $ALL; do bash "$ME" "$PK" $p > "$T/$p" 2>&1 & n=$((n+1)); [ $((n % 6)) = 0 ] && wait; done; wait; cat "$T"/*
    ok=$(cat "$T"/* | grep -c '^  ok '); bad=$(cat "$T"/* | grep -c '^  FAIL'); e=$(cat "$T"/* | grep -c '^part .* finished'); rm -rf "${T:?}"; echo "passed $ok, failed $bad, parts $e of $n"; [ $bad = 0 ] && [ $e = $n ]; exit; fi
P=$2; SIM="$(mktemp -d)"; S="$SIM/sd"; X="$SIM/rescue"; U="$SIM/u"; D="$U/mnt/mediadisk/mmi3gplus/carplay"; ST="$U/mnt/efs-persist/mmi3gplus-carplay"
check() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; fi; }
cp -r "$PK/install-card" "$S"; cp -r "$PK/rescue-card" "$X"
mkdir -p "$SIM/bin" "$U/mnt/mediadisk/mmi3gplus/aa" "$U/mnt/efs-persist/mmi3gplus" "$U/mnt/efs-system/mmi3gplus/bin" "$U/dev/shmem" "$U/etc" "$U/tmp" "$U/ram"
echo aa-hu > "$U/mnt/mediadisk/mmi3gplus/aa/aa-hu"; echo conf > "$U/mnt/efs-persist/mmi3gplus/aa.conf"; : > "$U/etc/pci-3g_9411.cfg"
echo HN+R_EU_AU_K0942_4 > "$U/dev/shmem/sw_trainname.txt"; [ $P = othersw ] && echo HN+R_EU_AU_K0821 > "$U/dev/shmem/sw_trainname.txt"
echo "ksh /mnt/mediadisk/mmi3gplus/carplay/cp-start.sh" > "$U/mnt/efs-system/mmi3gplus/bin/aa-start.sh"; [ $P = noapp ] && echo old > "$U/mnt/efs-system/mmi3gplus/bin/aa-start.sh"
[ $P = noid ] || { echo CERTIFICATE1 > "$S/carplay/mfi/certificate.p7b"; echo PRIVATEKEY1 > "$S/carplay/mfi/identity.pk8"; }
sums() { ( cd "$U/mnt" && find mediadisk/mmi3gplus/aa efs-persist/mmi3gplus efs-system -type f -exec cksum {} + | sort ); }; BEFORE="$(sums)"
# the MMI's own few commands: which ones our scripts use is checked in "scripts"; wrappers for each would take minutes on Windows
printf '#!/usr/bin/bash\nexec /usr/bin/sleep 0.05\n' > "$SIM/bin/sleep"; printf '#!/usr/bin/bash\necho "$*" >> "%s/mounts"\n' "$SIM" > "$SIM/bin/mount"; printf '#!/usr/bin/bash\nexit 0\n' > "$SIM/bin/renice"
[ $P = full ] && printf '#!/usr/bin/bash\ncase "$*" in *cpdsp*) echo x > "${@: -1}"; exit 0;; esac\nexec /usr/bin/cp "$@"\n' > "$SIM/bin/cp"
printf '#!/usr/bin/bash\necho "${1##*/}" >> "%s/shown"; [ "${1##*card-*}" ] || exit 0; trap "exit 0" TERM; case "$1" in *start.aapic|*connect.aapic|*keys.aapic|*wait.aapic|*replug.aapic) for i in {1..150}; do /usr/bin/sleep 0.2; done;; esac\n' "$SIM" > "$X/bin/cp-show"; cp "$X/bin/cp-show" "$S/bin/cp-show"
ins() { ( export MP_SYS="$U" MP_TMP="$U/tmp" PATH="$SIM/bin:/usr/bin"; /usr/bin/bash "$S/run.sh" "$S" ); }
res() { ( export MP_SYS="$U" MP_TMP="$U/tmp" PATH="$SIM/bin:/usr/bin"; /usr/bin/bash "$X/run.sh" "$X" ); }
last() { grep "^RESULT" "$1/log.txt" | tail -1; }
aa_same() { check "Android Auto, App connect and their settings untouched" '[ "$BEFORE" = "$(sums)" ]'; }
whole() { ( cd "$D" && while read -r c s f; do [ "$(cksum "$f")" = "$c $s $f" ] || exit 1; done < "$S/files/manifest.txt" ); }
echo "$P"
# the programs of the opened CarPlay, after the install
ML="$U/bin/vdev-medialaunch"
world() {
    mkdir -p "$D/identity" "$ST" "$U/bin"; cp -r "$S/files/"* "$D"; cp "$S/carplay/mfi/"*.p* "$D/identity"; cp "$S/bin/cp-show" "$D/cp-show"; echo Audi > "$SIM/chip"; echo "$ML -z -C -f /etc/umass-enum.cfg -H poll=1000,hub_detect" > "$SIM/ml"
    printf '#!/usr/bin/bash\n( trap ) > "%s/traps"; echo "$0 $*" > "%s/ml"\n' "$SIM" "$SIM" > "$ML"
    printf '#!/usr/bin/bash\necho "1 procnto"; echo "7 /sbin/io-fs-media -d tmp,maxsize=12M"; [ %s = busychip ] && echo "9 ./aa-chip run x"; [ -s "%s/ml" ] && echo "360514 $(/usr/bin/cat "%s/ml")"\n' $P "$SIM" "$SIM" > "$SIM/bin/pidin"
    printf '#!/usr/bin/bash\necho "$*" >> "%s/slain"; case "$*" in *vdev-medialaunch*) : > "%s/ml";; esac\n' "$SIM" "$SIM" > "$SIM/bin/slay"
    cat > "$D/cp-dsp" <<Y
#!/usr/bin/bash
case \$1 in off) [ $P = stuck ] || echo Audi > "$SIM/chip";; check) if [ "\$(cat "$SIM/chip")" = Audi ]; then echo "four words: 1 = Audi's"; else echo "four words: 1 = ours"; fi;; esac
Y
    printf '#!/usr/bin/bash\nexit 0\n' > "$D/cp-chip"
    cat > "$D/cp-stack" <<Y
#!/usr/bin/bash
[ "\$1" = uptime ] && { [ $P = early ] && echo 200 || echo 990; exit 0; }
echo run >> "$SIM/runs"; echo "v=\$CP_VIDEO m=\$MFI_DIR k=\$CP_KEYS p=\$CP_PLUG s=\$CP_SECONDS ml=\$(cat "$SIM/ml")" > "$SIM/env"; echo SECRETKEY > "\$CP_TRUST"
echo "[1.00] plug in the iPhone..."; /usr/bin/sleep 3; [ $P = quit ] && { echo "ended before a session"; exit 0; }; [ $P = nophone ] && { echo "no CarPlay mode in 120 s"; exit 1; }
echo "iPhone seen 00:11:22:33:44:55 devName=Marta's iPhone, x"; /usr/bin/sleep 3; echo "usbmux pipes open"; [ $P = broke ] && exit 1
echo ours > "$SIM/chip"; echo "DONE: CARPLAY PICTURE ON THE SCREEN"; /usr/bin/sleep 2; [ $P = twice ] && /usr/bin/sleep 3; [ $P = opened ] && echo Audi > "$SIM/chip"; [ $P = gone ] && { echo Audi > "$SIM/chip"; exit 3; }; exit 0
Y
    chmod +x "$SIM/bin/"* "$U/bin/"* "$D/"*; rm -f "$SIM/shown"
}
open_() { ( export CPDIR="$D" MP_SYS="$U" MP_TMP="$U/tmp" MP_RAM="$U/ram" MP_TICK=0.05 PATH="$SIM/bin:/usr/bin"; /usr/bin/bash "$D/cp-start.sh" ); C=$?; }
shown() { uniq "$SIM/shown" 2>/dev/null | sed 's/.aapic//' | tr '\n' ' '; }
after() { check "code $1, pictures: $2" '[ $C = '"$1"' ] && [ "$(shown)" = "'"$2"'" ]'; check "lock gone, Audi's iPod program runs again with its own command and can be stopped" '[ ! -e "$U/tmp/cp-card.pid" ] && [ "$(cat "$SIM/ml")" = "$ML -z -C -f /etc/umass-enum.cfg -H poll=1000,hub_detect" ] && ! grep -q "TERM" "$SIM/traps"'; check "never stopped io-fs-media" '! grep -q io-fs "$SIM/slain"'; aa_same; }
none() { check "code 3, CarPlay did not start, pictures: $1" '[ $C = 3 ] && [ ! -e "$SIM/runs" ] && [ ! -e "$SIM/slain" ] && [ "$(shown)" = "'"$1"'" ]'; aa_same; }
chmod +x "$SIM/bin/"* "$S/bin/"* "$X/bin/"*
case $P in
fresh) ins; check "installed, every file right, said so" 'whole && [ "$(last "$S")" = "RESULT: INSTALLED: open CarPlay from App connect" ] && [ "$(shown)" = "ok " ]'; check "own Apple files on the MMI" 'cmp -s "$S/carplay/mfi/identity.pk8" "$D/identity/identity.pk8" && cmp -s "$S/carplay/mfi/certificate.p7b" "$D/identity/certificate.p7b"'; check "switched on, no half files" '[ ! -e "$ST/cp-disabled" ] && [ -z "$(find "$U/mnt" -name "*.cp-new" -o -name "cp.probe")" ]'; aa_same
    check "nothing outside its own folders" '[ "$(cd "$U/mnt" && find . -newer "$SIM/bin/sleep" -type f | grep -v -e mediadisk/mmi3gplus/carplay/ -e efs-persist/mmi3gplus-carplay | wc -l)" = 0 ]' ;;
noapp) ins; check "older App connect: installed, says that it needs its update" 'whole && last "$S" | grep -q "INSTALLED. App connect needs its update" && [ "$(shown)" = "needsapp " ]'; aa_same ;;
othersw) ins; check "other software: nothing changed" 'last "$S" | grep -q "NOTHING CHANGED.*K0942_4 only" && [ ! -e "$D" ] && [ ! -e "$ST" ]'; aa_same ;;
noid) ins; check "no Apple files: nothing changed" 'last "$S" | grep -q "NOTHING CHANGED.*certificate.p7b is missing" && [ ! -e "$D" ]'; aa_same ;;
damaged) echo x >> "$S/files/cp-stack"; ins; check "damaged card: nothing changed" 'last "$S" | grep -q "NOTHING CHANGED.*cp-stack is damaged" && [ ! -e "$D" ]'; aa_same ;;
full) ins; check "a copy goes wrong: stays switched off" 'last "$S" | grep -q "NOT INSTALLED, CarPlay stays switched off: copy of cpdsp.bin" && [ -e "$ST/cp-disabled" ] && [ -z "$(find "$U/mnt" -name "*.cp-new")" ]'; aa_same ;;
again) ins; mkdir -p "$ST/last-run"; echo diary > "$ST/diary.log"; echo log > "$ST/last-run/stack.txt"; rm "$S/carplay/mfi/"*.p*; ins; check "second time, without the Apple files: nothing changed" 'last "$S" | grep -q "ALREADY INSTALLED" && whole && [ -s "$D/identity/identity.pk8" ]'; check "logs copied to the card, no key among them" '[ "$(cat "$S/logs/diary.log.txt" "$S/logs/stack.txt.txt")" = "$(printf "diary\nlog")" ] && ! grep -rq "PRIVATEKEY1" "$S/logs" "$S/log.txt"' ;;
update) ins; echo old > "$D/cp-stack"; echo OTHER > "$S/carplay/mfi/identity.pk8"; ins; check "update: file and identity replaced" 'whole && grep -q OTHER "$D/identity/identity.pk8" && last "$S" | grep -q "RESULT: INSTALLED"' ;;
cut) ins; echo "install running" > "$ST/cp-disabled"; ins; check "a cut-short install is repaired and switched on" '[ ! -e "$ST/cp-disabled" ] && last "$S" | grep -q "RESULT: INSTALLED"' ;;
undo) ins; mkdir -p "$ST-trust" "$ST/last-run"; echo SECRETKEY > "$ST-trust/trust.xml"; echo d > "$ST/diary.log"; echo l > "$ST/last-run/stack.txt"; : > "$SIM/shown"; res; check "removed everything, said so" '[ "$(last "$X")" = "RESULT: UNDONE: CarPlay is removed" ] && [ ! -e "$D" ] && [ ! -e "$ST" ] && [ ! -e "$ST-trust" ] && [ "$(shown)" = "undone " ]'; check "logs kept on the card, no key" '[ -s "$X/logs/diary.log.txt" ] && ! grep -rq -e SECRETKEY -e PRIVATEKEY "$X"'; aa_same
    res; check "once more: nothing to do" 'last "$X" | grep -q "NOTHING TO DO"' ;;
undorunning) ins; /usr/bin/sleep 30 & echo $! > "$U/tmp/cp-card.pid"; res; check "while it runs: only switched off" 'last "$X" | grep -q "SWITCHED OFF. CarPlay is still running" && [ -e "$ST/cp-disabled" ] && whole'; kill %1; res; check "then removed" 'last "$X" | grep -q "UNDONE" && [ ! -e "$D" ]'; aa_same ;;
opened) world; open_; after 0 "start connect "; check "started right: own folder, own identity, asks nobody to stop, iPod program away" 'grep -qF "v=$D m=$D/identity k=/none p=120 s=86400 ml=" "$SIM/env" && [ "$(sed "s/.*ml=//" "$SIM/env")" = "" ]'; check "log and diary kept, name and address hidden, no key" 'grep -q "PICTURE ON THE SCREEN" "$ST/last-run/stack.txt" && ! grep -rq -e Marta -e "00:11:22" -e SECRETKEY "$ST" && grep -q "Audi.s iPod program runs again" "$ST/diary.log"'; check "trust in its own folder, memory cleaned up" '[ -s "$ST-trust/trust.xml" ] && [ -z "$(ls "$U/ram")" ]'; open_; check "opened a second time: works again" '[ $C = 0 ] && [ "$(wc -l < "$SIM/runs")" = 2 ] && [ -s "$ST/last-run/stack-before.txt" ]' ;;
quit) world; open_; after 0 "start " ;;
nophone) world; open_; after 0 "start nophone " ;;
broke) world; open_; after 0 "start connect replug broken "; check "three times again, then given up" '[ "$(wc -l < "$SIM/runs")" = 4 ]' ;;
stuck) world; open_; after 4 "start connect trouble " ;;
gone) world; open_; after 4 "start connect trouble " ;;
early) world; open_; after 0 "wait start connect " ;;
disabled) world; echo x > "$ST/cp-disabled"; open_; none "" ;;
noapple) world; rm "$D/identity/identity.pk8"; open_; none "failed " ;;
busychip) world; open_; none "failed " ;;
twice) world; ( open_ ) & for i in {1..60}; do [ -s "$SIM/runs" ] && break; /usr/bin/sleep 0.1; done; open_; check "a second start while it runs: refused, nothing disturbed" '[ $C = 3 ] && [ "$(wc -l < "$SIM/runs")" = 1 ]'; wait; check "the first one ended well" '[ "$(cat "$SIM/chip")" = Audi ] && [ ! -e "$U/tmp/cp-card.pid" ]' ;;
scripts) K=/c/QNX632/host/win32/x86/usr/bin/ksh.exe; for f in "$S/run.sh" "$S/disk.sh" "$S/common.sh" "$S/files/cp-start.sh" "$X/run.sh"; do check "QNX ksh reads ${f#$SIM/}" '$K -n "$(cygpath -m "$f")"'; done
    check "only commands the MMI has" '! cat "$S/run.sh" "$S/disk.sh" "$S/files/cp-start.sh" "$X/run.sh" | grep -v "^ *#" | grep -nE "(^|[;&|(]|then|do|else) *(wc|head|tail|cut|sort|awk|find|tr|expr|printf|dd|touch|cmp) "'
    check "nothing starts it by itself" '! grep -v "^ *#" "$S/run.sh" "$S/disk.sh" "$S/files/cp-start.sh" | grep -nE "lsd.sh|srv-starter|/etc/.*>|aa-start.sh\" *>"'
    check "no Apple or Audi file, every file in the list" '[ -z "$(find "$PK" -name "*.p7b" -o -name "*.pk8" -o -name "*.jar" -o -name "*.jxe" -o -name "lsd*")" ] && [ "$(cd "$PK/install-card/files" && find . -type f ! -name manifest.txt | wc -l)" = "$(wc -l < "$PK/install-card/files/manifest.txt")" ]'
    check "the rescue card removes exactly what is installed" '[ "$(sed -n "s/.*for _f in \(.*\) identity\/certificate.p7b identity\/identity.pk8.*/\1/p" "$X/run.sh" | tr " " "\n" | sort)" = "$(sed "s/^[0-9]* [0-9]* //" "$PK/install-card/files/manifest.txt" | sort)" ]' ;;
maker) mkdir "$SIM/id" "$SIM/a" "$SIM/b" "$SIM/c" "$SIM/none"; { printf '\x30'; for i in $(seq 100); do printf x; done; } > "$SIM/id/certificate.p7b"; cp "$SIM/id/certificate.p7b" "$SIM/id/identity.pk8"
    mk() { powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$PK/make-$1-card.ps1")" -To "$(cygpath -w "$SIM/$2")" -Identity "$(cygpath -w "$SIM/$3")" > "$SIM/$2.txt" 2>&1; r=$?; }
    mk install a none; check "install card without Apple files: stops, card empty" '[ $r = 1 ] && [ -z "$(ls "$SIM/a")" ]'
    mk install b id; check "install card made" '[ $r = 0 ] && grep -q "a CarPlay install card now" "$SIM/b.txt" && cmp -s "$SIM/id/identity.pk8" "$SIM/b/carplay/mfi/identity.pk8" && rm "$SIM/b/carplay/mfi/"*.p*[78]* && diff -r "$PK/install-card" "$SIM/b"'
    mk rescue c none; check "rescue card made, needs no Apple files" '[ $r = 0 ] && grep -q "a CarPlay rescue card now" "$SIM/c.txt" && diff -r "$PK/rescue-card" "$SIM/c"' ;;
esac; rm -rf "${SIM:?}"; echo "part $P finished"
