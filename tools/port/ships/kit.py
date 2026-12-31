import math
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


class Shape:
    def __init__(self):
        self.corners, self.faces = [], []

    def add(self, corners, faces, material, smooth=True, uv=None):
        start = len(self.corners)
        self.corners += [Vector(c) for c in corners]
        for i, face in enumerate(faces):
            self.faces.append(([start + v for v in face], material, smooth, uv[i] if uv else None))
        return self

    def join(self, other, matrix=None):
        start = len(self.corners)
        flip = matrix is not None and matrix.to_3x3().determinant() < 0
        self.corners += [matrix @ c for c in other.corners] if matrix is not None else [c.copy() for c in other.corners]
        for face, material, smooth, uv in other.faces:
            face = [start + v for v in face]
            if flip:
                face, uv = face[::-1], uv[::-1] if uv else None
            self.faces.append((face, material, smooth, uv))
        return self

    def triangles(self):
        return sum(len(f[0]) - 2 for f in self.faces)


SIMPLE = False
LEAN = False


def fine(full, lean):
    return lean if LEAN else full


def round_with(sides):
    return max(6, sides // 2) if SIMPLE and sides > 6 else sides


def turned(angle, axis="Y"):
    return Matrix.Rotation(math.radians(angle), 4, axis)


def moved(*place):
    return Matrix.Translation(place)


def scaled(x=1, y=1, z=1):
    return Matrix.Diagonal((x, y, z, 1))


def facing_out(corners, faces):
    middle = sum((Vector(c) for c in corners), Vector()) / len(corners)
    room = 0.0
    for face in faces:
        a, *rest = (Vector(corners[v]) - middle for v in face)
        room += sum(a.dot(b.cross(c)) for b, c in zip(rest, rest[1:]))
    return faces if room >= 0 else [tuple(face[::-1]) for face in faces]


def loft(rings, material, closed=True, caps=(True, True), smooth=True):
    count = len(rings[0])
    corners = [c for ring in rings for c in ring]
    faces = []
    for r in range(len(rings) - 1):
        for i in range(count if closed else count - 1):
            j = (i + 1) % count
            faces.append((r * count + i, r * count + j, (r + 1) * count + j, (r + 1) * count + i))
    if closed and caps[0]:
        faces.append(tuple(range(count))[::-1])
    if closed and caps[1]:
        faces.append(tuple((len(rings) - 1) * count + i for i in range(count)))
    return Shape().add(corners, facing_out(corners, faces) if closed else faces, material, smooth)


def lathe(profile, sides, material, sheet=None, smooth=True, start=0.0, span=360.0, squash=1.0, ends=False):
    sides = round_with(sides)
    whole = span >= 360
    steps = sides if whole else sides + 1
    corners, faces, uv = [], [], []
    for along, radius in profile:
        for i in range(steps):
            angle = math.radians(start + span * i / sides)
            corners.append((math.sin(angle) * radius, along, math.cos(angle) * radius * squash))
    for r in range(len(profile) - 1):
        for i in range(sides):
            j = (i + 1) % steps
            faces.append((r * steps + i, r * steps + j, (r + 1) * steps + j, (r + 1) * steps + i))
            if sheet:
                a, b = i / sides, (i + 1) / sides
                (v0, v1) = sheet
                low, high = ((profile[k][0] - v0) / (v1 - v0) for k in (r, r + 1))
                uv.append(((a, low), (b, low), (b, high), (a, high)))
    if ends:
        faces += [tuple(r * steps for r in range(len(profile))), tuple(r * steps + sides for r in range(len(profile)))[::-1]]
        if sheet:
            heights = [(along - sheet[0]) / (sheet[1] - sheet[0]) for along, _ in profile]
            uv += [tuple((0.0, h) for h in heights), tuple((1.0, h) for h in heights[::-1])]
        places = [dict(zip(face, spots)) for face, spots in zip(faces, uv)]
        faces = facing_out(corners, faces)
        uv = [tuple(place[v] for v in face) for place, face in zip(places, faces)]
    return Shape().add(corners, faces, material, smooth, uv if sheet else None)


def disc(along, radius, sides, material, forward=True):
    sides = round_with(sides)
    corners = [(0, along, 0)] + [(math.sin(math.tau * i / sides) * radius, along, math.cos(math.tau * i / sides) * radius) for i in range(sides)]
    faces = [(0, 1 + (i + 1) % sides, 1 + i) if not forward else (0, 1 + i, 1 + (i + 1) % sides) for i in range(sides)]
    return Shape().add(corners, faces, material, False)


def block(low, high, material, cut=0.0, top=None):
    (x0, y0, z0), (x1, y1, z1) = low, high
    if not cut or SIMPLE or (LEAN and cut <= 0.04):
        corners = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
        if top:
            corners = corners[:4] + [((x0 + x1) / 2 + (c[0] - (x0 + x1) / 2) * top, (y0 + y1) / 2 + (c[1] - (y0 + y1) / 2) * top, z1) for c in corners[4:]]
        return Shape().add(corners, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], material, False)
    corners = [(x, y, z) for x, y, z in ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
                                         (x0, y0, z1 - cut), (x1, y0, z1 - cut), (x1, y1, z1 - cut), (x0, y1, z1 - cut),
                                         (x0 + cut, y0 + cut, z1), (x1 - cut, y0 + cut, z1), (x1 - cut, y1 - cut, z1), (x0 + cut, y1 - cut, z1))]
    faces = [(8, 9, 10, 11)] + [(a + s, (a + 1) % 4 + s, (a + 1) % 4 + s + 4, a + s + 4) for s in (0, 4) for a in range(4)]
    return Shape().add(corners, faces, material, False)


def bar(a, b, wide, material, sides=4, end=None, turn=45.0, smooth=False):
    a, b = Vector(a), Vector(b)
    way = (b - a).normalized()
    side = way.cross(Vector((0, 0, 1)) if abs(way.z) < 0.95 else Vector((0, 1, 0))).normalized()
    up = side.cross(way)
    rings = []
    for place, reach in ((a, wide / 2), (b, (end if end is not None else wide) / 2)):
        reach *= math.sqrt(2) if sides == 4 else 1
        rings.append([place + (side * math.cos(t) + up * math.sin(t)) * reach for t in (math.radians(turn) + math.tau * i / sides for i in range(sides))])
    return loft(rings, material, smooth=smooth)


def ball(centre, reach, material, across=12, down=8, top=0.0, bottom=180.0):
    rows = []
    for r in range(down + 1):
        t = math.radians(top + (bottom - top) * r / down)
        rows.append([(centre[0] + math.sin(t) * math.cos(math.tau * i / across) * reach[0],
                      centre[1] + math.sin(t) * math.sin(math.tau * i / across) * reach[1],
                      centre[2] + math.cos(t) * reach[2]) for i in range(across)])
    return loft(rows[::-1], material, caps=(False, False))


def rounded(before, corner, after, reach):
    corner = Vector(corner)
    a, b = Vector(before) - corner, Vector(after) - corner
    first = corner + a.normalized() * min(reach, a.length * 0.4)
    last = corner + b.normalized() * min(reach, b.length * 0.4)
    return [first, (first + last) / 4 + corner / 2, last]


def pane(points, width, frame, fill, deep=0.09, inside=(0, 0, 0)):
    points = [Vector(p) for p in points]
    middle = sum(points, Vector()) / len(points)
    widths = width if isinstance(width, tuple) else (width,) * len(points)
    normal = sum(((a - middle).cross(b - middle) for a, b in zip(points, points[1:] + points[:1])), Vector()).normalized()
    if normal.dot(middle - Vector(inside)) < 0:
        points, widths, normal = points[::-1], widths[-2::-1] + widths[-1:], -normal
    inner = []
    for i, corner in enumerate(points):
        a, b = (corner - points[i - 1]).normalized(), (points[(i + 1) % len(points)] - corner).normalized()
        na, nb = normal.cross(a), normal.cross(b)
        both = 1 - na.dot(nb) ** 2
        s, t = widths[i - 1], widths[i]
        inner.append(corner + na * ((s - t * na.dot(nb)) / both) + nb * ((t - s * na.dot(nb)) / both))
    n = len(points)
    down = normal * -deep
    corners = points + inner + [p + down for p in points] + [p + down for p in inner]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces += [(i, j, n + j, n + i), (n + i, n + j, 3 * n + j, 3 * n + i), (2 * n + j, 2 * n + i, 3 * n + i, 3 * n + j), (j, i, 2 * n + i, 2 * n + j)]
    shape = Shape().add(corners, faces, frame, False)
    shape.add([p + down * 0.5 for p in inner], [tuple(range(n))], fill, False)
    return shape.add([p + down * 0.6 for p in inner], [tuple(range(n))[::-1]], fill, False) if fill == frame else shape


def upright(shape):
    return Shape().join(shape, turned(90, "X"))


def sheet_uv(shape, sheets):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is None and material in sheets:
            axes, across, up = sheets[material]
            shape.faces[i] = (face, material, smooth, tuple(
                ((shape.corners[v][axes[0]] * (axes[2] if len(axes) > 2 else 1) - across[0]) / (across[1] - across[0]),
                 (shape.corners[v][axes[1]] - up[0]) / (up[1] - up[0])) for v in face))
    return shape


def build(name, shape, materials, sharp=41.0):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(shape.corners, [], [f[0] for f in shape.faces])
    layer = mesh.uv_layers.new(name="uv")
    slots = {}
    for polygon, (_, material, smooth, uv) in zip(mesh.polygons, shape.faces):
        if material not in slots:
            slots[material] = len(slots)
            mesh.materials.append(materials[material])
        polygon.material_index = slots[material]
        polygon.use_smooth = smooth
        for i, loop in enumerate(polygon.loop_indices):
            layer.data[loop].uv = uv[i] if uv else (0.5, 0.5)
    mesh.validate()
    mesh.set_sharp_from_angle(angle=math.radians(sharp))
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(thing)
    return thing


def plain(name, colour, rough=0.5, metal=0.0, glow=0.0, clear=1.0, coat=0.0):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    shader = material.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*colour, 1)
    shader.inputs["Roughness"].default_value = rough
    shader.inputs["Metallic"].default_value = metal
    shader.inputs["Alpha"].default_value = clear
    shader.inputs["Coat Weight"].default_value = coat
    if glow:
        shader.inputs["Emission Color"].default_value = (*colour, 1)
        shader.inputs["Emission Strength"].default_value = glow
    return material


def painted(name, folder, density, depth=0.045):
    material = plain(name, (1, 1, 1))
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = nodes["Principled BSDF"]
    pictures = {}
    for kind in ("colour", "height", "finish"):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(str(Path(folder) / f"{name}_{kind}.png"))
        if kind != "colour":
            node.image.colorspace_settings.name = "Non-Color"
        pictures[kind] = node
    links.new(pictures["colour"].outputs["Color"], shader.inputs["Base Color"])
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(pictures["finish"].outputs["Color"], split.inputs["Color"])
    links.new(split.outputs["Green"], shader.inputs["Roughness"])
    links.new(split.outputs["Blue"], shader.inputs["Metallic"])
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = depth * 8
    bump.inputs["Strength"].default_value = 0.6
    links.new(pictures["height"].outputs["Color"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    return material
