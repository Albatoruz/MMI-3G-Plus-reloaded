# Everything back, also after a crash. Then: reversing camera, restart the MMI.
cd $R || exit 1
echo x > live-stop
if runs "aa-hu.new --"; then ( echo quit; sleep 1 ) | $H/aakeys; sleep 2; runs "aa-hu.new --" && slay -f -Q aa-hu.new; fi
slay -f -Q fbplay; if runs "vchiptest.new live"; then slay -f vchiptest.new; i=0; while runs "vchiptest.new live" && [ $i -lt 10 ]; do i=$((i + 1)); sleep 1; done; fi
if runs "vchiptest play"; then slay -f vchiptest; i=0; while runs "vchiptest play" && [ $i -lt 10 ]; do i=$((i + 1)); sleep 1; done; fi
./vchiptest off > off.log 2>&1; cat off.log
if [ -x vchiptest.new ]; then ./vchiptest.new menu; else ./lmshow 16; fi   # never over a running camera (it went black, 2026-12-23)
if grep "^everything is back" off.log > /dev/null; then echo "RESULT: all back"; else echo "RESULT: NOT back, restart the MMI now"; fi
