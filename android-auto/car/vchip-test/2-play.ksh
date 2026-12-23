# F = chart | waze | menus, N = seconds. Android Auto must not be on the screen.
cd /fs/tmpfs/vchip-test || exit 1
./vchiptest play blank25.mp4 $F.mp4 $N > play-$F.log 2>&1 < /dev/null &
echo started
