"""Export a close-up soldier face from MPFB's CC0 human basemesh.

Blender: blender --background --factory-startup --python tools/blender/generate_soldier_head.py -- \
    /path/to/mpfb2/src assets/models/soldier/head.mhhd
The MPFB add-on is a build dependency only. Its GPL code is not included in the game.
"""
import os
import struct
import sys
import tempfile

import bpy
import bmesh

mpfb_src, output = sys.argv[sys.argv.index("--") + 1:][:2]
sys.path.insert(0, os.path.abspath(mpfb_src))
scratch = tempfile.mkdtemp(prefix="fps-mpfb-")
original_resource_path = bpy.utils.resource_path
bpy.utils.resource_path = lambda kind, *args: scratch if kind == "USER" else original_resource_path(kind, *args)
bpy.utils.extension_path_user = lambda package, **kwargs: scratch
bpy.ops.preferences.addon_enable(module="mpfb")
from mpfb.services.humanservice import HumanService

human = HumanService.create_human(scale=0.1, feet_on_ground=True)
human.shape_key_clear()
mesh = human.data
bm = bmesh.new()
bm.from_mesh(mesh)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < 1.48], context="VERTS")
bm.to_mesh(mesh)
bm.free()
decimate = human.modifiers.new("game face budget", "DECIMATE")
decimate.ratio = 0.19
bpy.context.view_layer.objects.active = human
bpy.ops.object.modifier_apply(modifier=decimate.name)
mesh.calc_loop_triangles()
try:
    corner_normals = mesh.corner_normals
    normal_of = lambda li: corner_normals[li].vector
except AttributeError:
    mesh.calc_normals_split()
    normal_of = lambda li: mesh.loops[li].normal

def transform(p):
    # MPFB: Blender Z up, -Y forward. SoldierModel: Y up, +Z forward.
    scale = 1.25 / 1.66
    return (p.x * scale, (p.z - 1.575) * scale, -p.y * scale + 0.015)

triangles = []
for tri in mesh.loop_triangles:
    values = []
    for li in tri.loops:
        p = transform(mesh.vertices[mesh.loops[li].vertex_index].co)
        n = normal_of(li)
        values.extend((*p, n.x, n.z, -n.y))
    triangles.append(values)

os.makedirs(os.path.dirname(output), exist_ok=True)
with open(output, "wb") as f:
    f.write(b"MHHD" + struct.pack("<II", 1, len(triangles)))
    for tri in triangles:
        f.write(struct.pack("<18f", *tri))
print("wrote %s: %d triangles" % (output, len(triangles)))
