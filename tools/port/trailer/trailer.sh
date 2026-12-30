#!/bin/sh
python="${PYTHON:-$HOME/venvs/rs64_hd/bin/python}"
exec "$python" -B "$(dirname "$0")/trailer.py" "$@"
