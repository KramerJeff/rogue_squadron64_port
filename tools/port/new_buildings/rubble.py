from pathlib import Path

import numpy as np
from PIL import Image

MODELS = Path(__file__).resolve().parent / "rubble_models"
WRECKS = dict(bld_a_dst=1024, bld_b_dst=719, bld_c_dst=727, fueltnk_dst=511)
SHEETS = dict(rubble_field=0.66, rubble_walls=0.58)
HEIGHTS = dict(WRECKS, rubble_kit=256)


def picture(name):
    made = np.asarray(Image.open(MODELS / f"{name}.jpg").convert("RGB"))
    return Image.fromarray(np.rint(made * SHEETS.get(name, 1)).astype(np.uint8))


def mats(scene):
    return {name: scene.mat(name, tex=scene.texture(picture(name))) for name in (*WRECKS, *SHEETS)}


def model(name):
    def build(scene, m):
        made = np.load(MODELS / f"{name}.npz")
        scene.add(made["p"], made["n"], made["uv"], m[name])
    return build


def sheets(scene, m):
    for i, name in enumerate(SHEETS):
        p = np.array([[(0, 0, i), (0, 1, i), (1, 0, i)]], "f4")
        scene.add(p, np.tile(np.array([0, 0, -1], "f4"), (1, 3, 1)), p[..., :2], m[name])


BUILDINGS = dict({name: model(name) for name in WRECKS}, rubble_kit=sheets)
