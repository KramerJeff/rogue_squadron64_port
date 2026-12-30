import json
import math
import os
import socket
import subprocess
import threading
from collections import OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DETAILS = {"high": 0, "low": 1, "original": 2}
SIZE = "1200x800"
KEPT = 3
SETTINGS = """look=custom
look_grading=on
look_ships=on
look_glow=off
look_hdr=off
look_fog=off
look_water=n64
look_sun=off
look_sky=n64
look_land=n64
look_buildings=off
hd_textures=off
widescreen=fill
draw_distance=max
ship_detail=high
"""


def request(detail, look):
    middle = [float(x) for x in look["middle"]]
    numbers = [float(look["turn"]), float(look["tilt"]), float(look["away"]), *middle]
    if detail not in DETAILS or len(middle) != 3 or not all(map(math.isfinite, numbers)):
        raise ValueError("not a view")
    if abs(numbers[1]) >= 90 or numbers[2] <= 0:
        raise ValueError("not a view")
    return (" ".join(map(str, numbers)) + f" {DETAILS[detail]}\n").encode()


def command(model, keep):
    words = [str(ROOT / "build/native/rs64"), "--rom", str(ROOT / "rogue_squadron.z64"), "--save-dir", str(keep), "--one-screen",
             "--fixed-step", "--render-size", SIZE, "--screenshot", str(keep / "last.png"), "--mission", str(model["level"])]
    if "craft" in model:
        words += ["--craft", str(model["craft"])]
    for cheat in model.get("cheats", []):
        words += ["--cheat", cheat]
    return words


def answer(io):
    head = io.readline()
    if not head.endswith(b"\n"):
        raise EOFError("the game stopped")
    sizes = json.loads(head)
    size = sizes["width"] * sizes["height"] * 4 + sizes["map_width"] * sizes["map_height"] * 5
    body = io.read(size)
    if len(body) != size:
        raise EOFError("the game stopped")
    return head + body


class Game:
    def __init__(self, model, folder):
        self.keep = folder / model["id"]
        self.keep.mkdir(parents=True, exist_ok=True)
        (self.keep / "settings.ini").write_text(SETTINGS)
        here, there = socket.socketpair()
        quiet = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        with open(self.keep / "log.txt", "w") as log:
            self.process = subprocess.Popen(
                command(model, self.keep), stdin=subprocess.DEVNULL, stdout=log, stderr=log, pass_fds=[there.fileno()],
                env={**quiet, "EGL_PLATFORM": "surfaceless", "RS64_CLOCK_SPEED": "16",
                     "RS64_MODEL_VIEW": f"{there.fileno()}:{model['object']}"})
        there.close()
        self.io = here.makefile("rwb")
        here.close()

    def frame(self, line):
        try:
            self.io.write(line)
            self.io.flush()
            return answer(self.io)
        except (OSError, EOFError):
            said = (self.keep / "log.txt").read_text(errors="replace").strip().splitlines()
            raise EOFError("The game stopped: " + (said[-1] if said else "it said nothing"))

    def stop(self):
        try:
            self.io.close()
        except OSError:
            pass
        try:
            self.process.wait(3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()


class Games:
    def __init__(self, folder):
        self.folder = folder
        self.running = OrderedDict()
        self.lock = threading.Lock()

    def frame(self, model, detail, look):
        line = request(detail, look)
        with self.lock:
            name = model["id"]
            if name not in self.running:
                while len(self.running) >= KEPT:
                    self.running.popitem(last=False)[1].stop()
                self.running[name] = Game(model, self.folder)
            self.running.move_to_end(name)
            try:
                return self.running[name].frame(line)
            except EOFError:
                self.running.pop(name).stop()
                raise

    def stop(self):
        with self.lock:
            while self.running:
                self.running.popitem()[1].stop()
