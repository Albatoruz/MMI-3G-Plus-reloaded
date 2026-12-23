#!/bin/ksh
# Android Auto from the MMI's hard disk: started once in the background by the menu's start script. No card, no laptop.
# The disk stays read-only: the Setup choice and the off switch (a file named aa-disabled) are in /mnt/efs-persist/mmi3gplus. Stop until the next start: touch /fs/tmpfs/aa/stop, then "quit" to port 5300.
# The video chip shows the picture (aa-chip). Without it, or with a file named aa-own-decoder beside aa-disabled: our own decoder.
trap '' 1
D=${AADIR:-/mnt/mediadisk/mmi3gplus/aa}
P=${AASTATE:-/mnt/efs-persist/mmi3gplus}
R=${AARAM:-/fs/tmpfs/aa}
n=0
# At power-on this script starts first: the hard disk comes at about 7 s, the memory disk at 12 s (2026-12-22)
ready() { [ -f $D/aa-hu ] && [ -d $P ] && mount | grep " /fs/tmpfs " > /dev/null; }
until ready; do
    n=$((n + 1)); [ $n -gt 150 ] && exit 0
    sleep 2
done
[ -f $P/aa-disabled ] && exit 0
mkdir -p $R && cd $R || exit 0
[ -f stop ] && rm stop
extra=
fails=0
while [ ! -f stop ] && [ ! -f $P/aa-disabled ]; do
    t=$SECONDS
    chip=
    [ -f $D/aa-chip ] && [ -f $D/blank25.mp4 ] && [ ! -f $P/aa-own-decoder ] && chip="--live /fs/aa/LIVE.mp4 --lead 4 --unacked 1 --chip $D/aa-chip $D/blank25.mp4"
    # the picture film as before 2026-12-23 evening (starts again every 18 minutes): a file named aa-film20 beside aa-disabled
    [ -n "$chip" ] && [ -f $P/aa-film20 ] && chip="$chip --film20"
    # speech over the car: "RATE LOUDNESS%" can be changed in the file aa-sound beside aa-disabled; the word "off" there = silent as before
    snd="44100 100"
    [ -f $P/aa-sound ] && snd=$(cat $P/aa-sound)
    case "$snd" in [1-9]*" "[0-9]*) [ -f $D/aa-sound ] && snd="--sound $D/aa-sound $snd" || snd= ;; *) snd= ;; esac
    # the car's microphone for the assistant; a file named aa-no-mic beside aa-disabled = off
    mic=
    [ -f $D/aa-mic ] && [ ! -f $P/aa-no-mic ] && mic="--mic $D/aa-mic"
    $D/aa-hu --screen $chip $snd $mic $extra --cert $D/certs/jvc --pages $D/pages.bin --settings $P/aa.conf --capture $R > aa.log 2>&1
    e=$?
    if [ -n "$chip" ]; then
        # after a crash: aa-chip notices it and puts everything back itself (about 5 s); "off" makes sure
        case $e in 0|10) ;; *) sleep 8; $D/aa-chip off > chip-off.log 2>&1 ;; esac
        $D/aa-chip menu > /dev/null 2>&1                 # Audi's menu, unless the reversing camera is on
    else
        [ -f aacover ] || $D/lmshow 16 > /dev/null 2>&1
    fi
    cp aa.log aa.old
    extra=
    [ $e = 10 ] && extra=--resume                       # broken session: open again if the phone comes back
    # the connection broke: a phone that is still plugged in only starts Android Auto again after a USB reset, also after a long session
    grep "phone gone / error" aa.log > /dev/null && grep "session running" aa.log > /dev/null && extra="$extra --usb-reset"
    # keep the end of a broken session: the memory disk is gone after a restart
    [ $e != 0 ] && grep -v -e "msg=0x000" -e "sound:" aa.log | sed -n -e ':a' -e '$p' -e 'N' -e '41,$D' -e 'ba' > $P/aa-last.log 2> /dev/null
    if [ $((SECONDS - t)) -lt 60 ]; then
        fails=$((fails + 1))
        [ $fails -ge 10 ] && exit 1                     # ten short runs in a row: give up until the next start
    else
        fails=0
    fi
    sleep 2
done
