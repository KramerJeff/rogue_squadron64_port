import importlib
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import base_kit
import unwrap

OUT = HERE.parents[2] / "build" / "new_buildings"
BLENDER = Path("/mnt/f/Program Files/Blender Foundation/Blender 5.3/blender.exe")
SHEETS, SIDE = 2, 2048


def folder_of(name):
    return OUT / name


def prepare(name, build, mats):
    scene = base_kit.Scene()
    build(scene, mats(scene))
    faces, numbers = unwrap.charts(scene)
    spots, sheets = unwrap.packed(faces, numbers, SHEETS, SIDE)
    folder = folder_of(name)
    folder.mkdir(parents=True, exist_ok=True)
    pictures = [base_kit.struct.unpack("<7fif", scene.mats[m])[7] for m in range(len(scene.mats))]
    for number in {pictures[m] for m in np.unique(faces["m"])}:
        Image.fromarray(scene.tex[number][..., :3]).save(folder / f"paint_{number}.png")
    np.savez(folder / "model.npz", places=faces["p"], normals=faces["n"], own=faces["uv"], spots=spots, sheets=sheets,
             materials=np.array(pictures)[faces["m"]], side=SIDE, mark=unwrap.mark(scene))
    return folder


def baked(name, scene, draft):
    folder = folder_of(name)
    if not all((folder / f).exists() for f in ("model.npz", *(f"sheet_{i}.png" for i in range(SHEETS)))):
        print(f"{name}: no bake of this model, so it has its plain paint", file=sys.stderr)
        return False
    model = np.load(folder / "model.npz")
    if str(model["mark"]) != unwrap.mark(draft):
        print(f"{name}: no bake of this model, so it has its plain paint", file=sys.stderr)
        return False
    for sheet in range(SHEETS):
        rows = model["sheets"] == sheet
        page = np.asarray(Image.open(folder / f"sheet_{sheet}.png").convert("RGB"))
        page = np.dstack([page, np.full(page.shape[:2], 153, np.uint8)])
        scene.add(model["places"][rows], model["normals"][rows], model["spots"][rows], scene.mat(f"{name}_{sheet}", (1, 1, 1), 0, .9, 0, 0, scene.texture(page)))
    return True


def main():
    source, name = importlib.import_module(sys.argv[1]), sys.argv[2]
    folder = prepare(name, source.DRAFTS[name], source.mats)
    inside = lambda path: subprocess.run(["wslpath", "-w", str(path)], capture_output=True, text=True, check=True).stdout.strip()
    for old in folder.glob("sheet_*.png"):
        old.unlink()
    subprocess.run([str(BLENDER), "-b", "--factory-startup", "-P", inside(HERE / "bake_blender.py"), "--", inside(folder)], check=True)
    assert all((folder / f"sheet_{i}.png").exists() for i in range(SHEETS))


if __name__ == "__main__":
    main()
