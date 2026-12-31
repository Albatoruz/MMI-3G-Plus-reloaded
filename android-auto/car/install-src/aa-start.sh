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
echo "$(date +%H:%M:%S) aa-start: the MMI started$([ -f $P/aa-disabled ] && echo ', Android Auto is switched off')" >> $P/aa-diary.log 2> /dev/null   # a crash restart shows as a start without a clean end before it
[ -f $P/aa-disabled ] && exit 0
mkdir -p $R && cd $R || exit 0
[ -f stop ] && rm stop
# Wireless (App connect > Setup, "wireless=1" in aa.conf beside aa-disabled): the car's own Bluetooth tells the phone the hotspot (aa-bt, memory only),
# the phone then calls aa-hu on port 5288. USB keeps working at the same time.
wifi=
fw() {      # our rule for 5288 in the running rules only; Audi loads its own rules only some time after power-on, and may load them again later
    f=${AASHM:-/dev/shmem}/aa-wifi.pf
    pfctl -sr > $f.now 2> /dev/null
    if grep 'label "mmi_aa"' $f.now > /dev/null; then rm -f $f.now; return 0; fi
    [ "$(grep -c '^pass out ' $f.now)" = 1 ] || { rm -f $f.now; return 1; }
    sed '/^pass out /i\
pass in quick on uap0 inet proto tcp from 192.168.1.96/28 to 192.168.1.1 port = 5288 flags S/SA keep state label "mmi_aa"
' $f.now > $f.next
    pfctl -n -R -f $f.next > /dev/null 2>&1 && pfctl -R -f $f.next > /dev/null 2>&1
    pfctl -sr 2> /dev/null | grep 'label "mmi_aa"' > /dev/null || { pfctl -R -f $f.now > /dev/null 2>&1; rm -f $f.now $f.next; return 1; }
    rm -f $f.now $f.next; return 0
}
# Android Auto switched off in App connect's Setup ("aa=0" in aa.conf): no wireless at all, aa-hu shows only App connect's pages
aaoff=; grep "^aa=0" $P/aa.conf > /dev/null 2>&1 && aaoff=1
# Apple CarPlay installed (its own folder, its own install card): App connect shows the two tiles, choosing CarPlay ends aa-hu with code 20
CP=${AACP:-/mnt/mediadisk/mmi3gplus/carplay}; cpopt=
[ -f $CP/cp-start.sh ] && [ ! -f ${AACPSTATE:-/mnt/efs-persist/mmi3gplus-carplay}/cp-disabled ] && cpopt=--carplay
if [ -z "$aaoff" ] && grep "^wireless=1" $P/aa.conf > /dev/null 2>&1 && [ -f $D/aa-bt ]; then
    wifi="--wifi-too listen:5288"
    echo "wireless: waiting for Audi's firewall rules" > $R/aa-wifi.txt
    (   t0=$SECONDS; ok=
        while [ ! -f $R/stop ] && [ ! -f $P/aa-disabled ]; do
            if fw; then [ -z "$ok" ] && { ok=1; echo "wireless: firewall rule set $((SECONDS - t0)) s after the start" > $R/aa-wifi.txt; }
            else [ -n "$ok" ] && { ok=; echo "wireless: firewall rule gone, waiting to set it again" > $R/aa-wifi.txt; }; fi
            [ -n "$ok" ] && sleep ${AAFWWAIT:-30} || sleep ${AAFWSTEP:-5}
        done
    ) &
    # Cold start: the MMI is busiest in its first ~3 minutes (Audi's main application starts ~2 min after power-on, 40 s at 100 %); a connection
    # made then broke once or twice and paused the music (car, 2026-12-25). So aa-bt answers the phone only once the MMI has settled:
    # Audi's log says MMI3GApplication is RUNNING (00:02:37 after power-on in every cold start; the process itself exists from the start) + 60 s.
    # Checked every 10 s, at most 5 minutes. A file aa-no-hold beside aa-disabled: no waiting.
    if [ ! -f $P/aa-no-hold ]; then
        echo starting > $R/mmi-starting
        (   k=0
            until sloginfo 2> /dev/null | grep "'RUN' '/usr/apps/MMI3GApplication'" > /dev/null; do k=$((k + 1)); [ $k -gt 30 ] && break; sleep ${AAHOLDSTEP:-10}; done
            sleep ${AAHOLD:-60}; rm -f $R/mmi-starting
            echo "$(date +%H:%M:%S) aa-start: the MMI has settled, wireless Android Auto may connect now" >> $P/aa-diary.log 2> /dev/null
        ) &
    fi
    # the Bluetooth part: once Audi's Bluetooth program runs; again after an end, at most 10 times
    (
        b=0
        while [ $b -lt 10 ] && [ ! -f $R/stop ] && [ ! -f $P/aa-disabled ]; do
            pid=; k=0
            while [ -z "$pid" ] || [ ! -e ${AADEV:-/dev}/scp_pss ] || [ ! -e ${AADEV:-/dev}/scp_nws ]; do
                k=$((k + 1)); [ $k -gt 90 ] && exit 0
                sleep 2
                pid=$(pidin -F "%a %n" 2> /dev/null | grep PSSBSSProcess | sed -n '1s/^ *\([0-9]*\).*/\1/p')
            done
            [ $b = 0 ] && sleep ${AABTWAIT:-2}
            # TEST6: switch BTHS on early (only if the car has it off), long before the phone comes; nothing is offered yet.
            # After one good start the phone tries Android Auto at every start, and a switch-on at 3.5 min was refused (issue 3).
            [ $b = 0 ] && $D/aa-bt $pid ${AABTEARLY:-180} early >> $R/aa-bt.log 2>&1 < /dev/null
            # announce only once the MMI has settled: held knocks came every 5-10 s and paused the music 11 times (car, 2026-12-25).
            # Test: does the phone (it knows Android Auto in this car) find a late announcement by itself?
            [ $b = 0 ] && [ -f $R/mmi-starting ] && { while [ -f $R/mmi-starting ] && [ ! -f $R/stop ]; do sleep 2; done
                echo "$(date +%H:%M:%S) aa-start: announcing wireless Android Auto now" >> $P/aa-diary.log 2> /dev/null; }
            $D/aa-bt $pid 0 own >> $R/aa-bt.log 2>&1 < /dev/null
            b=$((b + 1)); sleep ${AABTWAIT:-30}
        done
    ) &
fi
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
    # room per picture in the film, in KB (default in aa-hu): a number in the file aa-frame-kb beside aa-disabled
    fkb=
    [ -f $P/aa-frame-kb ] && fkb=$(cat $P/aa-frame-kb)
    case "$fkb" in [1-9][0-9]|[1-2][0-9][0-9]) fkb="--frame-kb $fkb" ;; *) fkb= ;; esac
    $D/aa-hu --screen $chip $snd $mic $wifi $fkb $extra $cpopt --cert $D/certs/jvc --pages $D/pages.bin --settings $P/aa.conf --capture $R > aa.log 2>&1
    e=$?
    if [ -n "$chip" ]; then
        # after a crash: aa-chip notices it and puts everything back itself (about 5 s); "off" makes sure
        case $e in 0|10|20) ;; *) sleep 8; $D/aa-chip off > chip-off.log 2>&1 ;; esac
        $D/aa-chip menu > /dev/null 2>&1                 # Audi's menu, unless the reversing camera is on
    else
        [ -f aacover ] || $D/lmshow 16 > /dev/null 2>&1
    fi
    [ -f aa.old2 ] && cp aa.old2 aa.old3; [ -f aa.old ] && cp aa.old aa.old2      # the last three runs, to read after a drive
    cp aa.log aa.old
    extra=
    [ $e = 10 ] && extra=--resume                       # broken session: open again if the phone comes back
    # the connection broke: a phone that is still plugged in only starts Android Auto again after a USB reset, also after a long session
    grep "phone gone / error" aa.log > /dev/null && grep "session running" aa.log > /dev/null && extra="$extra --usb-reset"
    # keep the end of a broken session: the memory disk is gone after a restart
    if [ $e = 20 ] && [ -n "$cpopt" ]; then
        # the user chose Apple CarPlay: aa-hu has put the video chip back and freed port 5300 and the USB. CarPlay runs in the foreground;
        # meanwhile aa-bt leaves Android Auto knocks alone (the file carplay-running). Not a failed start.
        echo 1 > carplay-running
        echo "$(date +%H:%M:%S) aa-start: Apple CarPlay chosen in App connect" >> $P/aa-diary.log 2> /dev/null
        ${AAKSH:-/bin/ksh} $CP/cp-start.sh > cp-start.log 2>&1 < /dev/null
        c=$?
        rm -f carplay-running
        echo "$(date +%H:%M:%S) aa-start: Apple CarPlay ended ($c)" >> $P/aa-diary.log 2> /dev/null
        [ $c = 4 ] && exit 0                            # 4: the video chip is not back to Audi's: no aa-hu until the next MMI start
        extra=; fails=0; sleep 1; continue
    fi
    [ $e != 0 ] && grep -v -e "msg=0x000" -e "sound:" aa.log | sed -n -e ':a' -e '$p' -e 'N' -e '41,$D' -e 'ba' > $P/aa-last.log 2> /dev/null
    if [ $((SECONDS - t)) -lt 60 ]; then
        fails=$((fails + 1))
        [ $fails -ge 10 ] && exit 1                     # ten short runs in a row: give up until the next start
    else
        fails=0
    fi
    sleep 2
done
