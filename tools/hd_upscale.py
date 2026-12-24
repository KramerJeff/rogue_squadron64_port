#!/usr/bin/env python3
"""Batch upscale assets/png/ into hd_src/ for an HD texture pack.

Every output is an exact integer multiple (2x, 4x or 8x) of its source's size, so the game's texture coordinates,
aspect ratios and wrap/mirror tiling still line up. Textures are grouped by what they are:

  model     HMT textures (ships, buildings, props)     ESRGAN, alpha-safe
  terrain   level/tex terrain tiles                      ESRGAN, alpha-safe
  sprite    full-header image files (effects, sprites)   ESRGAN, alpha-safe
  backdrop  menu/cutscene backdrops, JFIF JPEGs          ESRGAN
  ui        fonts, medals, icons, debug font             crisp resampling (no neural net)
  layer     extra I4/I8 glow layers                      smooth resampling (follows its main image's scale)

The wrap/mirror/clamp mode of each axis comes from assets/png/manifest.json (written by convert_images.py), and the
image is padded that way before upscaling, so a texture that tiles in the game still tiles seamlessly afterwards.
Colour is bled into transparent pixels before and after upscaling, so bilinear filtering and mipmaps do not pull
dark fringes into cut-out edges.

--strong makes the neural categories bolder: the average colour is pulled back to the source, the grain the network
smooths away is put back, and lines and panel edges are sharpened without halos. --layout joins textures that sit side
by side in the game: a JSON file {"sheets": [{"overlap": 1, "wrap_x": true, "grid": [["a.png", "b.png"], ...]}]} names
them row by row from the top (null for a gap), "overlap" being the source pixels neighbours share. Each one is then
upscaled with its real neighbours around it, and edges that match in the source match in the output. A sheet can name
its own --strong recipe with "look": "sky". "flipbook": {"a.png": ["a2.png", ...]} lists the other pictures of a tile
that moves, such as water: each is upscaled in the same place, and the still tiles around it do not change.
"fixed": ["a.png"] names tiles whose finished pictures are in --dst already, from another sheet: they stay as they are,
and the tiles around them are made to meet them. --no-grain leaves the grain out of the textures it names: on flat,
man-made surfaces such as walls it shows up as fine lines.

Needs numpy and Pillow. The neural categories also need torch and spandrel plus a 4x ESRGAN checkpoint
(--model); without them use --method lanczos for a quick preview.
"""
import argparse
import hashlib
import json
import math
import os
import sys
import zlib

import numpy as np
from PIL import Image

NEURAL = "esrgan"
CATEGORIES = ("model", "terrain", "sprite", "ui", "backdrop", "layer")
DEFAULT_SCALES = {"model": 4, "terrain": 4, "sprite": 4, "ui": 4, "backdrop": 4, "layer": 4}
ALLOWED_SCALES = (2, 4, 8)
METHOD_FOR = {"model": NEURAL, "terrain": NEURAL, "sprite": NEURAL, "backdrop": NEURAL, "ui": "crisp", "layer": "smooth"}
PAD = 16
RECIPE_VERSION = "1"
SOFT = {"grain": 0.0, "fine": 0.5, "mid": 0.3, "wide": 0.0, "lines": 0.0, "room": 8, "contrast": 1.1}
STRONG = {
    "model": {"grain": 0.35, "fine": 0.8, "mid": 1.5, "wide": 0.6, "lines": 0.8, "room": 40, "contrast": 1.25},
    "terrain": {"grain": 0.6, "fine": 0.7, "mid": 0.9, "wide": 0.5, "lines": 0.3, "room": 24, "contrast": 1.05},
    "sprite": SOFT,
    "backdrop": SOFT,
    "sky": {"grain": 0.0, "fine": 0.4, "mid": 1.0, "wide": 0.9, "lines": 0.0, "room": 40, "contrast": 1.2},
}
STRONG_VERSION = "strong5"
GRAIN_PATCH = 32
EDGE_FADE = 8
EDGE_BLUR = 3.0
EDGE_ROUNDS = 6
SAME_EDGE = 2.0
LUMA = (0.299, 0.587, 0.114)


def wrap_modes(ft):
    """(s, t) edge modes from a texture's flags: 'wrap', 'mirror' or 'clamp' (see loadTextureTile)."""
    def axis(wrap_bit, mirror_bit):
        if ft & wrap_bit:
            return "mirror" if ft & mirror_bit else "wrap"
        return "clamp"
    return axis(0x200, 0x80), axis(0x100, 0x40)


def layer_parent(rel):
    return rel[:-len("_layer.png")] + ".png" if rel.endswith("_layer.png") else None


def classify(rel, manifest):
    """Category of a file under assets/png (rel uses '/')."""
    entry = manifest.get(rel)
    if rel.endswith(".jpg"):
        return "backdrop"
    parent = layer_parent(rel)
    if parent is not None or (entry and entry["kind"] == "layer"):
        return "layer"
    if rel.startswith(("data/fonts/", "dbg_data/")):
        return "ui"
    if rel.startswith("data/backdrop/"):
        return "backdrop"
    kind = entry["kind"] if entry else "hmt_textures"
    if kind == "terrain_textures":
        return "terrain"
    if kind == "full_images":
        return "sprite"
    return "model"


def edge_modes(rel, manifest, terrain_pad):
    parent = layer_parent(rel)
    entry = manifest.get(parent if parent else rel)
    modes = wrap_modes(entry["ft"] if entry else 0)
    if entry and entry["kind"] == "terrain_textures" and terrain_pad != "game":
        return terrain_pad, terrain_pad
    return modes


def pad_array(a, p, modes):
    """Pad an HxWxC array by p pixels, rows by the t mode and columns by the s mode."""
    names = {"wrap": "wrap", "mirror": "symmetric", "clamp": "edge"}
    mode_s, mode_t = modes
    a = np.pad(a, ((p, p), (0, 0), (0, 0)), mode=names[mode_t])
    return np.pad(a, ((0, 0), (p, p), (0, 0)), mode=names[mode_s])


def _shift(a, dy, dx):
    out = np.zeros_like(a)
    h, w = a.shape[:2]
    ys, yd = (slice(0, h - dy), slice(dy, h)) if dy >= 0 else (slice(-dy, h), slice(0, h + dy))
    xs, xd = (slice(0, w - dx), slice(dx, w)) if dx >= 0 else (slice(-dx, w), slice(0, w + dx))
    out[yd, xd] = a[ys, xs]
    return out


def bleed(rgb, known, max_iter=64):
    """Fill the colour of pixels where `known` is False from their nearest known neighbours (alpha dilation)."""
    rgb = rgb.astype(np.float32).copy()
    known = known.copy()
    if not known.any():
        return rgb
    for _ in range(max_iter):
        if known.all():
            break
        k = known[..., None].astype(np.float32)
        acc = np.zeros_like(rgb)
        cnt = np.zeros(known.shape + (1,), np.float32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                acc += _shift(rgb * k, dy, dx)
                cnt += _shift(k, dy, dx)
        fill = (~known) & (cnt[..., 0] > 0)
        rgb[fill] = acc[fill] / cnt[fill]
        known |= fill
    if not known.all():
        rgb[~known] = rgb[known].mean(axis=0)
    return rgb


def smoothstep_alpha(a, scale):
    """Re-sharpen an upscaled binary alpha so cut-out edges stay about one output pixel wide."""
    hw = 0.5 / scale
    x = a.astype(np.float32) / 255.0
    t = np.clip((x - (0.5 - hw)) / (2 * hw), 0.0, 1.0)
    return (t * t * (3.0 - 2.0 * t)) * 255.0


def resize(a, size, method=Image.LANCZOS):
    """Resize an HxWxC uint8/float array to (w, h) with Pillow, channel by channel for float input."""
    w, h = size
    if a.dtype == np.uint8 and a.shape[2] in (1, 3, 4):
        mode = {1: "L", 3: "RGB", 4: "RGBA"}[a.shape[2]]
        img = Image.fromarray(a[..., 0] if a.shape[2] == 1 else a, mode)
        out = np.asarray(img.resize((w, h), method))
        return out[..., None] if out.ndim == 2 else out
    chans = [np.asarray(Image.fromarray(a[..., c].astype(np.float32), "F").resize((w, h), method)) for c in range(a.shape[2])]
    return np.stack(chans, axis=2)


class Engine:
    """Runs a 4x ESRGAN checkpoint (through spandrel) on RGB arrays, tiled so large images fit in memory."""

    def __init__(self, path, device):
        import torch
        from spandrel import ModelLoader
        self.torch = torch
        self.device = device
        self.model = ModelLoader().load_from_file(path)
        self.native = int(self.model.scale)
        self.model.to(device).eval()
        self.half = device.startswith("cuda")
        if self.half:
            self.model.model.half()

    def _run(self, tile):
        torch = self.torch
        t = torch.from_numpy(tile.astype(np.float32) / 255.0).permute(2, 0, 1)[None].to(self.device)
        if self.half:
            t = t.half()
        with torch.no_grad():
            out = self.model(t)
        return out.float().clamp(0, 1)[0].permute(1, 2, 0).cpu().numpy() * 255.0

    def once(self, rgb, tile=160, overlap=16):
        h, w = rgb.shape[:2]
        s = self.native
        if h <= tile and w <= tile:
            return self._run(rgb)
        out = np.zeros((h * s, w * s, 3), np.float32)
        step = tile - 2 * overlap
        for y in range(0, h, step):
            for x in range(0, w, step):
                y0, x0 = max(y - overlap, 0), max(x - overlap, 0)
                y1, x1 = min(y + step + overlap, h), min(x + step + overlap, w)
                res = self._run(rgb[y0:y1, x0:x1])
                cy0, cx0 = (y - y0) * s, (x - x0) * s
                cy1, cx1 = min(y + step, h) - y0, min(x + step, w) - x0
                out[y * s:min(y + step, h) * s, x * s:min(x + step, w) * s] = res[cy0:cy1 * s, cx0:cx1 * s]
        return out

    def upscale(self, rgb, scale):
        """RGB float array scaled to exactly scale x its size (model passes, then a Lanczos resize to the target)."""
        h, w = rgb.shape[:2]
        cur = rgb.astype(np.uint8) if rgb.dtype != np.uint8 else rgb
        factor = 1
        while factor < scale:
            cur = np.clip(self.once(cur), 0, 255).astype(np.uint8)
            factor *= self.native
        if factor != scale:
            cur = resize(cur, (w * scale, h * scale))
        return cur.astype(np.float32)


def upscale_rgb(rgb, scale, method, engine):
    h, w = rgb.shape[:2]
    if method == NEURAL and engine is not None:
        return engine.upscale(rgb, scale)
    out = resize(np.clip(rgb, 0, 255).astype(np.uint8), (w * scale, h * scale)).astype(np.float32)
    if method == "crisp":
        blur = resize(np.clip(out, 0, 255).astype(np.uint8), (w * scale // 2 or 1, h * scale // 2 or 1), Image.BOX)
        blur = resize(blur, (w * scale, h * scale), Image.BICUBIC).astype(np.float32)
        out = out + 0.6 * (out - blur)
    return out


def gaussian(a, sigma):
    r = int(3 * sigma + 1)
    k = np.exp(-np.arange(-r, r + 1, dtype=np.float32) ** 2 / (2 * sigma * sigma))
    k /= k.sum()
    for axis in (0, 1):
        n = a.shape[axis]
        pad = [(r, r) if i == axis else (0, 0) for i in range(3)]
        p = np.pad(a, pad, mode="edge")
        a = sum(k[i] * p[(slice(None),) * axis + (slice(i, i + n),)] for i in range(2 * r + 1))
    return a.astype(np.float32)


def lost_detail(up, src):
    h, w = src.shape[:2]
    return src.astype(np.float32) - resize(up.astype(np.float32), (w, h), Image.BOX)


def match_colour(up, src, sigma=2.0, rounds=3):
    """Pull the broad colours of an upscaled image back to its source, leaving the fine detail alone."""
    size = (up.shape[1], up.shape[0])
    for _ in range(rounds):
        up = up + resize(gaussian(lost_detail(up, src), sigma), size, Image.BICUBIC)
    return up


def neighbourhood_range(a, r):
    lo = hi = a
    for axis in (0, 1):
        pad = [(r, r) if i == axis else (0, 0) for i in range(3)]
        n = a.shape[axis]
        plo, phi = np.pad(lo, pad, mode="edge"), np.pad(hi, pad, mode="edge")
        cut = [(slice(None),) * axis + (slice(i, i + n),) for i in range(2 * r + 1)]
        lo = np.min([plo[c] for c in cut], axis=0)
        hi = np.max([phi[c] for c in cut], axis=0)
    return lo, hi


def dark_lines(luma, r=4):
    """How far each pixel lies below its surroundings when it is part of a thin dark line (0 elsewhere)."""
    widest = neighbourhood_range(luma, r)[1]
    return neighbourhood_range(widest, r)[0] - luma


def sharpen(rgb, look):
    """Boost lines, panel edges and broad shading; brightness stays within look["room"] of the local range."""
    luma = (rgb @ np.array(LUMA, np.float32))[..., None]
    near, far, broad = gaussian(luma, 1.2), gaussian(luma, 6.0), gaussian(luma, 20.0)
    lo, hi = neighbourhood_range(luma, 4)
    out = luma + look["fine"] * (luma - near) + look["mid"] * (near - far) + look["wide"] * (far - broad)
    out = np.clip(out - look["lines"] * dark_lines(luma), lo - look["room"], hi + look["room"])
    return rgb + (out - luma)


def grain_field(grain, h, w, seed):
    """An h x w field of blended random patches of grain, which tiles in both directions."""
    n = GRAIN_PATCH
    ramp = np.sin((np.arange(n) + 0.5) / n * np.pi).astype(np.float32)
    window = (ramp[:, None] * ramp[None, :])[..., None]
    out = np.zeros((h, w, 3), np.float32)
    rng = np.random.RandomState(seed)
    gh, gw = grain.shape[:2]
    down, across = max(1, round(h / (n // 2))), max(1, round(w / (n // 2)))
    for j in range(down):
        for i in range(across):
            y, x = j * h // down, i * w // across
            sy, sx = rng.randint(0, gh), rng.randint(0, gw)
            patch = grain[np.arange(sy, sy + n) % gh][:, np.arange(sx, sx + n) % gw] * window
            np.add.at(out, np.ix_(np.arange(y, y + n) % h, np.arange(x, x + n) % w), patch)
    return out


def regrain(up, src, amount, seed=1, pad=0, modes=("wrap", "wrap")):
    """Put back the grain the network smoothed away, as patches of the source's own grain at the output's pixel size.

    pad is how many source pixels of padding the images carry; the grain inside it follows the edge modes."""
    lost = lost_detail(up, src)
    lost = lost - gaussian(lost, 2.0)
    level = np.sqrt(gaussian(np.mean(lost * lost, axis=2, keepdims=True), 3.0))
    grain = np.clip(lost / np.maximum(level, 1.0), -3, 3)
    p = pad * up.shape[0] // src.shape[0]
    field = grain_field(grain, up.shape[0] - 2 * p, up.shape[1] - 2 * p, seed)
    if p:
        field = pad_array(field, p, modes)
    return up + amount * field * resize(level, (up.shape[1], up.shape[0]), Image.BILINEAR)


def contrast(rgb):
    return float((rgb @ np.array(LUMA, np.float32)).std())


def limit_contrast(plain, strong, src, most):
    """The mix of plain and strong nearest to strong whose contrast, at the source's size, is at most most times the source's."""
    size = (src.shape[1], src.shape[0])
    a, b = resize(plain, size, Image.BOX), resize(strong, size, Image.BOX)
    for step in range(20, 0, -1):
        if contrast(a + (b - a) * step / 20) <= most * contrast(src):
            return plain + (strong - plain) * step / 20
    return plain


def strengthen(up, src, look, seed=1, pad=0, modes=("wrap", "wrap")):
    up = match_colour(up, src)
    if look["grain"]:
        up = regrain(up, src, look["grain"], seed, pad, modes)
    return limit_contrast(up, match_colour(sharpen(up, look), src, 10.0, 1), src, look["contrast"])


def keep_average(up, up_alpha, rgb, alpha):
    """Scale an upscaled image so that the average colour of its visible pixels is the source's; black stays black."""
    if not alpha.any() or not up_alpha.any():
        return up
    want = np.average(rgb, axis=(0, 1), weights=alpha)
    for _ in range(8):
        up = np.clip(up, 0, 255)
        have = np.average(up, axis=(0, 1), weights=up_alpha)
        up = up * np.clip(want / np.maximum(have, 0.1), 0.5, 2.0).astype(np.float32)
    return up


def sheet_cells(sheet):
    return {(r, c): rel for r, row in enumerate(sheet["grid"]) for c, rel in enumerate(row) if rel is not None}


def sheet_neighbour(sheet, cells, r, c):
    if sheet.get("wrap_x"):
        c %= len(sheet["grid"][0])
    return cells.get((r, c))


def pad_from_sheet(sheet, images, rel, p):
    """Pad a tile by p pixels of the tiles around it where it has the most neighbours in the sheet."""
    cells = sheet_cells(sheet)
    around = [(-1, -1), (-1, 1), (1, -1), (1, 1), (-1, 0), (1, 0), (0, -1), (0, 1)]
    places = [at for at, name in cells.items() if name == rel]
    r, c = max(places, key=lambda at: sum(sheet_neighbour(sheet, cells, at[0] + dy, at[1] + dx) is not None
                                          for dy, dx in around))
    tile = images[rel]
    h, w = tile.shape[:2]
    out = pad_array(tile, p, ("clamp", "clamp"))
    for dy, dx in around + [(0, 0)]:
        name = sheet_neighbour(sheet, cells, r + dy, c + dx)
        if name is None:
            continue
        y, x = p + dy * (h - sheet["overlap"]), p + dx * (w - sheet["overlap"])
        y0, x0 = max(y, 0), max(x, 0)
        y1, x1 = min(y + h, h + 2 * p), min(x + w, w + 2 * p)
        out[y0:y1, x0:x1] = images[name][y0 - y:y1 - y, x0 - x:x1 - x]
    return out


def edge_groups(sheet, images):
    """Groups of (tile, side) edges that meet in the sheet and are the same in the source, commonest tile first."""
    cells = sheet_cells(sheet)
    uses = {}
    for name in cells.values():
        uses[name] = uses.get(name, 0) + 1
    parent = {}

    def root(e):
        parent.setdefault(e, e)
        while parent[e] != e:
            e = parent[e]
        return e

    ov = sheet["overlap"]
    for (r, c), a in cells.items():
        for dy, dx, sides in ((0, 1, ("right", "left")), (1, 0, ("bottom", "top"))):
            b = sheet_neighbour(sheet, cells, r + dy, c + dx)
            if b is None:
                continue
            ea = edge_strip(images[a], sides[0], ov).astype(np.float32)
            eb = edge_strip(images[b], sides[1], ov).astype(np.float32)
            if np.abs(ea - eb).mean() <= SAME_EDGE:
                parent[root((a, sides[0]))] = root((b, sides[1]))
    groups = {}
    for e in list(parent):
        groups.setdefault(root(e), []).append(e)
    fixed = set(sheet.get("fixed", ()))
    return [sorted(g, key=lambda e: (e[0] not in fixed, -uses[e[0]], e)) for g in groups.values() if len(g) > 1]


def edge_strip(a, side, n):
    if side in ("top", "bottom"):
        return a[:n] if side == "top" else a[-n:]
    return a[:, :n] if side == "left" else a[:, -n:]


def match_edges(sheet, images, up, scale):
    """Make edges that are shared in the source identical in the output, fading the broad part of each change inwards."""
    out = {k: v.astype(np.float32) for k, v in up.items()}
    n = sheet["overlap"] * scale
    fade = 0.5 + 0.5 * np.cos(np.arange(1, EDGE_FADE + 1, dtype=np.float32) / (EDGE_FADE + 1) * np.pi)
    groups = edge_groups(sheet, images)
    for _ in range(EDGE_ROUNDS):
        for group in groups:
            want = edge_strip(out[group[0][0]], group[0][1], n).copy()
            for name, side in group[1:]:
                view = out[name] if side in ("left", "right") else out[name].transpose(1, 0, 2)
                target = want if side in ("left", "right") else want.transpose(1, 0, 2)
                if side in ("right", "bottom"):
                    view, target = view[:, ::-1], target[:, ::-1]
                m = min(EDGE_FADE, view.shape[1] // 2 - n)
                delta = (target - view[:, :n]).mean(axis=1, keepdims=True)
                broad = gaussian(np.pad(delta, ((0, 0), (12, 12), (0, 0)), mode="edge"), EDGE_BLUR)[:, 12:13]
                view[:, :n] = target
                if m > 0:
                    view[:, n:n + m] += broad * fade[None, :m, None]
    return {k: np.clip(np.rint(v), 0, 255).astype(np.uint8) for k, v in out.items()}


def process(rgba, scale, method, modes, engine=None, look=None, around=None, seed=1):
    """Upscale an HxWx4 uint8 image by an integer factor; returns an (h*scale)x(w*scale)x4 uint8 array.

    look is one of the STRONG recipes; around is the image already padded by PAD pixels of its real neighbours."""
    h, w = rgba.shape[:2]
    alpha = rgba[..., 3]
    rgb = rgba[..., :3].astype(np.float32)
    binary = bool(np.all((alpha == 0) | (alpha == 255)))
    if (alpha < 255).any():
        rgb = bleed(rgb, alpha > 0)
    p = min(PAD, max(h, w))
    if around is not None:
        p = PAD
        padded = around.astype(np.float32)
    else:
        padded = pad_array(np.concatenate([rgb, alpha[..., None].astype(np.float32)], axis=2), p, modes)
    up_rgb = upscale_rgb(padded[..., :3], scale, method, engine)
    if look is not None and method not in ("crisp", "smooth"):
        up_rgb = strengthen(up_rgb, padded[..., :3], look if binary else STRONG["sprite"], seed, p, modes)
    up_a = resize(np.clip(padded[..., 3:], 0, 255).astype(np.uint8), (padded.shape[1] * scale, padded.shape[0] * scale))
    crop = (slice(p * scale, (p + h) * scale), slice(p * scale, (p + w) * scale))
    up_rgb, up_a = up_rgb[crop], up_a[crop][..., 0]
    if binary and (alpha == 0).any():
        up_a = smoothstep_alpha(up_a, scale)
    up_a = np.clip(np.rint(up_a), 0, 255).astype(np.uint8)
    if look is not None and around is None and method not in ("crisp", "smooth"):
        up_rgb = keep_average(up_rgb, up_a, rgb, alpha)
    if (up_a < 255).any():
        up_rgb = bleed(up_rgb, up_a > 0, max_iter=2 * scale + 8)
    return np.concatenate([np.clip(np.rint(up_rgb), 0, 255).astype(np.uint8), up_a[..., None]], axis=2)


def load_rgba(path):
    with Image.open(path) as im:
        return np.asarray(im.convert("RGBA"))


def out_name(rel):
    return rel[:-4] + ".png" if rel.endswith(".jpg") else rel


def fingerprint(data, category, method, scale, modes, model, extra=""):
    h = hashlib.sha1(data)
    h.update(f"|{category}|{method}|{scale}|{modes}|{model}|{RECIPE_VERSION}{extra}".encode())
    return h.hexdigest()


def collect(src):
    files = []
    for dirpath, dirnames, filenames in os.walk(src):
        dirnames.sort()
        for fn in sorted(filenames):
            if fn.endswith((".png", ".jpg")):
                rel = os.path.relpath(os.path.join(dirpath, fn), src).replace(os.sep, "/")
                files.append(rel)
    return files


def plan(src, manifest, scales, terrain_pad, only=None):
    files = [r for r in collect(src) if not only or any(o in r for o in only)]
    return plan_from_files(files, manifest, scales, terrain_pad)


def plan_from_files(files, manifest, scales, terrain_pad):
    jobs = []
    for rel in files:
        cat = classify(rel, manifest)
        scale = scales[cat]
        if cat == "layer":
            parent = layer_parent(rel)
            scale = scales[classify(parent, manifest)] if parent else scale
        jobs.append({"rel": rel, "category": cat, "scale": scale, "method": METHOD_FOR[cat],
                     "modes": edge_modes(rel, manifest, terrain_pad)})
    return jobs


def verify(src, dst):
    """Check every output is an exact 2x/4x/8x multiple of its source. Returns a list of problems."""
    problems = []
    with open(os.path.join(dst, "manifest.json")) as f:
        done = json.load(f)
    for rel in collect(src):
        out = out_name(rel)
        entry = done.get(out)
        if entry is None:
            problems.append(f"{rel}: not upscaled")
            continue
        with Image.open(os.path.join(src, rel)) as im:
            sw, sh = im.size
        try:
            with Image.open(os.path.join(dst, out)) as im:
                ow, oh = im.size
        except OSError as e:
            problems.append(f"{out}: {e}")
            continue
        s = entry["scale"]
        if s not in ALLOWED_SCALES:
            problems.append(f"{out}: scale {s} is not 2, 4 or 8")
        if (ow, oh) != (sw * s, sh * s):
            problems.append(f"{out}: {ow}x{oh}, expected {sw * s}x{sh * s}")
    return problems


def parse_scales(text, default):
    scales = dict(default)
    for part in filter(None, (text or "").split(",")):
        name, _, val = part.partition("=")
        if name == "all":
            scales = {c: int(val) for c in CATEGORIES}
        elif name in scales:
            scales[name] = int(val)
        else:
            raise SystemExit(f"unknown category {name!r}; use one of {', '.join(CATEGORIES)} or all")
    for c, s in scales.items():
        if s not in ALLOWED_SCALES:
            raise SystemExit(f"scale for {c} must be 2, 4 or 8, not {s}")
    return scales


def flipbook_sheets(sheet):
    """The sheet itself, then one for each further picture of its moving tiles, with the still tiles fixed.

    Tiles the sheet itself names as fixed, and all their pictures, are finished already."""
    book = sheet.get("flipbook", {})
    base = {k: v for k, v in sheet.items() if k != "flipbook"}
    kept = set(sheet.get("fixed", ()))
    out = [base]
    for i in range(max((len(rest) for rest in book.values()), default=0)):
        now = {first: rest[i % len(rest)] for first, rest in book.items() if rest}
        done = {first: rest[i % len(rest)] for first, rest in book.items() if rest and i >= len(rest)}
        still = {n for row in sheet["grid"] for n in row if n is not None and n not in now}
        grid = [[now.get(n, n) for n in row] for row in sheet["grid"]]
        out.append(dict(base, grid=grid, fixed=sorted(still | set(done.values()) | {now.get(n, n) for n in kept})))
    return out


def load_sheets(path, jobs):
    """The sheets of a --layout file whose tiles are all in the plan, as (sheet, jobs of its tiles)."""
    if not path:
        return []
    by_rel = {j["rel"]: j for j in jobs}
    with open(path) as f:
        sheets = [s for sheet in json.load(f)["sheets"] for s in flipbook_sheets(sheet)]
    found = []
    for sheet in sheets:
        if sheet.get("look", "sprite") not in STRONG:
            raise SystemExit(f"--layout: unknown look {sheet['look']!r}; use one of {', '.join(STRONG)}")
        names = sorted(set(sheet_cells(sheet).values()))
        if all(n in by_rel for n in names):
            found.append((sheet, [by_rel[n] for n in names]))
        elif any(n in by_rel for n in names):
            raise SystemExit("--layout: a sheet is only partly selected; widen --only or drop --limit")
    return found


def skips_grain(rel, no_grain):
    return any(part in rel for part in no_grain)


def upscale_group(group, sheet, images, engine, strong, no_grain=(), fixed=None):
    """Upscale one texture, or all the tiles of a sheet together. Returns {rel: output array}.

    fixed holds the finished pictures of the sheet's still tiles, which only give their edges."""
    out = dict(fixed or {})
    for j, method in group:
        rel = j["rel"]
        look = STRONG.get(sheet.get("look", j["category"]) if sheet else j["category"]) if strong else None
        if look and skips_grain(rel, no_grain):
            look = dict(look, grain=0.0)
        around = pad_from_sheet(sheet, images, rel, PAD) if sheet else None
        out[rel] = process(images[rel], j["scale"], method, j["modes"], engine, look, around, zlib.crc32(rel.encode()))
    if not sheet:
        return out
    joined = match_edges(sheet, images, out, group[0][0]["scale"])
    return {j["rel"]: joined[j["rel"]] for j, _ in group}


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", default="assets/png")
    ap.add_argument("--dst", default="hd_src")
    ap.add_argument("--model", default=os.path.expanduser("~/models/RealESRGAN_x4plus.pth"),
                    help="4x ESRGAN checkpoint for the neural categories")
    ap.add_argument("--method", choices=("auto", "lanczos"), default="auto",
                    help="lanczos skips the neural network (quick preview)")
    ap.add_argument("--scales", help="per-category scales, e.g. all=2 or model=4,ui=8,backdrop=4")
    ap.add_argument("--terrain-pad", choices=("game", "wrap", "clamp", "mirror"), default="wrap",
                    help="edge mode used to pad terrain tiles ('game' uses the game's own flags: clamp)")
    ap.add_argument("--strong", action="store_true", help="bolder colour, grain and lines for the neural categories")
    ap.add_argument("--no-grain", action="append", default=[],
                    help="with --strong, add no grain to files whose path contains this text (repeatable)")
    ap.add_argument("--layout", help="JSON file of textures that sit side by side in the game (see above)")
    ap.add_argument("--only", action="append", help="only files whose path contains this text (repeatable)")
    ap.add_argument("--limit", type=int, help="stop after this many files (for trials)")
    ap.add_argument("--device", default="cuda" if os.environ.get("CUDA_VISIBLE_DEVICES") != "" else "cpu")
    ap.add_argument("--dry-run", action="store_true", help="print the plan and exit")
    ap.add_argument("--verify", action="store_true", help="check existing outputs against sources and exit")
    args = ap.parse_args(argv[1:])

    if not os.path.isdir(args.src):
        print(f"hd_upscale: {args.src} not found; run tools/convert_images.py first", file=sys.stderr)
        return 1
    if args.verify:
        problems = verify(args.src, args.dst)
        for p in problems:
            print(p)
        print(f"{len(problems)} problem(s)")
        return 1 if problems else 0
    mpath = os.path.join(args.src, "manifest.json")
    manifest = {}
    if os.path.isfile(mpath):
        with open(mpath) as f:
            manifest = json.load(f)
    if not manifest:
        print("hd_upscale: no manifest.json in the source; re-run tools/convert_images.py. Wrap modes default to clamp.",
              file=sys.stderr)
    scales = parse_scales(args.scales, DEFAULT_SCALES)
    jobs = plan(args.src, manifest, scales, args.terrain_pad, args.only)
    if args.limit:
        jobs = jobs[:args.limit]
    if args.dry_run:
        tally = {}
        for j in jobs:
            tally[(j["category"], j["scale"], j["method"])] = tally.get((j["category"], j["scale"], j["method"]), 0) + 1
        for (cat, scale, method), n in sorted(tally.items()):
            print(f"{cat:9s} {scale}x {method:7s} {n} files")
        print(f"{len(jobs)} files")
        return 0

    engine = None
    model_name = "lanczos"
    if args.method == "auto" and any(j["method"] == NEURAL for j in jobs):
        engine = Engine(args.model, args.device)
        model_name = os.path.basename(args.model)
    os.makedirs(args.dst, exist_ok=True)
    dpath = os.path.join(args.dst, "manifest.json")
    done = {}
    if os.path.isfile(dpath):
        with open(dpath) as f:
            done = json.load(f)

    def save():
        with open(dpath + ".tmp", "w", newline="\n") as f:
            json.dump(done, f, indent=0, sort_keys=True)
        os.replace(dpath + ".tmp", dpath)

    sheets = load_sheets(args.layout, jobs)
    joined = {j["rel"] for _, members in sheets for j in members}
    groups = [(sheet, members) for sheet, members in sheets] + [(None, [j]) for j in jobs if j["rel"] not in joined]
    skipped = made = 0
    for sheet, members in groups:
        data = {}
        for j in members:
            with open(os.path.join(args.src, j["rel"]), "rb") as f:
                data[j["rel"]] = f.read()
        joint = ""
        if sheet:
            h = hashlib.sha1(json.dumps(sheet, sort_keys=True).encode())
            for rel in sorted(data):
                h.update(data[rel])
            joint = f"|sheet:{h.hexdigest()}"
        fixed = set(sheet.get("fixed", ())) if sheet else set()
        members = [j for j in members if j["rel"] not in fixed]
        group, prints = [], {}
        for j in members:
            used = j["method"] if (j["method"] != NEURAL or engine is not None) else "lanczos"
            look = f"|{STRONG_VERSION}" if args.strong and j["category"] in STRONG else ""
            if look and skips_grain(j["rel"], args.no_grain):
                look += "|no grain"
            group.append((j, used))
            prints[j["rel"]] = fingerprint(data[j["rel"]], j["category"], used, j["scale"], j["modes"],
                                           model_name if used == NEURAL else "-", look + joint)
        paths = {r: os.path.join(args.dst, *out_name(r).split("/")) for r in data}
        if all(done.get(out_name(r), {}).get("fingerprint") == prints[r] and os.path.isfile(paths[r]) for r in prints):
            skipped += len(members)
            continue
        images = {r: load_rgba(os.path.join(args.src, r)) for r in data}
        if sheet and len({i.shape for i in images.values()} | {(j["scale"],) for j in members}) != 2:
            raise SystemExit("--layout: the tiles of a sheet must share one size and scale")
        finished = {r: load_rgba(paths[r]) for r in fixed}
        results = upscale_group(group, sheet, images, engine, args.strong, args.no_grain, finished)
        for j, used in group:
            rel, out = j["rel"], out_name(j["rel"])
            rgba, res = images[rel], results[rel]
            os.makedirs(os.path.dirname(paths[rel]), exist_ok=True)
            Image.fromarray(res, "RGBA").save(paths[rel], optimize=False)
            done[out] = {"source": rel, "fingerprint": prints[rel], "category": j["category"], "method": used,
                         "scale": j["scale"], "mode_s": j["modes"][0], "mode_t": j["modes"][1],
                         "src_size": [rgba.shape[1], rgba.shape[0]], "out_size": [res.shape[1], res.shape[0]]}
            made += 1
            if made % 25 == 0:
                save()
                print(f"[{made + skipped}/{len(jobs)}] {made} upscaled, {skipped} up to date", flush=True)
    save()
    print(f"{made} upscaled, {skipped} up to date, {len(jobs)} total; see {dpath}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
