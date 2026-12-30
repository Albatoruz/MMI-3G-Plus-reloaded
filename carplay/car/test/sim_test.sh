#!/usr/bin/env bash
# The CarPlay test card against a pretend MMI: sim_test.sh CARD_FOLDER. All parts side by side.
set -u; CARD="$(cd "$1" && pwd)"; ME="$(cd "$(dirname "$0")" && pwd)/sim_test.sh"
if [ $# = 1 ]; then T="$(mktemp -d)"; for p in picture nopicture paired auth trust nophone othersw busychip stuck cardout killed scripts; do bash "$ME" "$CARD" $p > "$T/$p" 2>&1 & done; wait; cat "$T"/*
    ok=$(cat "$T"/* | grep -c '^  ok '); bad=$(cat "$T"/* | grep -c '^  FAIL'); e=$(cat "$T"/* | grep -c '^part .* finished'); rm -rf "${T:?}"; echo "passed $ok, failed $bad, parts $e of 12"; [ $bad = 0 ] && [ $e = 12 ]; exit; fi
P=$2; SIM="$(mktemp -d)"; S="$SIM/sd"; U="$SIM/u"; check() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; fi; }
cp -r "$CARD" "$S"; mkdir -p "$U/dev/shmem" "$U/etc" "$U/tmp" "$U/ram" "$SIM/bin"; echo HN+R_EU_AU_K0942_4 > "$U/dev/shmem/sw_trainname.txt"; touch "$U/etc/pci-3g_9411.cfg"; echo Audi > "$SIM/chip"
for c in cat chmod cksum cp date grep ls mkdir mv rm sed; do printf '#!/usr/bin/bash\nexec /usr/bin/%s "$@"\n' $c > "$SIM/bin/$c"; done
printf '#!/usr/bin/bash\nexec /usr/bin/sleep 0.05\n' > "$SIM/bin/sleep"; printf '#!/usr/bin/bash\n[ "%s" = busychip ] && echo "9 ./aa-chip run x"; echo "1 procnto"; echo "77 io-usb -d ehci"\n' $P > "$SIM/bin/pidin"
printf '#!/usr/bin/bash\necho "Jan 01 00:00:22 5 27 0 iofs-ipod: Accessory not authenticated, Serial: C39XK1ABCD12 bt 00:11:22:33:44:55"; echo "Jan 01 00:00:23 5 27 0 MME: store \\"Marta\\" on /fs/ipod0"; echo "Jan 01 00:00:24 5 27 0 PHONEBOOK: Secret Person"\n' > "$SIM/bin/sloginfo"
printf '#!/usr/bin/bash\necho "05ac:12a8 configuration 1"\n' > "$S/bin/cp-usb"; mkdir -p "$U/fs/tmpfs/aa"; echo "aa-hu: phone at 00:11:22:33:44:55" > "$U/fs/tmpfs/aa/aa.log"
for c in slay renice; do printf '#!/usr/bin/bash\nexit 0\n' > "$SIM/bin/$c"; done
printf '#!/usr/bin/bash\necho "${1##*/}" >> "%s/shown"\n' "$SIM" > "$S/bin/cp-show"
cat > "$S/bin/cp-dsp" <<X
#!/usr/bin/bash
case \$1 in off) [ $P = stuck ] || echo Audi > "$SIM/chip";; check) if [ "\$(cat "$SIM/chip")" = Audi ]; then echo "four words: 1 = Audi's"; else echo "four words: 1 = ours"; fi;; esac
X
printf '#!/usr/bin/bash\nexit 0\n' > "$S/bin/cp-chip"
cat > "$S/bin/cp-stack" <<X
#!/usr/bin/bash
echo "video=\$CP_VIDEO mfi=\$MFI_DIR s=\$CP_SECONDS" > "$SIM/env"; say() { echo "\$*"; }
say "[   1.00] plug in the iPhone..."; [ $P = nophone ] && exit 1; say "[   2.00] PHONE: iPhone14,5, iOS 18.2"
say "[usb] iPhone 05ac:12a8 at 00:11:22:33:44:55, a@b.example"; say "[   3.00] paired."; [ $P = trust ] && exit 1
[ $P = killed ] && while :; do /usr/bin/sleep 0.1; /usr/bin/grep -q "PHONE: iPhone14,5" "$S/logs/run-1/stack.txt" 2>/dev/null && echo yes > "$SIM/early"; done; [ $P = cardout ] && { /usr/bin/sleep 3; mv "$S/run.sh" "$S/run.away"; /usr/bin/sleep 1; mv "$S/run.away" "$S/run.sh"; }
say "DONE: iAP2 AUTHENTICATION SUCCEEDED"; [ $P = auth ] && exit 0
[ -n "\$CP_VIDEO" ] && echo ours > "$SIM/chip"
say "DONE: the iPhone reached the AirPlay control server"; say "AirPlay: PAIRED: x"; [ $P = paired ] && exit 0      # ends without putting the chip back
say "AirPlay: FIRST PICTURE from the phone: 9 bytes"; [ $P = picture ] || [ $P = stuck ] && say "DONE: CARPLAY PICTURE ON THE SCREEN"; [ $P = picture ] && echo Audi > "$SIM/chip"; exit 0
X
chmod +x "$SIM/bin/"* "$S/bin/"*; [ $P = othersw ] && echo HN+R_EU_AU_K0821 > "$U/dev/shmem/sw_trainname.txt"
( export MP_SYS="$U" MP_TMP="$U/tmp" MP_RAM="$U/ram" MP_TICK=0.05 MP_SH=/usr/bin/bash PATH="$SIM/bin"; [ $P = killed ] && export MP_MAX=70; [ $P = scripts ] || /usr/bin/bash "$S/run.sh" "$S" ); L="$S/logs/run-1"
is() { check "result: $1" 'grep -qxF "$W" "$L/RESULT.txt"'; }
rest() { check "Audi's decoder back, memory empty" '[ "$(cat "$SIM/chip")" = Audi ] && [ -z "$(ls "$U/ram" "$U/tmp" | grep -v :)" ]'; check "MMI state before and at the end" 'for x in 1-before 3-end; do for y in usb programs devices messages; do [ -s "$L/$x-$y.txt" ] || exit 1; done; done'; check "nothing personal" '! grep -rqE "00:11|C39XK|Marta|Secret|a@b" "$S/logs"'; check "no error messages" '! grep -iE "not found|syntax|cannot|usage:|No such file" "$L/log.txt"'; }
echo "$P"
case $P in
picture) W="CarPlay picture on the screen"; is "$W"; rest; check "video files handed over" 'grep -q "video=$U/ram mfi=$S/carplay/mfi s=900" "$SIM/env"'; check "phone model in the result, and the Android Auto log" 'grep -q "iPhone14,5, iOS 18.2" "$L/RESULT.txt" && grep -q "phone at (address)" "$L/appconnect-aa.log.txt"'; check "personal things hidden" '! grep -rqE "00:11:22|a@b" "$S/logs"'; sleep 0.3; check "pictures" 'grep -q start "$SIM/shown" && grep -q done "$SIM/shown"' ;;
nopicture) W="the iPhone sent its picture, but it did not reach the screen"; is "$W"; rest ;;
paired) W="AirPlay paired, no picture came from the iPhone"; is "$W"; rest ;;
auth) W="Apple authentication succeeded, no AirPlay connection"; is "$W"; rest ;;
trust) W="the iPhone trusts the car, Apple authentication did not succeed"; is "$W"; rest ;;
nophone) W="no iPhone seen: try another cable"; is "$W"; rest ;;
othersw|busychip) W="the iPhone sent its picture, but it did not reach the screen"; is "$W"; rest; check "video chip not touched" 'grep -q "video= mfi" "$SIM/env"' ;;
cardout) W="AirPlay paired, no picture came from the iPhone"; W="the iPhone sent its picture, but it did not reach the screen"; is "$W"; rest; check "log saved while it ran, and complete" 'grep -q "AUTHENTICATION SUCCEEDED" "$L/stack.txt"' ;;
killed) W="the iPhone trusts the car, Apple authentication did not succeed"; is "$W"; rest; check "the log is on the card while CarPlay still runs" '[ -f "$SIM/early" ]'; check "a program that hangs is stopped, its log is kept" 'grep -q "stopped by the card" "$L/stack.txt" && grep -q "STOPPED: no end" "$L/log.txt" && [ -s "$L/2-after-60s-messages.txt" ]' ;;
stuck) check "says: restart the MMI" 'grep -q "RESTART THE MMI" "$L/log.txt" && grep -q trouble "$SIM/shown"' ;;
scripts) K=/c/QNX632/host/win32/x86/usr/bin/ksh.exe; for f in run.sh common.sh; do check "QNX ksh reads $f" '$K -n "$(cygpath -m "$S/$f")"'; done
  check "only commands the MMI has" '! grep -v "^ *#" "$CARD/run.sh" | grep -nE "(^|[;&|(]|then|do|else) *(wc|head|tail|cut|sort|awk|find|tr|expr|printf|dd|touch|cmp) "'
  check "no Apple or Audi file" '[ "$(cd "$CARD" && find . -type f | sort | tr "\n" " ")" = "./README.txt ./bin/blank25.mp4 ./bin/cp-chip ./bin/cp-dsp ./bin/cp-show ./bin/cp-stack ./bin/cp-usb ./bin/cpdsp.bin ./carplay/mfi/PUT-YOUR-IDENTITY-HERE.txt ./common.sh ./copie_scr.sh ./lib/done.aapic ./lib/nophone.aapic ./lib/start.aapic ./lib/trouble.aapic ./run.sh " ]' ;;
esac; rm -rf "${SIM:?}"; echo "part $P finished"
