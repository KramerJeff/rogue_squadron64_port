import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from check_bottom_exit import SIZE, load

BEZEL = (0xFF, 0x8F, 0x20)
GOLD = (0xE1, 0xAF, 0x00)
COLUMN = 860
LARGE_TEXT = (128, 268, 840, 940)
HINTS = 1000


def colours(image, box):
    left, top, right, bottom = box
    return {tuple(image[(y * SIZE[0] + x) * 4:(y * SIZE[0] + x) * 4 + 3])
            for y in range(top, bottom) for x in range(left, right)}


def main():
    bottom, top, both = (load(path) for path in sys.argv[1:4])
    if both != bottom:
        raise SystemExit("BOTH changes the bottom picture")
    if BEZEL not in colours(bottom, (0, 0, COLUMN, SIZE[1])):
        raise SystemExit("the default bottom picture has no radar")
    if BEZEL in colours(top, (0, 0, SIZE[0], SIZE[1])):
        raise SystemExit("the radar is still on the bottom with TOP")
    if GOLD not in colours(top, LARGE_TEXT):
        raise SystemExit("the large objectives are not where the radar was")
    if colours(top, (COLUMN, 0, SIZE[0], HINTS)) != {(0, 0, 0)}:
        raise SystemExit("the shields, lives or weapon are still on the bottom with TOP")
    print("the bottom follows the HUD settings")


main()
