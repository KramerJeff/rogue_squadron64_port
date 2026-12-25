import json
from pathlib import Path

from shader_text import page_shader

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[2] / "build/sky_mockup"
CAPTURES = Path.home() / "rs64_work/sky_tool"


def captured(folder):
    levels = [json.loads(path.read_text()) for path in folder.glob("cap_*/info.json")]
    return sorted(levels, key=lambda level: level["level"])


def with_kept(levels, folder):
    sliders = {p["id"] for p in json.loads((HERE / "params.json").read_text()) if "id" in p}
    kept = {sky["level"]: sky for sky in (json.loads(path.read_text()) for path in folder.glob("*.json"))
            if "level" in sky}
    result = []
    for level in levels:
        sky = kept.get(level["level"], {})
        start = {**level["start"], **{name: value for name, value in sky.items() if name in sliders}}
        own = {"horizon": sky["HORIZON"]} if "HORIZON" in sky else {}
        result.append({**level, **own, "start": start, "kept": bool(sky)})
    return result


def page(levels):
    text = (HERE / "page.html").read_text()
    text = text.replace("/*SKY*/", json.dumps(page_shader()))
    text = text.replace("/*PARAMS*/", (HERE / "params.json").read_text())
    return text.replace("/*DATA*/", json.dumps(levels))


if __name__ == "__main__":
    levels = with_kept(captured(CAPTURES), HERE / "settings")
    if not levels:
        raise SystemExit("no level is captured yet: run capture.sh <level>")
    OUT.mkdir(parents=True, exist_ok=True)
    out = OUT / "sky_all_levels.html"
    out.write_text(page(levels))
    print(out, len(levels), "levels", "%.1f MB" % (out.stat().st_size / 1e6))
