import argparse
import functools
import importlib
import io
import json
import multiprocessing
from pathlib import Path

from PIL import Image, ImageDraw

import compare
import level_view
import originals
import page
import pictures

HERE = Path(__file__).resolve().parent
ASSETS = Path("/mnt/c/Users/jeffk/projects/rogue_squadron64/assets")
CARD, SMALL = (560, 480), (320, 320)
work = {}


def designed(data):
    try:
        own = importlib.import_module(data["designs"])
    except ModuleNotFoundError as missing:
        if missing.name != data["designs"]:
            raise
        return {}
    others = {name: importlib.import_module(source) for name, source in data.get("borrowed", {}).items()}
    return {**{name: own for name in own.BUILDINGS}, **others}


def start(data, assets):
    work["data"] = data
    work["level"] = originals.Level(assets, data["code"])
    work["designs"] = designed(data)


def resize(built, original):
    today = pictures.Scene()
    pictures.add_original(today, original)
    here, there = (high[0] - low[0] for low, high in map(pictures.bounds, (today, built)))
    for faces in built.t:
        faces["p"] *= here / there


def model(name, new, scene=None):
    original = work["level"].building(name)
    if not new or name not in work["designs"]:
        scene = scene or pictures.Scene()
        pictures.add_original(scene, original)
        return scene
    built = pictures.Scene()
    if scene:
        built.mats, built.tex = scene.mats, scene.tex
    source = work["designs"][name]
    source.BUILDINGS[name](built, source.mats(built))
    if name in work["data"].get("borrowed", {}):
        resize(built, original)
    done = pictures.shaded_like(built, original)
    if scene:
        scene.mats, scene.t = done.mats, done.t
        return scene
    return done


@functools.lru_cache(maxsize=4)
def kept(name, new):
    return model(name, new)


def shot(job):
    name, which, side, size, rays = job
    old = kept(name, False)
    scene = kept(name, True) if which == "new" else old
    return job, pictures.side(scene, pictures.bounds(old), side, size, rays), sum(map(len, scene.t))


def view_shot(job):
    which, view, width, rays, threads = job
    make = lambda part, name: model(name, which == "new", part)
    return job, level_view.picture(work["level"], work["data"], view, make, width, rays, threads)


def sheet(name, found, versions):
    sides = list(pictures.SIDES)
    w, h = SMALL
    textures = sorted({p for _, p in work["level"].building(name) if p})
    out = Image.new("RGB", (w * len(sides), h * len(versions) + (300 if textures else 0)), (20, 20, 20))
    draw = ImageDraw.Draw(out)
    flags = {}
    for i, side in enumerate(sides):
        shown = [found[name, which, side] for which in versions]
        for row, picture in enumerate(shown):
            out.paste(pictures.on_grey(picture), (i * w, row * h))
            draw.text((i * w + 6, row * h + 4), f"{side} {versions[row]}", (170, 30, 0))
        if len(shown) == 2 and side != "bottom":
            flags[side] = compare.notes(*shown)
            for line, note in enumerate(flags[side]):
                draw.text((i * w + 6, h + 18 + 12 * line), note, (170, 30, 0))
    each = w * len(sides) // max(len(textures), 7)
    for i, path in enumerate(textures):
        picture = Image.open(path).convert("RGB")
        k = min((each - 8) / picture.width, 270 / picture.height)
        out.paste(picture.resize((int(picture.width * k), int(picture.height * k)), Image.NEAREST), (i * each, h * len(versions) + 24))
        draw.text((i * each + 4, h * len(versions) + 6), f"{path.stem} {picture.size}", (255, 200, 0))
    return out, {side: notes for side, notes in flags.items() if notes}


def both_rows(name, folder):
    w, h = SMALL
    rows = [[Image.open(folder / f"{name}_{side}_{which}.png") for side in list(pictures.SIDES)[:6]] for which, _ in page.WHICH]
    out = Image.new("RGB", (w * 6, h * 2))
    for j, row in enumerate(rows):
        for i, picture in enumerate(row):
            out.paste(picture, (i * w, j * h))
    return out


def jpeg(image, width=None):
    if width and image.width > width:
        image = image.resize((width, image.height * width // image.width), Image.LANCZOS)
    out = io.BytesIO()
    image.convert("RGB").save(out, "JPEG", quality=86, subsampling=0)
    return out.getvalue()


def main():
    ask = argparse.ArgumentParser(description="Compare a level's new buildings with the originals and make the approval page.")
    ask.add_argument("level", help="a file name in levels/, such as kile_ii")
    ask.add_argument("step", choices=("originals", "sheets", "views", "page"))
    ask.add_argument("names", nargs="*", help="only these buildings or views")
    ask.add_argument("--assets", type=Path, default=ASSETS, help="the assets folder of the decompilation")
    ask.add_argument("--rays", type=int)
    ask.add_argument("--width", type=int, default=1280)
    ask.add_argument("--jobs", type=int, default=2)
    ask.add_argument("--new-only", action="store_true", help="views: keep the pictures of today and redraw only the new ones")
    args = ask.parse_intermixed_args()
    data = json.loads((HERE / "levels" / f"{args.level}.json").read_text(encoding="utf-8"))
    folder = pictures.OUT / args.level
    folder.mkdir(parents=True, exist_ok=True)
    pictures.tracer()
    start(data, args.assets)
    names = [b["name"] for b in data["buildings"] if not args.names or b["name"] in args.names]
    facts_file = folder / "facts.json"
    facts = json.loads(facts_file.read_text()) if facts_file.exists() else {}
    if args.step in ("originals", "sheets"):
        versions = ["today"] if args.step == "originals" else ["today", "new"]
        jobs = [(n, which, side, SMALL, args.rays or 16) for n in names for which in versions for side in pictures.SIDES]
        if len(versions) == 2:
            for source in set(work["designs"].values()):
                source.mats(pictures.Scene())
            jobs += [(n, which, "angle", CARD, args.rays or 40) for n in names for which in versions]
        stands = [p.name for p in originals.placed(work["level"].data())]
        with multiprocessing.Pool(args.jobs, start, (data, args.assets)) as pool:
            found = {}
            for (name, which, side, size, _), picture, count in pool.imap_unordered(shot, jobs):
                facts.setdefault(name, {})[which] = count
                facts[name]["placed"] = stands.count(name)
                label = "card" if size == CARD else side
                pictures.on_grey(picture).save(folder / f"{name}_{label}_{which}.png")
                if size == SMALL:
                    found[name, which, side] = picture
        for name in names:
            image, flags = sheet(name, found, versions)
            image.save(folder / f"check_{name}.png")
            print(name, facts[name], flags or "", flush=True)
        facts_file.write_text(json.dumps(facts, indent=1))
    elif args.step == "views":
        jobs = [(which, v, args.width, args.rays or 48, args.jobs) for v in data["views"] if not args.names or v["name"] in args.names
                for which, _ in page.WHICH if which == "new" or not args.new_only]
        for (which, view, *_), picture in map(view_shot, jobs):
            picture.save(folder / f"view_{view['name']}_{which}.png")
            print(view["name"], which, flush=True)
    else:
        def picture(kind, name, which):
            if kind == "sides":
                return jpeg(both_rows(name, folder))
            return jpeg(Image.open(folder / (f"view_{name}_{which}.png" if kind == "view" else f"{name}_card_{which}.png")))
        out = folder / f"{args.level}_review{'' if data['round'] == 1 else '_' + str(data['round'])}.html"
        out.write_text(page.build(data, facts, picture, args.names), encoding="utf-8")
        print(out, out.stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
