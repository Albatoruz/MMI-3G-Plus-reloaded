#!/bin/ksh
# Run only from the private RAM directory, with output redirected to wireless.log.
# Use the MMI's filter-only loader, as in aa-start.sh. Never write a boot file.
set -eu
PATH=/sbin:/usr/sbin:/bin:/usr/bin:$PATH
export PATH
label='label "mmi_wlan_test"'
rules() {
    pfctl -sr > "$1" && [ -s "$1" ]
}
apply() {
    pfctl -n -R -f "$1" || return 1
    rules pf.current || return 1
    [ "$(cksum < pf.current)" = "$(cksum < pf.before)" ] || return 1
    pfctl -R -f "$1"
}
remove_rule() {
    [ -f pf.owned ] || return 0
    rules pf.before || return 1
    if grep -F "$label" pf.before >/dev/null; then
        sed '/label "mmi_wlan_test"/d' pf.before > pf.next || return 1
        [ -s pf.next ] && apply pf.next || return 1
        rules pf.after || return 1
        if grep -F "$label" pf.after >/dev/null; then return 1; fi
    fi
    rm -f pf.owned
    echo "Temporary filter cleared"
}
case "$1" in
    close) remove_rule; exit $? ;;
    open) ;;
    *) exit 2 ;;
esac
rules pf.before || { echo "Cannot read active filters"; exit 1; }
if ! grep '^block .*in .*on uap0' pf.before >/dev/null; then
    echo "No matching WLAN block. Filters unchanged"
    exit 0
fi
[ "$(grep -c '^pass out ' pf.before)" = 1 ] || { echo "Unexpected filter layout"; exit 1; }
if grep -F "$label" pf.before >/dev/null; then
    echo "Filter label already in use"
    exit 1
fi
sed '/^pass out /i\
pass in quick on uap0 inet proto tcp from 192.168.1.101 to 192.168.1.1 port = 7000 flags S/SA keep state label "mmi_wlan_test"
' pf.before > pf.next
echo pending > pf.owned
apply pf.next || { echo "Filter validation or load failed"; exit 1; }
rules pf.after && grep -F "$label" pf.after >/dev/null || { echo "Filter verification failed"; exit 1; }
echo "Temporary TCP filter active for 192.168.1.101"
