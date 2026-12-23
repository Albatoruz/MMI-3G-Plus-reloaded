# Size chart through the video chip for up to 9.5 minutes, while car/sizer.py moves its edges. Ends with vt.sh off. Parked only.
cd $R || stopit "step 1 first"
grep "^check: usable" check.log > /dev/null || stopit "step 1 did not say usable"
for p in "aa-hu --" "aa-hu.new --" "vchiptest play" "vchiptest.new live" "fbplay"; do runs "$p" && stopit "still running: $p"; done
[ "$(sum $R/size.mp4)" = "$SIZE" ] || stopit "size chart arrived damaged"
[ -x vrect ] || stopit "vrect missing"
( trap '' 1; exec ./vchiptest.new live $R/blank25.mp4 $R/size.mp4 570 ) > size-chip.log 2>&1 < /dev/null &
sleep 8; sed -n '$p' size-chip.log
runs "vchiptest.new live" || { cat size-chip.log; stopit "the chart did not stay on"; }
echo "RESULT: chart on"
