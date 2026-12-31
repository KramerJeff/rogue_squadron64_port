from paint import draw
from turret_paint import burnt, gun, head, skin, wall

SHEETS = {"front": lambda: wall(11), "back": lambda: wall(12), "flank": lambda: wall(13), "burnt": burnt, "head": head, "skin": skin, "gun": gun}


if __name__ == "__main__":
    draw(SHEETS)
