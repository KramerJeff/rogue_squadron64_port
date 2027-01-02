import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import game
import server
from test_in_game import Picture

PARTS = {"snowspeeder": "speeder.", "koelsch": "naboo.", "gunturret": "turret.", "misturret": "missile.", "blockade_runner": "runner"}
PART, PARTS_RUN = (int(n) for n in (sys.argv[1:3] or (1, 1)))
PEOPLE = {"gt_strun": "trooper", "gt_civrun": "civil.", "gt_rprun": "pilot."}


def fault(model):
    look = {"turn": model.get("turn", 30), "tilt": model.get("tilt", 12), "away": model.get("away_in", {}).get(str(model["level"]), model["away"]), "middle": [0, model["up"], 0]}
    with tempfile.TemporaryDirectory() as folder:
        held = game.Game(model, Path(folder))
        try:
            seen = Picture(held.frame(game.request("high", look)))
        except EOFError as e:
            return str(e)
        finally:
            held.stop()
    if model["id"] == "dome":
        return None
    wanted = tuple({PARTS.get(model["id"], model["id"]), model["object"].lstrip("@"), PEOPLE.get(model["object"][:-2], model["id"])})
    right = {i + 1 for i, name in enumerate(seen.names) if name.startswith(wanted)}
    middle = [seen.part[y * seen.wide + x] for y in range(seen.tall // 4, seen.tall * 3 // 4, 4) for x in range(seen.wide // 4, seen.wide * 3 // 4, 4)]
    share = sum(p in right for p in middle) / len(middle)
    return None if share > 0.02 else f"only {share:.3f} of the middle shows it; parts {sorted(set(seen.names))[:8]}"


class EveryModel(unittest.TestCase):
    def test_every_model_opens_in_each_level_and_is_in_view(self):
        listed = [{**m, "level": n} for m in server.models() for n in server.levels_of(m) if "craft" not in m or n == m["level"] or m["id"] == "xwing"]
        mine = listed[PART - 1::PARTS_RUN]
        self.assertTrue(mine)
        faults = {(m["id"], m["level"]): f for m, f in zip(mine, map(fault, mine)) if f}
        self.assertEqual(faults, {})


if __name__ == "__main__":
    if not (game.ROOT / "rogue_squadron.z64").is_file():
        sys.exit(77)
    unittest.main(argv=sys.argv[:1])
