#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); O=~/rs64_work/sky_tool/check_$1
[ -f "$2" ] || { echo "usage: check.sh <level> <settings file>"; exit 1; }
export RS64_SKY_LOOK=$(realpath "$2") RS64_SKY_FROM=${FROM:-150} RS64_SKY_EVERY=${EVERY:-1} RS64_SKY_COUNT=${COUNT:-1}
bash "$H/play.sh" $1 "$O" ${INPUT:-level.txt} && ls "$O"/*.png
