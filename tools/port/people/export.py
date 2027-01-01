import json
import math
import multiprocessing
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / "tools/port/ships"), str(ROOT / "tools/port/new_buildings")]
import etc1
import game_pack

MADE = ROOT / "build/people"
OUT = ROOT / "port/data/new_people.bin"
LOOKS = {
    "trooper": ("trooper",),
    "civilian": ("traveller", "townsman", "farmer", "woman", "mechanic", "trader"),
    "pilot": ("dark", "fair", "crop", "woman", "liner"),
}
BRIGHTNESS = {
    "trooper.trooper": 1.11,
    "civilian.traveller": 1.10, "civilian.townsman": 1.04, "civilian.farmer": 0.84, "civilian.woman": 1.18, "civilian.mechanic": 1.38, "civilian.trader": 1.38,
    "pilot.dark": 0.90, "pilot.fair": 0.84, "pilot.crop": 0.97, "pilot.woman": 0.88, "pilot.liner": 0.88,
}
CLOSED = 0x1000
STEPS = 8192
LEVELS = 6
WHITE = 8
FLASH_SIDES = 8
FLASH_SIZE = 0.38
FLASH_CORE = (1.0, 0.97, 0.88)
FLASH_RIM = (1.0, 0.50, 0.28)


def in_game(places):
    return places[..., [0, 2, 1]] * -1


def mips(picture, levels):
    return b"".join(etc1.encode(np.asarray(picture.resize((picture.width >> k, picture.height >> k), Image.BOX))) for k in range(levels))


def painted(name):
    dots = np.load(MADE / f"{name}.npz")["picture"].astype(float) * BRIGHTNESS[name]
    return mips(Image.fromarray(np.clip(np.rint(dots), 0, 255).astype(np.uint8)), LEVELS)


def flash_at(place):
    places, colours, faces = [], [], []
    for turn in range(3):
        for side in (1, -1):
            first = len(places)
            places.append(place)
            colours.append((*FLASH_CORE, 1))
            for i in range(FLASH_SIDES):
                angle = 2 * math.pi * i / FLASH_SIDES * side
                flat = np.roll((math.cos(angle), math.sin(angle), 0), turn) * FLASH_SIZE * (1 if i % 2 == 0 else 0.55)
                places.append(place + flat)
                colours.append((*FLASH_RIM, 0))
                faces.append((first, first + 1 + i, first + 1 + (i + 1) % FLASH_SIDES))
    return np.array(places), np.array(colours), np.array(faces)


def person(name):
    found = np.load(MADE / f"{name}.npz")
    facts = json.loads(str(found["facts"]))
    vertices, indices, groups = [], [], []
    count = 0

    def add(places, ways, sheet, colours, faces, light, picture):
        nonlocal count
        rows = game_pack.packed(places, ways, sheet, colours[:, :3], STEPS)
        rows["colour"][:, 3] = np.rint(colours[:, 3] * 255)
        groups.append((sum(len(i) for i in indices), faces.size, light, picture))
        vertices.append(rows)
        indices.append((faces + count).astype("<u2").ravel())
        count += len(rows)

    pose = 0
    for clip in ("run", "shoot"):
        if f"{clip}.places" not in found.files:
            continue
        places, ways = in_game(found[f"{clip}.places"] / 8192), in_game(found[f"{clip}.ways"].astype(float))
        for frame, (p, w) in enumerate(zip(places, ways)):
            add(p, w, found["sheet"], np.ones((len(p), 4)), found["index"], game_pack.TINTED | CLOSED | pose, 0)
            lit = facts["flash"][frame] if clip == "shoot" else (0,)
            if lit[0] > 0.5:
                at, colours, faces = flash_at(np.array((-lit[1], -lit[2], lit[3])))
                add(at, np.tile((0.0, -1.0, 0.0), (len(at), 1)), np.full((len(at), 2), 0.5), colours, faces, game_pack.GLOWS | game_pack.SOFT | pose, 1)
            pose += 1
    return name, np.concatenate(vertices), np.concatenate(indices), groups, round(facts["stride"] * 256)


def written(people, pictures):
    head = 12 + 16 * len(pictures) + sum(44 + 16 * len(p[3]) for p in people)
    table, body = struct.pack("<3I", game_pack.MAGIC, len(pictures), len(people)), bytearray()

    def put(data):
        at = head + len(body)
        body.extend(data + bytes(-len(data) % 4))
        return at

    for (width, height, levels), data in pictures:
        table += struct.pack("<2H3I", width, height, levels, put(data), len(data))
    for number, (name, vertices, indices, groups, stride) in enumerate(people):
        table += struct.pack("<16s7I", short(name).encode(), len(vertices), len(indices), put(vertices.tobytes()), put(indices.tobytes()), stride, STEPS, len(groups))
        for first, count, light, picture in groups:
            table += struct.pack("<4I", first, count, light, len(pictures) if picture else number + 1)
    assert len(table) == head
    return table + bytes(body)


def short(name):
    kind, look = name.split(".")
    return kind if kind == look else f"{kind[:5]}.{look}"


def main():
    names = [f"{kind}.{look}" for kind, looks in LOOKS.items() for look in looks]
    with multiprocessing.Pool(8) as pool:
        pages = pool.map(painted, names, 1)
    width, height = Image.fromarray(np.load(MADE / f"{names[0]}.npz")["picture"]).size
    pictures = [((width, height, LEVELS), page) for page in pages]
    pictures.append(((WHITE, WHITE, 1), mips(Image.new("RGB", (WHITE, WHITE), "white"), 1)))
    people = [person(name) for name in names]
    for name, vertices, indices, groups, stride in people:
        print(short(name), groups[0][1] // 3, "triangles", len(vertices), "corners", len(groups), "groups", "stride", stride)
    OUT.write_bytes(written(people, pictures))
    print(OUT.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
