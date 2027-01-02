import functools
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import searchlight
from base_kit import fb

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "build/bunker_searchlight"
STONE, DARK = np.array((0.56, 0.565, 0.56)), np.array((0.10, 0.10, 0.105))


def blur(a, r):
    if r < 0.5:
        return a
    pad = int(r * 3) + 1
    b = np.pad(a, pad, mode="edge")
    fy, fx = np.fft.fftfreq(b.shape[0])[:, None], np.fft.rfftfreq(b.shape[1])[None]
    made = np.fft.irfft2(np.fft.rfft2(b) * np.exp(-2 * (np.pi * r) ** 2 * (fx * fx + fy * fy)), b.shape)
    return made[pad:-pad, pad:-pad]


def soft(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Plate:
    def __init__(self, wide, high, dots, seed, colour=STONE):
        self.w, self.h = round(wide * dots), round(high * dots)
        self.dots, self.seed = dots, seed
        self.deep = np.zeros((self.h, self.w))
        self.tone = np.ones((self.h, self.w, 3)) * colour
        self.shine = np.zeros((self.h, self.w))

    def mask(self, shape, edge=0.02):
        big = Image.new("L", (self.w * 2, self.h * 2))
        draw = ImageDraw.Draw(big)
        draw.polygon([(x * self.dots * 2, (self.h - y * self.dots) * 2) for x, y in shape], fill=255)
        return np.clip(blur(np.asarray(big.resize((self.w, self.h), Image.BOX)) / 255.0, edge * self.dots), 0, 1)

    def sink(self, shape, depth, edge=0.02, colour=None, much=1.0):
        m = self.mask(shape, edge)
        self.deep -= m * depth
        if colour is not None:
            m = (m * much)[..., None]
            self.tone = self.tone * (1 - m) + np.array(colour) * m
        return m

    def rect(self, x0, x1, y0, y1, depth, edge=0.02, colour=None, much=1.0):
        return self.sink([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], depth, edge, colour, much)

    def done(self, wear=1.0, top_light=0.5):
        d, k = self.deep, self.dots
        shade = np.ones_like(d)
        for reach, power in ((0.03, 1.6), (0.10, 1.5), (0.32, 0.7)):
            shade *= np.clip(1 - np.clip(blur(d, reach * k) - d, 0, None) * power / max(reach * 4, 0.3), 0.3, 1)
        slope = (np.roll(d, -1, 0) - np.roll(d, 1, 0)) * k / 2
        slope[[0, -1]] = 0
        shade *= 1 + np.clip(-slope, -1, 1) * 0.34 * top_light
        above = np.roll(d, int(0.06 * k), 0)
        above[:int(0.06 * k)] = 0
        shade *= 1 - 0.35 * np.clip(above - d, 0, 1)
        edge = np.clip((d - blur(d, 0.03 * k)) * 9, 0, 1)
        big, fine = fb(self.h, self.w, self.w / k * 0.5, self.h / k * 0.5, self.seed), fb(self.h, self.w, self.w / k * 7, self.h / k * 7, self.seed + 9)
        runs = soft(fb(self.h, self.w, self.w / k * 3.2, self.h / k * 0.35, self.seed + 21, 4), 0.52, 0.8)
        drops = soft(fb(self.h, self.w, self.w / k * 1.4, self.h / k * 1.2, self.seed + 33, 4), 0.62, 0.72)
        tone = self.tone * (1 + 0.10 * (big - 0.5) + 0.07 * (fine - 0.5))[..., None]
        tone = tone * (1 - wear * 0.10 * runs)[..., None] * (1 + wear * 0.04 * drops)[..., None]
        tone = tone * shade[..., None] + edge[..., None] * wear * 0.09
        m = self.shine[..., None]
        return np.clip(tone * (1 - m) + m, 0, 1)


@functools.lru_cache(None)
def searchlight_sheet(size=512):
    sheet = np.zeros((size, size, 3))
    def put(cell, made):
        x0, y0, x1, y1 = (round(v * size) for v in searchlight.CELLS[cell])
        sheet[y0:y1, x0:x1] = np.asarray(Image.fromarray(np.rint(made * 255).astype(np.uint8)).resize((x1 - x0, y1 - y0), Image.LANCZOS)) / 255.0
    steel = np.array((0.50, 0.51, 0.52))
    put("steel", Plate(1, 4, 256, 21, steel).done(1.3, 0))
    p = Plate(2, 2, 256, 23, steel * 0.86)
    for r in (0.06, 0.13):
        for i in range(25):
            t = r + (2 - 2 * r) * i / 24
            for x, y in ((t, r), (t, 2 - r), (r, t), (2 - r, t)):
                p.rect(x - 0.018, x + 0.018, y - 0.018, y + 0.018, 0.03, 0.004, DARK)
    m = p.rect(0.2, 1.8, 0.2, 1.8, 0.0, 0.006, (1.0, 0.985, 0.86))
    p.shine = m[..., 0] * 0
    made = p.done(0.25, 0)
    inside = m
    yy, xx = np.mgrid[-1:1:512j, -1:1:512j]
    glow = (0.86 + 0.14 * np.clip(1 - np.hypot(xx, yy), 0, 1))[..., None] * np.array((1.0, 0.985, 0.86))
    put("lamp", made * (1 - inside) + glow * inside)
    p = Plate(2, 2, 256, 25, steel * 0.9)
    p.rect(0.2, 1.8, 0.2, 1.8, 0.04, 0.02)
    put("back", p.done(1, 0.3))
    return sheet


def save(sheet, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.rint(sheet * 255).astype(np.uint8)).save(path)


if __name__ == "__main__":
    save(searchlight_sheet(), OUT / "searchlight.png")
