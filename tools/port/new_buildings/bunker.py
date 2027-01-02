import functools

import numpy as np

import base_kit
import kile

HIGH, USUAL, APPROVED = 4.5, (3.6, 2.4), "4e48b86d689e8b3d"
SHAPES = tuple(sorted((USUAL, *kile.BUNKERS.values())))


@functools.lru_cache(None)
def surfaces():
    scene = base_kit.Scene()
    return scene, kile.mats(scene)


@functools.lru_cache(None)
def model(wide, deep):
    scene, materials = surfaces()
    scene.t.clear()
    kile.ibun(scene, materials, wide, deep)
    rows = np.concatenate(scene.t)
    names = {number: name for name, number in materials.items()}
    return dict(p=rows["p"].copy(), n=rows["n"].copy(), uv=rows["uv"].copy(), m=rows["m"].copy(), name=np.array([names[int(m)] for m in rows["m"]]))
