import base64
import binascii
import json
import math
import threading

UNIT = 256
PICTURE = "data:image/png;base64,"


def built(place, source):
    x, y, z = place
    if "/new_buildings/" in source:
        return -x / UNIT, -y / UNIT, z / UNIT
    return x / UNIT, z / UNIT, -y / UNIT


def checked(point):
    place = [float(x) for x in point["place"]]
    size = float(point["size"])
    if not isinstance(point["part"], str) or len(place) != 3 or not all(map(math.isfinite, [*place, size])):
        raise ValueError("not a marked place")
    return {"part": point["part"][:16], "place": place, "size": size}


def sections(points, source):
    found = {}
    for p in points:
        found.setdefault(p["part"], []).append(built(p["place"], source))
    out = []
    for part, places in found.items():
        axes = list(zip(*places))
        out.append({"part": part, "points": len(places), "middle": [round(sum(a) / len(a), 3) + 0.0 for a in axes],
                    "low": [round(min(a), 3) + 0.0 for a in axes], "high": [round(max(a), 3) + 0.0 for a in axes]})
    return sorted(out, key=lambda s: -s["points"])


class Marks:
    def __init__(self, folder):
        self.folder = folder
        self.file = folder / "marks.json"
        self.lock = threading.Lock()
        self.kept = json.loads(self.file.read_text()) if self.file.exists() else {"next": 1, "marks": []}

    def save(self):
        self.folder.mkdir(parents=True, exist_ok=True)
        fresh = self.file.with_suffix(".new")
        fresh.write_text(json.dumps(self.kept, indent=1))
        fresh.replace(self.file)

    def all(self):
        return self.kept["marks"]

    def add(self, asked, source):
        try:
            points = [checked(p) for p in asked["points"]]
            picture = asked["picture"]
            if not points or not isinstance(asked["note"], str) or not picture.startswith(PICTURE):
                raise ValueError("a mark needs a place, a note and a picture")
            pixels = base64.b64decode(picture[len(PICTURE):], validate=True)
            mark = {"model": asked["model"], "source": source, "detail": asked["detail"], "note": asked["note"],
                    "look": asked["look"], **{k: asked[k] for k in ("level", "settings") if k in asked}}
        except (KeyError, TypeError, AttributeError, binascii.Error) as e:
            raise ValueError("not a mark") from e
        with self.lock:
            number = self.kept["next"]
            mark = {"id": number, **mark, "picture": f"pictures/{number}.png", "sections": sections(points, source), "points": points}
            (self.folder / "pictures").mkdir(parents=True, exist_ok=True)
            (self.folder / mark["picture"]).write_bytes(pixels)
            self.kept["next"] = number + 1
            self.kept["marks"].append(mark)
            self.save()
        return mark

    def note(self, number, text):
        with self.lock:
            for mark in self.kept["marks"]:
                if mark["id"] == number:
                    mark["note"] = str(text)
                    self.save()
                    return True
        return False

    def remove(self, number):
        with self.lock:
            left = [m for m in self.kept["marks"] if m["id"] != number]
            found = len(left) != len(self.kept["marks"])
            if found:
                self.kept["marks"] = left
                self.save()
        return found
