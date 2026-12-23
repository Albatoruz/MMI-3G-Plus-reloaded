# Copies the program to RAM and only reads: same software as on the PC? Does the video chip hold Audi's values?
date; [ -f $C/list.txt ] || stopit "test files not found on the SD card ($C)"
mkdir -p $R; df -k /fs/tmpfs; pidin info | grep -i freemem
[ "$(sum $FLASH/sbin/io-media-nvidia)" = "1040036853 3298076" ] || stopit "io-media-nvidia is another version"
[ "$(sum $FLASH/etc/NvDspCodecs.elf)" = "2604588740 2845012" ] || stopit "NvDspCodecs.elf is another version"
runs "vchiptest play" && stopit "a test is still running"
for f in vchiptest fbplay lmshow; do take $f $f; chmod 755 $R/$f; done
take blank25.bin blank25.mp4
cd $R || exit 1
./vchiptest check > check.log 2>&1; e=$?; cat check.log
n=0; while read a b c d; do [ "$c" = original ] && n=$((n + 1)); done < check.log
echo "values as expected: $n of 19"
if [ $e = 0 ] && [ $n = 19 ]; then echo "RESULT: ready"; else echo "RESULT: NOT ready, do not play"; fi
