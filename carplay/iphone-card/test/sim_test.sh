#!/usr/bin/env bash
# The iPhone log card against a pretend MMI in a temp folder. sim_test.sh CARD_FOLDER [a-h] ; without letters all parts run side by side.
# Part b runs with nothing but the commands of a list: anything the MMI does not have fails there too (STRICT). The other parts
# call the PC's tools directly, that is much faster. KSH=FILE: another shell (QNX's own ksh.exe).
set -u
CARD="$(cd "$1" && pwd)"; HERE="$(cd "$(dirname "$0")/.." && pwd)"; ME="$HERE/test/sim_test.sh"
if [ $# = 1 ]; then
    T="$(mktemp -d)"; for p in a b c d e f g h; do bash "$ME" "$CARD" $p > "$T/$p" 2>&1 & [ $p = d ] && wait; done; wait; cat "$T"/?; ok=$(cat "$T"/? | grep -c '^  ok '); bad=$(cat "$T"/? | grep -c '^  FAIL')
    ends=$(cat "$T"/? | grep -c '^part . finished'); rm -rf "${T:?}"; echo; echo "passed $ok, failed $bad, parts finished $ends of 8"; [ "$bad" = 0 ] && [ "$ends" = 8 ]; exit
fi
PART="$2"; SIM="$(cygpath -m "$(mktemp -d)")"; U="$SIM/u"; S="$SIM/sd"
check() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; fi; }
STRICT=; MMI_HAS="cat chmod cksum cp date grep ls mkdir mv rm sed sleep"
# bash: a first line for the stand-ins. QNX's ksh.exe cannot start script files: there every stand-in is a small program that runs the script.
hooks() {
    for c in "$S/bin/iphone-show" "$SIM/bin/"*; do
        n="${c##*/}"; n="${n%.exe}"; case "$c" in *.sh) continue ;; esac
        if [ -n "${KSH:-}" ]; then export STANDIN="$SIM/standin"; mkdir -p "$STANDIN"; cmp -s "$c" "$HERE/out/pc/standin.exe" && continue
            mv "$c" "$STANDIN/$n.sh"; case "$n" in iphone-show) cp "$HERE/out/pc/standin.exe" "$c" ;; *) cp "$HERE/out/pc/standin.exe" "$c.exe" ;; esac
        else IFS= read -r l < "$c"; [[ "$l" == '#!'* ]] || { l="$(cat "$c")"; printf '#!/usr/bin/bash\n%s\n' "$l" > "$c"; }; fi
    done
}
fresh() {
    rm -rf "${SIM:?}/u" "${SIM:?}/sd"; cp -r "$CARD" "$S"; mkdir -p "$SIM/bin" "$U"/{tmp,sbin,etc,dev/shmem,dev/io-usb,dev/snd,lib/dll,fs/tmpfs/aa,fs/sda0,mnt/ifs-root/usr/bin,mnt/ifs-root/etc,mnt/efs-persist/mmi3gplus}
    echo "HN+R_EU_AU_K0942_4" > "$U/dev/shmem/sw_trainname.txt"; touch "$U/etc/pci-3g_9411.cfg" "$U/dev/serfpga3" "$U/dev/medialauncher" "$U/lib/dll/iofs-pfs.so"; echo drv > "$U/lib/dll/iofs-ipod.so"
    echo "vendor=0x05ac,device=0x12ff,type=AUD,args=acp=cta" > "$U/mnt/ifs-root/etc/umass-enum_def.cfg"
    printf 'aa-hu: phone at aa:BB:cc:DD:ee:ff\n' > "$U/fs/tmpfs/aa/aa.log"
    rm -f "$SIM/bin/"*
    [ -n "$STRICT" ] && for c in $MMI_HAS; do printf '#!/usr/bin/bash\nexec /usr/bin/%s "$@"\n' $c > "$SIM/bin/$c"; done
    printf 'exit 0\n' > "$SIM/bin/renice"
    cp "$HERE/out/pc/iphone-usb.exe" "$S/bin/iphone-usb"; printf 'echo "$1" >> "%s/shown"\n' "$SIM" > "$S/bin/iphone-show"; rm -f "$SIM/shown"
    # anything that would change the MMI: remembered, and the test fails
    for c in mount umount slay dev-i2c-hbfpga io-fs-media shutdown mmecli ln touch; do printf 'echo "%s $*" >> "%s/forbidden"\n' $c "$SIM" > "$SIM/bin/$c"; done; rm -f "$SIM/forbidden"
    cat > "$SIM/bin/pidin" <<P
[ "\$*" = ar ] || echo "pidin \$*" >> "$SIM/forbidden"
echo "  1 procnto"; echo " 77 /sbin/io-usb -c -d ehci"
[ -d "$U/fs/ipod0" ] && echo "900 io-fs-media -dipod,transport=usb:busno=1:devno=1,acp=cta,mount=/fs/ipod0"
exit 0
P
    cat > "$SIM/bin/sloginfo" <<P
cat <<L
Jan 01 00:00:20    1 32768     0 vdev-medialaunch: Insertion Callback Device[0x12a8] Vendor[0x5ac] Instance[0] Configuration[1]
Jan 01 00:00:21    1 32768     0 vdev-medialaunch: Insertion Callback Device[0x1003] Vendor[0x1bc7] Instance[0] Configuration[1]
Jan 01 00:00:22    5    27     0 iofs-ipod: Accessory not authenticated, Serial: C39XK1ABCD12 udid 00008030-001A2D3E0A12802E
Jan 01 00:00:23    5    27     0 MME: store "Marta Müller/Tel [2]" on /fs/ipod0, mail marta@example.com, bt 40-4e-36-AA-bb-0c 404e36aabb0c
Jan 01 00:00:24    5    27     0 MME: Peeter's iPhone attached, iPhone de Marta
Jan 01 00:00:25    5    27     0 serusb: modem usb AT+CIMI 248011234567890
Jan 01 00:00:26    5    27     0 PHONEBOOK: Secret Person +372 5551234
L
P
    hooks
    chmod +x "$SIM/bin/"* "$S/bin/"*
    ( cd "$U" && find . -type f | sort | xargs -d '\n' cksum; find . -type d | sort ) > "$SIM/before"
}
ipod() { mkdir -p "$U/fs/ipod0/.FS_info." "$U/fs/ipod0/Music"; printf '<?xml version="1.0"?><media><ipod><name>Marta Müller/Tel [2]</name><serial>C39XK1ABCD12</serial><model>0x000B0000</model></ipod><capabilities><cta>yes</cta></capabilities><authcoproc><type>i2c</type><firmware>1</firmware><protocol>2.00</protocol><x509><size>908</size></x509></authcoproc><accessory><name>AUDI MMI</name></accessory></media>' > "$U/fs/ipod0/.FS_info./info.xml"; }
export MP_SYS="$U" MP_TMP="$U/tmp" MP_TICK=0.1 MP_STEP=0.2 MP_WAIT=60 MP_AT="0 1 2" MP_AGAIN=4
card() { ( B="$(cygpath -u "$SIM/bin")"; PATH="$B:/usr/bin"; [ -n "$STRICT" ] && PATH="$B"; export PATH; "${KSH:-/usr/bin/bash}" "$S/run.sh" "$S" ); L="$S/logs/run-${1:-1}"; R="$(grep RESULT: "$L/log.txt")"; }
same() { ( cd "$U" && find . -type f -not -path './fs/ipod0/*' | sort | xargs -d '\n' cksum; find . -type d -not -path './fs/ipod0*' | sort ) | diff - "$SIM/before"; }
nothing_changed() { check "  the MMI is byte for byte as before, memory cleaned up" 'same'; check "  nothing on the MMI mounted, started or stopped" '[ ! -f "$SIM/forbidden" ]'; check "  no error messages" '! grep -iE "not found|syntax|cannot|usage:|No such file" "$L/log.txt"'; }
no_secret() { check "  no personal data on the card" '! grep -rniE "40.?4e.?36|C39XK|001A2D3E|Marta|M.ller|example\.com|Peeter|24801|Secret|5551234" "$S/logs"'; }

case "$PART" in
a) echo "0. the scripts"
for f in "$S/run.sh" "$S/common.sh"; do :; done; fresh
for f in "$HERE"/mmi/*.sh "$S/run.sh" "$S/common.sh"; do
    bash -n "$f" || check "$f parses" false
    grep -v '^ *#' "$f" | grep -nE '(^|[;&|(`]|then|do|else) *(wc|head|tail|cut|sort|uniq|awk|find|xargs|tr|seq|stat|tee|dd|nohup|cmp|printf|od|test|touch|basename|dirname|expr|kill -s)( |$)|(^|[;&|] *)(stop|history|local|type|r|hash|login|suspend) *\(\)' && check "${f##*/} uses only what the MMI has" false
    grep -v '^ *#' "$f" | grep -oE '\brm(dir)? [^;|&]*' | grep -oE '"\$\{?[A-Z_0-9a-z]+[}/"]' | grep -q . && check "${f##*/}: deletes only with checked paths" false
    [ "${f##*/}" = launcher.sh ] || { grep -v '^ *#' "$f" | grep -nE '(^|[;&|(] *)(mount|umount|slay|ln|on|shutdown|mmecli|mv [^"]*"\$\{?(SYS|STATE|RUN))|>>? *"?\$\{?(SYS|STATE|RUN)|mount -u' && check "${f##*/} writes only to the card and memory" false; }
done; check "no carriage returns, no forbidden command" '! grep -lq $'"'\\r'"' "$S"/*.sh'
K=/c/QNX632/host/win32/x86/usr/bin/ksh.exe; [ -x $K ] && for f in run common; do check "QNX's own ksh reads $f.sh" '$K -n "$(cygpath -m "$S/$f.sh")"'; done
python - "$S/copie_scr.sh" "$HERE" <<'PY' && check "card starts by itself: autorun decodes to the launcher" true || check "autorun decodes" false
import sys; sys.dont_write_bytecode=True; sys.path.insert(0,sys.argv[2]+"/.."); from cardtools import aa as make_card
sys.exit(make_card.autorun(open(sys.argv[1],"rb").read())!=open(sys.argv[2]+"/mmi/launcher.sh","rb").read().replace(b"\r\n",b"\n"))
PY
check "no Audi file on the card" '[ "$(cd "$CARD" && find . -type f | sort | tr "\n" " ")" = "./README.txt ./bin/iphone-show ./bin/iphone-usb ./common.sh ./copie_scr.sh ./lib/again.aapic ./lib/done.aapic ./lib/nophone.aapic ./lib/start.aapic ./run.sh " ]'
check "iphone-usb: only listens and reads descriptions" '! grep -v "^ \*\|^/\*" "$HERE/src/iphone-usb.c" | grep -E "usbd_(select|reset|setup|open|io|feature|abort|hub_event)"' ;;
b) echo "1. an iPhone comes, with Audi's iPod driver"; STRICT=1; [ -n "${KSH:-}" ] && STRICT=; fresh; ipod; FAKE_IPHONE_MS=700 card; check "$R" '[[ "$R" == *"DONE: iPhone watched to the end"* ]]'
check "USB: all four configurations, the one in use at first and the one taken later" '[ "$(grep -c "^  configuration [1-4]" "$L/usb.txt")" = 4 ] && grep -q "configuration 1 (IN USE)" "$L/usb.txt" && [ "$(grep -c "05ac:12a8 configuration 2" "$L/plug1-2s-usb-now.txt")" = 3 ] && grep -q "Apple usbmux" "$L/usb.txt"'
check "  its serial number was not read" 'grep -q "there, not read" "$L/usb.txt" && ! grep -q SERIAL "$L/usb.txt"'
check "Apple chip: type, protocol, certificate size kept" 'grep -A9 "<authcoproc>" "$L/plug1-2s-ipod0-info.txt" | grep -q "<size>908" && grep -q "<protocol>2.00" "$L/plug1-0s-ipod0-info.txt" && grep -q "<cta>yes" "$L/plug1-0s-ipod0-info.txt"'
check "driver's start line, MMI's messages, settings" 'grep -q "acp=cta" "$L/plug1-2s-programs.txt" && grep -q "not authenticated" "$L/plug1-0s-messages.txt" && grep -q "Vendor.0x5ac" "$L/0-before-messages.txt" && grep -q "acp=cta" "$L/installed.txt" && grep -q "not there: /dev/i2c0" "$L/plug1-0s-devices.txt"'
check "only the lines we need: no phone book, no phone module" '! grep -rqE "PHONEBOOK|serusb|0x1bc7" "$L"/*messages.txt'
check "timeline: the iPod driver was there" 'grep -q "iPod parts of the MMI: ipod0" "$L/timeline.txt"'
check "our own logs, address hidden" 'grep -q "phone at (address)" "$L/appconnect-aa.log.txt"'; check "pictures: start, done" 'grep -q start "$SIM/shown" && grep -q done "$SIM/shown"'; no_secret; nothing_changed
echo "2. the same card again"; STRICT=; FAKE_IPHONE_MS=100 card 2; check "a second folder, the first one kept: $R" '[ -f "$S/logs/run-1/usb.txt" ] && [[ "$R" == *"DONE: iPhone watched to the end"* ]]'; no_secret; nothing_changed ;;
c) echo "3. no iPhone"; fresh; export MP_WAIT=4; card; check "$R" '[[ "$R" == *"NO IPHONE"* ]]'; check "logs there all the same" '[ -s "$L/9-no-iphone-messages.txt" ] && grep -q "1bc7:1003" "$L/usb.txt"'; check "picture says so" 'grep -q nophone "$SIM/shown"'; no_secret; nothing_changed ;;
e) echo "4. an iPhone, but Audi's driver does not start"; fresh; export MP_WAIT=60; FAKE_IPHONE_MS=100 card; check "$R" '[[ "$R" == *"DONE: iPhone watched to the end"* ]] && ! ls "$L" | grep -q info.txt'; no_secret; nothing_changed ;;
f) echo "5. broken USB answer, USB service not there"; fresh; FAKE_IPHONE_BAD=1 FAKE_IPHONE_MS=100 card; check "$R" '[[ "$R" == *"DONE: iPhone watched to the end"* ]] && grep -q "broken description" "$L/usb.txt"'; nothing_changed
fresh; export MP_WAIT=4; FAKE_USB_DEAD=1 card; check "$R" 'grep -q "no connection" "$L/usb.txt" && [[ "$R" == *"NO IPHONE"* ]]'; nothing_changed ;;
d) echo "6. the iPod driver hangs"; fresh; ipod; printf '#!/usr/bin/bash\ncase "$*" in *info.xml*) exec /usr/bin/sleep 300;; esac\nexec /usr/bin/cat "$@"\n' > "$SIM/bin/cat"; hooks; FAKE_IPHONE_MS=100 card
check "card goes on: $R" '[[ "$R" == *"DONE: iPhone watched to the end"* ]] && grep -q "no answer after 20 s" "$L/plug1-0s-ipod0-info.txt"'; no_secret; nothing_changed ;;
g) echo "7. not a 3G+"; fresh; rm "$U/etc/pci-3g_9411.cfg"; ( cd "$U" && find . -type f | sort | xargs -d '\n' cksum; find . -type d | sort ) > "$SIM/before"; card; check "$R" '[[ "$R" == *"NOT DONE"* ]]'; nothing_changed
echo "8. card taken out while waiting"; fresh; ( sleep 3; rm "$S/run.sh" ) & card; check "ends by itself, no result" '[ -z "$R" ]'; sleep 0.5; check "  memory cleaned up" 'same'
echo "9. hiding fails: nothing is kept"; fresh; printf '#!/usr/bin/bash\n[ "$1" = -f ] && exit 1\nexec /usr/bin/sed "$@"\n' > "$SIM/bin/sed"; hooks; FAKE_IPHONE_MS=100 card; check "$R" '[ "$(ls "$L")" = log.txt ]'; no_secret; nothing_changed ;;
h) echo "10. unplugged too early, plugged in again"; fresh; FAKE_IPHONE_MS=100 FAKE_GONE_MS=9000 FAKE_AGAIN_MS=5000 MP_AGAIN=60 MP_AT="0 20" card
check "$R" '[[ "$R" == *"watched to the end, plug-in no. 2"* ]]'; check "both times written down" '[ -s "$L/plug1-0s-messages.txt" ] && [ -s "$L/plug1-gone-messages.txt" ] && [ -s "$L/plug2-20s-messages.txt" ] && [ "$(grep -c "iPhone there" "$L/timeline.txt")" = 2 ] && grep -q "plug-in 1.*iPhone gone" "$L/timeline.txt"'
check "asked to plug it in again" 'grep -q again "$SIM/shown"'; no_secret; nothing_changed
echo "11. unplugged too early, does not come back"; fresh; FAKE_IPHONE_MS=100 FAKE_GONE_MS=1500 MP_AT="0 50" card; check "$R" '[[ "$R" == *"UNPLUGGED EARLY"*"1 plug-ins"* ]]'; no_secret; nothing_changed
echo "12. never ends by itself: the time limit"; fresh; FAKE_IPHONE_MS=100 MP_AT="0 500" MP_MAX=4 card; check "$R" '[[ "$R" == *"TIME LIMIT"* ]] && grep -q "long enough" "$L/log.txt"'; nothing_changed ;;
esac
rm -rf "${SIM:?}"; echo "part $PART finished"
