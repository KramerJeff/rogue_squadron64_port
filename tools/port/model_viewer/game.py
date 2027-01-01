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
FIXED = {"look": "custom", "look_ships": "on", "look_buildings": "on", "look_hdr": "off", "look_fog": "off", "widescreen": "fill",
         "ship_detail": "high"}
OFF_ON = [["off", "Off"], ["on", "On"]]


def choice(key, label, values, plain, n64, remaster):
    return {"key": key, "label": label, "values": values, "profiles": {"plain": plain, "n64": n64, "remaster": remaster}}


PROFILES = [{"id": "plain", "name": "Models only"}, {"id": "n64", "name": "N64"}, {"id": "remaster", "name": "Remaster"}]
CHOICES = [
    choice("look_grading", "Colour grading", OFF_ON, "off", "off", "on"),
    choice("look_sky", "Sky", [["n64", "N64"], ["real", "Real"]], "n64", "n64", "real"),
    choice("look_land", "Terrain", [["n64", "N64"], ["detail", "Detail"]], "n64", "n64", "detail"),
    choice("look_sun", "Sun shadows", [["off", "Off"], ["craft", "Craft"], ["all", "All"]], "off", "off", "all"),
    choice("look_hills", "Hill shadows", OFF_ON, "off", "off", "on"),
    choice("look_lamps", "Lamp light", OFF_ON, "off", "off", "on"),
    choice("look_glow", "Glow", [["off", "Off"], ["soft", "Soft"], ["strong", "Strong"]], "off", "off", "soft"),
    choice("look_water", "Water", [["n64", "N64"], ["smooth", "Smooth"], ["real", "Real"]], "n64", "n64", "real"),
    choice("look_shine", "Water shine", [["low", "Low"], ["medium", "Medium"], ["high", "High"]], "medium", "medium", "medium"),
    choice("look_trench", "Film trench", OFF_ON, "off", "off", "on"),
    choice("anti_aliasing", "Anti-aliasing", [["off", "Off"], ["2x", "2x"], ["4x", "4x"]], "off", "off", "4x"),
    choice("supersampling", "Supersampling", OFF_ON, "off", "off", "off"),
    choice("texture_filter", "Distant textures", [["n64", "N64"], ["sharp", "Smooth"]], "n64", "n64", "sharp"),
    choice("draw_distance", "Draw distance", [["n64", "N64"], ["far", "Far"], ["max", "Max"]], "max", "n64", "max"),
    choice("hd_textures", "HD textures", OFF_ON, "off", "off", "off"),
]


def chosen(asked):
    if not isinstance(asked, dict) or set(asked) - {c["key"] for c in CHOICES}:
        raise ValueError("not a setting")
    out = {c["key"]: asked.get(c["key"], c["profiles"]["plain"]) for c in CHOICES}
    if any(out[c["key"]] not in [value for value, _ in c["values"]] for c in CHOICES):
        raise ValueError("not a value of that setting")
    return out


def settings_file(asked):
    kept = {**FIXED, **chosen(asked), "look_grading": "on"}
    return "".join(f"{key}={value}\n" for key, value in kept.items())


def hd_pack(root=ROOT):
    places = [root, root.parents[2]] if root.parent.name == "worktrees" else [root]
    named = os.environ.get("RS64_HD_PACK")
    packs = ([Path(named)] if named else []) + [place / "build/rogue_hd_astc.zip" for place in places]
    return next((pack for pack in packs if pack.exists()), None)


def request(detail, look, settings=None):
    middle = [float(x) for x in look["middle"]]
    numbers = [float(look["turn"]), float(look["tilt"]), float(look["away"]), *middle]
    if detail not in DETAILS or len(middle) != 3 or not all(map(math.isfinite, numbers)):
        raise ValueError("not a view")
    if abs(numbers[1]) >= 90 or numbers[2] <= 0:
        raise ValueError("not a view")
    live = "".join(f" {key}={value}" for key, value in chosen(settings or {}).items() if key != "hd_textures")
    return (" ".join(map(str, numbers)) + f" {DETAILS[detail]}{live}\n").encode()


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
    def __init__(self, model, folder, settings=None):
        settings = chosen(settings or {})
        self.keep = folder / model["id"]
        self.keep.mkdir(parents=True, exist_ok=True)
        (self.keep / "settings.ini").write_text(settings_file({**settings, "draw_distance": "max"}))
        here, there = socket.socketpair()
        quiet = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        pack = hd_pack() if settings["hd_textures"] == "on" else None
        if pack:
            quiet["RS64_HD_PACK"] = str(pack)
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

    def frame(self, model, detail, look, settings):
        line = request(detail, look, settings)
        with self.lock:
            name = f"{model['id']}_{model['level']}_{chosen(settings)['hd_textures']}"
            if name not in self.running:
                while len(self.running) >= KEPT:
                    self.running.popitem(last=False)[1].stop()
                self.running[name] = Game(model, self.folder / name, settings)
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
