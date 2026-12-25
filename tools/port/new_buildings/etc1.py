import numpy as np

TABLES = np.array([[2, 8], [5, 17], [9, 29], [13, 42], [18, 60], [24, 80], [33, 106], [47, 183]])
MODIFIERS = np.stack([TABLES[:, 0], TABLES[:, 1], -TABLES[:, 0], -TABLES[:, 1]], -1)


def fit_half(pixels, base):
    tries = np.clip(base[:, None, None, None, :] + MODIFIERS[None, :, None, :, None], 0, 255)
    error = ((tries - pixels[:, None, :, None, :]) ** 2).sum(-1)
    pick = error.argmin(-1)
    total = np.take_along_axis(error, pick[..., None], -1)[..., 0].sum(-1)
    table = total.argmin(-1)
    rows = np.arange(len(pixels))
    return total[rows, table], table, pick[rows, table]


def expand(colour, bits):
    return colour << 3 | colour >> 2 if bits == 5 else colour << 4 | colour


def encode_blocks(blocks):
    n = len(blocks)
    best = np.full(n, np.iinfo(np.int64).max)
    words = np.zeros((n, 2), np.uint64)
    ys, xs = np.mgrid[0:4, 0:4]
    flat = blocks.reshape(n, 16, 3).astype(np.int64)
    order = (xs * 4 + ys).reshape(-1)
    for flip in (0, 1):
        first = ((ys if flip else xs) < 2).reshape(-1)
        halves = [np.flatnonzero(first), np.flatnonzero(~first)]
        means = [flat[:, h].mean(1) for h in halves]
        for differential in (0, 1):
            top = 31 if differential else 15
            coded = [np.clip(np.rint(m * top / 255), 0, top).astype(np.int64) for m in means]
            if differential:
                coded[1] = coded[0] + np.clip(coded[1] - coded[0], -4, 3)
            fits = [fit_half(flat[:, h], expand(c, 5 if differential else 4)) for h, c in zip(halves, coded)]
            error = fits[0][0] + fits[1][0]
            high = np.zeros(n, np.int64)
            for i, shift in enumerate((24, 16, 8)):
                a, b = coded[0][:, i], coded[1][:, i]
                high |= (a << 3 | (b - a) & 7 if differential else a << 4 | b) << shift
            high |= fits[0][1] << 5 | fits[1][1] << 2 | differential << 1 | flip
            low = np.zeros(n, np.int64)
            for h, (_, _, pick) in zip(halves, fits):
                for j, pixel in enumerate(h):
                    low |= (pick[:, j] >> 1) << (16 + order[pixel]) | (pick[:, j] & 1) << order[pixel]
            better = error < best
            best = np.where(better, error, best)
            words[better, 0] = high[better]
            words[better, 1] = low[better]
    return words.astype(">u4").tobytes()


def encode(picture):
    h, w = picture.shape[:2]
    padded = np.pad(picture, ((0, -h % 4), (0, -w % 4), (0, 0)), "edge")
    h, w = padded.shape[:2]
    blocks = padded.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 4, 4, 3)
    return encode_blocks(blocks)
