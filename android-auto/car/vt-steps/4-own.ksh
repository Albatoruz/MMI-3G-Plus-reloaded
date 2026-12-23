# The same recording with our own decoder. F = waze | menus
cd $R || stopit "step 1 first"
runs "aa-hu --" && stopit "Android Auto still runs: step 2 first"
runs "vchiptest play" && stopit "a test is still running"
runs "fbplay" && stopit "the comparison still runs"
[ -f chip-$F.log ] && { grep "^everything is back" chip-$F.log > /dev/null || stopit "the chip test did not put everything back"; }
./fbplay $C/$F.own $N > own-$F.log 2>&1 < /dev/null &
sleep 1; echo "RESULT: started $F with our own decoder"
