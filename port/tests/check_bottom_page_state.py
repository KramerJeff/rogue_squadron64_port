import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from check_bottom_exit import SIZE, load
from check_bottom_medals import ICONS, LEAST_LIT, RING, check, crosses, lit

FRAMES = 60
GRAPH_FLOOR = (400, 502, 1180, 504)
HINTS_TOP = 1000
HINTS = (0, HINTS_TOP, SIZE[0], SIZE[1])
BACK_HINT = (0, HINTS_TOP, 400, SIZE[1])
NEXT_HINT = (900, HINTS_TOP, SIZE[0], SIZE[1])
HINT_LIT = 0.01


def lines(path, count):
    found = path.read_text().splitlines()[:count]
    if len(found) != count:
        raise SystemExit(f"FAIL {path.name} has {len(found)} lines, not {count}")
    return found


def same(directory, first, second, seconds):
    count = seconds * FRAMES
    pairs = zip(lines(directory / f"{first}.txt", count), lines(directory / f"{second}.txt", count))
    for a, b in pairs:
        if a != b:
            raise SystemExit(f"FAIL {first} and {second} differ:\n{a}\n{b}")
    print(f"ok {first} and {second} have the same {count} frames")


def is_flight(image):
    return lit(image, RING) > 0.9


def is_medals(image):
    return lit(image, RING) == 0 and all(lit(image, icon) > LEAST_LIT for icon in ICONS)


def is_performance(image):
    return lit(image, GRAPH_FLOOR) > 0.5 and lit(image, RING) < 0.9 and not is_medals(image)


def check_flight(directory, picture):
    same(directory, "flight", "medals", 5)
    same(directory, "flight", "off", 5)
    same(directory, "flight", "performance", 5)
    check("the flight run shows page 1", is_flight(picture["flight"]))
    check("the medals run shows page 2", is_medals(picture["medals"]))
    above = HINTS_TOP * SIZE[0] * 4
    check("OFF shows page 1, pixel for pixel, and RB does nothing", picture["off"][:above] == picture["flight"][:above])
    check("with no page names, as there is one page", lit(picture["off"], HINTS) == 0)
    check("two pages name the next one only",
          lit(picture["flight"], NEXT_HINT) > HINT_LIT and lit(picture["flight"], BACK_HINT) == 0)
    check("the performance run shows the performance page",
          is_performance(picture["performance"]) and not is_performance(picture["flight"]))


def check_race(directory, picture):
    same(directory, "race_flight", "race_medals", 3)
    same(directory, "race_flight", "race_performance", 3)
    check("the performance run shows the performance page", is_performance(picture["race_performance"]))
    check("three pages name both sides", all(lit(picture["race_performance"], box) > HINT_LIT for box in (BACK_HINT, NEXT_HINT)))
    check("level 16 shows page 2 with no red cross",
          is_medals(picture["race_medals"]) and not any(crosses(picture["race_medals"])))


def check_pause(directory, picture):
    same(directory, "pause_off", "pause_medals", 4)
    check("RB in the pause menu shows page 2", is_medals(picture["pause_medals"]) and is_flight(picture["pause_off"]))


CHECKS = {"flight": check_flight, "race": check_race, "pause": check_pause}


def main(directory, group):
    CHECKS[group](directory, {path.stem: load(path) for path in directory.glob("*.png")})


if __name__ == "__main__":
    main(pathlib.Path(sys.argv[1]), sys.argv[2])
