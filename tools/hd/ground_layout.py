#!/usr/bin/env python3
"""Write the --layout file of tools/hd_upscale.py for one level's ground, from the level's own ground map.

usage: ground_layout.py <unpacked asset dir with data/level> <level: 0 to 9, a to k> <output.json>
"""
import json
import os
import struct
import sys

HEADER = 0x28
TILE_SIZE = 0x1E
CELL_MASK = 0x1FFF
NO_TEXTURE = 0xFFFF


def ground_sheet(level_dir, level):
    with open(os.path.join(level_dir, f"lv_{level}", "hmp"), "rb") as f:
        hmp = f.read()
    with open(os.path.join(level_dir, f"lv_{level}_TEX"), "rb") as f:
        table = f.read()
    tiles, _, width, height = struct.unpack_from(">2I2H", hmp, 0x1C)
    cells = struct.unpack_from(f">{width * height}H", hmp, HEADER)

    def name(cell):
        slot = struct.unpack_from(">H", hmp, tiles + (cell & CELL_MASK) * TILE_SIZE)[0]
        texture = struct.unpack_from(">H", table, slot * 4)[0]
        return None if texture == NO_TEXTURE else f"data/level/tex/{texture:04d}.png"

    rows = [[name(c) for c in cells[r * width:(r + 1) * width]] for r in range(height)]
    return {"overlap": 1, "wrap_x": False, "grid": rows[::-1]}


def write_layout(sheets, path):
    out = []
    for sheet in sheets:
        head = ", ".join(f'"{k}": {json.dumps(v)}' for k, v in sheet.items() if k != "grid")
        grid = ",\n".join(json.dumps(row, separators=(",", ":")) for row in sheet["grid"])
        out.append("{" + head + ', "grid": [\n' + grid + "\n]}")
    with open(path, "w", newline="\n") as f:
        f.write('{"sheets": [\n' + ",\n".join(out) + "\n]}\n")


def main(argv):
    if len(argv) != 4:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    sheet = ground_sheet(os.path.join(argv[1], "data", "level"), argv[2])
    write_layout([sheet], argv[3])
    print(f"{len(sheet['grid'])} rows, {len({n for row in sheet['grid'] for n in row if n})} textures")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
