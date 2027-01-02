import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "ships"), str(HERE.parent / "building_review")]

import bunker
import compare_page
import originals
import searchlight
import searchlight_paint

ROOT, OUT = searchlight_paint.ROOT, searchlight_paint.OUT
BUNKERS = dict(usual=("Usual (approved)", "7", (3.6, 2.4)), nine=("Level 9", "9", (4.32, 2.4)), eleven=("Level 11", "b", (6.0, 4.0)), long=("Level 18, long", "i", (4.5, 9.0)), broad=("Level 18, broad", "i", (6.0, 6.0)),
               deep=("Level 9, deep", "9", (3.6, 4.115)), six=("Level 6", "6", (3.27, 2.18)), tall=("Level 5, tall", "5", (2.4, 1.6)), square=("Level 5, square", "5", (1.8, 1.68)),
               one=("Level 1", "1", (4.32, 2.88)), onewide=("Level 1, wide", "1", (5.4, 3.6)), dam=("Level 13", "d", (4.8, 3.2)), damwide=("Level 13, wide", "d", (5.76, 3.84)))
CLIP, GALLERY = "https://www.starwars.com/video/breaching-the-endor-bunker", "https://www.starwars.com/Endor-history-gallery"
STILL = "https://lumiere-a.akamaihd.net/v1/images/"
PHOTOS = dict.fromkeys(BUNKERS, [(STILL + "image_17acbeb8.jpeg", "Film still, the doors (the clip shows the whole bunker at 0:47)", CLIP, "starwars.com")])
PHOTOS["searchlight"] = [(STILL + "open-uri20150608-27674-1a4x5cs_3c4fbf74.png", "Film still, the masts on the Endor platform", GALLERY, "starwars.com")]


def stored(name, side, parts):
    materials, groups, rows, first = [], [], [], 0
    for material, p, n, uv, shade in parts:
        p, n, uv = (np.asarray(a, float).reshape(-1, k) for a, k in ((p, 3), (n, 3), (uv, 2)))
        turn = lambda a: np.stack([a[:, 0], -a[:, 2], a[:, 1]], -1)
        rows.append(compare_page.vertices(turn(p), turn(n), np.stack([uv[:, 0], 1 - uv[:, 1]], -1), np.broadcast_to(shade, (len(p), 4))))
        groups.append((len(materials), first, len(p) // 3))
        materials.append(material)
        first += len(p) // 3
    rows = np.concatenate(rows)
    info = dict(materials=materials, groups=groups, triangles=first, low=rows["place"].min(0).tolist(), high=rows["place"].max(0).tolist())
    (OUT / f"{name}_{side}_model.json").write_text(json.dumps(info))
    (OUT / f"{name}_{side}_model.bin").write_bytes(rows.tobytes())


def material(name, picture=None, colour=(1, 1, 1), clear=1.0, glow=0.0):
    return dict(name=name, colour=list(colour), rough=0.85, metal=0.0, clear=clear, glow=glow, bump=0, chrome=False, pictures={"colour": str(picture)} if picture else {})


def old(data, mesh_name, pictures, scale, clear=()):
    out = {}
    for number, (face, picture) in enumerate(pictures):
        corners = np.array(face.corners) * scale
        uv = np.array(face.uv) if face.uv else np.zeros((len(corners), 2))
        if np.allclose(corners[0], corners[1]):
            continue
        for i in range(1, len(corners) - 1):
            k = [0, i, i + 1]
            way = np.cross(corners[i] - corners[0], corners[i + 1] - corners[0])
            way = way / (np.linalg.norm(way) or 1)
            kind = out.setdefault(str(picture), ([], [], [], []))
            kind[0].append(corners[k])
            kind[1].append(np.tile(way, (3, 1)))
            kind[2].append(uv[k])
            kind[3].append(np.tile([*(np.array(face.colour or (255, 255, 255)) / 255), 0.28 if picture is None else 1.0], (3, 1)))
    return [(material(k, None if k == "None" else k), *(np.concatenate(v) for v in kind)) for k, kind in out.items()]


def new_bunker(shape):
    made = bunker.model(*shape)
    scene, _ = bunker.surfaces()
    out = []
    for number in np.unique(made["m"]):
        *base, _, _, emit, _, tex, _ = struct.unpack("<7fif", scene.mats[number])
        picture = None
        if tex >= 0:
            picture = OUT / f"kile_{tex}.png"
            if number not in SAVED:
                SAVED.add(number)
                Image.fromarray(np.dstack([scene.tex[tex][..., :3], np.full(scene.tex[tex].shape[:2], 255, np.uint8)])).save(picture)
        mine = made["m"] == number
        out.append((material(f"kile{number}", picture, np.clip(base, 0, 1)), made["p"][mine], made["n"][mine], made["uv"][mine], (1, 1, 1, 1)))
    return out


SAVED = set()


def page(assets):
    OUT.mkdir(parents=True, exist_ok=True)
    sheets = dict(searchlight=OUT / "searchlight.png")
    names = {}
    for name, (title, code, shape) in BUNKERS.items():
        names[name] = title
        level = originals.Level(assets, code)
        faces = level.building("i_bun_hi")
        places = np.concatenate([f.corners for f, _ in faces])
        size = places.max(0) - places.min(0)
        stored(name, "today", old(None, name, faces, np.array((shape[0], 1, shape[1])) * bunker.HIGH / size))
        stored(name, "new", new_bunker(shape))
    names["searchlight"] = "Searchlight tower"
    faces = originals.Level(assets, "9").pack("gnrc_stuff/lamps")["i_ltsrc_hi"]
    stored("searchlight", "today", old(None, "searchlight", faces, 1))
    new, parts = searchlight.model(), []
    for part, look in ((searchlight.STEEL, material("steel", sheets["searchlight"])), (searchlight.LAMP, material("lamp", sheets["searchlight"], (1, 0.97, 0.8), glow=0.75)),
                       (searchlight.BEAM, material("beam", None, (0.55, 0.58, 0.68), 0.45, 2.0))):
        mine = new["part"] == part
        shade = np.ones((mine.sum() * 3, 4))
        shade[:, 3] = new["fade"][mine].reshape(-1)
        parts.append((look, new["p"][mine], new["n"][mine], new["uv"][mine], shade))
    stored("searchlight", "new", parts)
    versions = [("today", "Original", True), ("new", "New", False)]
    sys.argv[1:] = [str(assets)]
    for name in names:
        compare_page.pack(name, OUT, [key for key, _, _ in versions])
    return compare_page.write_page(OUT, OUT / "bunker_searchlight.html", "Imperial bunker and searchlight tower", versions, ships=names, brightness=dict.fromkeys(names, 100), photos=PHOTOS)


if __name__ == "__main__":
    print(page(Path(sys.argv[1])))
