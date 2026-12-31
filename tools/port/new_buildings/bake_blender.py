import sys
from pathlib import Path

import bpy
import numpy as np

SAMPLES = 48
PALER = 1.69


def picture_node(tree, picture, layer):
    where = tree.nodes.new("ShaderNodeUVMap")
    where.uv_map = layer
    node = tree.nodes.new("ShaderNodeTexImage")
    node.image = picture
    tree.links.new(where.outputs[0], node.inputs[0])
    return node


class Paint:
    def __init__(self, tree):
        self.tree = tree
        self.place = tree.nodes.new("ShaderNodeNewGeometry")

    def node(self, kind, *inputs, **settings):
        node = self.tree.nodes.new(kind)
        for name, value in settings.items():
            setattr(node, name, value)
        for number, value in enumerate(inputs):
            if isinstance(value, bpy.types.NodeSocket):
                self.tree.links.new(value, node.inputs[number])
            elif value is not None:
                node.inputs[number].default_value = value
        return node

    def math(self, how, *inputs):
        return self.node("ShaderNodeMath", *inputs, operation=how).outputs[0]

    def between(self, value, low, high):
        return self.node("ShaderNodeMapRange", value, low, high, 0., 1., interpolation_type="SMOOTHSTEP").outputs[0]

    def noise(self, size, steps=4., shift=0.):
        moved = self.node("ShaderNodeVectorMath", self.place.outputs["Position"], size, operation="MULTIPLY").outputs[0]
        moved = self.node("ShaderNodeVectorMath", moved, (shift, shift * 1.7, shift * .6), operation="ADD").outputs[0]
        node = self.node("ShaderNodeTexNoise")
        self.tree.links.new(moved, node.inputs["Vector"])
        node.inputs["Scale"].default_value, node.inputs["Detail"].default_value = 1., steps
        return node.outputs[0]

    def mixed(self, amount, under, over):
        node = self.node("ShaderNodeMix", data_type="RGBA")
        for name, value in (("Factor_Float", amount), ("A_Color", under), ("B_Color", over)):
            socket = next(s for s in node.inputs if s.identifier == name)
            if isinstance(value, bpy.types.NodeSocket):
                self.tree.links.new(value, socket)
            else:
                socket.default_value = value
        return next(s for s in node.outputs if s.identifier == "Result_Color")

    def darker(self, colour, amount):
        return self.node("ShaderNodeVectorMath", colour, self.node("ShaderNodeCombineXYZ", amount, amount, amount).outputs[0], operation="MULTIPLY").outputs[0]

    def hidden(self, reach):
        node = self.node("ShaderNodeAmbientOcclusion", samples=16)
        node.inputs["Distance"].default_value = reach
        return node.outputs["AO"]

    def relief(self, height, depth):
        rough = self.node("ShaderNodeBump")
        rough.inputs["Strength"].default_value, rough.inputs["Distance"].default_value = 1., depth
        self.tree.links.new(height, rough.inputs["Height"])
        change = self.node("ShaderNodeVectorMath", rough.outputs[0], self.place.outputs["Normal"], operation="SUBTRACT").outputs[0]
        lit = self.node("ShaderNodeVectorMath", change, (.25, -.35, .9), operation="DOT_PRODUCT").outputs["Value"]
        return self.node("ShaderNodeClamp", self.math("ADD", 1., self.math("MULTIPLY", lit, .7)), .55, 1.5).outputs[0]

    def cracks(self, size, width):
        moved = self.node("ShaderNodeVectorMath", self.place.outputs["Position"], size, operation="MULTIPLY").outputs[0]
        bent = self.node("ShaderNodeVectorMath", moved, self.node("ShaderNodeCombineXYZ", self.noise((2.5, 2.5, 2.5)), self.noise((2.5, 2.5, 2.5), 4., 5.), self.noise((2.5, 2.5, 2.5), 4., 9.)).outputs[0], operation="ADD").outputs[0]
        node = self.node("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE")
        self.tree.links.new(bent, node.inputs["Vector"])
        node.inputs["Scale"].default_value = 1.
        return self.between(node.outputs["Distance"], width, 0.)

    def edges(self, size):
        soft = self.node("ShaderNodeBevel", samples=8)
        soft.inputs["Radius"].default_value = size
        same = self.node("ShaderNodeVectorMath", soft.outputs[0], self.place.outputs["True Normal"], operation="DOT_PRODUCT").outputs["Value"]
        return self.between(self.math("SUBTRACT", 1., same), .02, .2)


def material(name, picture, sheet):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    tree = made.node_tree
    tree.nodes.clear()
    paint = Paint(tree)
    colour = picture_node(tree, picture, "own").outputs[0]
    wide, close = paint.hidden(1.3), paint.hidden(.22)
    drip, spots, patches = paint.noise((5.5, 5.5, .35)), paint.noise((9., 9., 9.), 6., 7.), paint.noise((.3, .3, .2), 1., 3.)
    colour = paint.darker(colour, paint.math("ADD", .9, paint.math("MULTIPLY", patches, .2)))
    colour = paint.darker(colour, paint.math("SUBTRACT", 1., paint.math("MULTIPLY", paint.between(drip, .52, .74), .26)))
    pits = paint.between(paint.noise((26., 26., 26.), 3., 11.), .6, .74)
    crack = paint.math("MULTIPLY", paint.cracks((.8, .8, .55), .018), paint.between(patches, .45, .62))
    chipped = paint.between(paint.noise((2.6, 2.6, 2.), 8., 17.), .6, .625)
    grey = paint.node("ShaderNodeRGBToBW", colour).outputs[0]
    height = paint.math("ADD", paint.math("MULTIPLY", paint.noise((14., 14., 9.), 8., 13.), .7), paint.math("MULTIPLY", grey, 3.))
    height = paint.math("SUBTRACT", paint.math("SUBTRACT", height, paint.math("MULTIPLY", pits, .3)), paint.math("MULTIPLY", chipped, .28))
    colour = paint.darker(colour, paint.relief(height, .035))
    colour = paint.darker(colour, paint.math("SUBTRACT", 1., paint.math("ADD", paint.math("MULTIPLY", pits, .2), paint.math("ADD", paint.math("MULTIPLY", crack, .4), paint.math("MULTIPLY", chipped, .1)))))
    crevice = paint.math("MULTIPLY", paint.between(close, .95, .45), paint.math("ADD", .35, paint.math("MULTIPLY", spots, .8)))
    colour = paint.mixed(paint.math("MULTIPLY", crevice, .6), colour, (.02, .014, .01, 1))
    split = paint.node("ShaderNodeSeparateXYZ", paint.place.outputs["Normal"])
    upward = paint.math("MULTIPLY", paint.between(split.outputs[2], .55, .98), paint.between(spots, .42, .68))
    colour = paint.mixed(paint.math("MULTIPLY", upward, .08), colour, (.36, .27, .17, 1))
    worn = paint.math("MULTIPLY", paint.edges(.05), paint.math("MULTIPLY", paint.between(spots, .36, .6), paint.between(close, .7, .95)))
    colour = paint.mixed(paint.math("MULTIPLY", worn, .8), colour, (.34, .24, .16, 1))
    colour = paint.darker(colour, paint.math("ADD", .3 * PALER, paint.math("MULTIPLY", wide, .74 * PALER)))
    light, out = tree.nodes.new("ShaderNodeEmission"), tree.nodes.new("ShaderNodeOutputMaterial")
    tree.links.new(colour, light.inputs[0])
    tree.links.new(light.outputs[0], out.inputs[0])
    target = tree.nodes.new("ShaderNodeTexImage")
    target.image = sheet
    tree.nodes.active = target
    return made


def shape(name, faces, smooth, own, spots):
    mesh = bpy.data.meshes.new(name)
    places, order = np.unique(np.round(faces.reshape(-1, 3), 5), axis=0, return_inverse=True)
    mesh.from_pydata((places[:, [0, 2, 1]] * (1, -1, 1)).tolist(), [], order.reshape(-1, 3).tolist())
    for layer, values in (("own", own), ("sheet", spots)):
        flat = values.reshape(-1, 2).copy()
        flat[:, 1] = 1 - flat[:, 1]
        mesh.uv_layers.new(name=layer).data.foreach_set("uv", flat.ravel())
    mesh.uv_layers.active = mesh.uv_layers["sheet"]
    mesh.normals_split_custom_set((smooth.reshape(-1, 3)[:, [0, 2, 1]] * (1, -1, 1)).tolist())
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(thing)
    return thing


def ready():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    cards = bpy.context.preferences.addons["cycles"].preferences
    cards.compute_device_type = "OPTIX"
    cards.get_devices()
    for device in cards.devices:
        device.use = device.type == "OPTIX"
    scene.cycles.device, scene.cycles.samples = "GPU", SAMPLES
    scene.view_settings.view_transform = "Standard"
    scene.render.bake.margin = 3
    scene.render.bake.use_clear = True


def ground(low, high):
    bpy.ops.mesh.primitive_plane_add(size=float(max(high - low)) * 4, location=(0, 0, 0))


def main():
    folder = Path(sys.argv[sys.argv.index("--") + 1])
    model = np.load(folder / "model.npz")
    ready()
    side, sheets = int(model["side"]), model["sheets"]
    things = []
    for sheet in range(sheets.max() + 1):
        image = bpy.data.images.new(f"sheet_{sheet}", side, side)
        rows = sheets == sheet
        thing = shape(f"part_{sheet}", model["places"][rows], model["normals"][rows], model["own"][rows], model["spots"][rows])
        used = model["materials"][rows]
        for slot, number in enumerate(np.unique(used)):
            picture = bpy.data.images.load(str(folder / f"paint_{number}.png"), check_existing=True)
            thing.data.materials.append(material(f"{sheet}_{number}", picture, image))
            for face in np.flatnonzero(used == number):
                thing.data.polygons[int(face)].material_index = slot
        things.append((thing, image, sheet))
    ground(model["places"].min((0, 1)), model["places"].max((0, 1)))
    for thing, image, sheet in things:
        bpy.ops.object.select_all(action="DESELECT")
        thing.select_set(True)
        bpy.context.view_layer.objects.active = thing
        bpy.ops.object.bake(type="EMIT")
        image.filepath_raw, image.file_format = str(folder / f"sheet_{sheet}.png"), "PNG"
        image.save()
        print("baked", image.name, flush=True)


main()
