import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import backdrop_pack
from check_bottom_exit import BRIGHT, LOGO, SIZE, in_logo, load

GREEN = (0, 255, 0, 255)
LEAST_LIT = 0.2


def pack(path, kind):
    data = backdrop_pack.ktx2(768, 192, bytes(GREEN) * (768 * 192))
    backdrop_pack.write(path, 512, {"logo": data if kind == "green" else data[:200]})


def pixels(image):
    for y in range(SIZE[1]):
        for x in range(SIZE[0]):
            at = (y * SIZE[0] + x) * 4
            yield x, y, image[at:at + 3]


def check(menu, cutscene, green, broken, off):
    if any(any(colour) for _, _, colour in pixels(off)):
        raise SystemExit("the menu picture is not black with BOTTOM LOGO off")
    lit = 0
    for x, y, colour in pixels(menu):
        if not in_logo(x, y) and any(colour):
            raise SystemExit(f"the menu picture is not black at {x},{y}, beside the logo")
        lit += max(colour) >= BRIGHT
    share = lit / ((LOGO[2] - LOGO[0]) * (LOGO[3] - LOGO[1]))
    print(f"the ROM logo lights {share:.3f} of its box")
    if share < LEAST_LIT:
        raise SystemExit("the menu picture shows no bright logo")
    if cutscene != menu:
        raise SystemExit("a cutscene inside a mission does not show the menus' logo")
    for x, y, colour in pixels(green):
        if tuple(colour) != (GREEN[:3] if in_logo(x, y) else (0, 0, 0)):
            raise SystemExit(f"the pack's logo is not shown at {x},{y}")
    again = sum(max(colour) >= BRIGHT for _, _, colour in pixels(broken))
    print(f"with a broken pack logo {again} pixels are lit, against {lit}")
    if abs(again - lit) > lit * 0.1:
        raise SystemExit("a broken pack logo does not fall back to the ROM's")


if sys.argv[1] == "pack":
    pack(sys.argv[2], sys.argv[3])
else:
    check(*(load(path) for path in sys.argv[2:]))
