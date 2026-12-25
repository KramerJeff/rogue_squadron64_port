#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); L=$1; C=~/rs64_work/sky_tool/cap_$L
case $L in 5|17) echo "Level $L has a star sky: the new sky would wipe out the stars."; exit 1 ;;
10) echo "Taloraan's sky is cloud above and below: it needs its own version."; exit 1 ;;
''|*[!0-9]*) echo "usage: capture.sh <level>"; exit 1 ;; esac
rm -rf "$C"; mkdir -p "$C"; export RS64_SKY_PARTS=1
RS64_SKY_FROM=26 RS64_SKY_EVERY=62 RS64_SKY_COUNT=3 bash "$H/play.sh" $L "$C/a" level.txt &
RS64_SKY_FROM=274 RS64_SKY_NAME=3 bash "$H/play.sh" $L "$C/b" level.txt &
RS64_SKY_FROM=120 RS64_SKY_NAME=4 bash "$H/play.sh" $L "$C/c" climb.txt &
RS64_SKY_BODY=1 RS64_SKY_FROM=60 RS64_SKY_NAME=5 bash "$H/play.sh" $L "$C/d" turn.txt &
wait
${PYTHON:-$HOME/venvs/rs64_hd/bin/python} -B "$H/pack.py" $L "$C" && ${PYTHON:-$HOME/venvs/rs64_hd/bin/python} -B "$H/gather.py"
