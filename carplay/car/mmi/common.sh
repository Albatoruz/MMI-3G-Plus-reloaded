# iPhone log card: shared parts. READ ONLY for the MMI: writes only to the card and to MP_TMP (memory, cleaned up at the end).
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
card_there() { [ -f "${SDPATH}/run.sh" ]; }
# One picture on our own layer; aa-show gives the screen back by itself and leaves the reversing camera alone.
picture() {
    [ -f "${TMP_DIR}/cp-show" ] && [ -f "${SDPATH}/lib/$1.aapic" ] || return 0
    "${TMP_DIR}/cp-show" "${SDPATH}/lib/$1.aapic" "$2" >/dev/null 2>&1
    return 0
}
