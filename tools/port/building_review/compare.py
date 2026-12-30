import numpy as np

OUTLINE, BRIGHTNESS, PATTERN = .06, .12, .10
CELLS = 16


def shape(picture):
    return picture[..., 3] > .5


def brightness(picture):
    inside = shape(picture)
    return picture[..., :3].mean(-1)[inside].mean() if inside.any() else 0


def blocks(values):
    rows = np.array_split(values, CELLS, 0)
    return np.array([[part.mean() for part in np.array_split(row, CELLS, 1)] for row in rows])


def pattern(today, new):
    both = shape(today) & shape(new)
    if not both.any():
        return np.zeros((CELLS, CELLS))
    a, b = (np.where(both, p[..., :3].mean(-1), 0) for p in (today, new))
    b = b * a.sum() / max(b.sum(), 1e-9)
    return np.abs(blocks(a) - blocks(b))


def notes(today, new):
    out = []
    a, b = shape(today), shape(new)
    off = (a ^ b).sum() / max(a.sum(), 1)
    if off > OUTLINE:
        out.append(f"outline {off:.0%} off")
    change = brightness(new) / max(brightness(today), 1e-6) - 1
    if abs(change) > BRIGHTNESS:
        out.append(f"{abs(change):.0%} {'brighter' if change > 0 else 'darker'}")
    if pattern(today, new).max() > PATTERN:
        out.append("light and dark parts differ")
    return out
