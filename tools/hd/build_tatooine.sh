#!/bin/bash
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: build_tatooine.sh <png dir from convert_images.py> <base pack.zip> <output dir>" >&2
    echo "writes the upscaled PNGs to <output dir> and the pack to <output dir>.zip; PYTHON names the Python to use" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
out=${3%/}
layout=$here/tatooine_layout.json
only=()
for part in data/level/lv_0/ data/level/sky_0_HMT data/pl_crafts/wmxwng_HMT data/pl_crafts/xwing_HMT data/weapons_HMT \
    data/gnrc_stuff/destbuild data/gnrc_stuff/civilian data/gnrc_stuff/sfx data/gnrc_stuff/tat_sun \
    data/imp_stuff/prbdroid data/imp_stuff/tie $(grep -o 'data/level/tex/[0-9]*' "$layout" | sort -u); do
    only+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$layout" "${only[@]}"
"$python" "$here/../build_hd_pack.py" --src "$out" --base "$2" --out "$out.zip" --workers "${WORKERS:-4}"
"$python" "$here/../build_hd_pack.py" --verify --out "$out.zip"
