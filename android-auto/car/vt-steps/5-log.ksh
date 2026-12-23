# Shows what the runs said and what still runs. Changes nothing.
cd $R || exit 1
for f in ${ONLY:-chip-*.log own-*.log live-*.log size-*.log}; do [ -f $f ] && { echo "=== $f"; cat $f; }; done
pidin ar | grep -v grep | grep -e vchiptest -e fbplay -e "aa-hu"
sloginfo -t 2>/dev/null | grep -i -e tvp -e vcap -e NVTS -e "input dimension" | sed -n '1,12p'
echo "RESULT: end of log"
