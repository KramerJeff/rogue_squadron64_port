import base64
import gzip
import io
import json
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "build/ships/compare"
SHIPS = {
    "xwing": "X-wing", "awing": "A-wing", "ywing": "Y-wing", "snowspeeder": "Snowspeeder", "falcon": "Millennium Falcon",
    "tiefighter": "TIE fighter", "tiebomber": "TIE bomber", "tieinter": "TIE interceptor", "koelsch": "Naboo starfighter", "t16": "T-16 skyhopper", "vwing": "V-wing",
    "probedroid": "Probe droid", "atat": "AT-AT", "atst": "AT-ST", "shuttle": "Imperial shuttle", "atpt": "AT-PT", "gunturret": "Imperial gun turret", "misturret": "Imperial missile turret", "generator": "Shield generator",
}
BRIGHTNESS = {"xwing": 83, "awing": 63, "ywing": 77, "snowspeeder": 86, "falcon": 64, "tiefighter": 60, "tiebomber": 70, "tieinter": 57, "koelsch": 65, "t16": 65, "vwing": 84, "probedroid": 85, "atat": 85, "atst": 85, "shuttle": 85, "atpt": 85, "gunturret": 85, "misturret": 85, "generator": 85}
ROW = np.dtype([("place", "<f4", 3), ("way", "i1", 4), ("sheet", "<f4", 2), ("shade", "u1", 4)])


def vertices(places, ways, sheets, shades):
    rows = np.zeros(len(places), ROW)
    rows["place"], rows["sheet"] = places, sheets
    rows["way"][:, :3] = np.round(np.clip(ways, -1, 1) * 127)
    rows["shade"] = np.floor(np.clip(shades, 0, 1) * 255 + 0.5)
    return rows


def grouped(materials):
    materials = np.asarray(materials)
    order = np.argsort(materials, kind="stable")
    numbers, starts, counts = np.unique(materials[order], return_index=True, return_counts=True)
    return order, [(int(n), int(s), int(c)) for n, s, c in zip(numbers, starts, counts)]


def text_of(data):
    return base64.b64encode(data).decode("ascii")


def picture(path, kind, original):
    from PIL import Image
    if original:
        return "data:image/png;base64," + text_of(path.read_bytes())
    image, out = Image.open(path), io.BytesIO()
    if kind == "height":
        if image.mode.startswith("I"):
            image = Image.fromarray((np.asarray(image) / 257).astype(np.uint8))
        image.convert("L").save(out, "PNG", optimize=True)
        return "data:image/png;base64," + text_of(out.getvalue())
    image.convert("RGB").save(out, "JPEG", quality=88, subsampling=0 if kind == "finish" else 2)
    return "data:image/jpeg;base64," + text_of(out.getvalue())


def pack(ship, folder, versions=("today", "new"), originals=("today",)):
    sides = {}
    for side in versions:
        info = json.loads((folder / f"{ship}_{side}_model.json").read_text())
        pictures, places = [], {}
        for material in info["materials"]:
            for kind, path in material["pictures"].items():
                if path not in places:
                    places[path] = len(pictures)
                    pictures.append(picture(Path(sys.argv[1]) / path if side in originals else ROOT / path, kind, side in originals))
                material["pictures"][kind] = places[path]
        blob = gzip.compress((folder / f"{ship}_{side}_model.bin").read_bytes(), 9, mtime=0)
        sides[side] = dict(info, pictures=pictures, data=text_of(blob))
    (folder / f"{ship}.json").write_text(json.dumps(dict(ship=ship, **sides)))


def write_page(folder, out, title="Ship comparison", versions=(("today", "Original", True), ("new", "New", False)), ships=None, brightness=None, photos=None):
    ships, brightness = ships or SHIPS, brightness or BRIGHTNESS
    missing = [ship for ship in ships if not (folder / f"{ship}.json").exists()]
    if missing:
        raise SystemExit(f"not exported yet: {', '.join(missing)}")
    blocks = "\n".join(f'<script type="application/json" id="ship_{ship}">{(folder / f"{ship}.json").read_text()}</script>' for ship in ships)
    page = (Path(__file__).with_name("compare_page.html")).read_text(encoding="utf-8")
    out.write_text(page.replace("/*NAMES*/", json.dumps(ships)).replace("/*BRIGHTNESS*/", json.dumps(brightness)).replace("/*PHOTOS*/", json.dumps(photos or {})).replace("/*TITLE*/", title).replace("/*SIDES*/", json.dumps(versions)).replace("<!--SHIPS-->", blocks), encoding="utf-8", newline="\n")
    return out


if __name__ == "__main__":
    for name in SHIPS if len(sys.argv) > 1 else ():
        pack(name, OUT)
        print(name, f"{(OUT / f'{name}.json').stat().st_size / 1e6:.1f} MB", flush=True)
    made = write_page(OUT, OUT / "ship_comparison.html")
    print(made, f"{made.stat().st_size / 1e6:.1f} MB")
