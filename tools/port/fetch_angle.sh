#!/bin/bash
set -euo pipefail

VERSION=43.10.1
SHA256=ff9986831bf094c492caa2cfc34c0a8a769841f0973866f23f24388b8041c15a
NAME=electron-v$VERSION-win32-x64.zip
URL=https://github.com/electron/electron/releases/download/v$VERSION/$NAME

root=$(cd "$(dirname "$0")/../.." && pwd)
out=$root/build/angle
archive=$out/$NAME
mkdir -p "$out"

if [ ! -f "$archive" ] || ! echo "$SHA256  $archive" | sha256sum -c --status; then
    rm -f "$archive.part"
    curl -fL --retry 3 -o "$archive.part" "$URL"
    mv "$archive.part" "$archive"
fi

if ! echo "$SHA256  $archive" | sha256sum -c --status; then
    echo "sha256 mismatch for $archive" >&2
    rm -f "$archive"
    exit 1
fi
echo "sha256 ok"

rm -rf "$out/files"
mkdir "$out/files"
python3 -I - "$archive" "$out/files" <<'PY'
import pathlib
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as z:
    for name in ("libEGL.dll", "libGLESv2.dll", "LICENSE", "LICENSES.chromium.html"):
        pathlib.Path(sys.argv[2], name).write_bytes(z.read(name))
PY
echo "unpacked $out/files"
