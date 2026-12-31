import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import hob_reader
import pose

OUT = Path(__file__).with_name("walker_pose.json")
WALKERS = {"atat": ("imp_stuff/atat", "atat_walk", 1.0), "atst": ("imp_stuff/atst_hi", "atst_walk", 0.029541), "atpt": ("reb_stuff/atpt_i_hi", "atpt_walk", 1.0)}
AXES = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1.0]])


def standing(folder, model, walk, scale, phase=0.0):
    _, parts, _ = hob_reader.read_objects((folder / f"{model}_HOB").read_bytes())[0]
    parents = [parent for _, parent in sorted({(p.node, p.parent) for p in parts})]
    whole = pose.posed(pose.read_animation(((folder / model).parent / walk).read_bytes()), parents, phase)
    grown = np.diag([1 / scale] * 3 + [1])
    return [AXES @ grown @ m @ AXES.T for m in whole]


def main():
    folder = Path(sys.argv[1]) / "blob/files/data"
    found = {name: [np.round(m[:3], 5).tolist() for m in standing(folder, *how)] for name, how in WALKERS.items()}
    OUT.write_text(json.dumps(found, separators=(",", ":")) + "\n", newline="\n")


if __name__ == "__main__":
    main()
