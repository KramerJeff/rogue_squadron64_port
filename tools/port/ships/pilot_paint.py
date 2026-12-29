import sys
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parent / "pilot"
SIDE = 1024
RIDGE = (0.560, 0.222, 0.793, 0.285)
HELMET = ((0.133, 0.193, 0.285, 0.338), (0.281, 0.195, 0.434, 0.340), RIDGE, (0.554, 0.285, 0.597, 0.336))
ORANGE = np.array((0.74, 0.445, 0.185))
RED = (0.50, 0.075, 0.060)
LOOKS = {
    "rebel": dict(suit=(0.86, 0.40, 0.12), ridge=RED), "green": dict(suit=(0.36, 0.60, 0.20), ridge=RED),
    "racer": dict(suit=(0.66, 0.10, 0.08), helmet=(0.72, 0.11, 0.09)), "naboo": dict(suit=(0.56, 0.37, 0.20), leather=(0.34, 0.20, 0.115)),
}


def blurred(values, reach):
    weights = np.exp(-0.5 * (np.arange(-3 * reach, 3 * reach + 1) / reach) ** 2)
    for axis in (0, 1):
        values = np.apply_along_axis(np.convolve, axis, values, weights / weights.sum(), "same")
    return values


def folds(normal):
    ways = np.asarray(normal.convert("RGB"), np.float32) / 127.5 - 1
    out = np.zeros(ways.shape[:2], np.float32)
    for blur, gain in ((1, 0.8), (4, 3.0), (12, 7.0)):
        x, y = (blurred(ways[..., i], blur) for i in (0, 1))
        out += gain * (np.gradient(x, axis=1) - np.gradient(y, axis=0))
    return np.clip(1 + out, 0.45, 1.35)[..., None]


def inside(area):
    x0, y0, x1, y1 = (int(v * SIDE) for v in area)
    mask = np.zeros((SIDE, SIDE, 1), np.float32)
    mask[y0:y1, x0:x1] = 1
    return mask


def spread(picture):
    empty = picture.max(-1) < 0.03
    out = picture.copy()
    for _ in range(12):
        near = [np.roll(out, s, a) for s, a in ((1, 0), (-1, 0), (1, 1), (-1, 1))]
        best = np.max(near, 0)
        out[empty] = best[empty]
        empty = out.max(-1) < 0.03
    return out


def main():
    source = Path(sys.argv[1]) / "textures"
    base = Image.open(source / "atlas-xwing-rebel-flightsuit_Baked_baseColor.jpeg").convert("RGB")
    colour = np.asarray(base.resize((SIDE, SIDE), Image.LANCZOS), np.float32) / 255
    shade = folds(Image.open(source / "atlas-xwing-rebel-flightsuit_Baked_normal.png").resize((SIDE, SIDE), Image.LANCZOS))
    cloth = np.clip((colour[..., :1] - colour[..., 2:] - 0.25) / 0.15, 0, 1) * (1 - np.clip(sum(inside(a) for a in HELMET), 0, 1))
    pale = np.clip((colour.min(-1, keepdims=True) - 0.45) / 0.2, 0, 1)
    light = colour.mean(-1, keepdims=True)
    for look, wear in LOOKS.items():
        out = colour * (1 - cloth) + np.array(wear["suit"]) * (light / ORANGE.mean()) * cloth
        for part, areas in (("helmet", HELMET), ("ridge", (RIDGE,))):
            if part in wear:
                mask = pale * np.clip(sum(inside(a) for a in areas), 0, 1)
                out = out * (1 - mask) + np.array(wear[part]) * (light / 0.82) * mask
        if "leather" in wear:
            worn = np.clip((light - 0.30) / 0.1, 0, 1) * (1 - cloth)
            out = out * (1 - worn) + np.array(wear["leather"]) * (light / 0.75) * worn
        out = spread(np.clip(out * shade, 0, 1))
        Image.fromarray((out * 255).astype(np.uint8)).save(OUT / f"{look}.jpg", quality=90)


if __name__ == "__main__":
    main()
