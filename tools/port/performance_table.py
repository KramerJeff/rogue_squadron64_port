import argparse
import re
import sys

sys.dont_write_bytecode = True

MAGIC = "rs64-performance-log"
AWAY_US = 1000000
SLOW_CORES = range(0, 3)
STAGES = [("game_us", "Game ms"), ("interpret_us", "Draw list ms"), ("gl_submit_us", "Drawing commands ms"),
          ("audio_us", "Sound ms"), ("bottom_us", "Bottom screen ms"), ("present_wait_us", "Game waiting for the picture ms"),
          ("swap_us", "Waiting for the screen ms")]
CORES = [("core_game", "Game on slow cores"), ("core_gl_submit", "Drawing on slow cores")]
WHOLE = re.compile(r"-?\d+$")


class Part:
    def __init__(self, level, settings):
        self.level = level
        self.settings = settings
        self.frames = []
        self.watts = []
        self.device = []

    def seconds(self):
        return sum(f["frame_us"] for f in self.frames) / 1e6


def pairs(text):
    return dict(p.split("=", 1) for p in text.split() if "=" in p)


def read(path, activity):
    parts = {}
    columns = []
    device_columns = []
    settings = {}
    scene = {}
    with open(path, errors="replace") as f:
        if not f.readline().startswith(MAGIC):
            sys.exit(f"{path} is not a performance log")
        for text in f:
            kind, _, rest = text.rstrip("\n").partition(" ")
            if kind == "columns":
                columns = rest.split()
            elif kind == "device_columns":
                device_columns = rest.split()
            elif kind == "s":
                settings = pairs(rest)
            elif kind == "v":
                scene = pairs(rest)
            elif kind in ("f", "b", "d") and activity in ("any", scene.get("activity")):
                key = (scene.get("level"), tuple(sorted(settings.items())))
                part = parts.setdefault(key, Part(scene.get("level", "-1"), settings))
                values = rest.split()
                if kind == "b" and len(values) == 3 and values[2] == "0":
                    part.watts.append(abs(int(values[0])) * int(values[1]) / 1e6)
                elif kind == "d" and len(values) == len(device_columns) and text.endswith("\n"):
                    part.device.append({c: int(v) for c, v in zip(device_columns, values) if WHOLE.match(v)})
                elif kind == "f" and len(values) == len(columns) and text.endswith("\n"):
                    frame = {c: int(v) for c, v in zip(columns, values) if WHOLE.match(v)}
                    if frame["frame_us"] < AWAY_US:
                        part.frames.append(frame)
    return list(parts.values())


def names(parts):
    keys = [k for k in (parts[0].settings if parts else {}) if len({p.settings.get(k) for p in parts}) > 1]
    out = []
    for p in parts:
        place = f"level {p.level}" if p.level != "-1" else "no level"
        out.append(", ".join([place] + [f"{k.replace('_', ' ')} {p.settings.get(k)}" for k in keys]))
    return out


def values(part, column):
    return sorted(f[column] for f in part.frames if column in f)


def at(ordered, share):
    return ordered[min(len(ordered) - 1, int(len(ordered) * share))]


def ms(ordered, share):
    return f"{at(ordered, share) / 1000:.1f}" if ordered else "-"


def mean(ordered, scale, digits):
    return f"{sum(ordered) / len(ordered) / scale:.{digits}f}" if ordered else "-"


def device(part, column):
    return [d[column] for d in part.device if column in d]


def most(numbers, scale, digits):
    return f"{max(numbers) / scale:.{digits}f}" if numbers else "-"


def slow_seconds(part):
    slow = 0
    whole = 0
    time = 0
    count = 0
    for f in part.frames:
        time += f["frame_us"]
        count += 1
        if time >= 1e6:
            whole += 1
            slow += count / (time / 1e6) < 59
            time = 0
            count = 0
    return f"{slow} of {whole}"


def on_slow(part, column):
    cores = values(part, column)
    return f"{100 * sum(c in SLOW_CORES for c in cores) / len(cores):.0f}%" if cores else "-"


def table(parts, labels):
    rows = [("Part", labels), ("Seconds", [f"{p.seconds():.1f}" for p in parts]),
            ("Frames per second", [f"{len(p.frames) / p.seconds():.1f}" for p in parts]),
            ("Seconds under 59 fps", [slow_seconds(p) for p in parts])]
    for title, share in (("Frame ms, middle", 0.5), ("Frame ms, slowest 1%", 0.99), ("Worst frame ms", 1)):
        rows.append((title, [ms(values(p, "frame_us"), share) for p in parts]))
    for title, share in (("Graphics chip ms, middle", 0.5), ("Graphics chip ms, slowest 1%", 0.99)):
        rows.append((title, [ms(values(p, "gpu_us"), share) for p in parts]))
    rows.append(("Power W", [mean(p.watts, 1, 1) for p in parts]))
    if any(p.device for p in parts):
        rows.append(("Graphics chip load %", [mean(device(p, "gpu_load"), 1, 0) for p in parts]))
        rows.append(("Hottest processor C", [most(device(p, "temp_tenths"), 10, 1) for p in parts]))
        rows.append(("Most memory MB", [most(device(p, "app_mb"), 1, 0) for p in parts]))
        rows.append(("Most graphics memory MB", [most(device(p, "gpu_mb"), 1, 0) for p in parts]))
    for column, title in STAGES:
        rows.append((title, [mean(values(p, column), 1000, 1) for p in parts]))
    for column, title in CORES:
        rows.append((title, [on_slow(p, column) for p in parts]))
    rows.append(("Draws", [mean(values(p, "draws"), 1, 0) for p in parts]))
    lines = ["| " + " | ".join([title, *cells]) + " |" for title, cells in rows]
    return [lines[0], "|" + "---|" * (len(parts) + 1), *lines[1:]]


def main():
    args = argparse.ArgumentParser(description="Turn a performance log into a table, a column for each level and settings")
    args.add_argument("log")
    args.add_argument("--activity", default="flying", choices=["flying", "paused", "cutscene", "menu", "other", "any"])
    args.add_argument("--min-seconds", type=float, default=5)
    args = args.parse_args()
    found = [p for p in read(args.log, args.activity) if p.frames]
    labels = names(found)
    kept = [(p, n) for p, n in zip(found, labels) if p.seconds() >= args.min_seconds]
    if not kept:
        sys.exit(f"nothing to show: no {args.min_seconds:g} seconds of {args.activity} in {args.log}")
    print("\n".join(table([p for p, _ in kept], [n for _, n in kept])))
    short = [f"{n} ({p.seconds():.1f} s)" for p, n in zip(found, labels) if p.seconds() < args.min_seconds]
    if short:
        print("\nToo short, left out: " + "; ".join(short))


if __name__ == "__main__":
    main()
