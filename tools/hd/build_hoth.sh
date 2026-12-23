#!/bin/bash
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: build_hoth.sh <png dir from convert_images.py> <base pack.zip> <output dir>" >&2
    echo "writes the upscaled PNGs to <output dir> and the pack to <output dir>.zip; PYTHON names the Python to use" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
out=${3%/}
layout=$here/hoth_layout.json
only=()
for part in data/level/lv_i/opkg_HMT data/pl_crafts/snowspeeder_HMT data/pl_crafts/wmspdr_HMT data/pl_crafts/c_spdr_HMT \
    data/pl_crafts/wmfalc_HMT data/imp_stuff/atat_HMT data/imp_stuff/atat_lo_HMT data/imp_stuff/atst_HMT \
    data/imp_stuff/atst_hi_HMT data/imp_stuff/trooper_HMT data/imp_stuff/bsoldier_HMT data/reb_stuff/r_pilot_HMT \
    data/reb_stuff/r_turret_HMT $(grep -o 'data/level/tex/[0-9]*' "$layout" | sort -u); do
    only+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$layout" "${only[@]}"
"$python" "$here/../build_hd_pack.py" --src "$out" --base "$2" --out "$out.zip" --workers "${WORKERS:-4}"
"$python" "$here/../build_hd_pack.py" --verify --out "$out.zip"
