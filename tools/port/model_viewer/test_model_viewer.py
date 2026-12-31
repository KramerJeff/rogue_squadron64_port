import base64
import json
import socket
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import game
import marks
import server

HERE = Path(__file__).resolve().parent
LOOK = {"turn": 30, "tilt": 10, "away": 1.5, "middle": [0, 1, 0]}
PICTURE = "data:image/png;base64," + base64.b64encode(b"\x89PNG\r\n\x1a\nrest").decode()


def mark(**more):
    return {"model": "atst", "detail": "high", "note": "too dark", "look": LOOK, "picture": PICTURE,
            "points": [{"part": "atst.head", "place": [256, -512, 128], "size": 10},
                       {"part": "atst.head", "place": [0, -256, 128], "size": 10},
                       {"part": "atst.chin", "place": [0, 0, 0], "size": 5}], **more}


class Models(unittest.TestCase):
    def test_every_model_has_its_maker_and_a_place_in_the_game(self):
        listed = server.models()
        self.assertEqual(len(listed), 19)
        self.assertEqual(len({m["id"] for m in listed}), 19)
        for m in listed:
            self.assertTrue((HERE.parent / "ships" / m["source"]).is_file(), m["source"])
            self.assertIn(m["level"], set(range(21)) - {19})
            self.assertGreater(m["away"], 0)
            self.assertEqual("craft" in m, m["object"] == "player")


class Game(unittest.TestCase):
    def test_only_the_new_models_are_switched_on(self):
        kept = dict(line.split("=") for line in game.SETTINGS.split())
        self.assertEqual((kept.pop("look"), kept.pop("look_ships")), ("custom", "on"))
        self.assertEqual(kept.pop("look_grading"), "on")
        for name, value in kept.items():
            if name.startswith("look_"):
                self.assertIn(value, ("off", "n64"), name)

    def test_a_request_is_one_line_in_the_games_order(self):
        self.assertEqual(game.request("low", LOOK), b"30.0 10.0 1.5 0.0 1.0 0.0 1\n")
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
        added = self.marks.add(mark(), "atst.py")
        self.assertEqual(added["id"], 1)
        self.assertEqual(marks.Marks(self.root).all(), [added])
        self.assertEqual((self.root / added["picture"]).read_bytes()[:4], b"\x89PNG")
        self.assertEqual(added["source"], "tools/port/ships/atst.py")

    def test_the_marked_places_are_given_as_the_model_was_built(self):
        head, chin = self.marks.add(mark(), "atst.py")["sections"]
        self.assertEqual((head["part"], chin["part"]), ("atst.head", "atst.chin"))
        self.assertEqual(head["middle"], [0.5, 0.5, 1.5])
        self.assertEqual((head["low"], head["high"]), ([0.0, 0.5, 1.0], [1.0, 0.5, 2.0]))

    def test_numbers_are_never_used_again(self):
        self.marks.add(mark(), "atst.py")
        self.marks.add(mark(), "atst.py")
        self.assertTrue(self.marks.remove(2))
        self.assertFalse(self.marks.remove(2))
        self.assertEqual(marks.Marks(self.root).add(mark(), "atst.py")["id"], 3)

    def test_a_note_can_change(self):
        self.marks.add(mark(), "atst.py")
        self.assertTrue(self.marks.note(1, "now too light"))
        self.assertFalse(self.marks.note(9, "nothing"))
        self.assertEqual(marks.Marks(self.root).all()[0]["note"], "now too light")

    def test_a_mark_without_a_place_or_picture_is_refused(self):
        for bad in (mark(points=[]), mark(picture="data:text/html;base64,AAAA"), mark(note=5), {},
                    mark(points=[{"part": "a", "place": [1, 2], "size": 1}])):
            with self.assertRaises(ValueError):
                self.marks.add(bad, "atst.py")
        self.assertEqual(self.marks.all(), [])


class FakeGames:
    def frame(self, model, detail, look):
        if model["id"] == "atat":
            raise EOFError("the game stopped")
        if model["id"] == "falcon":
            raise OSError(26, "Text file busy")
        return f"{model['id']} {detail}".encode()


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
        self.assertEqual((len(listed["models"]), listed["marks"]), (19, []))

    def test_a_frame_comes_from_the_game(self):
        self.assertEqual(self.ask("POST", "/frame", {"model": "atst", "detail": "low", "look": LOOK}), (200, b"atst low"))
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


if __name__ == "__main__":
    unittest.main()
