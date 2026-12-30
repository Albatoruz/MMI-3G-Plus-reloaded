#!/bin/sh
# Makes films like an iPhone's (High, CABAC, no B-pictures, 800x480) with FFmpeg and compares every decoded picture.
cd "$(dirname "$0")/../../.." || exit 1
FF=${FFMPEG:-../../tools/ffmpeg/bin/ffmpeg.exe}; D=src/out/pc/avcfilms; mkdir -p "$D"
one() {   # name, source, bit rate, reference pictures, slices
    [ -s "$D/$1.yuv" ] || { "$FF" -y -loglevel error -f lavfi -i "$2" -frames:v 90 -pix_fmt yuv420p -c:v libx264 -profile:v high -level 3.1 \
        -x264-params "cabac=1:bframes=0:8x8dct=1:ref=$4:slices=$5:keyint=60:scenecut=0" -b:v $3 "$D/$1.h264" &&
        "$FF" -y -loglevel error -i "$D/$1.h264" -f rawvideo -pix_fmt yuv420p "$D/$1.yuv"; }
    r=$(src/out/pc/avc_compare.exe "$D/$1.h264" "$D/$1.yuv") && s=0 || s=1; echo "$1:"; echo "$r"; return $s
}
one calm "testsrc2=size=800x480:rate=30" 3M 1 1 & a=$!
one busy "mandelbrot=size=800x480:rate=30" 6M 3 1 & b=$!
one slices "testsrc2=size=800x480:rate=30" 4M 2 4 & c=$!
wait $a; x=$?; wait $b; y=$?; wait $c; z=$?; exit $((x + y + z))
