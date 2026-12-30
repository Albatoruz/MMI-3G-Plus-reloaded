# Embedded in both verified launchers. Only the receiver writes pairing data.
persist=/mnt/efs-persist
profiles=$persist/mmi-carplay-wired
profile_rw=no
profile_mount() {
    [ -d "$persist" ] && [ ! -L "$persist" ] &&
        mount | grep " $persist " >/dev/null
}
profile_known() {
    [ -d "$profiles" ] && [ ! -L "$profiles" ] &&
    [ -f "$profiles/owner" ] && [ ! -L "$profiles/owner" ] &&
    [ "$(cat "$profiles/owner")" = MMI-wired-profiles-v1 ] &&
    [ ! -L "$profiles/lockdown" ] || return 1
    for entry in "$profiles"/* "$profiles"/.[!.]* "$profiles"/..?* \
                 "$profiles"/lockdown/* "$profiles"/lockdown/.[!.]* "$profiles"/lockdown/..?*; do
        [ ! -L "$entry" ] || return 1
        [ -e "$entry" ] || continue
        case "${entry#"$profiles"/}" in
            lockdown) [ -d "$entry" ] || return 1; continue ;;
            owner|airplay-identity|airplay-identity.new|airplay-pairings|airplay-pairings.new|lockdown/SystemBUID|lockdown/SystemBUID.new|lockdown/phones|lockdown/phones.new) ;;
            lockdown/*.plist|lockdown/*.plist.new)
                phone=${entry##*/}
                phone=${phone%.new}
                case "${phone%.plist}" in ''|*[!A-Za-z0-9-]*) return 1 ;; esac ;;
            *) return 1 ;;
        esac
        [ -f "$entry" ] || return 1
    done
}
profile_writable() {
    [ -w "$1" ] && return 0
    mount -uw "$persist" || return 1
    profile_rw=yes
    [ -w "$1" ]
}
profile_finish() {
    [ "$profile_rw" = no ] || mount -u -r "$persist"
}
profile_open() {
    profile_mount || return 1
    if [ ! -e "$profiles" ] && [ ! -L "$profiles" ]; then
        profile_writable "$persist" && mkdir "$profiles" || return 1
        echo MMI-wired-profiles-v1 > "$profiles/owner" || return 1
    fi
    profile_known && profile_writable "$profiles" || return 1
    [ -d "$profiles/lockdown" ] || mkdir "$profiles/lockdown" || return 1
    ln -s "$profiles" state
}
profile_session() {
    if profile_open; then
        echo "Persistent phone profiles" >> "$MMI_CP_TRACE"
    else
        # Storage unavailable or not ours. Never replace unrecognized files.
        mkdir state && mkdir state/lockdown || return 1
        echo "Temporary phone profiles" >> "$MMI_CP_TRACE"
    fi
}
