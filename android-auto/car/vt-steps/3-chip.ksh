# Video chip. Full paths: Audi's player opens the files itself, from its own folder (2026-12-23). F = chart (N 10) | waze (N 25) | menus (N 50)
cd $R || stopit "step 1 first"
runs "aa-hu --" && stopit "Android Auto still runs: step 2 first"
runs "vchiptest play" && stopit "a test is still running"
runs "fbplay" && stopit "the comparison still runs"
grep "^check: usable" check.log > /dev/null || stopit "step 1 did not say usable"
for f in chart waze menus; do [ -f $f.mp4 ] && rm $f.mp4; done
take $F.bin $F.mp4
./vchiptest play $R/blank25.mp4 $R/$F.mp4 $N > chip-$F.log 2>&1 < /dev/null &
sleep 1; echo "RESULT: started $F, about $((N + 10)) seconds"
