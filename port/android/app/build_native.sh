#!/bin/bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
ndk=${ANDROID_NDK:-$HOME/android/android-ndk-r30}
build=$root/build/android
libs=$root/build/rs64_app
pacing=OFF
if [ "${1:-}" = pacing ]; then
    build=$root/build/android-pacing
    libs=$root/build/rs64_app/pacing
    pacing=ON
fi
out=$libs/lib/arm64-v8a
strip=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip

if [ ! -d "$root/build/sdl2/SDL2-2.30.12" ]; then
    echo "no SDL2 source; run tools/port/fetch_sdl2.sh first" >&2
    exit 1
fi
if [ ! -f "$build/build.ninja" ]; then
    cmake -S "$root/port" -B "$build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33 -DRS64_PACING_LOG=$pacing
fi
cmake --build "$build"
if [ ! -f "$build/librs64.so" ]; then
    echo "$build has no librs64.so" >&2
    exit 1
fi

rm -rf "$out"
mkdir -p "$out"
"$strip" --strip-all -o "$out/librs64.so" "$build/librs64.so"
"$strip" --strip-all -o "$out/libSDL2.so" "$build/sdl2/libSDL2.so"
echo "native libraries in $out"
