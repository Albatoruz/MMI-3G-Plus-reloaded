# Plays FILM for N seconds through our decoder on the video chip, then puts everything back. RAM only. Runs by itself, logs beside it.
# ksh film.ksh FILM.mp4 N
trap '' 1
R=${CP_RAM:-/fs/tmpfs/cp}; B=${CP_BLANK:-/mnt/mediadisk/mmi3gplus/aa/blank25.mp4}; F=$1; N=$2; cd $R || exit 1
for f in chip.log load.log status.log end.log; do [ -f $f ] && rm $f; done
> chip.log; > status.log
feed() {
    i=0; while ! grep "^@ready" chip.log > /dev/null; do i=$((i + 1)); [ $i -gt 25 ] && return; grep -e "^@end" -e "^@unusable" chip.log > /dev/null && return; echo t; sleep 1; done
    ./cp-dsp load cpdsp.bin > load.log 2>&1 || return
    echo play; echo show; i=0
    while [ $i -lt $N ]; do i=$((i + 1)); echo t; sleep 1; ./cp-dsp status cpdsp.bin 2>&1 | grep -e "^opened" -e "^no status" -e "^ccfg" -e "^bench" -e "^calls" -e "^speed" >> status.log; done
    echo hide; sleep 1
}
feed | ./cp-chip run $B $R/$F > chip.log 2>&1
{ ./cp-dsp off; ./cp-chip off; ./cp-dsp blank $B; ./cp-dsp check cpdsp.bin; echo "RESULT: finished"; } > end.log 2>&1
