import sys
from multiprocessing import get_context
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

WHITE = (0.71, 0.70, 0.665)
GREY = (0.42, 0.43, 0.44)
DARK = (0.075, 0.078, 0.085)
RED = (0.52, 0.062, 0.028)
YELLOW = (0.66, 0.42, 0.10)


class Sheet:
    def __init__(self, across, up, density, base=WHITE, seed=1, repeat=False):
        self.across, self.up, self.density = across, up, density
        self.wide = round((across[1] - across[0]) * density)
        self.high = round((up[1] - up[0]) * density)
        self.random = np.random.default_rng(seed)
        self.repeat = repeat
        self.colour = np.ones((self.high, self.wide, 3)) * base
        self.height = np.zeros((self.high, self.wide))
        self.rough = np.full((self.high, self.wide), 0.52)
        self.metal = np.zeros((self.high, self.wide))
        self.lines = np.zeros((self.high, self.wide))

    def spot(self, point):
        return (point[0] - self.across[0]) * self.density, (self.up[1] - point[1]) * self.density

    def mask(self, draw, soft=0.6):
        page = Image.new("L", (self.wide * 2, self.high * 2))
        draw(ImageDraw.Draw(page), lambda p: tuple(2 * v for v in self.spot(p)))
        page = page.resize((self.wide, self.high), Image.BOX)
        if soft:
            page = page.filter(ImageFilter.GaussianBlur(soft))
        return np.asarray(page, float) / 255

    def area(self, points, soft=0.6):
        return self.mask(lambda pen, at: pen.polygon([at(p) for p in points], fill=255), soft)

    def round_area(self, centre, radius, soft=0.6):
        def draw(pen, at):
            x, y = at(centre)
            reach = radius * self.density * 2
            pen.ellipse((x - reach, y - reach, x + reach, y + reach), fill=255)
        return self.mask(draw, soft)

    def noise(self, size, stretch=(1, 1), octaves=4):
        total, weight = np.zeros((self.high, self.wide)), 0
        for i in range(octaves):
            across = max(2, round((self.across[1] - self.across[0]) / (size * stretch[0]) * 2 ** i))
            up = max(2, round((self.up[1] - self.up[0]) / (size * stretch[1]) * 2 ** i))
            grain = self.random.random((min(up, self.high), min(across, self.wide)))
            if self.repeat:
                grain[-1] = grain[0]
            page = Image.fromarray((grain * 65535).astype(np.uint16)).convert("F").resize((self.wide, self.high), Image.BICUBIC)
            total += np.asarray(page) / 65535 * 0.5 ** i
            weight += 0.5 ** i
        return np.clip(total / weight, 0, 1)

    def blend(self, mask, colour):
        self.colour = self.colour * (1 - mask[..., None]) + np.array(colour) * mask[..., None]

    def groove(self, *paths, width=0.036, dark=0.72):
        def draw(pen, at):
            for path in paths:
                pen.line([at(p) for p in path], fill=255, width=max(2, round(width * self.density * 2)), joint="curve")
        mask = self.mask(draw, 0.5)
        self.lines = np.maximum(self.lines, mask * dark)
        self.height -= mask * 0.55

    def outline(self, *shapes, **how):
        self.groove(*[list(s) + [s[0]] for s in shapes], **how)

    def tone(self, points, amount):
        self.colour *= 1 + self.area(points, 0.4)[..., None] * amount

    def patchwork(self, columns, rows, amount=0.035):
        for a, b in zip(columns, columns[1:]):
            for c, d in zip(rows, rows[1:]):
                self.tone(box(a, c, b, d), self.random.uniform(-amount, amount * 0.5))

    def patches(self, count, region, amount=0.16, smallest=0.18, largest=1.3, step=0.12):
        (x0, y0), (x1, y1) = region
        kept = np.clip(1.3 - np.clip((self.noise(0.25) - 0.55) * 6, 0, 1), 0, 1)
        lines = []
        for _ in range(count):
            wide, high = (round(self.random.uniform(smallest, largest) * k / step) * step for k in (1, 0.55))
            x = x0 + round(self.random.uniform(0, max(0.01, x1 - x0 - wide)) / step) * step
            y = y0 + round(self.random.uniform(0, max(0.01, y1 - y0 - high)) / step) * step
            shape = box(x, y, x + max(step, wide), y + max(step, high))
            mask = self.area(shape, 0.5) * kept
            tint = np.array([1.0, 1.0 + self.random.uniform(-0.02, 0.05), 1.0 + self.random.uniform(-0.1, 0.2)])
            self.colour *= 1 - mask[..., None] * self.random.uniform(0.25, 1.0) * amount * tint
            if self.random.random() < 0.35:
                lines.append(shape)
        self.outline(*lines, width=0.022, dark=0.45)

    def plate(self, points, raise_by=0.5, amount=-0.03):
        mask = self.area(points, 0.7)
        self.height += mask * raise_by
        self.colour *= 1 + mask[..., None] * amount
        self.outline(points, width=0.02, dark=0.4)

    def hole(self, points, colour=DARK, depth=2.0):
        mask = self.area(points, 0.8)
        self.blend(mask, colour)
        self.height -= mask * depth
        self.rough += mask * 0.2

    def grille(self, corner, size, bars, upright=False):
        x, y = corner
        self.hole(box(x, y, x + size[0], y + size[1]))
        for i in range(bars):
            at = (i + 0.5) / bars
            if upright:
                slat = box(x + size[0] * (at - 0.25 / bars), y, x + size[0] * (at + 0.25 / bars), y + size[1])
            else:
                slat = box(x, y + size[1] * (at - 0.25 / bars), x + size[0], y + size[1] * (at + 0.25 / bars))
            mask = self.area(slat, 0.5)
            self.blend(mask * 0.8, GREY)
            self.height += mask * 1.4
        self.outline(box(x, y, x + size[0], y + size[1]), width=0.03, dark=0.5)

    def rivets(self, *points, radius=0.028):
        for point in points:
            mask = self.round_area(point, radius, 0.4)
            self.height -= mask * 0.5
            self.lines = np.maximum(self.lines, mask * 0.45)

    def marking(self, points, colour, wear=0.5):
        mask = self.area(points, 0.5)
        fine = self.noise(0.07, (2, 1), octaves=3)
        broad = self.noise(0.9, octaves=2)
        rim = 1 - np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.09 * self.density)), float) / 255
        worn = np.clip((fine + broad * 0.35 + rim * 0.42 * wear - 1.09 + 0.10 * wear) * 12, 0, 1)
        mask = mask * (1 - worn * 0.9)
        shade = 1 + (self.noise(2.0) - 0.5)[..., None] * 0.22
        self.colour = self.colour * (1 - mask[..., None]) + np.array(colour) * shade * mask[..., None]
        self.height += mask * 0.12

    def soot(self, points, amount=0.5, soft=0.5):
        page = Image.fromarray((self.area(points, 0) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(soft * self.density))
        mask = np.asarray(page, float) / 255 * (0.55 + 0.45 * self.noise(0.9)) * amount
        self.blend(np.clip(mask, 0, 1), (0.13, 0.12, 0.115))
        self.rough += mask * 0.15

    def weather(self, flow=(6, 0.35), grime=0.24, streaks=0.24):
        near = Image.fromarray((np.clip(self.lines, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.07 * self.density))
        near = np.asarray(near, float) / 255
        dirt = np.clip((self.noise(3.0, octaves=5) - 0.42) * 2.2, 0, 1)
        flows = np.clip((self.noise(1.0, flow, 4) - 0.5) * 3.2, 0, 1)
        self.colour *= 1 - (near * (0.45 + dirt * 0.6))[..., None] * np.array([0.62, 0.68, 0.76])
        self.colour *= 1 - (dirt * grime)[..., None] * np.array([0.8, 0.95, 1.15])
        self.colour *= 1 - (flows * streaks)[..., None] * np.array([0.85, 0.95, 1.1])
        self.colour *= 1 + (self.noise(0.12, octaves=2) - 0.5)[..., None] * 0.05
        self.colour *= 1 - self.lines[..., None] * 0.85
        self.rough += dirt * 0.14 + (self.noise(0.4) - 0.5) * 0.12

    def save(self, folder, name):
        folder = Path(folder)
        folder.mkdir(parents=True, exist_ok=True)
        light = np.clip(self.colour, 0, 1)
        Image.fromarray((np.where(light <= 0.0031308, light * 12.92, 1.055 * np.maximum(light, 1e-6) ** (1 / 2.4) - 0.055) * 255 + 0.5).astype(np.uint8)).save(folder / f"{name}_colour.png")
        Image.fromarray((np.clip(self.height / 8 + 0.5, 0, 1) * 65535).astype(np.uint16)).save(folder / f"{name}_height.png")
        packed = np.stack([np.zeros_like(self.rough), np.clip(self.rough, 0.05, 1), np.clip(self.metal, 0, 1)], -1)
        Image.fromarray((packed * 255).astype(np.uint8)).save(folder / f"{name}_finish.png")


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def mirrored(points):
    return [(-x, y) for x, y in points]


def stain(s, points, colour, amount, soft=0.25):
    page = Image.fromarray((s.area(points, 0) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(soft * s.density))
    s.blend(np.asarray(page, float) / 255 * amount * (0.4 + 0.6 * s.noise(1.1)), colour)


def smudge(s, *spots):
    for x, y, wide, high in spots:
        stain(s, box(x - wide / 2, y - high / 2, x + wide / 2, y + high / 2), (0.05, 0.05, 0.048), 0.85, min(wide, high) * 0.45)


def circle(x, y, r):
    return [(x + np.cos(i * np.pi / 8) * r, y + np.sin(i * np.pi / 8) * r) for i in range(16)]


def draw(sheets):
    folder, names = sys.argv[1], sys.argv[2:] or list(sheets)
    works = [get_context("fork").Process(target=lambda n=n: sheets[n]().save(folder, n)) for n in names]
    for start in range(0, len(works), 4):
        for work in works[start:start + 4]:
            work.start()
        for work in works[start:start + 4]:
            work.join()
            if work.exitcode:
                sys.exit("a sheet failed")
