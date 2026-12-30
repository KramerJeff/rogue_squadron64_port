import sys
from pathlib import Path

import hob_reader


def turned(x, y, z):
    return x, z, -y


def show(values):
    return "(" + ", ".join(f"{v:.2f}" for v in values) + ")"


def facts(assets, ship):
    found = next((Path(assets) / "blob/files/data").glob(f"*/{ship}_HOB"))
    for index, (name, parts, points) in enumerate(hob_reader.read_objects(found.read_bytes())):
        print(f"{ship} object {index} '{name}'")
        for part in parts:
            places = [turned(*c) for c in part.corners]
            size = f"{show(map(min, zip(*places)))} to {show(map(max, zip(*places)))}, {len(part.faces)} faces" if places else "empty"
            print(f"  part {part.node} '{part.name}' parent {part.parent}: {size}; place {show(part.matrix[9:])}")
        for point in points:
            for place in point.places:
                print(f"  point '{point.name}' on part {point.node}: {show(turned(*place[:3]))}, way {show(turned(*place[3:6]))}")


if __name__ == "__main__":
    for ship in sys.argv[2:]:
        facts(sys.argv[1], ship)
