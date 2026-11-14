"""Bake the CC0 M4A1's colour map into separately animated game parts.

Run with Blender: blender -b --python tools/blender/convert_m4_cc0.py -- \
  tools/modelgen/source/m4a1_cc0/M4A1.fbx \
  tools/modelgen/source/m4a1_cc0/M4A1_Base_Color.png assets/models/guns/m4a1
"""
import os
import sys

import bpy
import numpy as np

source, image_path, output = sys.argv[-3:]
os.makedirs(output, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=source)
image = bpy.data.images.load(image_path)
width, height = image.size
pixels = np.empty(width * height * 4, dtype=np.float32)
image.pixels.foreach_get(pixels)
pixels = pixels.reshape(height, width, 4)

groups = {
    "mag": {"Magazine"},
    "trigger": {"Trigger"},
    # (Switch1 and Switch2 are the folding sight's own release catches: they go with it, or they are left
    # hanging over the receiver when an optic replaces the sight.)
    "sights": {"Sight", "Sight_2", "Switch1", "Switch2"},
}
# The source leaves the ejection cover and a small ejector detail posed open,
# away from the receiver. They should not float beside the held weapon.
omit = {"Ejector_Lid", "Ejector_2", "Charging_Handle"}

for obj in [o for o in bpy.context.scene.objects if o.type == "MESH"]:
    mesh = obj.data
    uv = mesh.uv_layers.active.data
    colors = mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER")
    for poly in mesh.polygons:
        coords = [uv[li].uv for li in poly.loop_indices]
        u = sum(v.x for v in coords) / len(coords)
        v = sum(v.y for v in coords) / len(coords)
        sample = pixels[min(height-1, max(0, round((v % 1) * (height-1)))),
                        min(width-1, max(0, round((u % 1) * (width-1))))]
        rgb = np.clip(sample[:3], 0, 1)
        # Blender's image pixels are scene-linear; glTF vertex colours are linear too.
        for li in poly.loop_indices:
            colors.data[li].color = (float(rgb[0]), float(rgb[1]), float(rgb[2]), 1)
    mesh.color_attributes.active_color = colors
    # A material lets the exporter keep vertex colours on otherwise bare FBX meshes.
    metal = obj.name in {"Barrel", "Switch1", "Switch2", "Firemode_Selector", "Ejector_2", "Trigger"}
    rubber = obj.name == "Stock"
    mat = bpy.data.materials.new("steel_brushed" if metal else "rubber" if rubber else "polymer")
    mat.use_nodes = True
    attr = mat.node_tree.nodes.new("ShaderNodeVertexColor")
    attr.layer_name = "Color"
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    mat.node_tree.links.new(attr.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Metallic"].default_value = 0.85 if metal else 0.0
    bsdf.inputs["Roughness"].default_value = 0.38 if metal else 0.96 if rubber else 0.78
    mesh.materials.append(mat)

for group in ["body", "mag", "trigger", "sights"]:
    bpy.ops.object.select_all(action="DESELECT")
    wanted = groups.get(group, set())
    selected = [o for o in bpy.context.scene.objects if o.type == "MESH" and
                (o.name in wanted if group != "body" else
                 o.name not in omit and all(o.name not in s for s in groups.values()))]
    for obj in selected:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = selected[0]
    bpy.ops.export_scene.gltf(filepath=os.path.join(output, group + ".glb"),
                              export_format="GLB", use_selection=True,
                              export_apply=True)
    print(group, [o.name for o in selected])
