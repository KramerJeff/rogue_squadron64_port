#!/bin/bash
R=$(cd "$(dirname "$0")/../../.." && pwd)
[ -e "$R/build/native/build.ninja" ] || CC=clang cmake -S "$R/port" -B "$R/build/native" -G Ninja || exit 1
cmake --build "$R/build/native" --target rs64 || exit 1
exec python3 -B "$R/tools/port/model_viewer/server.py" "$@"
