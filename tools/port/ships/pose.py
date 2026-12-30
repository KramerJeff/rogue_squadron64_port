import struct

import numpy as np

IDENTITY = np.eye(4)
ALONG, GROW, TURN, SHIFT = 1, 2, 4, 8


def turned(quaternion):
    w, x, y, z = np.array(quaternion, float) / np.linalg.norm(quaternion)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def placed(pivot, scale, quaternion, shift):
    out = np.eye(4)
    out[:3, :3] = turned(quaternion) * np.array(scale)
    out[:3, 3] = np.array(pivot) + shift - out[:3, :3] @ np.array(pivot)
    return out


def read_animation(data):
    at = struct.unpack_from(">2I", data, 0)[1]
    first, _, _, _, count = struct.unpack_from(">3I2H", data, at)
    tracks = []
    for node in range(count):
        size, flags, times, *lists = struct.unpack_from(">7I", data, first + 28 * node)
        track = dict(times=np.array(struct.unpack_from(f">{size}h", data, times), float))
        for name, flag, place, wide, unit in zip(("pivot", "scale", "turn", "shift"), (ALONG, GROW, TURN, SHIFT), lists, (3, 3, 4, 3), (256, 4096, 4096, 256)):
            rows = size if flags & flag else 1
            track[name] = np.array(struct.unpack_from(f">{rows * wide}h", data, place), float).reshape(rows, wide) / unit
        tracks.append(track)
    return tracks


def between(rows, low, share):
    if len(rows) == 1:
        return rows[0]
    a, b = rows[low], rows[min(low + 1, len(rows) - 1)]
    return a * (1 - share) + (b if len(a) < 4 or a @ b >= 0 else -b) * share


def posed(tracks, parents, phase):
    whole = [IDENTITY] * len(parents)
    last = max((t["times"][-1] for t in tracks if len(t["times"])), default=0)
    for node in range(1, len(parents)):
        track = tracks[node - 1]
        times = track["times"]
        time = phase * last
        low = int(np.clip(np.searchsorted(times, time, "right") - 1, 0, max(len(times) - 2, 0)))
        share = 0 if len(times) < 2 else (time - times[low]) / max(times[low + 1] - times[low], 1e-6)
        x, y, z, w = between(track["turn"], low, share)
        local = placed(between(track["pivot"], low, share), between(track["scale"], low, share), (w, x, y, z), between(track["shift"], low, share))
        whole[node] = whole[parents[node]] @ local
    return whole
