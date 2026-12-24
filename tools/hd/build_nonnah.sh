#!/bin/bash
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: build_nonnah.sh <png dir from convert_images.py> <base pack.zip> <output dir>" >&2
    echo "writes the upscaled PNGs to <output dir> and the pack to <output dir>.zip; PYTHON names the Python to use" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
out=${3%/}
layout=$here/nonnah_layout.json
sea=$here/corellia_layout.json
shared=()
for part in $(grep -o 'data/level/tex/[0-9]*' "$sea" | sort -u); do
    shared+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$sea" "${shared[@]}"
only=()
for part in data/level/lv_2/opkg_HMT data/imp_stuff/tankdroid_HMT data/reb_stuff/atpt_i_hi_HMT \
    $(cd "$1" && ls data/pl_crafts/awing_HMT/*.png data/pl_crafts/wmawng_HMT/*.png | grep -v _glw_) \
    data/pl_crafts/c_awg_HMT $(grep -o 'data/level/tex/[0-9]*' "$layout" | sort -u); do
    only+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$layout" "${only[@]}" \
    --no-grain data/level/lv_2/ --no-grain data/imp_stuff/ --no-grain data/reb_stuff/
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --method lanczos --only data/pl_crafts/c_awg_HMT/02_c_awg_wo_1 \
    --only lv_2/opkg_HMT/00_non_panels --only lv_2/opkg_HMT/02_rim01_kor --only lv_2/opkg_HMT/03_non_brnmrk01
"$python" "$here/../build_hd_pack.py" --src "$out" --base "$2" --out "$out.zip" --workers "${WORKERS:-4}"
"$python" "$here/../build_hd_pack.py" --verify --out "$out.zip"
