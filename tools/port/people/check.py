import json
import sys

import numpy as np

import page

LIMIT = 3100
GAME_SPEED = 0.4 / 0.075


def main():
    wrong = 0
    for kind, facts in page.PEOPLE.items():
        for name in facts["looks"]:
            d = np.load(page.OUT / f"{kind}.{name}.npz")
            told = json.loads(str(d["facts"]))
            rate = GAME_SPEED / told["stride"]
            tests = [(told["triangles"] <= LIMIT, f"{told['triangles']} triangles"), (0.95 <= rate <= 1.35, f"{rate:.2f} cycles a second")]
            for clip in ("run", "shoot"):
                if clip + ".places" not in d.files:
                    continue
                p = d[clip + ".places"] / 8192 * 1.83 / 2.93
                step = np.abs(np.roll(p, -1, 0) - p).max((1, 2))
                tests += [(step[-1] <= 1.3 * np.sort(step[:-1])[-3], f"{clip} loops"), (abs(p[:, :, 2].min()) < 0.006, f"{clip} stands on the ground"), (1.55 < p[:, :, 2].max() < 2.0, f"{clip} {p[:, :, 2].max():.2f} m tall")]
            bad = [text for good, text in tests if not good]
            wrong += len(bad)
            print("FAIL" if bad else "ok  ", kind, name, "; ".join(bad or [text for _, text in tests]))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
