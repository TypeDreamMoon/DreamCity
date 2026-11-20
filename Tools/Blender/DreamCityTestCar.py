# Copyright DreamMoon. All Rights Reserved.
#
# A test car made as DreamCity's vehicles are made (Traffic.md, Paint and lights; the vehicle standard): a skeletal mesh of
# real size in a scene whose unit is a centimetre (made here in metres, a hundred times as many units when it is exported),
# its front along +X and its left along +Y in Blender, its origin on the ground midway between its axles; its
# armature object named Armature, its root bone root, its parts each on a bone of its own; its material slots by name, Paint
# unwrapped in UV0 without overlaps and each plate filling 0 to 1; its lamps told apart by the red of a Face Corner Byte
# Color attribute named Lamps, every other slot's corners white. Exported to FBX as the standard says, then read back: which
# lamp bands came out of it, its bones and where they stand, its size, and a picture of it. The plugin's test of an import
# (DreamCity.Editor.Vehicles) reads the FBX this writes, kept in the plugin's Tests/Vehicles.
#
#   blender.exe -b --factory-startup --python DreamCityTestCar.py -- <out folder> [name=value ...]
#
# Writes <out>/SK_Veh_TestCar.fbx, <out>/SK_Veh_TestCar.png and <out>/SK_Veh_TestCar.json. A car made wrongly on purpose, for
# the plugin's test of what the vehicle tool says of one (DreamCity.Editor.Vehicles): name=SK_Veh_BadCar to call it so,
# misname=<bone>:<name> to name a bone otherwise, share=<bone> to weight one of that bone's vertices half to it and half to the
# body. van=1 for the test van instead, SK_Veh_TestVan: a tall box, a door each side of its cab, a door on its right to its
# cargo, two doors at its back hinged at its outer edges.

import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else os.getcwd()
NAME = "SK_Veh_TestCar"

SLOTS = ["Paint", "Trim", "Glass", "Lamps", "Interior", "Wheels", "Plate"]
PREVIEW = {"Paint": (0.55, 0.12, 0.12, 1), "Trim": (0.05, 0.05, 0.05, 1), "Glass": (0.35, 0.45, 0.55, 1), "Lamps": (0.9, 0.9, 0.85, 1),
           "Interior": (0.15, 0.13, 0.12, 1), "Wheels": (0.08, 0.08, 0.08, 1), "Plate": (0.9, 0.9, 0.9, 1)}

# The lamps' bands: the middle of each of eight. Every other slot's corners are white.
HOUSING, POSITION, HEADLIGHT, TAIL, TURN_LEFT, TURN_RIGHT, REVERSING, EXTRA = 16, 48, 80, 112, 144, 176, 208, 240
WHITE = 255

# Its size, metres: 4.6 long over its bumpers, 1.8 wide, 1.45 high to its roof, 2.8 between its axles, 0.15 over the ground.
HALF_LENGTH, HALF_WIDTH, ROOF, CLEARANCE = 2.3, 0.9, 1.45, 0.15
AXLE, TRACK, WHEEL_RADIUS, WHEEL_WIDTH, WHEEL_SEGMENTS = 1.4, 0.78, 0.33, 0.22, 32

# Bones: name, parent, head (metres, Blender: +X front, +Y left, +Z up). Each lies along +Y with no roll, so its axes are the
# world's: placed, not turned.
BONES = [
    ("root", None, (0.0, 0.0, 0.0)),
    ("body", "root", (0.0, 0.0, 0.6)),
    ("wheel_fl", "body", (AXLE, TRACK, WHEEL_RADIUS)),
    ("wheel_fr", "body", (AXLE, -TRACK, WHEEL_RADIUS)),
    ("wheel_rl", "body", (-AXLE, TRACK, WHEEL_RADIUS)),
    ("wheel_rr", "body", (-AXLE, -TRACK, WHEEL_RADIUS)),
    ("door_fl", "body", (0.75, HALF_WIDTH, 0.75)),
    ("door_fr", "body", (0.75, -HALF_WIDTH, 0.75)),
    ("door_rl", "body", (-0.25, HALF_WIDTH, 0.75)),
    ("door_rr", "body", (-0.25, -HALF_WIDTH, 0.75)),
    ("hood", "body", (0.95, 0.0, 1.0)),
    ("trunk", "body", (-1.15, 0.0, 1.0)),
    ("bumper_f", "body", (2.15, 0.0, 0.42)),
    ("bumper_r", "body", (-2.15, 0.0, 0.42)),
]

# The test van, metres: 4.8 long over its plates, 1.84 wide over its doors, 1.95 high to its roof, 3.0 between its axles, 0.18
# over the ground. A box behind a short nose, no hood or trunk: a door each side of its cab, hinged at its front edge; a door on
# its right to its cargo -- sliding, as a van's is, but made a door hinged at its front edge -- and two at its back, each hinged
# at its outer edge, beside which its tail lamps run up its back corners in strips.
VAN = False
VAN_AXLE, VAN_ROOF, VAN_CLEARANCE = 1.5, 1.95, 0.18
VAN_BONES = [
    ("root", None, (0.0, 0.0, 0.0)),
    ("body", "root", (0.0, 0.0, 0.9)),
    ("wheel_fl", "body", (VAN_AXLE, TRACK, WHEEL_RADIUS)),
    ("wheel_fr", "body", (VAN_AXLE, -TRACK, WHEEL_RADIUS)),
    ("wheel_rl", "body", (-VAN_AXLE, TRACK, WHEEL_RADIUS)),
    ("wheel_rr", "body", (-VAN_AXLE, -TRACK, WHEEL_RADIUS)),
    ("door_fl", "body", (1.15, 0.92, 0.7)),
    ("door_fr", "body", (1.15, -0.92, 0.7)),
    ("door_rr", "body", (0.35, -0.92, 1.1)),
    ("door_bl", "body", (-2.247, 0.797, 1.2)),
    ("door_br", "body", (-2.247, -0.797, 1.2)),
    ("bumper_f", "body", (2.25, 0.0, 0.42)),
    ("bumper_r", "body", (-2.25, 0.0, 0.42)),
]

# How it is exported (the standard's section 7): mesh and armature alone, no leaf bones, no animation, the scale applied to
# every transform so no node of it is scaled, the axes Blender's defaults for FBX. In a scene of metres a skeletal mesh comes
# into Unreal with its root bone scaled 100, whatever the scale is applied as; in one of centimetres, scaled 1.
EXPORT = dict(object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type='FACE',
              apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL', global_scale=1.0, axis_forward='-Z', axis_up='Y',
              primary_bone_axis='Y', secondary_bone_axis='X', armature_nodetype='NULL',
              colors_type='SRGB', prioritize_active_color=True)

# The scene's unit of length: CENTIMETERS, a unit a centimetre, the car a hundred times as many units; or METERS, a unit a metre.
UNITS = 'CENTIMETERS'

# A bone named otherwise, by its name; a bone one of whose vertices is weighted half to it and half to the body.
MISNAME = {}
SHARE = None

# Any of those given after the folder as name=value, to try another way of exporting: True and False, numbers, or words;
# units=CENTIMETERS for the scene's units; name, misname and share for a car made wrongly; van=1 for the van.
_named = False
for _setting in (sys.argv[sys.argv.index("--") + 2:] if "--" in sys.argv else []):
    _name, _value = _setting.split("=", 1)
    if _name == "units":
        UNITS = _value
        continue
    if _name == "name":
        NAME = _value
        _named = True
        continue
    if _name == "van":
        VAN = _value not in ("0", "False")
        continue
    if _name == "misname":
        _bone, _called = _value.split(":", 1)
        MISNAME[_bone] = _called
        continue
    if _name == "share":
        SHARE = _value
        continue
    EXPORT[_name] = True if _value == "True" else False if _value == "False" else float(_value) if _value.replace(".", "", 1).isdigit() else _value
if VAN:
    BONES = VAN_BONES
    NAME = NAME if _named else "SK_Veh_TestVan"


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def car_shape(box):
    # The body: a lower shell over the ground, the cabin's glass and roof, the doors, hood and trunk each a panel of its own
    # a few millimetres off the shell, the bumpers.
    box((-2.1, -0.85, CLEARANCE), (2.1, 0.85, 0.95), "Paint", "body")
    box((-1.1, -0.8, 0.95), (0.9, 0.8, ROOF - 0.05), "Glass", "body")
    box((-1.0, -0.75, ROOF - 0.05), (0.8, 0.75, ROOF), "Paint", "body")
    box((-0.9, -0.7, 0.5), (0.7, 0.7, 1.3), "Interior", "body")
    box((0.05, 0.853, 0.4), (0.75, HALF_WIDTH, 0.95), "Paint", "door_fl")
    box((0.05, -HALF_WIDTH, 0.4), (0.75, -0.853, 0.95), "Paint", "door_fr")
    box((-0.75, 0.853, 0.4), (0.0, HALF_WIDTH, 0.95), "Paint", "door_rl")
    box((-0.75, -HALF_WIDTH, 0.4), (0.0, -0.853, 0.95), "Paint", "door_rr")
    box((0.95, -0.8, 0.953), (2.05, 0.8, 1.0), "Paint", "hood")
    box((-2.05, -0.8, 0.953), (-1.15, 0.8, 1.0), "Paint", "trunk")
    box((2.103, -0.88, 0.3), (2.25, 0.88, 0.55), "Trim", "bumper_f")
    box((-2.25, -0.88, 0.3), (-2.103, 0.88, 0.55), "Trim", "bumper_r")
    # Plates, flat on the bumpers' middles.
    box((2.25, -0.26, 0.36), (HALF_LENGTH, 0.26, 0.48), "Plate", "bumper_f")
    box((-HALF_LENGTH, -0.26, 0.36), (-2.25, 0.26, 0.48), "Plate", "bumper_r")
    # Lamps, front: a headlight and a position lamp each side, the turn signals at the corners; rear: the tail lamps, the
    # turn signals, a reversing lamp; a sign on the roof; a housing beside each headlight.
    for side, turn in ((1, TURN_LEFT), (-1, TURN_RIGHT)):
        y0, y1 = sorted((side * 0.45, side * 0.7))
        box((2.1, y0, 0.7), (2.15, y1, 0.85), "Lamps", "body", HEADLIGHT)
        box((2.1, y0, 0.62), (2.15, y1, 0.68), "Lamps", "body", POSITION)
        yo0, yo1 = sorted((side * 0.72, side * 0.84))
        box((2.08, yo0, 0.62), (2.13, yo1, 0.85), "Lamps", "body", turn)
        box((-2.15, y0, 0.7), (-2.1, y1, 0.85), "Lamps", "body", TAIL)
        box((-2.15, yo0, 0.7), (-2.08, yo1, 0.85), "Lamps", "body", turn)
        box((2.1, side * 0.3 - 0.05, 0.66), (2.12, side * 0.3 + 0.05, 0.88), "Lamps", "body", HOUSING)
    box((-2.15, -0.15, 0.62), (-2.1, 0.15, 0.68), "Lamps", "body", REVERSING)
    box((-0.3, -0.2, ROOF), (0.3, 0.2, ROOF + 0.12), "Lamps", "body", EXTRA)


def van_shape(box):
    # The body: a lower shell over the ground, its cab's glass and roof, the box behind them, what is inside the cab and the
    # cargo; the doors each a panel of its own a few millimetres off the shell, the bumpers below the doors at its back.
    box((-2.2, -0.87, VAN_CLEARANCE), (2.2, 0.87, 1.0), "Paint", "body")
    box((0.4, -0.84, 1.0), (2.1, 0.84, 1.7), "Glass", "body")
    box((0.4, -0.84, 1.7), (2.05, 0.84, VAN_ROOF - 0.03), "Paint", "body")
    box((-2.2, -0.87, 1.0), (0.4, 0.87, VAN_ROOF), "Paint", "body")
    box((0.5, -0.75, 0.5), (1.9, 0.75, 1.5), "Interior", "body")
    box((-2.15, -0.82, 0.3), (0.35, 0.82, 1.9), "Interior", "body")
    box((0.4, 0.873, 0.4), (1.15, 0.92, 1.0), "Paint", "door_fl")
    box((0.4, -0.92, 0.4), (1.15, -0.873, 1.0), "Paint", "door_fr")
    box((-0.65, -0.92, 0.4), (0.35, -0.873, 1.85), "Paint", "door_rr")
    box((-2.247, 0.003, 0.58), (-2.203, 0.797, 1.9), "Paint", "door_bl")
    box((-2.247, -0.797, 0.58), (-2.203, -0.003, 1.9), "Paint", "door_br")
    box((2.203, -0.9, 0.3), (2.35, 0.9, 0.55), "Trim", "bumper_f")
    box((-2.35, -0.9, 0.3), (-2.203, 0.9, 0.55), "Trim", "bumper_r")
    # Plates, flat on the bumpers' middles.
    box((2.35, -0.26, 0.36), (2.4, 0.26, 0.48), "Plate", "bumper_f")
    box((-2.4, -0.26, 0.36), (-2.35, 0.26, 0.48), "Plate", "bumper_r")
    # Lamps, front: as the car's. Back: up each corner beside the doors, a reversing lamp, the tail lamp a strip, the turn
    # signal; a beacon on the roof.
    for side, turn in ((1, TURN_LEFT), (-1, TURN_RIGHT)):
        y0, y1 = sorted((side * 0.45, side * 0.7))
        box((2.2, y0, 0.7), (2.25, y1, 0.85), "Lamps", "body", HEADLIGHT)
        box((2.2, y0, 0.62), (2.25, y1, 0.68), "Lamps", "body", POSITION)
        yo0, yo1 = sorted((side * 0.72, side * 0.84))
        box((2.18, yo0, 0.62), (2.23, yo1, 0.85), "Lamps", "body", turn)
        box((2.2, side * 0.3 - 0.05, 0.66), (2.22, side * 0.3 + 0.05, 0.88), "Lamps", "body", HOUSING)
        p0, p1 = sorted((side * 0.81, side * 0.86))
        box((-2.25, p0, 0.6), (-2.2, p1, 0.7), "Lamps", "body", REVERSING)
        box((-2.25, p0, 0.72), (-2.2, p1, 1.5), "Lamps", "body", TAIL)
        box((-2.25, p0, 1.52), (-2.2, p1, 1.64), "Lamps", "body", turn)
    box((-0.6, -0.2, VAN_ROOF), (0.0, 0.2, VAN_ROOF + 0.12), "Lamps", "body", EXTRA)


def build():
    bm = bmesh.new()
    group = bm.verts.layers.int.new("group")
    band = bm.faces.layers.int.new("band")
    uv = bm.loops.layers.uv.new("UVMap")
    bone_names = [b[0] for b in BONES]
    paint_faces = []
    plate_faces = []

    def box(minimum, maximum, slot, bone, lamp=WHITE):
        (x0, y0, z0), (x1, y1, z1) = minimum, maximum
        corners = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
        verts = [bm.verts.new(c) for c in corners]
        for v in verts:
            v[group] = bone_names.index(bone)
        # Each face's corners counter-clockwise seen from outside, so its normal faces out.
        quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
        for q in quads:
            face = bm.faces.new([verts[i] for i in q])
            face.material_index = SLOTS.index(slot)
            face[band] = lamp
            for loop, (u, v) in zip(face.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
                loop[uv].uv = (u, v)
            if slot == "Paint":
                paint_faces.append(face)
            elif slot == "Plate":
                plate_faces.append(face)

    def wheel(center, bone):
        cx, cy, cz = center
        ring = []
        for side in (-1, 1):
            y = cy + side * WHEEL_WIDTH * 0.5
            vs = []
            for i in range(WHEEL_SEGMENTS):
                a = 2 * math.pi * i / WHEEL_SEGMENTS
                v = bm.verts.new((cx + WHEEL_RADIUS * math.cos(a), y, cz + WHEEL_RADIUS * math.sin(a)))
                v[group] = bone_names.index(bone)
                vs.append(v)
            ring.append(vs)
        faces = []
        for i in range(WHEEL_SEGMENTS):
            j = (i + 1) % WHEEL_SEGMENTS
            faces.append(bm.faces.new([ring[0][i], ring[0][j], ring[1][j], ring[1][i]]))
        faces.append(bm.faces.new(list(reversed(ring[0]))))
        faces.append(bm.faces.new(ring[1]))
        for f in faces:
            f.material_index = SLOTS.index("Wheels")
            f[band] = WHITE

    if VAN:
        van_shape(box)
    else:
        car_shape(box)
    for bone, (x, y, z) in [(b[0], b[2]) for b in BONES if b[0].startswith("wheel_")]:
        wheel((x, y, z), bone)

    # Every shell closed, its faces facing out.
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.normal_update()

    # Paint unwrapped without overlaps: each face a cell of its own in a square grid over 0 to 1.
    cells = math.ceil(math.sqrt(len(paint_faces)))
    for index, face in enumerate(paint_faces):
        cu, cv = index % cells, index // cells
        for loop, (u, v) in zip(face.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
            loop[uv].uv = ((cu + 0.05 + 0.9 * u) / cells, (cv + 0.05 + 0.9 * v) / cells)
    # A plate's outer face fills 0 to 1, left to right and bottom to top seen from outside.
    for face in plate_faces:
        outward = face.normal
        for loop in face.loops:
            co = loop.vert.co
            if abs(outward.x) > 0.9:
                left_to_right = (co.y + 0.26) / 0.52 if outward.x < 0 else (0.26 - co.y) / 0.52
                loop[uv].uv = (left_to_right, (co.z - 0.36) / 0.12)

    mesh = bpy.data.meshes.new(NAME)
    bm.normal_update()
    bm.to_mesh(mesh)
    bands = [f[band] for f in bm.faces]
    groups = [v[group] for v in bm.verts]
    bm.free()

    for slot in SLOTS:
        material = bpy.data.materials.new(slot)
        material.diffuse_color = PREVIEW[slot]
        mesh.materials.append(material)

    # The lamps' bands: one Byte Color on the face corners, written as its bytes -- color_srgb, not color.
    lamps = mesh.color_attributes.new(name="Lamps", type='BYTE_COLOR', domain='CORNER')
    for poly in mesh.polygons:
        red = bands[poly.index] / 255.0
        lit = poly.material_index == SLOTS.index("Lamps")
        for loop in poly.loop_indices:
            lamps.data[loop].color_srgb = (red, 0.0, 0.0, 1.0) if lit else (1.0, 1.0, 1.0, 1.0)
    mesh.color_attributes.active_color = lamps
    mesh.color_attributes.render_color_index = mesh.color_attributes.find("Lamps")

    car = bpy.data.objects.new(NAME, mesh)
    bpy.context.scene.collection.objects.link(car)
    for name in [b[0] for b in BONES]:
        car.vertex_groups.new(name=MISNAME.get(name, name))
    for index, g in enumerate(groups):
        car.vertex_groups[g].add([index], 1.0, 'REPLACE')
    if SHARE:
        # One of its vertices half on it and half on the body, as the standard says none may be.
        shared = groups.index(bone_names.index(SHARE))
        car.vertex_groups[bone_names.index(SHARE)].add([shared], 0.5, 'REPLACE')
        car.vertex_groups[bone_names.index("body")].add([shared], 0.5, 'REPLACE')

    # The skeleton: the armature object named Armature, its root bone root.
    armature = bpy.data.armatures.new("Armature")
    rig = bpy.data.objects.new("Armature", armature)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode='EDIT')
    edit = {}
    for name, parent, head in BONES:
        bone = armature.edit_bones.new(MISNAME.get(name, name))
        bone.head = Vector(head)
        bone.tail = Vector(head) + Vector((0.0, 0.2, 0.0))
        bone.roll = 0.0
        if parent:
            bone.parent = edit[parent]
        edit[name] = bone
    bpy.ops.object.mode_set(mode='OBJECT')
    car.parent = rig
    modifier = car.modifiers.new("Armature", 'ARMATURE')
    modifier.object = rig
    return car, rig


def export(car, rig, path):
    bpy.ops.object.select_all(action='DESELECT')
    car.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    if UNITS == 'CENTIMETERS':
        # A unit a centimetre: the scene says so, and the car, made in metres, is a hundred times as many units.
        bpy.context.scene.unit_settings.scale_length = 0.01
        bpy.context.scene.unit_settings.length_unit = 'CENTIMETERS'
        rig.scale = (100.0, 100.0, 100.0)
        bpy.context.view_layer.update()
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, **EXPORT)


def read_back(path):
    clear()
    bpy.ops.import_scene.fbx(filepath=path)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    rigs = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE']
    lamps = {}
    others = set()
    for o in meshes:
        attr = o.data.color_attributes.get("Lamps")
        if not attr:
            continue
        lamp_slot = [m.name for m in o.data.materials].index("Lamps")
        for poly in o.data.polygons:
            for loop in poly.loop_indices:
                c = attr.data[loop].color_srgb
                key = tuple(round(x * 255.0) for x in c)
                if poly.material_index == lamp_slot:
                    lamps[key] = lamps.get(key, 0) + 1
                else:
                    others.add(key)
    bounds = None
    for o in meshes:
        for corner in o.bound_box:
            world = o.matrix_world @ Vector(corner)
            bounds = [world.copy(), world.copy()] if bounds is None else [Vector(map(min, bounds[0], world)), Vector(map(max, bounds[1], world))]
    return {
        "objects": [(o.name, o.type, [round(s, 6) for s in o.scale]) for o in bpy.context.scene.objects],
        "bones": [(b.name, b.parent.name if b.parent else None, [round(x, 4) for x in (r.matrix_world @ b.head_local)]) for r in rigs for b in r.data.bones],
        "slots": [m.name for o in meshes for m in o.data.materials],
        "lamp corners (r, g, b, a): count": {str(k): v for k, v in sorted(lamps.items())},
        "other slots' corners": [str(k) for k in sorted(others)],
        "colour attributes": [(a.name, a.domain, a.data_type) for o in meshes for a in o.data.color_attributes],
        "bounds, m": [[round(x, 4) for x in bounds[0]], [round(x, 4) for x in bounds[1]]] if bounds else None,
        "triangles": sum(len(p.vertices) - 2 for o in meshes for p in o.data.polygons),
    }


def picture(path):
    clear()
    bpy.ops.import_scene.fbx(filepath=os.path.join(OUT, NAME + ".fbx"))
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_cavity = True
    scene.render.resolution_x, scene.render.resolution_y = 800, 800
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    # The car from ahead of it, on its left; the van from behind, to see the doors at its back.
    camera.location = (-6.5, 5.0, 3.2) if VAN else (6.5, 5.0, 3.2)
    direction = Vector((0.0, 0.0, 0.7)) - camera.location
    camera.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    clear()
    car, rig = build()
    fbx = os.path.join(OUT, NAME + ".fbx")
    export(car, rig, fbx)
    report = {"export": {k: (sorted(v) if isinstance(v, set) else v) for k, v in EXPORT.items()}, "read back": read_back(fbx)}
    picture(os.path.join(OUT, NAME + ".png"))
    with open(os.path.join(OUT, NAME + ".json"), "w") as out:
        json.dump(report, out, indent=2)
    print("DreamCityTestCar:", json.dumps(report))


main()
