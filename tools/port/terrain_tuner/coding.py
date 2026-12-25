import base64
import zlib

import numpy as np


def pack(planes):
    data = b"".join(np.ascontiguousarray(plane).tobytes() for plane in planes)
    squeeze = zlib.compressobj(9, zlib.DEFLATED, 31)
    return base64.b64encode(squeeze.compress(data) + squeeze.flush()).decode()


def steps(plane):
    return np.diff(plane, axis=1, prepend=plane[:, :1] * 0)


def bytes_of(picture):
    return [steps(picture[:, :, k].astype(np.uint8)) for k in range(picture.shape[2])]


def depth_planes(depth):
    twice = steps(steps(depth.astype(np.int64))) & 0xFFFFFF
    return [(twice >> shift & 255).astype(np.uint8) for shift in (0, 8, 16)]


def map_planes(shape):
    whole = np.clip(np.round(shape * 1024), -32767, 32767).astype(np.int64)
    planes = []
    for k in range(3):
        change = steps(whole[:, :, k]) & 0xFFFF
        planes += [(change & 255).astype(np.uint8), (change >> 8).astype(np.uint8)]
    return planes
