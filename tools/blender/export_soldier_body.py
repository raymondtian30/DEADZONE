"""Build the CC0 MPFB soldier body for the game's GPU skinning path.

blender --background --factory-startup --python tools/blender/export_soldier_body.py -- \
    /path/to/mpfb2/src assets/models/soldier/body.mhsk
The MPFB add-on is used at build time only. Its source is not distributed.
"""
import math
import os
import struct
import sys
import tempfile

import bpy

mpfb_src, output = sys.argv[sys.argv.index("--") + 1:][:2]
sys.path.insert(0, os.path.abspath(mpfb_src))
scratch = tempfile.mkdtemp(prefix="fps-mpfb-body-")
resource_path = bpy.utils.resource_path
bpy.utils.resource_path = lambda kind, *args: scratch if kind == "USER" else resource_path(kind, *args)
bpy.utils.extension_path_user = lambda package, **kwargs: scratch
bpy.ops.preferences.addon_enable(module="mpfb")
from mpfb.services.humanservice import HumanService

human = HumanService.create_human(scale=0.1, feet_on_ground=True)
human.shape_key_clear()
rig = HumanService.add_builtin_rig(human, "default")
bpy.context.view_layer.objects.active = human
decimate = human.modifiers.new("game body budget", "DECIMATE")
decimate.ratio = 0.31
bpy.ops.object.modifier_apply(modifier=decimate.name)
mesh = human.data
mesh.calc_loop_triangles()

# Order is part of the MHSk file format; runtime pose matrices use the same order.
bones = ["root", "spine02", "head",
         "upperarm01.L", "lowerarm01.L", "wrist.L",
         "upperarm01.R", "lowerarm01.R", "wrist.R",
         "upperleg01.L", "lowerleg01.L", "foot.L",
         "upperleg01.R", "lowerleg01.R", "foot.R"]
bone_ids = {name: i for i, name in enumerate(bones)}
groups = {g.index: g.name for g in human.vertex_groups}
body_group = human.vertex_groups.get("body")
body_idx = body_group.index
names = {b.name: b for b in rig.data.bones}

def chosen_bone(name):
    bone = names.get(name)
    while bone is not None:
        if bone.name in bone_ids:
            return bone_ids[bone.name]
        bone = bone.parent
    return 0

def weights(vertex):
    accum = {}
    for g in vertex.groups:
        name = groups.get(g.group, "")
        if name in {"body", "Left", "Right", "Mid", "HelperGeometry", "JointCubes"} or name.startswith(("helper-", "joint-")):
            continue
        idx = chosen_bone(name)
        accum[idx] = accum.get(idx, 0.0) + g.weight
    ranked = sorted(accum.items(), key=lambda pair: -pair[1])[:4]
    total = sum(w for _, w in ranked)
    if total < 1e-5:
        ranked = [(0, 1.0)]
        total = 1.0
    return ([i for i, _ in ranked] + [0] * 4)[:4], ([w / total for _, w in ranked] + [0.0] * 4)[:4]

def body_color(p):
    x, y, z = p
    # Skin only on face and exposed fingers. The body itself becomes an olive combat uniform.
    if z > 1.44 and y < -0.045:
        return 5, 0.0
    if abs(x) > 0.42 and z < 1.12:
        return 1, 0.0  # upper arms: pants (sleeves)
    if z < 0.15:
        return 1, 0.0  # feet: pants (boots)
    if z > 1.37:
        return 0, 9.0  # face: skin
    if 0.90 < z < 1.31 and abs(x) < 0.25:
        return 2, 9.0  # chest: vest
    return (1 if z < 0.9 else 0), 9.0  # legs: pants, torso: uniform

verts = []
def add(p, n, color, mat, ids, ws):
    # Blender is Z-up and faces -Y; game model uses +Y forward and Z-up.
    verts.append(struct.pack("<3f3f4Bf4B4f", p[0], -p[1], p[2], n[0], -n[1], n[2],
                             *color, mat, *ids, *ws))

corners = mesh.corner_normals
for tri in mesh.loop_triangles:
    if any(not any(g.group == body_idx and g.weight > 0.5 for g in mesh.vertices[mesh.loops[li].vertex_index].groups)
           for li in tri.loops):
        continue
    for li in tri.loops:
        v = mesh.vertices[mesh.loops[li].vertex_index]
        region, mat = body_color(v.co)
        ids, ws = weights(v)
        add(v.co, corners[li].vector, (255,255,255,255), mat + 128*region, ids, ws)

# Rigid combat equipment on top of the skinned body: plate carrier, magazine pouches, pack and helmet.
def box(lo, hi, color, bone, mat=0.0, region=4):
    x0,y0,z0 = lo; x1,y1,z1 = hi
    faces = [((x0,y0,z0),(x0,y1,z0),(x0,y1,z1),(x0,y0,z1),(-1,0,0)),
             ((x1,y0,z0),(x1,y0,z1),(x1,y1,z1),(x1,y1,z0),(1,0,0)),
             ((x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),(0,0,-1)),
             ((x0,y0,z1),(x0,y1,z1),(x1,y1,z1),(x1,y0,z1),(0,0,1)),
             ((x0,y0,z0),(x0,y0,z1),(x1,y0,z1),(x1,y0,z0),(0,-1,0)),
             ((x0,y1,z0),(x1,y1,z0),(x1,y1,z1),(x0,y1,z1),(0,1,0))]
    for a,b,c,d,n in faces:
        for p in (a,b,c,a,c,d): add(p,n,(255,255,255,255),mat+128*region,[bone,0,0,0],[1,0,0,0])

box((-.19,-.14,1.00),(.19,.14,1.28),(61,67,49,255),1,region=2)
box((-.16,-.165,1.02),(.16,-.138,1.24),(81,83,60,255),1,region=2)
box((-.22,.135,1.02),(.22,.21,1.28),(54,59,44,255),1,region=4)
for x in (-.105,0,.105):
    box((x-.044,-.205,.98),(x+.044,-.164,1.075),(66,71,51,255),1)
for x in (-.13,.13):
    box((x-.04,-.13,.78),(x+.04,-.02,.88),(45,49,38,255),9 if x>0 else 12)
    box((x-.045,-.15,.37),(x+.045,-.02,.45),(44,48,39,255),10 if x>0 else 13)
box((-.09,-.095,1.57),(.09,.075,1.655),(65,69,51,255),2,region=3)
box((-.098,-.125,1.565),(.098,-.095,1.59),(48,51,40,255),2,region=3)

# Rounded ballistic shell. The MPFB scalp is wider at the brow than the small top block above.
for ring in range(5):
    t0 = (ring / 5) * math.pi / 2
    t1 = ((ring + 1) / 5) * math.pi / 2
    for segment in range(16):
        a0 = segment * 2 * math.pi / 16
        a1 = (segment + 1) * 2 * math.pi / 16
        def shell(t,a):
            return (.125*math.cos(t)*math.cos(a), -.005 + .15*math.cos(t)*math.sin(a), 1.555 + .15*math.sin(t))
        def normal(t,a):
            return (math.cos(t)*math.cos(a), math.cos(t)*math.sin(a), math.sin(t))
        for t,a in ((t0,a0),(t0,a1),(t1,a1),(t0,a0),(t1,a1),(t1,a0)):
            add(shell(t,a),normal(t,a),(255,255,255,255),384.0,[2,0,0,0],[1,0,0,0])

# Boots: closed boot shape weighted to foot and toe bones.
# Left foot (bone 11), right foot (bone 14)
def boot(lo, hi, color, bone, region=1):
    x0,y0,z0 = lo; x1,y1,z1 = hi
    faces = [((x0,y0,z0),(x0,y1,z0),(x0,y1,z1),(x0,y0,z1),(-1,0,0)),
             ((x1,y0,z0),(x1,y0,z1),(x1,y1,z1),(x1,y1,z0),(1,0,0)),
             ((x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),(0,0,-1)),
             ((x0,y0,z1),(x0,y1,z1),(x1,y1,z1),(x1,y0,z1),(0,0,1)),
             ((x0,y0,z0),(x0,y0,z1),(x1,y0,z1),(x1,y0,z0),(0,-1,0)),
             ((x0,y1,z0),(x1,y1,z0),(x1,y1,z1),(x0,y1,z1),(0,1,0))]
    for a,b,c,d,n in faces:
        for p in (a,b,c,a,c,d): add(p,n,(255,255,255,255),128*region,[bone,0,0,0],[1,0,0,0])

# Left boot (weighted to left foot bone 11)
boot((-.11,-.18,-.02),(.11,.05,.10),(50,40,30,255),11)
# Right boot (weighted to right foot bone 14)
boot((-.11,-.18,-.02),(.11,.05,.10),(50,40,30,255),14)

# Cuffs at wrists (weighted to wrist bones 5 and 8)
def cuff(lo, hi, color, bone, region=1):
    x0,y0,z0 = lo; x1,y1,z1 = hi
    faces = [((x0,y0,z0),(x0,y1,z0),(x0,y1,z1),(x0,y0,z1),(-1,0,0)),
             ((x1,y0,z0),(x1,y0,z1),(x1,y1,z1),(x1,y1,z0),(1,0,0)),
             ((x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),(0,0,-1)),
             ((x0,y0,z1),(x0,y1,z1),(x1,y1,z1),(x1,y0,z1),(0,0,1)),
             ((x0,y0,z0),(x0,y0,z1),(x1,y0,z1),(x1,y0,z0),(0,-1,0)),
             ((x0,y1,z0),(x1,y1,z0),(x1,y1,z1),(x0,y1,z1),(0,1,0))]
    for a,b,c,d,n in faces:
        for p in (a,b,c,a,c,d): add(p,n,(255,255,255,255),128*region,[bone,0,0,0],[1,0,0,0])

# Left cuff (bone 5 - left wrist)
cuff((-.08,-.06,1.02),(.08,.06,1.08),(50,40,30,255),5)
# Right cuff (bone 8 - right wrist)
cuff((-.08,-.06,1.02),(.08,.06,1.08),(50,40,30,255),8)

# Collar at neck (weighted to head bone 2)
def collar(lo, hi, color, bone, region=0):
    x0,y0,z0 = lo; x1,y1,z1 = hi
    faces = [((x0,y0,z0),(x0,y1,z0),(x0,y1,z1),(x0,y0,z1),(-1,0,0)),
             ((x1,y0,z0),(x1,y0,z1),(x1,y1,z1),(x1,y1,z0),(1,0,0)),
             ((x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),(0,0,-1)),
             ((x0,y0,z1),(x0,y1,z1),(x1,y1,z1),(x1,y0,z1),(0,0,1)),
             ((x0,y0,z0),(x0,y0,z1),(x1,y0,z1),(x1,y0,z0),(0,-1,0)),
             ((x0,y1,z0),(x1,y1,z0),(x1,y1,z1),(x0,y1,z1),(0,1,0))]
    for a,b,c,d,n in faces:
        for p in (a,b,c,a,c,d): add(p,n,(255,255,255,255),128*region,[bone,0,0,0],[1,0,0,0])

collar((-.15,-.10,1.39),(.15,.10,1.45),(50,40,30,255),2)

os.makedirs(os.path.dirname(output), exist_ok=True)
with open(output,"wb") as f:
    f.write(b"MHSK" + struct.pack("<II",1,len(verts)))
    for name in bones:
        p = names[name].head_local
        f.write(struct.pack("<3f",p.x,-p.y,p.z))
    f.writelines(verts)
print("wrote",output,"triangles",len(verts)//3,"bytes",os.path.getsize(output))
