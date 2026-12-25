import json
from pathlib import Path

import numpy as np

from coding import pack

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[2] / "build/terrain_tuner"
CAPTURES = Path.home() / "rs64_work/land_tool"


def captured(folder):
    levels = [json.loads(path.read_text()) for path in folder.glob("cap_*/info.json")]
    return sorted(levels, key=lambda level: level["level"])


def with_kept(levels, folder):
    sliders = {p["id"] for p in json.loads((HERE / "params.json").read_text()) if "id" in p}
    files = [json.loads(path.read_text()) for path in folder.glob("*.json")]
    kept = {look["level"]: look for look in files if "level" in look}
    result = []
    for level in levels:
        look = kept.get(level["level"], {})
        start = {**level["start"], **{name: value for name, value in look.items() if name in sliders}}
        result.append({**level, "game": level["start"], "start": start, "kept": bool(look)})
    return result


def page(levels, paint):
    text = (HERE / "page.html").read_text()
    text = text.replace("/*PAINT*/", json.dumps(paint))
    text = text.replace("/*PARAMS*/", (HERE / "params.json").read_text())
    return text.replace("/*DATA*/", json.dumps(levels))


def newest(folder, name):
    return max(folder.glob(f"cap_*/{name}"), key=lambda path: path.stat().st_mtime)


if __name__ == "__main__":
    levels = with_kept(captured(CAPTURES), HERE / "settings")
    if not levels:
        raise SystemExit("no level is captured yet: run capture.sh <level>")
    OUT.mkdir(parents=True, exist_ok=True)
    grain = np.fromfile(newest(CAPTURES, "grain.bin"), np.uint8)
    (OUT / "grain.js").write_text(f'const GRAIN="{pack([grain])}";\n')
    out = OUT / "terrain_all_levels.html"
    out.write_text(page(levels, newest(CAPTURES, "paint.glsl").read_text()))
    print(out, len(levels), "levels")
