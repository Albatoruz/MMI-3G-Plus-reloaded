#!/bin/ksh
# Dedicated removal card. Never invoke an installer or initialize the viewer.
SD=$1
case "$SD" in /*) ;; *) exit 1 ;; esac
[ ! -e "$SD/combined-menu.tag" ] || exit 1
set -- $(cksum < "$SD/carplay_disk.sh")
[ "$1 $2" = "@MANAGE@" ] || exit 1
exec /bin/ksh "$SD/carplay_disk.sh" "$SD" 24
