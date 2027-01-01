import base64
import io
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/port/ships"))
import hob_reader

OUT = ROOT / "build/people"
PEOPLE = {
    "trooper": dict(looks=("trooper",), hob="imp_stuff/trooper", run="imp_stuff/trp_anm_run", shoot="imp_stuff/trp_anm_sht", speed=0.4, ground=(0.62, 0.50, 0.36), sky=(0.60, 0.70, 0.80),
                    note="About 200 stormtroopers are placed in 9 levels. They run about and stop to fire, as in the original."),
    "civilian": dict(looks=("traveller", "townsman", "farmer", "woman", "mechanic", "trader"), hob="gnrc_stuff/civilian", run="gnrc_stuff/civ_anm_run", speed=0.4, ground=(0.66, 0.54, 0.39), sky=(0.58, 0.70, 0.84),
                     note="180 civilians run through 8 levels. The first keeps the original's grey hair, tan cape, brown top and dark trousers. The others follow the Mos Eisley extras in A New Hope."),
    "pilot": dict(looks=("dark", "fair", "crop", "woman", "liner"), hob="reb_stuff/r_pilot", run="reb_stuff/r_pilot_anm", speed=0.42, ground=(0.44, 0.45, 0.47), sky=(0.50, 0.58, 0.66),
                  note="37 Rebel pilots run through 5 levels, bareheaded as in the original. The suit follows Luke's in The Empire Strikes Back, and the flight cap is one worn at the Hoth briefing."),
}


def address(picture, kind="PNG", **more):
    held = io.BytesIO()
    picture.save(held, kind, **more)
    return f"data:image/{kind.lower()};base64," + base64.b64encode(held.getvalue()).decode()


def cut(path):
    picture = Image.open(path).convert("RGBA")
    dots = np.array(picture)
    edge = np.concatenate([dots[0], dots[-1], dots[:, 0], dots[:, -1]])
    if (edge[:, 3] > 0).mean() > 0.5:
        kinds, counts = np.unique(edge[:, :3], axis=0, return_counts=True)
        away = np.abs(dots[..., :3].astype(int) - kinds[counts.argmax()]).max(-1)
        dots[away < 12, 3] = 0
    return Image.fromarray(dots)


def original(assets, hob, pictures, which=0):
    _, parts, _ = hob_reader.read_objects((assets / "blob/files/data" / (hob + "_HOB")).read_bytes())[which]
    part = parts[0]
    places, sheet = [], []
    for face in part.faces:
        for corner, uv in zip(face.corners, face.uv):
            x, y, z = part.corners[corner]
            places += [-x, -y, z]
            sheet += uv
    found = sorted((assets / "png/data" / pictures).glob("*.png"))
    return dict(places=places, sheet=sheet, pictures=[address(cut(p)) for p in found])


def packed(path):
    found = np.load(path)
    facts = json.loads(str(found["facts"]))
    text = lambda a: base64.b64encode(a.tobytes()).decode()
    clips = {}
    for clip in ("run", "shoot"):
        if clip + ".places" in found.files:
            places, ways = (found[f"{clip}.{k}"][:, :, [0, 2, 1]] * np.array((1, 1, -1)) for k in ("places", "ways"))
            clips[clip] = dict(frames=len(places), places=text(places.astype("<i2")), ways=text(ways.astype("i1")))
    picture = address(Image.fromarray(found["picture"]), "JPEG", quality=91, subsampling=0)
    return facts | dict(index=text(found["index"].astype("<u2")), sheet=text(np.clip(found["sheet"] * 65535, 0, 65535).astype("<u2")), count=len(found["sheet"]), picture=picture, clips=clips)


def main():
    assets, refs = Path(sys.argv[1]), Path(sys.argv[2])
    people = {}
    for name, facts in PEOPLE.items():
        person = {k: facts[k] for k in ("speed", "ground", "sky", "note")}
        person["looks"] = [packed(OUT / f"{name}.{k}.npz") for k in facts["looks"]]
        person["heavy"] = [packed(OUT / f"heavy/{name}.{k}.npz") for k in facts["looks"] if (OUT / f"heavy/{name}.{k}.npz").exists()]
        person["oldRun"] = original(assets, facts["hob"], facts["run"])
        if "shoot" in facts:
            person["oldShoot"] = original(assets, facts["hob"], facts["shoot"], 1)
        people[name] = person
    shown = []
    for line in json.loads((refs / "refs.json").read_text()):
        picture = Image.open(refs / line["file"]).convert("RGB")
        if "crop" in line:
            w, h = picture.size
            a, b, c, d = line["crop"]
            picture = picture.crop((int(a * w), int(b * h), int(c * w), int(d * h)))
        picture.thumbnail((420, 420))
        shown.append(dict(who=line["who"], text=line["text"], **{"from": line["from"]}, picture=address(picture, "JPEG", quality=82)))
    data = dict(people=people, refs=shown, names=dict(trooper="Stormtrooper", civilian="Civilian", pilot="Rebel pilot", run="Run", shoot="Shoot"))
    page = (Path(__file__).with_name("page.html")).read_text().replace("/*DATA*/", json.dumps(data))
    (OUT / "ground_people.html").write_text(page)
    print(len(page) // 1000, "KB")


if __name__ == "__main__":
    main()
