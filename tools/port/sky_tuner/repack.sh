#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); export PY=${PYTHON:-$HOME/venvs/rs64_hd/bin/python} H
ls -d ~/rs64_work/sky_tool/cap_* | xargs -P 3 -I{} bash -c 'c={}; "$PY" -B "$H/pack.py" ${c##*_} "$c" | tail -1 | cut -c1-60'
"$PY" -B "$H/gather.py"
