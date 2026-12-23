C=${VT_CARD:-/mnt/sdcard10t12/aa-vchip}; R=${VT_RAM:-/fs/tmpfs/vt}; A=${VT_AA:-/fs/tmpfs/aa}; FLASH=${VT_FLASH:-/mnt/efs-system}; H=${VT_HDD:-/mnt/mediadisk/mmi3gplus/aa}
stopit() { echo "STOP: $1"; exit 1; }
sum() { set -- $(cksum "$1" 2>/dev/null); echo "$1 $2"; }
# take NAME-ON-CARD NAME-IN-RAM : copy and compare with the list made on the PC
take() {
    want=$(grep " $1\$" $C/list.txt); set -- "$1" "$2" $want
    [ -n "$3" ] || stopit "$1 is not in the list"
    cp "$C/$1" "$R/$2" || stopit "copy $1 (memory full?)"
    [ "$(sum "$R/$2")" = "$3 $4" ] || stopit "$1 arrived damaged"
}
runs() { pidin ar 2>/dev/null | grep -v grep | grep -e "$1" > /dev/null; }
