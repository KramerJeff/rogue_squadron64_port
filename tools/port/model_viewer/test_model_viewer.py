import base64
import json
import os
import re
import socket
import struct
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import game
import marks
import server

HERE = Path(__file__).resolve().parent
LOOK = {"turn": 30, "tilt": 10, "away": 1.5, "middle": [0, 1, 0]}
ATST = "tools/port/ships/atst.py"
PICTURE = "data:image/png;base64," + base64.b64encode(b"\x89PNG\r\n\x1a\nrest").decode()


def mark(**more):
    return {"model": "atst", "detail": "high", "note": "too dark", "look": LOOK, "picture": PICTURE,
            "points": [{"part": "atst.head", "place": [256, -512, 128], "size": 10},
                       {"part": "atst.head", "place": [0, -256, 128], "size": 10},
                       {"part": "atst.chin", "place": [0, 0, 0], "size": 5}], **more}


def redone_buildings():
    data = (game.ROOT / "port/data/new_buildings.bin").read_bytes()
    pages, count = struct.unpack_from("<2I", data, 4)
    at, names = 12 + 16 * pages, set()
    for _ in range(count):
        names.add(data[at:at + 16].split(b"\0")[0].decode().split("/")[0])
        at += 44 + 16 * struct.unpack_from("<I", data, at + 40)[0]
    return {"i_bun_hi" if name.startswith("i_bun_") else name for name in names} - {"rubble_kit"}


def ship_makers():
    made = {p.name.replace("_paint", "") for p in (HERE.parent / "ships").glob("*_paint.py")}
    return {name for name in made if (HERE.parent / "ships" / name).is_file()} - {"turret.py"}


class Models(unittest.TestCase):
    def test_every_model_has_its_maker_and_a_place_in_the_game(self):
        listed = server.models()
        self.assertEqual(len({m["id"] for m in listed}), len(listed))
        self.assertEqual(len({m["name"] for m in listed}), len(listed))
        for m in listed:
            self.assertTrue((game.ROOT / m["source"]).is_file(), m["source"])
            self.assertTrue(m["group"])
            self.assertIn(m["level"], set(range(21)) - {19})
            self.assertIn(m["level"], server.levels_of(m))
            self.assertLessEqual(set(server.levels_of(m)), set(server.LEVELS))
            self.assertIn(m["kind"], ("Ships", "Walkers and droids", "Defences", "Buildings", "People"))
            self.assertGreater(m["away"], 0)
            self.assertEqual("craft" in m, m["object"] == "player")
            self.assertEqual(m.get("details", ["high", "original"])[-1], "original")
        groups = [m["group"] for m in listed]
        self.assertEqual(groups, sorted(groups, key=groups.index))

    def test_everything_redone_is_listed(self):
        listed = {m["object"].lstrip("@") for m in server.models()}
        self.assertEqual(redone_buildings() - {name.split("/")[0] for name in listed}, set())
        sources = {Path(m["source"]).name for m in server.models() if "/ships/" in m["source"]}
        self.assertEqual(ship_makers() - sources, set())
        self.assertIn("shield", listed)
        people = [m["object"] for m in server.models() if m["kind"] == "People"]
        self.assertEqual(len(people), len(set(people)))
        self.assertEqual({name.split("#")[0] for name in people if "#" in name}, {"gt_strun", "gt_civrun", "gt_rprun"})

    def test_a_craft_goes_wherever_it_can_be_flown_and_others_where_they_stand(self):
        self.assertEqual(server.levels_of({"object": "player", "level": 0}), [n for n in server.LEVELS if n != 20])
        self.assertEqual(server.levels_of({"object": "@a", "level": 3}), [3])
        self.assertEqual(server.levels_of({"object": "@a", "level": 3, "levels": [3, 7]}), [3, 7])
        self.assertEqual(server.LEVELS[20], "AT-ST")


class Settings(unittest.TestCase):
    def test_they_are_the_games_own_names_and_profile_values(self):
        code = (game.ROOT / "port/src/settings.c").read_text()
        header = (game.ROOT / "port/src/settings.h").read_text()
        profiles = (game.ROOT / "port/src/profiles.c").read_text()
        numbers = {name: i for line in re.findall(r"^enum \{(.*)\};", header, re.M) for i, name in enumerate(line.replace(" ", "").split(","))}
        rows = {}
        for key, values, best in re.findall(r'\{"(\w+)", "[^"]*", \d, \{([^}]*)\}, \{[^}]*\}(?:, (\w+))?\}', code):
            names = re.findall(r'"([^"]*)"', values)
            rows[key] = names, names[int(best) if best.isdigit() else numbers[best]] if best else names[0]
        for name, best in re.findall(r"\[RS64_SET_(\w+)\] = (RS64_\w+)", profiles):
            rows[name.lower()] = rows[name.lower()][0], rows[name.lower()][0][numbers[best]]
        for s in game.CHOICES:
            names, remaster = rows[s["key"]]
            self.assertEqual({v for v, _ in s["values"]}, set(names), s["key"])
            self.assertEqual((s["profiles"]["n64"], s["profiles"]["remaster"]), (names[0], remaster), s["key"])
            self.assertIn(s["profiles"]["plain"], names)

    def test_every_look_effect_the_game_shows_can_be_chosen(self):
        code = (game.ROOT / "port/src/settings.c").read_text()
        offered = {s["key"] for s in game.CHOICES}
        unused = {"look_hdr", "look_fog", "look_ships", "look_buildings"}
        self.assertEqual(set(re.findall(r'"(look_\w+)"', code)) - unused, {k for k in offered if k.startswith("look_")})
        self.assertLessEqual({"anti_aliasing", "supersampling", "texture_filter", "draw_distance", "hd_textures"}, offered)

    def test_missing_ones_are_plain_and_wrong_ones_are_refused(self):
        self.assertEqual(game.chosen({}), {s["key"]: s["profiles"]["plain"] for s in game.CHOICES})
        self.assertEqual(game.chosen({"look_sky": "real"})["look_sky"], "real")
        for bad in ({"look_sky": "green"}, {"resolution": "n64"}, {"look_sky": "real\n"}, [], "a"):
            with self.assertRaises(ValueError):
                game.chosen(bad)

    def test_the_hd_pack_is_found_beside_the_build(self):
        with tempfile.TemporaryDirectory() as folder, mock.patch.dict(os.environ):
            os.environ.pop("RS64_HD_PACK", None)
            root = Path(folder) / ".claude/worktrees/one"
            (root / "build").mkdir(parents=True)
            self.assertIsNone(game.hd_pack(root))
            pack = Path(folder) / "build/rogue_hd_astc.zip"
            pack.parent.mkdir()
            pack.write_bytes(b"x")
            self.assertEqual(game.hd_pack(root), pack)
            own = root / "build/rogue_hd_astc.zip"
            own.write_bytes(b"x")
            self.assertEqual(game.hd_pack(root), own)
            os.environ["RS64_HD_PACK"] = str(pack)
            self.assertEqual(game.hd_pack(root), pack)


class Game(unittest.TestCase):
    def test_only_the_new_models_are_switched_on(self):
        kept = dict(line.split("=") for line in game.settings_file({}).split())
        self.assertEqual((kept.pop("look"), kept.pop("look_ships"), kept.pop("look_buildings")), ("custom", "on", "on"))
        self.assertEqual(kept.pop("look_grading"), "on")
        for name, value in kept.items():
            if name.startswith("look_"):
                self.assertIn(value, ("off", "n64") if name != "look_shine" else ("medium",), name)

    def test_a_request_is_one_line_in_the_games_order(self):
        plain = "".join(f" {k}={v}" for k, v in game.chosen({}).items() if k != "hd_textures").encode()
        self.assertEqual(game.request("low", LOOK), b"30.0 10.0 1.5 0.0 1.0 0.0 1" + plain + b"\n")
        self.assertIn(b" look_sky=real", game.request("low", LOOK, {"look_sky": "real"}))
        self.assertNotIn(b"hd_textures", game.request("low", LOOK))
        for bad in ({**LOOK, "away": 0}, {**LOOK, "tilt": 90}, {**LOOK, "turn": float("nan")}, {**LOOK, "middle": [0, 0]}):
            with self.assertRaises(ValueError):
                game.request("high", bad)
        with self.assertRaises(ValueError):
            game.request("best", LOOK)

    def test_a_craft_and_its_cheats_reach_the_command(self):
        words = game.command({"level": 0, "craft": 8, "cheats": ["A?", "B!"]}, Path("keep"))
        text = " ".join(words)
        self.assertIn("--mission 0 --craft 8 --cheat A? --cheat B!", text)
        self.assertNotIn("--craft", game.command({"level": 11}, Path("keep")))

    def test_an_answer_is_read_to_its_last_byte(self):
        here, there = socket.socketpair()
        head = json.dumps({"width": 4, "height": 2, "map_width": 2, "map_height": 1, "parts": []}).encode() + b"\n"
        body = bytes(range(4 * 2 * 4 + 2 * 5))
        threading.Thread(target=lambda: (there.sendall(head + body), there.close())).start()
        with here.makefile("rb") as io:
            self.assertEqual(game.answer(io), head + body)
            with self.assertRaises(EOFError):
                game.answer(io)
        here.close()


class Marks(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.marks = marks.Marks(self.root)

    def test_a_mark_is_kept_with_its_picture(self):
        added = self.marks.add(mark(), ATST)
        self.assertEqual(added["id"], 1)
        self.assertEqual(marks.Marks(self.root).all(), [added])
        self.assertEqual((self.root / added["picture"]).read_bytes()[:4], b"\x89PNG")
        self.assertEqual(added["source"], ATST)
        self.assertNotIn("level", added)

    def test_a_mark_remembers_the_level_and_settings_it_was_made_in(self):
        added = self.marks.add(mark(level=9, settings={"look_sky": "real"}), ATST)
        self.assertEqual((added["level"], added["settings"]), (9, {"look_sky": "real"}))

    def test_the_marked_places_are_given_as_the_model_was_built(self):
        head, chin = self.marks.add(mark(), ATST)["sections"]
        self.assertEqual((head["part"], chin["part"]), ("atst.head", "atst.chin"))
        self.assertEqual(head["middle"], [0.5, 0.5, 1.5])
        self.assertEqual((head["low"], head["high"]), ([0.0, 0.5, 1.0], [1.0, 0.5, 2.0]))
        house = self.marks.add(mark(), "tools/port/new_buildings/corellia.py")["sections"][0]
        self.assertEqual(house["middle"], [-0.5, 1.5, 0.5])

    def test_numbers_are_never_used_again(self):
        self.marks.add(mark(), ATST)
        self.marks.add(mark(), ATST)
        self.assertTrue(self.marks.remove(2))
        self.assertFalse(self.marks.remove(2))
        self.assertEqual(marks.Marks(self.root).add(mark(), ATST)["id"], 3)

    def test_a_note_can_change(self):
        self.marks.add(mark(), ATST)
        self.assertTrue(self.marks.note(1, "now too light"))
        self.assertFalse(self.marks.note(9, "nothing"))
        self.assertEqual(marks.Marks(self.root).all()[0]["note"], "now too light")

    def test_a_mark_without_a_place_or_picture_is_refused(self):
        for bad in (mark(points=[]), mark(picture="data:text/html;base64,AAAA"), mark(note=5), {},
                    mark(points=[{"part": "a", "place": [1, 2], "size": 1}])):
            with self.assertRaises(ValueError):
                self.marks.add(bad, ATST)
        self.assertEqual(self.marks.all(), [])


class FakeGames:
    def frame(self, model, detail, look, settings):
        if model["id"] == "atat":
            raise EOFError("the game stopped")
        if model["id"] == "falcon":
            raise OSError(26, "Text file busy")
        return f"{model['id']} {detail} {model['level']} {settings.get('look_sky')}".encode()


class Server(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.server = server.make(0, Path(folder.name), FakeGames())
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def ask(self, method, path, data=None, **headers):
        url = f"http://127.0.0.1:{self.server.server_port}{path}"
        body = None if data is None else json.dumps(data).encode()
        r = urllib.request.Request(url, body, {"Content-Type": "application/json", **headers}, method=method)
        try:
            with urllib.request.urlopen(r) as answer:
                return answer.status, answer.read()
        except urllib.error.HTTPError as e:
            with e:
                return e.code, e.read()

    def test_the_page_and_the_list(self):
        self.assertIn(b"<canvas", self.ask("GET", "/")[1])
        listed = json.loads(self.ask("GET", "/models")[1])
        self.assertEqual((listed["models"], listed["marks"]), (server.listed()["models"], []))
        self.assertEqual([p["id"] for p in listed["profiles"]], ["plain", "n64", "remaster"])
        self.assertEqual(listed["levels"]["0"], "Mos Eisley")
        self.assertEqual({s["key"] for s in listed["settings"]} | {"hd_textures"}, {s["key"] for s in game.CHOICES})

    def test_a_frame_comes_from_the_game(self):
        self.assertEqual(self.ask("POST", "/frame", {"model": "atst", "detail": "low", "look": LOOK}), (200, b"atst low 14 None"))
        self.assertEqual(self.ask("POST", "/frame", {"model": "atst", "detail": "low", "look": LOOK, "level": 9, "settings": {"look_sky": "real"}}),
                         (200, b"atst low 9 real"))
        self.assertEqual(self.ask("POST", "/frame", {"model": "atst", "detail": "low", "look": LOOK, "level": 3})[0], 400)
        self.assertEqual(self.ask("POST", "/frame", {"model": "nothing", "detail": "low", "look": LOOK})[0], 400)
        self.assertEqual(self.ask("POST", "/frame", {"model": "atat", "detail": "low", "look": LOOK}), (500, b"the game stopped"))
        self.assertEqual(self.ask("POST", "/frame", {"model": "falcon", "detail": "low", "look": LOOK}),
                         (500, b"The game could not start: Text file busy"))

    def test_marks_come_and_go(self):
        status, added = self.ask("POST", "/marks", mark())
        self.assertEqual((status, json.loads(added)["id"]), (200, 1))
        self.assertEqual(self.ask("GET", "/pictures/1.png")[1][:4], b"\x89PNG")
        self.assertEqual(self.ask("POST", "/marks/1", {"note": "new"})[0], 200)
        self.assertEqual(json.loads(self.ask("GET", "/models")[1])["marks"][0]["note"], "new")
        self.assertEqual(self.ask("DELETE", "/marks/1")[0], 200)
        self.assertEqual(self.ask("DELETE", "/marks/1")[0], 404)

    def test_other_sites_and_other_files_are_refused(self):
        self.assertEqual(self.ask("GET", "/models", Host="evil.example")[0], 403)
        self.assertEqual(self.ask("DELETE", "/marks/1", Origin="http://evil.example")[0], 403)
        self.assertEqual(self.ask("GET", "/pictures/../marks.json")[0], 404)
        self.assertEqual(self.ask("GET", "/nothing")[0], 404)


class Opening(unittest.TestCase):
    def test_it_opens_the_page_once_it_is_ready(self):
        opened = []
        with tempfile.TemporaryDirectory() as folder:
            made = server.start(0, Path(folder), FakeGames(), opened.append)
            self.addCleanup(made.server_close)
            self.assertEqual(opened, [f"http://localhost:{made.server_port}"])
            self.assertIsNone(server.start(made.server_port, Path(folder), FakeGames(), opened.append))
            self.assertEqual(opened, [f"http://localhost:{made.server_port}"] * 2)

    def test_a_double_click_starts_it(self):
        words = (game.ROOT / "model_viewer.cmd").read_text()
        self.assertIn("tools/port/model_viewer/view.sh --open", words)


if __name__ == "__main__":
    unittest.main()
