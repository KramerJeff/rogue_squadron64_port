import gzip
import io
import json
import math

import numpy as np

import compare_page
import game_pack

OUT = compare_page.ROOT / "build/ships/detail/page"
VERSIONS = (("high", "High", False), ("low", "Low", False))
OPEN = {"xwing": {"wings_b": -12.0, "wings_a": 12.0}}


def rolled(rows, angle):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    rows = rows.copy()
    for field in ("place", "way"):
        x, z = rows[field][:, 0].astype(float), rows[field][:, 2].astype(float)
        rows[field][:, 0], rows[field][:, 2] = c * x + s * z, c * z - s * x
    return rows


def picture(path, kind):
    from PIL import Image
    image, out = Image.open(path), io.BytesIO()
    if image.mode.startswith("I"):
        image = Image.fromarray((np.asarray(image) / 257).astype(np.uint8))
    image.convert("L" if kind == "height" else "RGB").convert("RGB").save(out, "WEBP", quality=86, lossless=kind == "height", method=4)
    return "data:image/webp;base64," + compare_page.text_of(out.getvalue())


def joined(parts, arrays, pictures, turns):
    materials, groups, rows, start = [], [], [], 0
    for name, part in parts.items():
        first = len(materials)
        for material in part["materials"]:
            numbers = {kind: pictures.setdefault((path, kind), len(pictures)) for kind, path in material["pictures"].items()}
            materials.append(dict(material, pictures=numbers))
        groups += [(number + first, at + start, count) for number, at, count in part["groups"]]
        rows.append(rolled(arrays[name], turns.get(name, 0)))
        start += len(arrays[name]) // 3
    rows = np.concatenate(rows)
    return dict(materials=materials, groups=groups, triangles=start, low=rows["place"].min(0).tolist(), high=rows["place"].max(0).tolist(),
                data=compare_page.text_of(gzip.compress(rows.tobytes(), 9, mtime=0)))


def pack(ship):
    pictures, sides = {}, {}
    for level, _, _ in VERSIONS:
        name = ship if level == "high" else f"{ship}_{level}"
        parts = json.loads((game_pack.PARTS / f"{name}.json").read_text())
        sides[level] = joined(parts, np.load(game_pack.PARTS / f"{name}.npz"), pictures, OPEN.get(ship, {}))
    made = [picture(compare_page.ROOT / path, kind) for path, kind in pictures]
    (OUT / f"{ship}.json").write_text(json.dumps(dict(ship=ship, pictures=made, **sides)))
    return ship, [sides[level]["triangles"] for level, _, _ in VERSIONS]


def main():
    from multiprocessing import Pool
    OUT.mkdir(parents=True, exist_ok=True)
    with Pool(4) as pool:
        for ship, counts in pool.imap(pack, compare_page.SHIPS):
            print(ship, counts, flush=True)
    made = compare_page.write_page(OUT, OUT.parent / "ship_detail_comparison.html", "Ship detail levels", VERSIONS)
    print(made, f"{made.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
