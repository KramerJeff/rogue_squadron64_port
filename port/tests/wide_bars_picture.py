import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "port"))
from test_compare_png import write_png

GREY = (90, 90, 90, 255)
COLOURS = {"painted": (255, 0, 255, 255), "tinted": (200, 0, 200, 255), "black": (0, 0, 0, 255), "none": GREY}
WIDTH, HEIGHT, BAR, STRIP = 40, 20, 6, 9

path, kind = sys.argv[1:3]
colour = COLOURS["painted" if kind in ("strip", "boxed", "banded") else "black" if kind == "rows" else kind]
pixels = []
for y in range(HEIGHT):
    for x in range(WIDTH):
        side = x < BAR or x >= WIDTH - BAR
        band = y < BAR or y >= HEIGHT - BAR
        bar = {"rows": y < BAR, "banded": band, "boxed": side or band}.get(kind, side)
        pixels += GREY if not bar or (kind == "strip" and y == STRIP) else colour
write_png(path, WIDTH, HEIGHT, pixels)
