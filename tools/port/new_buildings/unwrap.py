import hashlib

import numpy as np

SPLITS = 3
PADDING = 3


def around(corners):
    middle = corners.reshape(-1, 3)
    middle = (middle.min(0) + middle.max(0)) / 2
    away = corners.mean(1) - middle
    turn = np.arctan2(away[:, 2], away[:, 0]) / (2 * np.pi) % 1
    return np.minimum((turn * SPLITS).astype(int), SPLITS - 1)


def pieces(part):
    if len(part) > 12 and np.ptp(part["uv"][0, :, 0]) < .5:
        return around(part["p"])
    shared = [i > 0 and len({tuple(c) for c in np.round(part["p"][i], 5)} & {tuple(c) for c in np.round(part["p"][i - 1], 5)}) == 2
              and abs(part["n"][i].mean(0) @ part["n"][i - 1].mean(0)) > .99 and (i == 1 or not joined(part, i - 1)) for i in range(len(part))]
    return np.cumsum(~np.array(shared)) - 1


def joined(part, i):
    return i > 0 and i % 2 == 1


def charts(scene):
    faces, numbers, start = np.concatenate(scene.t), [], 0
    for part in scene.t:
        own = pieces(part)
        numbers.append(np.unique(own, return_inverse=True)[1].reshape(-1) + start)
        start = numbers[-1].max() + 1
    return faces, np.concatenate(numbers)


def stretch(places, uv):
    edges = np.stack([places[:, 1] - places[:, 0], places[:, 2] - places[:, 0]], 1)
    steps = np.stack([uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]], 1)
    good = np.abs(np.linalg.det(steps)) > 1e-9
    slopes = np.linalg.solve(steps[good], edges[good])
    weight = np.linalg.norm(np.cross(edges[good][:, 0], edges[good][:, 1]), axis=1)
    return (np.linalg.norm(slopes, axis=2) * weight[:, None]).sum(0) / weight.sum()


def flattened(faces, numbers):
    flat = np.zeros((len(faces), 3, 2))
    order = np.argsort(numbers, kind="stable")
    for rows in np.split(order, np.flatnonzero(np.diff(numbers[order])) + 1):
        uv = faces["uv"][rows]
        uv = uv - np.floor(uv.min((0, 1)))
        uv = (uv - uv.min((0, 1))) * stretch(faces["p"][rows], uv)
        if np.ptp(uv[..., 1]) > np.ptp(uv[..., 0]):
            uv = uv[..., ::-1]
        flat[rows] = uv
    return flat


def shelves(sizes, count, side):
    out, sheet, left, top, tall = np.zeros((len(sizes), 3), int), 0, 0, 0, 0
    for i in np.lexsort((-sizes[:, 0], -sizes[:, 1])):
        wide, high = sizes[i]
        if left + wide > side:
            left, top, tall = 0, top + tall, 0
        if top + high > side:
            sheet, left, top, tall = sheet + 1, 0, 0, 0
        if sheet >= count or wide > side or high > side:
            return None
        out[i], left, tall = (sheet, left, top), left + wide, max(tall, high)
    return out


def packed(faces, numbers, count, side):
    flat = flattened(faces, numbers)
    sizes = np.zeros((numbers.max() + 1, 2))
    np.maximum.at(sizes, np.repeat(numbers, 3), flat.reshape(-1, 2))
    low, high, best = 5., 400., None
    for _ in range(14):
        fine = (low + high) / 2
        places = shelves(np.ceil(sizes * fine).astype(int) + 2 * PADDING, count, side)
        if places is None:
            high = fine
        else:
            low, best = fine, (fine, places)
    fine, places = best
    spots = (flat * fine + places[numbers][:, None, 1:] + PADDING) / side
    return spots, places[numbers, 0]


def mark(scene):
    print_of = hashlib.sha256()
    for part in scene.t:
        print_of.update(np.round(part["p"], 4).tobytes() + np.round(part["uv"], 4).tobytes())
    for picture in scene.tex:
        print_of.update(picture.tobytes())
    return print_of.hexdigest()
