#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../../.." && pwd)
unset DISPLAY WAYLAND_DISPLAY; export EGL_PLATFORM=surfaceless LP_NUM_THREADS=${LP:-4}
PACK=${PACK:-$(ls -t "$R"/build/a_rogue_hd_*.zip "$R"/../../../build/a_rogue_hd_*.zip 2>/dev/null | head -1)}
rm -rf "$2"; mkdir -p "$2/save"; export RS64_LAND_SHOTS="$2" RS64_LAND_FRAMES=${FRAMES:-60,170,280}
printf "look=remaster\nwidescreen=16:9\ndraw_distance=max\nanti_aliasing=${AA:-4x}\n" > "$2/save/settings.ini"
timeout 400 "$R/build/native/rs64" --rom "$R/rogue_squadron.z64" --save-dir "$2/save" ${PACK:+--hd-pack "$PACK"} \
 --render-size ${SIZE:-1280x720} --fixed-step --mission $1 --exit-at "mission_frame#1600" --screenshot "$2/x.png" --input "$H/${INPUT:-level.txt}" --timeout 390 > "$2/out.txt" 2>&1
r=$?; grep -E "does not compile|falls back|land tool" "$2/out.txt"; [ $r = 0 ] || { echo "level $1 failed ($r)"; tail -3 "$2/out.txt"; exit 1; }
