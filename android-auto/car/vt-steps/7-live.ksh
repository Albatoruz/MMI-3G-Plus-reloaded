# The phone's live Android Auto through the video chip. Parked only. SUMS (from vt.sh) = the programs as on the PC.
cd $R || stopit "step 1 first"
grep "^check: usable" check.log > /dev/null || stopit "step 1 did not say usable"
runs "aa-hu --" && stopit "Android Auto already runs"
runs "vchiptest play" && stopit "a test is still running"; runs "vchiptest.new live" && stopit "a live test is still running"; runs "fbplay" && stopit "the comparison still runs"
set -- $SUMS
[ "$(sum $R/aa-hu.new)" = "$1 $2" ] || stopit "aa-hu arrived damaged"
[ "$(sum $R/vchiptest.new)" = "$3 $4" ] || stopit "vchiptest arrived damaged"
chmod 755 aa-hu.new vchiptest.new
[ -f $H/certs/jvc/hu.crt ] || stopit "certificate not found"
for f in chart waze menus; do [ -f $f.mp4 ] && rm $f.mp4; done
# own script file, so that the SSH connection is free at once. aa-hu waits 60 s for a phone: up to 5 tries, one session.
# No recordings (the folder does not exist); the per-picture lines would fill the small RAM disk.
[ -f live-stop ] && rm live-stop
cat > live-run.sh <<END
trap '' 1
cd $R
i=0
# up to 5 phone connections one after the other; vt.sh off ends it (live-stop)
while [ \$i -lt 5 ] && [ ! -f live-stop ]; do
    i=\$((i + 1)); k=0
    ./vchiptest.new live $R/blank25.mp4 /fs/aa/LIVE.mp4 1140 > live-chip\$i.log 2>&1 &
    v=\$!
    while [ \$k -lt 5 ] && [ ! -f live-stop ]; do
        k=\$((k + 1))
        ./aa-hu.new --cert $H/certs/jvc --capture $R/none --live /fs/aa/LIVE.mp4 --lead ${LEAD:-4} --margins 0 0 --dpi 160 --unacked 1 2>&1 | grep -v -e "msg=0x0000" -e "msg=0x0001 " -e "live file: opened" -e "live file: closed" > live-hu\$i.log
        grep "TLS OK" live-hu\$i.log > /dev/null && break
    done
    wait \$v
done
END
for f in live-chip*.log live-hu*.log; do [ -f $f ] && rm $f; done
/bin/ksh live-run.sh > /dev/null 2>&1 < /dev/null &
sleep 3; runs "aa-hu.new --" || { cat live-hu1.log; stopit "Android Auto did not start"; }
echo "RESULT: waiting for the phone (5 minutes)"
