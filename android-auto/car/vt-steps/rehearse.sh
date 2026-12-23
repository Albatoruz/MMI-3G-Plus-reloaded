#!/bin/bash
# Rehearses car/vt.sh on the PC with a pretend MMI. rehearse.sh WORKFOLDER
H="$(cd "$(dirname "$0")/.." && pwd)"; W=${1:?folder}; mkdir -p "$W" && W="$(cd "$W" && pwd)" || exit 1
export VT_CARD=$W/card VT_RAM=$W/ram VT_AA=$W/aa VT_FLASH=$W/flash VT_HDD=$W/hdd VT_RUN=$W/run.sh
fresh() { rm -rf "${W:?}/card" "${W:?}/ram" "${W:?}/aa" "${W:?}/flash" "${W:?}/hdd" "${W:?}/state"; mkdir -p "$W"/{card,flash/sbin,flash/etc,hdd,bin,state}
  cp "$H/../work/fw/io-media-nvidia" "$W/flash/sbin/"; cp "$H/../work/fw/NvDspCodecs.elf" "$W/flash/etc/"
  cp "$H"/card-vchip/aa-vchip/*.{bin,own} "$W/card/"; cp "$W/t/"* "$W/card/"; ( cd "$W/card"; for f in *; do cksum $f; done > ../l; mv ../l list.txt ); cp "$W/t2/aakeys" "$W/hdd/"; echo "1 aa-hu --screen" > "$W/state/aa"; }
mkdir -p "$W"/{t,t2,bin}
cat > "$W/t/vchiptest" <<'X'
#!/bin/bash
S=$VT_CARD/../state
case $1 in check) for i in $(seq 1 ${BADN:-19}); do echo "  0000 1111 original word"; done; echo "check: usable";;
play) echo "2 ./vchiptest play" > $S/vc; [ -f "$2" ] && [ -f "$3" ] || echo missing; for i in 1 2 3 4 5 6 7 8; do echo "free 60 % time $i"; sleep 1; done; [ -z "$BADEND" ] && echo "everything is back to Audi's values" || echo "NOT everything is back"; rm $S/vc;;
off) echo "everything is back to Audi's values";; esac
X
printf '#!/bin/bash\necho "3 ./fbplay" > $VT_CARD/../state/fb; [ -s "$1" ] && echo "frames ok"; sleep 1; rm $VT_CARD/../state/fb\n' > "$W/t/fbplay"; printf '#!/bin/bash\necho lmshow $1\n' > "$W/t/lmshow"
printf '#!/bin/bash\nread x; echo "sent $x"; rm -f $VT_CARD/../state/aa\n' > "$W/t2/aakeys"
printf '#!/bin/bash\ncat $VT_CARD/../state/* 2>/dev/null; echo "FreeMem 100"\n' > "$W/bin/pidin"; printf '#!/bin/bash\n:\n' > "$W/bin/slay"; cp "$W/bin/slay" "$W/bin/sloginfo"; chmod 755 "$W"/{t,t2,bin}/*
printf '#!/bin/bash\nPATH="%s/bin:$PATH" bash -s < "$1"\n' "$W" > "$W/run.sh"
p=0; f=0; t() { local want="$1"; shift; o=$(bash "$H/vt.sh" "$@" 2>&1); if echo "$o" | grep -q "$want"; then p=$((p+1)); else f=$((f+1)); echo "FAIL $* : wanted '$want', got: $(echo "$o" | tail -3)"; fi; }
fresh; t "step 1 first" chip waze 5; t "RESULT: ready" check; t "step 2 first" chip waze 5; t "step 2 first" own waze 5; t "RESULT: Android Auto is off" aaoff
t "started chart" chip chart 5; t "still running" own waze 5; t "still running" chip waze 5; sleep 9; t "started waze" chip waze 5; [ -f "$W/ram/chart.mp4" ] && { echo "FAIL old film kept"; f=$((f+1)); }
sleep 9; t "our own decoder" own waze 5; sleep 2; t "frames ok" log; t "RESULT: all back" off; t "which film" chip nonsense
export BADEND=1; t "started menus" chip menus 5; sleep 9; t "did not put everything back" own menus 5; unset BADEND
export BADN=18; t "NOT ready" check; unset BADN
fresh; echo x >> "$W/flash/etc/NvDspCodecs.elf"; t "another version" check
fresh; echo x >> "$W/card/vchiptest"; t "arrived damaged" check
fresh; rm "$W/card/list.txt"; t "not found on the SD card" check
printf '#!/bin/bash\nexit 255\n' > "$W/run.sh"; t "NO RESULT" log
echo "rehearsal: passed $p, failed $f"; [ $f = 0 ]
