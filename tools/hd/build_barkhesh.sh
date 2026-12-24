#!/bin/bash
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: build_barkhesh.sh <png dir from convert_images.py> <base pack.zip> <output dir>" >&2
    echo "writes the upscaled PNGs to <output dir> and the pack to <output dir>.zip; PYTHON names the Python to use" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
out=${3%/}
layout=$here/barkhesh_layout.json
only=()
for part in data/level/lv_1/opkg_HMT data/imp_stuff/megaturret_HMT data/imp_stuff/gun_turret_HMT \
    data/imp_stuff/cargo01_HMT data/reb_stuff/r_transp_HMT data/reb_stuff/r_combat_HMT \
    $(grep -o 'data/level/tex/[0-9]*' "$layout" | sort -u); do
    only+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$layout" "${only[@]}" \
    --no-grain _b_co2_ --no-grain _i_bun_ --no-grain _i_rfc_ --no-grain data/imp_stuff/ --no-grain data/reb_stuff/
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --method lanczos \
    --only data/imp_stuff/megaturret_HMT/02_i_gtu_hi_brl_ba --only data/imp_stuff/gun_turret_HMT/02_i_gtu_hi_bbase
"$python" "$here/../build_hd_pack.py" --src "$out" --base "$2" --out "$out.zip" --workers "${WORKERS:-4}"
"$python" "$here/../build_hd_pack.py" --verify --out "$out.zip"
