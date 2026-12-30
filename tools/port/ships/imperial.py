import json
import math
from pathlib import Path

from mathutils import Matrix, Vector

import kit
from kit import Shape, moved, turned

SKIN = ((-6.0, 6.0), (-6.0, 6.0))


def heading(turn, tilt=0.0, spot=(0, 0, 0)):
    return moved(*spot) @ turned(turn - 90, "Z") @ turned(tilt, "X")


def out_from(turn, reach, high):
    t = math.radians(turn)
    return math.cos(t) * reach, math.sin(t) * reach, high


def lengths(profile):
    total = [0.0]
    for (a, b), (c, d) in zip(profile, profile[1:]):
        total.append(total[-1] + math.hypot(c - a, d - b))
    return total


def around(profile, sides, material, smooth=True):
    sides, total = kit.round_with(sides), lengths(profile)
    corners = [out_from(360 * i / sides, r, z) for r, z in profile for i in range(sides)]
    faces, uv = [], []
    for k in range(len(profile) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            faces.append((k * sides + i, k * sides + j, (k + 1) * sides + j, (k + 1) * sides + i))
            low, high = total[k] / total[-1], total[k + 1] / total[-1]
            uv.append(((i / sides, low), ((i + 1) / sides, low), ((i + 1) / sides, high), (i / sides, high)))
    return Shape().add(corners, faces, material, smooth, uv)


def wrapped(shape, material="skin", sheet=SKIN, shift=(0.0, 0.0)):
    (u0, u1), (v0, v1) = sheet
    for i, (face, name, smooth, uv) in enumerate(shape.faces):
        if name != material or uv is not None:
            continue
        points = [shape.corners[v] for v in face]
        normal = sum(((a - points[0]).cross(b - points[0]) for a, b in zip(points[1:], points[2:])), Vector())
        axis = max(range(3), key=lambda k: abs(normal[k]))
        u, v = ((1, 2), (0, 2), (0, 1))[axis]
        shape.faces[i] = (face, name, smooth, tuple(
            (min(max((c[u] + shift[0] - u0) / (u1 - u0), 0), 1), min(max((c[v] + shift[1] - v0) / (v1 - v0), 0), 1)) for c in points))
    return shape


def turned_part(profile, sides, material="skin", smooth=True):
    return kit.lathe([(along, radius) for along, radius in profile], sides, material, smooth=smooth)


def between(a, b, up=(0, 0, 1)):
    a, b = Vector(a), Vector(b)
    way = (b - a).normalized()
    side = way.cross(Vector(up)).normalized()
    top = side.cross(way)
    return Matrix([[side[i], way[i], top[i], a[i]] for i in range(3)] + [[0, 0, 0, 1]])


def assembled(shapes, paint):
    things = {}
    for name, shape in shapes.items():
        things[name] = kit.build(name, shape, paint)
        print(name, "triangles", shape.triangles())
    return things


def flipped(shape):
    shape.faces = [(f[::-1], m, s, uv[::-1] if uv else None) for f, m, s, uv in shape.faces]
    return shape


def frame(origin, up, front=(0, 1, 0), side=1):
    z = Vector(up).normalized()
    y = Vector(front)
    y = (y - z * y.dot(z)).normalized()
    x = y.cross(z) * side
    return Matrix([[x[i], y[i], z[i], origin[i]] for i in range(3)] + [[0, 0, 0, 1]])


def poses(walker):
    rows = json.loads(Path(__file__).with_name("walker_pose.json").read_text())[walker]
    return [Matrix([*row, (0, 0, 0, 1)]) for row in rows]


def stand(things, nodes, walker):
    whole = poses(walker)
    for name, thing in things.items():
        thing.matrix_world = whole[nodes[name]]
    return things


def on_face(spot, normal, along=(0, 0, 1)):
    out = Vector(normal).normalized()
    up = Vector(along)
    up = (up - out * up.dot(out)).normalized()
    side = out.cross(up)
    return Matrix([[side[i], out[i], up[i], spot[i]] for i in range(3)] + [[0, 0, 0, 1]])


def drum(profile, sides, material="skin", smooth=True):
    return kit.lathe(profile, sides, material, smooth=smooth)


def sided(shape, rules, plain="skin"):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material != "hull":
            continue
        points = [shape.corners[v] for v in face]
        normal = sum(((a - points[0]).cross(b - points[0]) for a, b in zip(points[1:], points[2:])), Vector()).normalized()
        shape.faces[i] = (face, next((name for name, test in rules if test(normal, points)), plain), smooth, uv)
    return shape
