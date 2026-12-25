#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); PY=${PYTHON:-$HOME/venvs/rs64_hd/bin/python}
[ $# -gt 0 ] || { echo "usage: capture.sh <level>..."; exit 1; }
one() { case $1 in 10) echo "Taloraan has no ground to tune."; return ;; 3|15) FRAMES=280,420,560 ;; 8) FRAMES=60,120,190 ;; esac; export FRAMES; C=~/rs64_work/land_tool/cap_$1; RS64_LAND_PARTS=1 bash "$H/play.sh" $1 "$C" && "$PY" -B "$H/pack.py" $1 "$C" && find "$C" -name "*.png" ! -name "game_*" -delete || { echo "level $1 was NOT captured: run it again"; return 1; }; }
export -f one; export H PY
printf "%s\n" "$@" | xargs -P ${JOBS:-3} -I{} bash -c 'one {}'
"$PY" -B "$H/gather.py"
