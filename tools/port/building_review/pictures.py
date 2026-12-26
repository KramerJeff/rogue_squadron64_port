import math
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / "build/building_review"
sys.path.insert(0, str(HERE.parent / "new_buildings"))

from base_kit import Scene

SIDES = {"front": (0, 0, 1), "right": (1, 0, 0), "back": (0, 0, -1), "left": (-1, 0, 0),
         "top": (.001, 1, 0), "bottom": (.001, -1, 0), "angle": (.62, .4, .7)}
SUN = (2.6, 2.5, 2.4)
EXPOSURE = 1.9


def tracer():
    source, program = HERE / "trace.c", OUT / "trace"
    if not program.exists() or program.stat().st_mtime < source.stat().st_mtime:
        OUT.mkdir(parents=True, exist_ok=True)
        subprocess.run(["cc", "-O3", "-march=native", "-fno-math-errno", "-o", program, source, "-lm", "-lpthread"], check=True)
    return program


def surroundings(top, middle, ground, width=512, height=256):
    y = np.cos((np.arange(height) + .5) / height * np.pi)[:, None]
    top, middle, ground = map(np.array, (top, middle, ground))
    rows = np.where(y > 0, middle + (top - middle) * np.abs(y) ** .6, middle + (ground - middle) * np.abs(y) ** .35)
    return np.repeat(rows[:, None], width, 1).astype(np.float32)


GREY = surroundings((.5, .52, .56), (.55, .56, .58), (.35, .35, .35))


def render(scene, eye, at, fov, size, rays, sun, colour, sky=GREY, spread=.03, fog=None, limit=12, threads=1):
    faces = np.concatenate(scene.t)
    with tempfile.TemporaryDirectory() as folder:
        source, result = Path(folder) / "scene", Path(folder) / "picture"
        with open(source, "wb") as f:
            f.write(struct.pack("<8i", *size, rays, len(faces), len(scene.mats), len(scene.tex), sky.shape[1], sky.shape[0]))
            f.write(struct.pack("<18f", *eye, *at, fov, 0, 1, *sun, *colour, spread, 1, 0))
            f.write(faces.tobytes() + b"".join(scene.mats))
            for texture in scene.tex:
                f.write(struct.pack("<2i", texture.shape[1], texture.shape[0]) + texture.tobytes())
            f.write(sky.astype("<f4").tobytes())
        settings = {**os.environ, "CLAMP": str(limit), **({"FOG": ",".join(map(str, fog))} if fog else {})}
        subprocess.run(["nice", "-n", "19", tracer(), source, result, str(threads)], check=True, env=settings)
        return np.fromfile(result, "<f4").reshape(size[1], size[0], 4)


def toned(light, exposure=1.):
    x = np.maximum(light * exposure, 0)
    x = np.clip(x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14), 0, 1)
    return np.where(x <= .0031308, x * 12.92, 1.055 * x ** (1 / 2.4) - .055)


def add_original(scene, model):
    for face, picture in model:
        colour = tuple(np.round((np.array(face.colour) / 255) ** 2.2, 2)) if face.colour else (1, 1, 1)
        name = f"original {picture} {colour}"
        if name not in scene.names:
            texture = -1
            if picture:
                image = Image.open(picture).convert("RGBA")
                texture = scene.texture(image.resize([n * 4 for n in image.size], Image.BICUBIC))
            scene.mat(name, colour, 0, .9, 0, -1, texture)
        corners = np.array(face.corners)
        uv = np.array(face.uv or [(0, 0)] * len(corners))
        for one in ([0, 1, 2], [0, 2, 3])[:len(corners) - 2]:
            p = corners[one]
            out = np.cross(p[1] - p[0], p[2] - p[0])
            length = np.linalg.norm(out)
            if length > 1e-9:
                scene.add(p[None], np.repeat(out[None] / length, 3, 0)[None], uv[one][None], scene.names[name])


def bounds(scene):
    places = np.concatenate([t["p"].reshape(-1, 3) for t in scene.t])
    return places.min(0), places.max(0)


def side(scene, frame, name, size, rays):
    low, high = frame
    middle, extent = (low + high) / 2, high - low
    radius = np.linalg.norm(extent) / 2
    way = np.array(SIDES[name], float)
    way /= np.linalg.norm(way)
    if name in ("top", "bottom"):
        height = max(extent[2], extent[0]) * 1.1
    elif name == "angle":
        height = radius * 2.08
    else:
        height = max(extent[1], (extent[0] if way[0] == 0 else extent[2]) * size[1] / size[0]) * 1.1
    far = radius * 14
    sun = way * .6 + np.array((.45, .75, .2))
    fov = 2 * math.degrees(math.atan(height / 2 / (far - radius * .5)))
    picture = render(scene, middle + way * far, middle, fov, size, rays, tuple(sun / np.linalg.norm(sun)), SUN)
    picture[..., :3] = toned(picture[..., :3], EXPOSURE)
    return picture


def on_grey(picture, grey=(.62, .63, .65)):
    alpha = np.clip(picture[..., 3:], 0, 1)
    return Image.fromarray((np.clip(picture[..., :3] * alpha + np.array(grey) * (1 - alpha), 0, 1) * 255 + .5).astype(np.uint8))


def shaded_like(scene, model):
    sides = []
    for face, _ in model:
        p = np.array(face.corners)
        out = np.cross(p[2] - p[0], p[-1] - p[1])
        size = np.linalg.norm(out)
        if size > 1e-6 and face.colour:
            sides.append((*(out / size), size, *((np.array(face.colour) / 255) ** 2.2)))
    if not sides:
        return scene
    sides = np.array(sides)
    done = Scene()
    done.mats, done.tex, done.names = list(scene.mats), scene.tex, dict(scene.names)
    seen = {}
    for faces in scene.t:
        out = np.cross(faces["p"][:, 1] - faces["p"][:, 0], faces["p"][:, 2] - faces["p"][:, 0])
        out /= np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-9)
        weight = np.maximum(out @ sides[:, :3].T, .02) ** 6 * sides[:, 3]
        colour = np.round(weight @ sides[:, 4:] / weight.sum(1, keepdims=True) * 250) / 250
        faces = faces.copy()
        for i, (old, one) in enumerate(zip(faces["m"], colour)):
            values = struct.unpack("<7fif", scene.mats[old])
            one = one if values[5] <= 0 else np.ones(3)
            key = int(old), tuple(one)
            if key not in seen:
                seen[key] = len(done.mats)
                done.mats.append(struct.pack("<7fif", *(np.array(values[:3]) * one), *values[3:]))
            faces["m"][i] = seen[key]
        done.t.append(faces)
    return done
