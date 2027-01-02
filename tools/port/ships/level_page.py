import json
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import compare_page

MODELS = {"landspeeder": ("Landspeeder", "0", "v_spd_hi", 1024), "dewback": ("Dewback and rider", "0", "v_dew_hi", 1024), "blockade_runner": ("Blockade Runner", "a", "r_blk_hi", 2048)}
ON_GROUND = ("landspeeder", "dewback")
FACES_BACK = ("dewback",)
FIT_HEIGHT = ("dewback",)
BOXES = {"landspeeder": ((-0.80078125, -1.3984375, 0.078125), (0.80078125, 1.0, 0.62109375)), "dewback": ((-0.33203125, -1.16796875, 0.0), (0.33203125, 1.05078125, 1.00390625)),
         "blockade_runner": ((-6.3984375, -43.98046875, -4.80078125), (6.3984375, 4.80078125, 4.80078125))}
CAR, PETERSEN, TOY = "https://mycarquest.com/wp-content/uploads/2014/02/IMG_", "https://www.fanthatracks.com/wp-content/uploads/2019/09/PAM_X-34_", "https://rebelscum.com/hasbro-star-wars/X-34-Landspeeder-The-Black-Series-Hasbro/X-34-Landspeeder-The-Black-Series-Hasbro-"
HOT, ILM, PLANTE = "https://www.sideshow.com/storage/product-images/", "https://modelermagic.com/wp-content/uploads/2009/02/kg_tantive-iv_blockade_runner-0", "https://modelermagic.com/wp-content/uploads/2014/04/IMG_"


def shots(root, end, page, site, **views):
    return [(root + name.lstrip("_") + end, says, page, site) for name, says in views.items()]


PHOTOS = {
    "landspeeder": [("https://lumiere-a.akamaihd.net/v1/images/E4D_IA_1136_6b8704fa.jpeg", "Film still, side", "https://www.starwars.com/databank/x-34-landspeeder", "starwars.com")]
    + shots(CAR, ".jpg", "https://mycarquest.com/2014/02/hot-rods-in-space.html", "mycarquest.com", _0631="Film prop, front", _0634="Film prop, right side and hood", _0607="Film prop, right side", _0636="Film prop, rear right", _0637="Film prop, back", _0640="Film prop, front right")
    + shots(PETERSEN, ".jpg", "https://www.fanthatracks.com/?p=60283", "fanthatracks.com", _1="Film prop, right side", _2="Film prop, front right", _3="Film prop, open left engine", _4="Film prop, cockpit")
    + shots(TOY, ".jpg", "https://rebelscum.com/X-34-Landspeeder-The-Black-Series-Hasbro.asp", "rebelscum.com", _019="Hasbro toy, top (shape only)", _004="Hasbro toy, back (shape only)", _003="Hasbro toy, side (shape only)"),
    "dewback": [("https://lumiere-a.akamaihd.net/v1/images/databank_dewback_01_169_bc886996.jpeg?region=0%2C0%2C1560%2C878", "Film still, side", "https://www.starwars.com/databank/dewback", "starwars.com")]
    + shots(HOT, ".jpg", "https://www.sideshow.com/collectibles/star-wars-sandtrooper-sergeant-and-dewback-hot-toys-912535", "sideshow.com",
            **{"912535/sandtrooper-sergeant-and-dewback_star-wars_gallery_64dfa0ee8821f": "Hot Toys model, front", "912535/sandtrooper-sergeant-and-dewback_star-wars_gallery_64dfa0f4b27c6": "Hot Toys model, front right",
               "912678/dewback_star-wars_gallery_64dfa13982585": "Hot Toys model, left", "912678/dewback_star-wars_gallery_64dfa138ebca7": "Hot Toys model, rear left"})
    + shots("https://www.theforce.net/swtc/Pix/auction/CIMG", ".JPG", "https://www.theforce.net/swtc/exhibit/dewback.html", "theforce.net", _0036="1976 film prop, right eye", _0043="1976 film prop, right side", _0054="1976 film prop, left side")
    + shots("https://www.toyark.com/wp-content/uploads/2018/05/Black-Series-Dewback-", ".jpg", "https://www.toyark.com/2018/05/23/star-wars-black-series-dewback-with-sandtrooper-photo-review-300273", "toyark.com", _006="Hasbro toy, head (shape only)"),
    "blockade_runner": shots(PLANTE, ".jpg", "https://modelermagic.com/studio-anh-blockade-runner-photographed-by-michael-plante/", "modelermagic.com", _1625="ILM film model, side", _1573="ILM film model, side")
    + shots(ILM, ".jpg", "https://modelermagic.com/blockade-runner-tantive-iv-studio-model/", "modelermagic.com", _05="ILM film model, rear left", _02="ILM film model, engines", _10="ILM film model, head", _23="ILM film model, neck", _33="ILM film model, top turret",
            _17="ILM film model, middle", _37="ILM film model, top", _52="ILM film model, engine block", _56="ILM film model, engine tops"),
}


def bounds(things):
    import numpy as np
    import skin
    return tuple(f([skin.box_of(t)[k] for t in things], axis=0) for k, f in enumerate((np.min, np.max)))


def placed(new, box, on_ground, faces_back=False, by_height=False):
    from mathutils import Matrix
    if faces_back:
        for thing in new:
            thing.data.transform(Matrix.Diagonal((-1, -1, 1, 1)))
    (low, high), (start, end) = box, bounds(new)
    along = 2 if by_height else 1
    size = float((high[along] - low[along]) / (end[along] - start[along]))
    move = Matrix.Translation((0, float((low[1] + high[1] - (start[1] + end[1]) * size) / 2), float(low[2] - start[2] * size) if on_ground else 0)) @ Matrix.Scale(size, 4)
    for thing in new:
        thing.data.transform(move)
    return size


def in_place(name, new):
    return placed(new, BOXES[name], name in ON_GROUND, name in FACES_BACK, name in FIT_HEIGHT)


def made(name):
    import importlib
    things = importlib.import_module(name).assemble(compare_page.ROOT / "build/ships/paint" / name, MODELS[name][3])
    in_place(name, list(things.values()))
    return things


def export(assets, names, sides=("today", "new")):
    import compare_export
    import studio
    import today
    for name in names:
        _, level, original, _ = MODELS[name]
        studio.clear()
        old = today.load_level(assets, level, original)
        compare_export.save(name, "today", old, Path(assets))
        if "new" not in sides:
            continue
        compare_export.save(name, "new", list(made(name).values()), compare_page.ROOT)


def saved_side(name, saved):
    out = compare_page.OUT / f"{name}_full_model"
    info = json.loads((saved / f"models/{name}_new_model.json").read_text())
    for material in info["materials"]:
        material["pictures"] = {kind: (saved / "paint" / name / Path(path).name).relative_to(compare_page.ROOT).as_posix() for kind, path in material["pictures"].items()}
    out.with_suffix(".json").write_text(json.dumps(info))
    out.with_suffix(".bin").write_bytes((saved / f"models/{name}_new_model.bin").read_bytes())


def page(saved=None):
    versions = [("today", "Original", True), ("new", "New", False)]
    if saved:
        versions = [versions[0], ("full", "New, saved version", False), ("new", "New, fewer triangles", False)]
    for name in MODELS:
        if saved:
            saved_side(name, saved)
        compare_page.pack(name, compare_page.OUT, [key for key, _, _ in versions])
    return compare_page.write_page(compare_page.OUT, compare_page.OUT / "speeder_dewback_runner.html", "Landspeeder, dewback and Blockade Runner", versions, ships={k: v[0] for k, v in MODELS.items()}, brightness=dict.fromkeys(MODELS, 85), photos=PHOTOS)


if __name__ == "__main__":
    if "--" in sys.argv:
        given = sys.argv[sys.argv.index("--") + 1:]
        names = [name for name in given[1:] if name in MODELS]
        export(Path(given[0]).resolve(), names or MODELS, ("today",) if "today" in given else ("today", "new"))
    else:
        made = page(Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None)
        print(made, f"{made.stat().st_size / 1e6:.1f} MB")
