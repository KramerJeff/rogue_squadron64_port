import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "port"))
from compare_png import read_png

SIZE = (1240, 1080)
CENTRE = (440, 540)
BEZEL = (366, 390)
BRIGHT = 128
FAINTEST = 0.1
STRONGEST = 0.8
UNEVEN = 0.02
STEP = 2
LOGO = (44, 396, 1196, 684)
DARK = 8
MIX = 0.03


def load(path):
    width, height, pixels = read_png(path)
    if (width, height) != SIZE:
        raise SystemExit(f"{path}: {width}x{height}, not {SIZE[0]}x{SIZE[1]}")
    return pixels


def in_logo(x, y):
    return LOGO[0] <= x < LOGO[2] and LOGO[1] <= y < LOGO[3]


def logo_share(mission, half, menu):
    part = whole = 0
    for y in range(LOGO[1], LOGO[3], STEP):
        for x in range(LOGO[0], LOGO[2], STEP):
            red = (y * SIZE[0] + x) * 4
            if menu[red] >= BRIGHT and max(mission[red:red + 3]) < DARK:
                part += half[red]
                whole += menu[red]
    if whole == 0:
        raise SystemExit("the menu picture has no logo")
    return part / whole


def bezel_shares(mission, half):
    sums = {name: [0, 0] for name in ("left", "right", "top", "bottom")}
    for y in range(CENTRE[1] - BEZEL[1], CENTRE[1] + BEZEL[1], STEP):
        for x in range(CENTRE[0] - BEZEL[1], CENTRE[0] + BEZEL[1], STEP):
            if in_logo(x, y):
                continue
            dx, dy = x - CENTRE[0], y - CENTRE[1]
            if not BEZEL[0] ** 2 <= dx * dx + dy * dy <= BEZEL[1] ** 2:
                continue
            red = (y * SIZE[0] + x) * 4
            if mission[red] < BRIGHT:
                continue
            for name in ("right" if dx > 0 else "left", "bottom" if dy > 0 else "top"):
                sums[name][0] += half[red]
                sums[name][1] += mission[red]
    if any(whole == 0 for _, whole in sums.values()):
        raise SystemExit("the mission picture has no radar ring")
    return {name: part / whole for name, (part, whole) in sums.items()}


def main(paths):
    mission, half, after, menu = (load(path) for path in paths)
    shares = bezel_shares(mission, half)
    print("half way the radar ring shows " + ", ".join(f"{share:.3f} {name}" for name, share in shares.items()))
    if not all(FAINTEST <= share <= STRONGEST for share in shares.values()):
        raise SystemExit("half way the bottom is not between the mission picture and the menu picture")
    if max(shares.values()) - min(shares.values()) > UNEVEN:
        raise SystemExit("half way the bottom does not fade evenly")
    logo = logo_share(mission, half, menu)
    ring = sum(shares.values()) / len(shares)
    print(f"half way the logo shows {logo:.3f}")
    if abs(logo + ring - 1) > MIX:
        raise SystemExit("half way the logo does not come in as the mission picture goes")
    if after != menu:
        raise SystemExit("after the swipe the bottom is not the menu picture")


if __name__ == "__main__":
    main(sys.argv[1:])
