#!/bin/bash
# Two short clips for tests/check_shots.py: a colourful SDR one, and an HDR10 one
# with eight grey bands whose PQ signal is 0, 1/8, 2/8 ... 7/8.
set -euo pipefail
mkdir -p "$1"
ffmpeg -v error -y -f lavfi -i "testsrc2=s=1280x720:r=24:d=20" -c:v libx264 -preset ultrafast -pix_fmt yuv420p "$1/sdr.mkv"
ffmpeg -v error -y -f lavfi -i "color=black:s=1280x720:r=24:d=20,format=yuv420p10le,geq=lum='64+876*floor(X/160)/8':cb=512:cr=512,setparams=color_primaries=bt2020:color_trc=smpte2084:colorspace=bt2020nc:range=tv" \
  -c:v libx265 -preset ultrafast -x265-params "log-level=none:lossless=1:colorprim=bt2020:transfer=smpte2084:colormatrix=bt2020nc:range=limited:master-display=G(13250,34500)B(7500,3000)R(34000,16000)WP(15635,16450)L(40000000,50):max-cll=1200,180" "$1/hdr.mkv"
# Smaller than any screen, so that there's something to upscale.
ffmpeg -v error -y -i "$1/sdr.mkv" -vf scale=640:360 -c:v libx264 -preset ultrafast -crf 12 "$1/small.mkv"
