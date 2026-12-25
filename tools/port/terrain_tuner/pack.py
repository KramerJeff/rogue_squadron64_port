import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

from coding import bytes_of, depth_planes, map_planes, pack
from levels import NAMES

OUT = Path(__file__).resolve().parents[3] / "build/terrain_tuner"


def picture(folder, name, shot):
    return np.asarray(Image.open(folder / f"{name}_{shot}.png").convert("RGB"))


def number(folder, name, shot):
    p = picture(folder, name, shot).astype(np.int64)
    return p[:, :, 0] | p[:, :, 1] << 8 | p[:, :, 2] << 16


def camera(place, near, ground):
    h, w = ground.shape
    ys, xs = np.nonzero(ground)
    pick = np.random.default_rng(1).choice(len(ys), min(20000, len(ys)), replace=False)
    ys, xs = ys[pick], xs[pick]
    screen = np.stack([(xs + 0.5) / w * 2 - 1, 1 - (ys + 0.5) / h * 2, np.ones(len(xs))], 1)
    ray = place[ys, xs] * near[ys, xs, None]
    fit, _, rank, _ = np.linalg.lstsq(screen, ray, rcond=None)
    if rank < 3:
        return None, 0.0
    off = np.linalg.norm(screen @ fit / near[ys, xs, None] - place[ys, xs], axis=1) / np.linalg.norm(place[ys, xs], axis=1)
    return fit, float(np.quantile(off, 0.99))


def widen(ground, planes):
    ground = ground.copy()
    for axis, by in ((1, 1), (1, -1), (0, 1), (0, -1)):
        there = np.roll(ground, by, axis)
        fill = there & ~ground
        for plane in planes:
            plane[fill] = np.roll(plane, by, axis)[fill]
        ground |= fill


def scene(folder, shot):
    facts = json.loads((folder / f"facts_{shot}.json").read_text())
    depth = number(folder, "depth", shot)
    ground = depth > 0
    black = picture(folder, "black", shot)
    through = np.clip(picture(folder, "white", shot).astype(int) - black, 0, 255).astype(np.uint8)
    shown = ground & (through.max(2) > 20)
    share = float(shown.mean())
    if share < 0.04:
        print(f"  view {shot}: skipped, {share:.0%} ground")
        return None, None
    near = depth / 16777215 / 16
    place = np.stack([(number(folder, k, shot) / 16777215 - 0.5) * 1024 for k in "xyz"], 2)
    fit, off = camera(place, near, ground)
    print(f"  view {shot}: {share:.0%} ground, nearest {np.linalg.norm(place[shown], axis=1).min():.2f}, camera error {off:.5f}")
    if fit is None or off > 0.002 or depth.max() >= 16777215:
        raise SystemExit("the camera cannot be worked out")
    colour = picture(folder, "colour", shot).copy()
    foot = np.clip(np.round((number(folder, "foot", shot) / 16777215 * 32 - 20 + 16) * 12), 0, 255).astype(np.uint8)
    slope = np.stack([number(folder, f"slope_{k}", shot) for k in "xy"], 2) / 16777215 * 16 - 8
    slope = np.round(np.sign(slope) * np.sqrt(np.abs(slope) / 8) * 127 + 128).astype(np.uint8)
    depth = depth.copy()
    widen(ground, [depth, colour, foot, slope])
    blob = pack(bytes_of(black) + bytes_of(through) + bytes_of(colour) + bytes_of(np.dstack([foot, slope])) + depth_planes(depth))
    h, w = depth.shape
    seen = place[shown] + np.array(facts["eye"])
    box = [seen[:, 0].min(), seen[:, 2].min(), seen[:, 0].max(), seen[:, 2].max()]
    return dict(sun=facts["sun"], eye=facts["eye"], grade=facts.get("grade"), camera=[float(v) for v in fit.reshape(-1)],
                size=[w, h], data=blob), box


def main(level, folder):
    print(f"level {level} {NAMES[level]}")
    facts = json.loads((folder / "facts_0.json").read_text())
    found = [scene(folder, shot) for shot in range(len(list(folder.glob("facts_*.json"))))]
    scenes = [s for s, _ in found if s]
    if not scenes:
        raise SystemExit("  no view shows enough ground")
    boxes = np.array([b for s, b in found if s])
    wide, tall, left, top = facts["map"]
    shape = np.fromfile(folder / "map.bin", np.float32).reshape(int(tall), int(wide), 4)[:, :, :3]
    x0, z0 = (np.maximum((boxes[:, :2].min(0) - [left, top]) * 4 - 3, 0)).astype(int)
    x1, z1 = ((boxes[:, 2:].max(0) - [left, top]) * 4 + 4).astype(int)
    shape = shape[z0:z1, x0:x1]
    info = dict(level=level, name=NAMES[level], start=facts["look"])
    land = dict(size=[shape.shape[1], shape.shape[0]], corner=[left + x0 / 4, top + z0 / 4], data=pack(map_planes(shape)))
    (folder / "info.json").write_text(json.dumps(info))
    OUT.mkdir(parents=True, exist_ok=True)
    out = OUT / f"level_{level:02d}.js"
    out.write_text(f"loaded({level},{json.dumps(dict(map=land, scenes=scenes))});\n")
    print(f"  {out.name} {out.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main(int(sys.argv[1]), Path(sys.argv[2]))
