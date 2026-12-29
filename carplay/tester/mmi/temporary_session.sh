#!/bin/ksh
# Interpreter, programs, pairing state and output are all off the card now.
SD=$1
[ "$PWD" = /fs/tmpfs/mmi-cp-test ] || exit 1
R=$PWD
trap 'cd /; rm -rf "$R"' 0
trap '' 1 2 15
ulimit -c 0 2>/dev/null
export MMI_CP_TRACE="$SD/carplay.log"
if [ -s "$MMI_CP_TRACE" ]; then
    cp "$MMI_CP_TRACE" "$SD/carplay-previous.log" || exit 1
fi
echo "Starting viewer" > "$MMI_CP_TRACE"
if [ -f "$SD/ami-wired.tag" ] && [ -f wait.bin ]; then
    export MMI_AMI_VIEW=1
    export MMI_CP_DISPLAY="$SD/display.conf"
fi
viewer=./cp-view
if [ "$MMI_DISK_RECEIVER" = 1 ]; then viewer=/mnt/mediadisk/mmi-carplay/cp-view; fi
"$viewer" "$SD/bin/cp-view" </dev/null >session.log 2>&1
rc=$?
if [ -f "$SD/bin/cp-view" ]; then
    {
        echo "Temporary session ended. Viewer exit $rc"
        echo "Viewer exit $rc" >> "$MMI_CP_TRACE"
        grep -e 'screen: first picture' -e 'screen: picture ' -e 'Camera active' -e 'No input reader' session.log
    } > "$SD/status.txt" 2>/dev/null
fi
exit $rc
