# CarPlay card: shared parts. Writes to the card, to memory (cleaned up at the end) and the small diary below.
# MP_* change the paths for tests on a PC. pdksh, only commands the MMI has.
SYS="${MP_SYS:-}"
TMP_DIR="${MP_TMP:-/tmp}"
STATE="${SYS}/mnt/efs-persist/mmi3gplus"
RUN="${SYS}/fs/tmpfs/aa"
TRAIN_FILE="${SYS}/dev/shmem/sw_trainname.txt"
MU_CFG="${SYS}/etc/pci-3g_9411.cfg"
RAW="${TMP_DIR}/cp-raw.txt"
HIDE="${TMP_DIR}/cp-hide.sed"
LOCK="${TMP_DIR}/cp-card.pid"

# Personal things: Bluetooth / Wi-Fi addresses, long numbers (serials, phone module), e-mail, the phone's name and serial number.
# The MMI's sed is old: only plain patterns, no \{n\} and no "or".
X='[0-9A-Fa-f]'; X2="$X$X"; X4="$X2$X2"; X8="$X4$X4"
hide_rules() {
    echo "s/$X2[:-]$X2[:-]$X2[:-]$X2[:-]$X2[:-]$X2/(address)/g"
    echo "s/$X8-$X8$X8/(number)/g"
    echo "s/$X8$X4$X*/(number)/g"
    echo 's/[^ "<>=]*@[^ "<>]*\.[^ "<>]*/(e-mail)/g'
    echo 's/<name>[^<]*/<name>(hidden)/g'
    echo 's/<serial>[^<]*/<serial>(hidden)/g'
    echo 's/\([Ss]erial[A-Za-z_ ]*[:=] *\)[^ ,<>][^ ,<>]*/\1(hidden)/g'
    echo 's/\(Ser[Nn]o[:=] *\)[^ ,<>][^ ,<>]*/\1(hidden)/g'
    echo "s/[^ \"<>=]*'s iP/(name) iP/g"
    echo 's/\([Dd]ev[Nn]ame *[:=] *\)[^,;<>]*/\1(hidden) /g'                    # the Bluetooth messages: "devName=NAME's iPhone", also with a curly apostrophe
    echo 's/\([Dd]evice[_ ]*[Nn]ame *[:=] *\)[^,;<>]*/\1(hidden) /g'
    for _w in de von van di af od; do echo "s/iPhone $_w [^ \",<>]*/iPhone (name)/g"; done
}
# $1 = info.xml split into one tag a line: hide the phone's own name and serial number everywhere else too
learn() {
    sed -n -e 's/^<name>\(....*\)$/\1/p' -e 's/^<serial>\(....*\)$/\1/p' "$1" 2>/dev/null | sed -e 's/[][\/.*^$&]/\\&/g' | while read -r _v; do
        case "$_v" in "AUDI MMI"|iPhone|iPod|iPad|MME_*) continue ;; esac
        echo "s/$_v/(hidden)/g" >> "$HIDE"
    done
}
# what is in RAW goes to the card as $1, personal things hidden. If hiding fails nothing is kept.
keep() {
    sed -f "$HIDE" "$RAW" > "${OUT}/$1" 2>/dev/null || { rm -f "${OUT:?}/$1"; echo "could not hide the personal things in $1: not kept"; }
    rm -f "${RAW:?}"
}
# guard SECONDS command...: output to RAW. A command that hangs (a driver that does not answer) must not hang the card.
guard() {
    _max="$1"; shift
    "$@" > "$RAW" 2>&1 &
    _p=$!; _n=0
    while kill -0 "$_p" 2>/dev/null; do
        [ "$_n" -ge "$_max" ] && { kill -9 "$_p" 2>/dev/null; echo "(no answer after $_max s: $*)" >> "$RAW"; return 1; }
        sleep "${MP_TICK:-1}"; _n=$((_n + 1))
    done
    return 0
}
# The diary stays in the MMI, so a crash or a card taken out early loses nothing: one line for each step reached (two files of 16 KB at most)
# the end of the last log, and all log files of the last two runs (for whoever starts us over SSH from the memory: a restart wipes that).
# About 24 MB are free there, a run takes about 0.1 MB, no file over 0.3 MB is kept. A folder of our own; Android Auto's is not touched. A file "no-diary" on the card: none is kept, an old one goes.
DIARY="${SYS}/mnt/efs-persist/mmi3gplus-carplay"
# The iPhone's trust (our keys for it) is kept too, so Trust is tapped once: in a folder of its own, never copied to the card or into the logs.
TRUST="${SYS}/mnt/efs-persist/mmi3gplus-carplay-trust"
trust_file() { [ -n "$DIARY" ] || return 0; [ -d "$TRUST" ] || mkdir "$TRUST" 2>/dev/null; chmod 700 "$TRUST" 2>/dev/null && echo "${TRUST}/trust.xml"; return 0; }
# is SSH still there, and memory? One tester lost SSH during runs and we do not know why: the diary shows when. $1 = where we are
ssh_state() {
    [ -n "$DIARY" ] || return 0
    guard 8 pidin ar
    _s=0; _k=0; while read -r _l; do case "$_l" in *sshd*|*dropbear*) _s=$((_s + 1)) ;; *io-pkt*) case "$_l" in *dumper*) ;; *) _k=$((_k + 1)) ;; esac ;; esac; done < "$RAW"
    guard 8 pidin in; _m=$(sed -n 's/.*FreeMem:\([^ ]*\).*/\1/p' "$RAW" 2>/dev/null); rm -f "${RAW:?}"
    diary "$1: SSH programs $_s, network programs $_k, free memory ${_m:-?}"
}
diary_open() {
    if [ -f "${SDPATH}/no-diary" ]; then
        rm -f "${DIARY:?}/diary.log" "${DIARY:?}/diary.log.1" "${DIARY:?}/last.log"; [ -d "$DIARY" ] && rm -r "${DIARY:?}"
        [ -d "$TRUST" ] && rm -r "${TRUST:?}"
        DIARY=; return 0
    fi
    [ -d "$DIARY" ] || mkdir "$DIARY" 2>/dev/null
    ( echo >> "${DIARY}/diary.log" ) 2>/dev/null || { echo "no diary inside the MMI: its storage cannot be written"; DIARY=; return 0; }
    set -- $(ls -l "${DIARY}/diary.log"); [ "${5:-0}" -gt 16384 ] 2>/dev/null && mv "${DIARY}/diary.log" "${DIARY}/diary.log.1"
    [ -d "${DIARY}/older-run" ] && rm -r "${DIARY:?}/older-run"
    [ -d "${DIARY}/last-run" ] && mv "${DIARY}/last-run" "${DIARY}/older-run"
    mkdir "${DIARY}/last-run" 2>/dev/null
    return 0
}
# this run's files so far, as they are on the card (personal things are hidden in them already)
diary_run() {
    [ -n "$DIARY" ] && [ -d "${DIARY}/last-run" ] && card_there || return 0
    for _f in "$OUT"/*; do
        case "${_f##*/}" in mmi-*|stack.new) continue ;; esac
        set -- $(ls -l "$_f"); [ "${5:-0}" -le 300000 ] 2>/dev/null && cp "$_f" "${DIARY}/last-run/${_f##*/}" 2>/dev/null
    done
    return 0
}
diary() { [ -n "$DIARY" ] && echo "$(date +%H:%M:%S) $*" >> "${DIARY}/diary.log" 2>/dev/null; return 0; }
# the last 120 lines of our log $1, personal things hidden
diary_last() {
    [ -n "$DIARY" ] && [ -s "$1" ] || return 0
    _l="$(sed -n '$=' "$1")"; [ "$_l" -gt 120 ] && _l=$((_l - 119)) || _l=1
    sed -n "$_l,\$p" "$1" > "$RAW" && sed -f "$HIDE" "$RAW" > "${DIARY}/last.log" 2>/dev/null || rm -f "${DIARY:?}/last.log"
    rm -f "${RAW:?}"
}
# what the MMI has kept goes to the card, $1 in front of the name
diary_copy() {
    [ -n "$DIARY" ] && card_there || return 0
    for _f in diary.log.1 diary.log last.log; do [ -f "${DIARY}/$_f" ] && cp "${DIARY}/$_f" "${OUT}/$1-$_f.txt"; done
    return 0
}
card_there() { [ -f "${SDPATH}/run.sh" ]; }
# One picture on our own layer; aa-show gives the screen back by itself and leaves the reversing camera alone.
picture() {
    [ -f "${TMP_DIR}/cp-show" ] && [ -f "${SDPATH}/lib/$1.aapic" ] || return 0
    "${TMP_DIR}/cp-show" "${SDPATH}/lib/$1.aapic" "$2" >/dev/null 2>&1
    return 0
}
