#!/bin/bash
set -euo pipefail
if [ $# -ne 3 ]; then
    echo "usage: build_corellia.sh <png dir from convert_images.py> <base pack.zip> <output dir>" >&2
    echo "writes the upscaled PNGs to <output dir> and the pack to <output dir>.zip; PYTHON names the Python to use" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
out=${3%/}
layout=$here/corellia_layout.json
only=()
for part in data/level/lv_3/opkg_HMT data/imp_stuff/assboat_HMT data/gnrc_stuff/powerup_HMT \
    $(cd "$1" && ls data/imp_stuff/shuttle_HMT/*.png data/imp_stuff/hvyshut_HMT/*.png | grep -v eng_glo) \
    $(grep -o 'data/level/tex/[0-9]*' "$layout" | sort -u); do
    only+=(--only "$part")
done
"$python" "$here/../hd_upscale.py" --src "$1" --dst "$out" --strong --layout "$layout" "${only[@]}" \
    --no-grain data/level/lv_3/ --no-grain data/imp_stuff/
"$python" "$here/../build_hd_pack.py" --src "$out" --base "$2" --out "$out.zip" --workers "${WORKERS:-4}"
"$python" "$here/../build_hd_pack.py" --verify --out "$out.zip"
