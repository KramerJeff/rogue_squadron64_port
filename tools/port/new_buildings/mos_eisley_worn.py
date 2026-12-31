from pathlib import Path

import numpy as np
from PIL import Image

from mos_eisley import HEIGHTS

MODELS = Path(__file__).resolve().parent / "mos_eisley_models"


PAINT = {"b_me1_hi": 1.09, "b_me3_hi": 1.13, "b_me4_hi": 1.13, "b_me5_hi": 1.22, "b_me6_hi": 1.22, "b_me7_hi": 1.13,
         "b_me8_hi": 1.02, "b_mec_hi": 1.0, "b_med_hi": 1.0, "b_vap_hi": 1.45}


def painted(name):
    return Image.open(MODELS / f"{name}.jpg").point(lambda level: min(255, round(level * PAINT[name])))


def mats(scene):
    return {name: scene.mat(name, tex=scene.texture(painted(name))) for name in HEIGHTS}


def model(name):
    def build(scene, m):
        made = np.load(MODELS / f"{name}.npz")
        scene.add(made["p"], made["n"], made["uv"], m[name])
    return build


BUILDINGS = {name: model(name) for name in HEIGHTS}
