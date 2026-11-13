"""Blender (headless) script: render a picture of converted world models (.mdl), to check them by eye.

    blender --background --factory-startup --python tools/blender/preview_mdl.py -- out.png model.mdl [model2.mdl ...]

Reads each .mdl with its textures (as the game does), stands the models in a row on a grey floor scaled to the same
height, and renders with Cycles on the CPU (no display needed). Alpha cut-outs are honoured.
"""
import math
import os
import struct
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:]
out, files = argv[0], argv[1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
x_at = 0.0
for path in files:
    base = path[:-4].replace("_lod", "")
    with open(path, "rb") as f:
        assert f.read(4) == b"FPSM"
        _, nsub, sx, sy, sz = struct.unpack("<II3f", f.read(20))
        scale = 2.0 / max(sz, 1e-3)
        for k in range(nsub):
            cut, has_n, png, _, nv, ni = struct.unpack("<4BII", f.read(12))
            v = struct.unpack("<%df" % (nv * 8), f.read(nv * 32))
            idx = struct.unpack("<%dI" % ni, f.read(ni * 4))
            me = bpy.data.meshes.new("m")
            me.from_pydata([(v[i * 8] * scale + x_at + sx * scale / 2, v[i * 8 + 1] * scale, v[i * 8 + 2] * scale)
                            for i in range(nv)], [], [idx[i:i + 3] for i in range(0, ni, 3)])
            uv = me.uv_layers.new()
            for li, loop in enumerate(me.loops):
                vi = loop.vertex_index
                uv.data[li].uv = (v[vi * 8 + 6], 1.0 - v[vi * 8 + 7])
            for p in me.polygons:
                p.use_smooth = True
            ob = bpy.data.objects.new("o", me)
            scene.collection.objects.link(ob)
            mat = bpy.data.materials.new("mat")
            mat.use_nodes = True
            bsdf = mat.node_tree.nodes["Principled BSDF"]
            tex_path = "%s_%d_c.%s" % (base, k, "png" if png else "jpg")
            if os.path.exists(tex_path):
                tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
                tex.image = bpy.data.images.load(tex_path)
                mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
                if cut:
                    mat.node_tree.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
            bsdf.inputs["Roughness"].default_value = 0.8
            me.materials.append(mat)
    x_at += sx * scale + 0.6

bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
floor = bpy.context.active_object
fm = bpy.data.materials.new("floor")
fm.use_nodes = True
fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.35, 0.35, 0.35, 1)
floor.data.materials.append(fm)
sun = bpy.data.lights.new("sun", "SUN")
sun.energy = 4
so = bpy.data.objects.new("sun", sun)
so.rotation_euler = (math.radians(50), 0, math.radians(35))
scene.collection.objects.link(so)
world = bpy.data.worlds.new("w")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.6, 0.7, 0.85, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
scene.world = world
cam = bpy.data.cameras.new("cam")
co = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(co)
width = max(2.0, x_at)
co.location = (width / 2, -(width * 0.9 + 3.5), 1.7)
co.rotation_euler = (math.radians(84), 0, 0)
scene.camera = co
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 24
scene.render.resolution_x = 1200
scene.render.resolution_y = 600
scene.render.filepath = out
bpy.ops.render.render(write_still=True)
print("rendered", out)
