#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd)
for c in ~/rs64_work/sky_tool/cap_*; do ${PYTHON:-$HOME/venvs/rs64_hd/bin/python} -B "$H/pack.py" ${c##*_} "$c" | tail -1 | cut -d' ' -f1-3 & done; wait
