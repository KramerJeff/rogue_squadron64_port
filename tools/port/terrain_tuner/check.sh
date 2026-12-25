#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); O=~/rs64_work/land_tool/check_$1
[ -f "$2" ] || { echo "usage: check.sh <level> <settings file>"; exit 1; }
RS64_LAND_LOOK=$(realpath "$2") bash "$H/play.sh" $1 "$O" && ls "$O"/*.png
