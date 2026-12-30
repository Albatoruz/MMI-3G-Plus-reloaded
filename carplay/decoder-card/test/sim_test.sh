#!/usr/bin/env bash
# The decoder test card against a pretend MMI: sim_test.sh CARD_FOLDER. All parts side by side. Stand-ins for the chip programs keep a "chip" file.
set -u; CARD="$(cd "$1" && pwd)"; ME="$(cd "$(dirname "$0")" && pwd)/sim_test.sh"; CP="$(cd "$(dirname "$0")/../.." && pwd)"
if [ $# = 1 ]; then T="$(mktemp -d)"; for p in good busychip othersw noload stuck badfilm twice scripts; do bash "$ME" "$CARD" $p > "$T/$p" 2>&1 & done; wait; cat "$T"/*
    ok=$(cat "$T"/* | grep -c '^  ok '); bad=$(cat "$T"/* | grep -c '^  FAIL'); e=$(cat "$T"/* | grep -c '^part .* finished'); rm -rf "${T:?}"; echo "passed $ok, failed $bad, parts $e of 8"; [ $bad = 0 ] && [ $e = 8 ]; exit; fi
P=$2; SIM="$(mktemp -d)"; S="$SIM/sd"; U="$SIM/u"; check() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; fi; }
cp -r "$CARD" "$S"; mkdir -p "$U/dev/shmem" "$U/etc" "$U/tmp" "$U/ram" "$SIM/bin"; echo HN+R_EU_AU_K0942_4 > "$U/dev/shmem/sw_trainname.txt"; touch "$U/etc/pci-3g_9411.cfg"; echo Audi > "$SIM/chip"
for c in cat chmod cp date grep mkdir mv rm sed; do printf '#!/usr/bin/bash\nexec /usr/bin/%s "$@"\n' $c > "$SIM/bin/$c"; done
printf '#!/usr/bin/bash\nexec /usr/bin/sleep 0.05\n' > "$SIM/bin/sleep"; printf '#!/usr/bin/bash\n[ "%s" = busychip ] && echo "9 ./aa-chip run x"; echo "1 procnto"\n' $P > "$SIM/bin/pidin"
printf '#!/usr/bin/bash\necho "${1##*/}" >> "%s/shown"\n' "$SIM" > "$S/bin/cp-show"
cat > "$S/bin/cp-dsp" <<X
#!/usr/bin/bash
case \$1 in load) [ $P = noload ] && exit 1; echo ours > "$SIM/chip";; off) [ $P = stuck ] && exit 1; echo Audi > "$SIM/chip";; blank) echo "blank film: ok";;
check) if [ "\$(cat "$SIM/chip")" = Audi ]; then echo "four words: 1 2 3 4 = Audi's"; else echo "four words: 1 2 3 4 = ours"; fi;;
status) echo "opened 1, calls 9, pictures 9, errors $([ $P = badfilm ] && echo 3 || echo 0) (last 0), x"; echo "speed: 9 pictures decoded, 0 repeats, 19.9 M clocks a picture";; esac
X
cat > "$S/bin/cp-chip" <<X
#!/usr/bin/bash
[ "\$1" = off ] && { echo "video chip back: ok"; exit 0; }
[ -f "\$3" ] || exit 1; echo "\$(cat "$SIM/chip") at start" ; echo @ready; while read -r l; do [ "\$l" = show ] && { [ "\$(cat "$SIM/chip")" = ours ] && echo @shown; echo "played with \$(cat "$SIM/chip")" >> "$SIM/played"; }; [ "\$l" = t ] && echo @t; done; echo @end
X
cat > "$S/bin/cp-video-replay" <<X
#!/usr/bin/bash
[ -f "\$1" ] && [ -f "\$2" ] && [ -f "\$3" ] && [ -f "\$4" ] || exit 2
echo "LIVE: 800 pictures decoded, 90 repeats, 0 errors in 30.0 s, 19.0 M clocks a picture"; echo "RESULT: live picture shown; 900 pictures sent"
X
printf '#!/usr/bin/bash\necho "TIME: 9 ms"; echo "RESULT: PASS"\n' > "$S/bin/cp-crypto-test"
chmod +x "$SIM/bin/"* "$S/bin/"*; [ $P = othersw ] && echo HN+R_EU_AU_K0821 > "$U/dev/shmem/sw_trainname.txt"
sed -i 's#/bin/ksh "$R#/usr/bin/bash "$R#' "$S/run.sh"
run() { ( export MP_SYS="$U" MP_TMP="$U/tmp" MP_RAM="$U/ram" MP_TICK=0.05 MP_FILM=4 MP_LIVE=4 MP_PAUSE=0 PATH="$SIM/bin"; /usr/bin/bash "$S/run.sh" "$S" ); L="$S/logs/run-${1:-1}"; Q="$(grep RESULT: "$L/log.txt")"; }
back() { check "  Audi's decoder back, memory empty" '[ "$(cat "$SIM/chip")" = Audi ] && [ -z "$(ls "$U/ram" "$U/tmp" | grep -v :)" ]'; }
clean() { check "  no error messages" '! grep -iE "not found|syntax|cannot|usage:|No such file" "$L/log.txt"'; }
nothing() { check "  no film was played" '[ ! -f "$SIM/played" ]'; }
echo "$P"
case $P in
good) run; check "$Q" '[[ "$Q" == *"DONE: all three"* ]]'; check "speeds of all three" '[ "$(grep -c "M clocks a picture" "$L/RESULT.txt")" = 4 ]'; check "pairing maths timed" 'grep -q "right, 9 ms" "$L/RESULT.txt" && [ -s "$L/maths.txt" ]'; check "logs kept" '[ -s "$L/car-chip.txt" ] && [ -s "$L/busy-status.txt" ] && [ -s "$L/live.txt" ]'
  check "both films with our decoder" '[ "$(grep -c "with ours" "$SIM/played")" = 2 ]'; check "pictures start, done" '[ "$(cat "$SIM/shown" | tr "\n" " ")" = "start.aapic done.aapic " ]'; back; clean ;;
busychip) run; check "$Q" '[[ "$Q" == *"NOT DONE: Android Auto"* ]]'; nothing; back ;;
othersw) run; check "$Q" '[[ "$Q" == *"NOT DONE: made for"* ]]'; nothing; back ;;
noload) run; check "$Q" '[[ "$Q" == *TROUBLE* ]] && grep -q "film car: no picture" "$L/RESULT.txt"'; back ;;
stuck) run; check "$Q" '[[ "$Q" == *TROUBLE* ]] && grep -q "restart the MMI" "$L/RESULT.txt"'; check "stops after the first film" '[ "$(grep -c played "$SIM/played")" = 1 ]' ;;
badfilm) run; check "$Q" '[[ "$Q" == *TROUBLE* ]] && grep -q "reported errors" "$L/RESULT.txt"'; back ;;
twice) run; run 2; check "a second folder: $Q" '[ -s "$S/logs/run-1/RESULT.txt" ] && [[ "$Q" == *"DONE: all three"* ]]'; back; echo ours > "$SIM/chip"; rm "$SIM/played"; run 3; check "$Q" '[[ "$Q" == *"NOT DONE: the video chip"* ]]'; nothing ;;
scripts) K=/c/QNX632/host/win32/x86/usr/bin/ksh.exe; for f in run.sh common.sh bin/film.ksh; do check "QNX ksh reads $f" '$K -n "$(cygpath -m "$S/$f")"'; done
  check "only commands the MMI has" '! cat "$CARD/run.sh" "$CARD/bin/film.ksh" | grep -v "^ *#" | grep -nE "(^|[;&|(]|then|do|else) *(wc|head|tail|cut|sort|awk|find|tr|expr|printf|dd|touch|cmp) "'
  check "no Apple or Audi file" '[ "$(cd "$CARD" && find . -type f | sort | tr "\n" " ")" = "./README.txt ./bin/blank25.mp4 ./bin/cp-chip ./bin/cp-crypto-test ./bin/cp-dsp ./bin/cp-show ./bin/cp-video-replay ./bin/cpdsp.bin ./bin/film.ksh ./common.sh ./copie_scr.sh ./films/busy.mp4 ./films/car.mp4 ./films/live.h264 ./lib/done.aapic ./lib/start.aapic ./lib/stopped.aapic ./lib/trouble.aapic ./run.sh " ]' ;;
esac; rm -rf "${SIM:?}"; echo "part $P finished"
