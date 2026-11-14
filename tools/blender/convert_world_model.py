"""Blender (headless) script: turn a downloaded glTF model into the game's world-model files.

    blender --background --factory-startup --python tools/blender/convert_world_model.py -- in.gltf out_dir name budget [lod] [rot90] [only=ObjectName]

Reads in.gltf (with its textures beside it), joins its meshes, triangulates, reduces it to about `budget` triangles
when it has more, moves it so it stands on z = 0 centred on the origin (Blender's axes: z up, metres), and writes

`rot90` turns a source whose length points along -Y to face +X; `only=` extracts one object from a modular kit.

    out_dir/name.mdl          the mesh, one sub-mesh per material (format below)
    out_dir/name_<k>_c.png    sub-mesh k's colour (PNG is supported by the game's raylib build)
    out_dir/name_<k>_n.jpg    its normal map (OpenGL convention) in R and G, and its roughness in B

.mdl, little endian: "FPSM", u32 version (1), u32 sub-mesh count, f32 size x, y, z (metres); then per sub-mesh:
u8 cut-out, u8 has normal map, u8 colour is PNG, u8 0, u32 vertex count, u32 index count, vertices (f32 x, y, z,
nx, ny, nz, u, v; v = 0 at the top of the picture), indices (u32). gfx/ModelLib.cpp reads it.
"""
import os
import struct
import sys

import bpy
import numpy as np

argv = sys.argv[sys.argv.index("--") + 1:]
src, out_dir, name, budget = argv[0], argv[1], argv[2], int(argv[3])
LOD = "lod" in argv[4:]   # write only name_lod.mdl (it uses name's textures)
ROT90 = "rot90" in argv[4:]  # source length along -Y, destination length along +X
ROTATE = next((int(flag[7:]) for flag in argv[4:] if flag.startswith("rotate=")), 90 if ROT90 else 0)
ONLY = next((flag[5:] for flag in argv[4:] if flag.startswith("only=")), None)
NORMAL_SIZE = 512
COLOR_SIZE = 512

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
if ONLY:
    objs = [o for o in objs if o.name == ONLY]
    for other in [o for o in bpy.context.scene.objects if o.type == "MESH" and o not in objs]:
        bpy.data.objects.remove(other, do_unlink=True)
if not objs:
    print("no meshes in", src)
    sys.exit(2)
bpy.ops.object.select_all(action="DESELECT")
for o in objs:
    o.select_set(True)
bpy.context.view_layer.objects.active = objs[0]
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
if len(objs) > 1:
    bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
if ROTATE:
    from mathutils import Matrix
    ob.matrix_world = Matrix.Rotation(ROTATE * 0.017453292519943295, 4, "Z") @ ob.matrix_world
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

# glTF meshes come split along every UV seam and hard edge: weld them first, or the reduction stalls at the seams.
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.remove_doubles(threshold=1e-5)
bpy.ops.object.mode_set(mode="OBJECT")
def is_cutout(mi):
    mat = ob.data.materials[mi] if mi < len(ob.data.materials) else None
    if not (mat and mat.use_nodes):
        return False
    bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
    return bool(bsdf and bsdf.inputs["Alpha"].is_linked)




CARDS = None   # leaf cards standing in for a crown of real leaves: (vertices, indices), see leaf_cards()


def leaf_cards(m, co, leaf_vert_mask, leaf_poly_mask, lv, ls, lt, tex_index):
    """A crown of millions of real leaves cannot be drawn in a game. Photograph one clump of them (an orthographic
    render with a clear background -> name_<tex_index>_c.png) and build the crown from flat cards carrying that
    picture, one at each of a sample of the places the real leaves were, turned every way."""
    global CARDS
    import bmesh
    import math
    pts = co[leaf_vert_mask]
    centre = pts.mean(axis=0)
    height = co[:, 2].max() - co[:, 2].min()
    # A small shrub still needs a useful clump in the photograph. Five percent of
    # its height can be only a few centimetres and capture almost no leaves.
    radius = max(0.12, 0.05 * height)
    seed_pt = pts[len(pts) // 2]
    if not LOD:
        # The clump: the leaf polygons round one leaf, as an object of their own, rendered from the side.
        near_v = leaf_vert_mask & (np.linalg.norm(co - seed_pt, axis=1) < radius)
        dup = ob.copy()
        dup.data = m.copy()
        bpy.context.scene.collection.objects.link(dup)
        bm = bmesh.new()
        bm.from_mesh(dup.data)
        bm.verts.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[v for v, k in zip(bm.verts, near_v.tolist()) if not k], context="VERTS")
        bm.to_mesh(dup.data)
        bm.free()
        scene = bpy.context.scene
        ob.hide_render = True
        cam = bpy.data.cameras.new("clump")
        cam.type = "ORTHO"
        cam.ortho_scale = radius * 2
        cam_ob = bpy.data.objects.new("clump", cam)
        cam_ob.location = (seed_pt[0], seed_pt[1] - radius * 4, seed_pt[2])
        cam_ob.rotation_euler = (math.radians(90), 0, 0)
        scene.collection.objects.link(cam_ob)
        scene.camera = cam_ob
        world = bpy.data.worlds.new("w")
        world.use_nodes = True
        background = world.node_tree.nodes["Background"]
        background.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
        background.inputs["Strength"].default_value = 1.6
        scene.world = world
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.samples = 16
        scene.render.film_transparent = True
        scene.render.resolution_x = scene.render.resolution_y = 512
        scene.render.image_settings.file_format = "PNG"
        scene.render.image_settings.color_mode = "RGBA"
        scene.render.filepath = os.path.join(out_dir, "%s_cards.png" % name)
        bpy.ops.render.render(write_still=True)
        ob.hide_render = False
        bpy.data.objects.remove(dup)
        bpy.data.objects.remove(cam_ob)
    count = 500 if LOD else 1500
    size = radius * (1.2 if LOD else 0.7)
    step = max(1, len(pts) // count)
    verts, idx = [], []
    for n, c in enumerate(pts[::step][:count]):
        h = (n * 2654435761) & 0xFFFFFF
        yaw = (h & 0xFFF) / 4096.0 * 6.2831853
        tilt = (((h >> 12) & 0xFFF) / 4096.0 - 0.5) * 1.4
        s = size * (0.8 + 0.4 * ((h >> 4) & 0xFF) / 255.0)
        u = (math.cos(yaw) * s, math.sin(yaw) * s, 0.0)
        v = (-math.sin(yaw) * math.sin(tilt) * s, math.cos(yaw) * math.sin(tilt) * s, math.cos(tilt) * s)
        # Lit like a round crown: the card's normal points out from the middle of the crown, and up a little.
        out = c - centre
        out = out / max(1e-6, np.linalg.norm(out)) * 0.7 + np.array([0, 0, 0.3])
        out = out / np.linalg.norm(out)
        base = len(verts)
        for su, sv, tu, tv in ((-1, -1, 0, 1), (1, -1, 1, 1), (1, 1, 1, 0), (-1, 1, 0, 0)):
            verts.append((c[0] + u[0] * su + v[0] * sv, c[1] + u[1] * su + v[1] * sv, c[2] + u[2] * su + v[2] * sv,
                          out[0], out[1], out[2], tu, tv))
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    CARDS = (verts, idx)


def reduce_to_budget():
    """Bring the model down to about `budget` triangles, material by material. A solid part (a trunk, a crate: a
    few connected pieces) is reduced by edge collapse. A scattered part (film-quality trees are millions of separate
    leaves and twigs, which collapse cannot merge) is thinned first: leaves keep a random share of their pieces,
    each enlarged about its own middle so the crown stays as full; twigs keep their largest pieces."""
    import bmesh
    m = ob.data
    nv, npoly = len(m.vertices), len(m.polygons)
    nmat = max(1, len(m.materials))
    mi = np.empty(npoly, np.int32)
    m.polygons.foreach_get("material_index", mi)
    targets = {}
    if npoly > budget * 2:
        parent = list(range(nv))

        def find(a):
            root = a
            while parent[root] != root:
                root = parent[root]
            while parent[a] != root:
                parent[a], a = root, parent[a]
            return root

        ev = np.empty(len(m.edges) * 2, np.int32)
        m.edges.foreach_get("vertices", ev)
        for k in range(0, len(ev), 2):
            a, b = find(int(ev[k])), find(int(ev[k + 1]))
            if a != b:
                parent[a] = b
        vroot = np.fromiter((find(i) for i in range(nv)), np.int64, nv)
        ls = np.empty(npoly, np.int32)
        m.polygons.foreach_get("loop_start", ls)
        lt = np.empty(npoly, np.int32)
        m.polygons.foreach_get("loop_total", lt)
        lv = np.empty(len(m.loops), np.int32)
        m.loops.foreach_get("vertex_index", lv)
        proot = vroot[lv[ls]]
        ptris = lt - 2
        info = {}
        for k in range(nmat):
            sel = mi == k
            if not sel.any():
                continue
            roots, inv = np.unique(proot[sel], return_inverse=True)
            sizes = np.bincount(inv, weights=ptris[sel]).astype(np.int64)
            scattered = len(roots) > 20
            leafy = scattered and ("leaf" in m.materials[k].name.lower() or "leaves" in m.materials[k].name.lower()
                                   or is_cutout(k))
            info[k] = (sel, roots, sizes, scattered, leafy)
        weight = {k: (2.0 if v[4] else 1.5 if v[3] else 1.0) for k, v in info.items()}
        total_w = sum(weight.values())
        keep = np.ones(npoly, bool)
        co = np.empty(nv * 3, np.float64)
        m.vertices.foreach_get("co", co)
        co = co.reshape(nv, 3)
        moved = False
        for k, (sel, roots, sizes, scattered, leafy) in info.items():
            target = budget * weight[k] / total_w
            targets[k] = target
            if not scattered or sizes.sum() <= target:
                continue
            # Small scanned shrubs have actual leaf geometry and often no usable
            # alpha in their JPEG atlas. Baking them onto cards makes opaque
            # rectangles, so thin their real leaf pieces instead.
            model_height = co[:, 2].max() - co[:, 2].min()
            if leafy and model_height > 2.0 and sizes.sum() > target * 20:
                # Real leaves, far too many: cards with a picture of them instead, and the leaves themselves go.
                lmask = np.zeros(nv, bool)
                lmask[lv[np.repeat(ls[sel], 3) + np.tile(np.arange(3), int(sel.sum()))]] = True
                leaf_cards(m, co, lmask, sel, lv, ls, lt, nmat)
                keep &= ~sel
                continue
            if leafy:
                order = np.argsort((roots * 2654435761) & 0xFFFFF)   # a fixed shuffle
                goal = target
            else:
                order = np.argsort(-sizes)                           # the largest pieces
                goal = target if LOD else target * 3                  # full model keeps twig detail; LOD does not
            cum = np.cumsum(sizes[order])
            n_keep = max(1, int(np.searchsorted(cum, goal) + 1))
            kept_roots = set(roots[order[:n_keep]].tolist())
            keep &= ~sel | np.fromiter((r in kept_roots for r in proot.tolist()), bool, npoly)
            if leafy:
                grow = min(3.0, (sizes.sum() / max(1, cum[min(n_keep, len(cum)) - 1])) ** 0.5)
                kv = np.zeros(nv, bool)
                kv[np.fromiter(kept_roots, np.int64)] = True   # roots are vertex indices
                vsel = kv[vroot]
                r_u, inv_v = np.unique(vroot[vsel], return_inverse=True)
                mid = np.zeros((len(r_u), 3))
                cnt = np.bincount(inv_v, minlength=len(r_u))[:, None]
                for ax in range(3):
                    mid[:, ax] = np.bincount(inv_v, weights=co[vsel][:, ax], minlength=len(r_u))
                mid /= np.maximum(cnt, 1)
                co[vsel] = mid[inv_v] + (co[vsel] - mid[inv_v]) * grow
                moved = True
        if moved:
            m.vertices.foreach_set("co", co.ravel())
        if not keep.all():
            bm = bmesh.new()
            bm.from_mesh(m)
            bm.faces.ensure_lookup_table()
            bmesh.ops.delete(bm, geom=[f for f, k in zip(bm.faces, keep.tolist()) if not k], context="FACES")
            bm.to_mesh(m)
            bm.free()
            m.update()
            print("thinned %d polygons to %d" % (npoly, len(m.polygons)))
    # Each material on its own: triangulate, collapse to its share, then one object again.
    mats = list(m.materials)
    if len(mats) > 1:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.separate(type="MATERIAL")
        bpy.ops.object.mode_set(mode="OBJECT")
    parts = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for part in parts:
        bpy.context.view_layer.objects.active = part
        mod = part.modifiers.new("tri", "TRIANGULATE")
        bpy.ops.object.modifier_apply(modifier=mod.name)
        slot = part.data.polygons[0].material_index if part.data.polygons else 0
        material = part.data.materials[slot] if slot < len(part.data.materials) else None
        k = mats.index(material) if material in mats else 0
        target = targets.get(k, budget / max(1, len(parts)))
        for _ in range(4):
            now = len(part.data.polygons)
            if now <= target * 1.15:
                break
            mod = part.modifiers.new("dec", "DECIMATE")
            mod.ratio = max(0.01, target / now * 0.95)
            bpy.ops.object.modifier_apply(modifier=mod.name)
            if len(part.data.polygons) > now * 0.97:
                break
        if LOD and CARDS and material and "branch" in material.name.lower():
            # The scanned twigs resist edge collapse. At distance the card crown
            # hides their gaps, so keep a quarter of their final triangles.
            bm = bmesh.new()
            bm.from_mesh(part.data)
            bm.faces.ensure_lookup_table()
            bmesh.ops.delete(bm, geom=[face for i, face in enumerate(bm.faces) if i % 4 != 0], context="FACES")
            bm.to_mesh(part.data)
            bm.free()
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


ob = reduce_to_budget()
print("triangles after reduction: %d (budget %d)" % (len(ob.data.polygons), budget))
# Smooth shading with sharp edges kept where faces meet at more than about 40 degrees.
try:
    bpy.ops.object.shade_auto_smooth(angle=0.7)
except Exception:
    bpy.ops.object.shade_smooth()
me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
me.calc_loop_triangles()
try:
    corner_normals = me.corner_normals
    normal_of = lambda li: corner_normals[li].vector
except AttributeError:
    me.calc_normals_split()
    normal_of = lambda li: me.loops[li].normal
uvs = me.uv_layers.active.data if me.uv_layers.active else None

# Stand it on the ground, centred.
xs = [v.co.x for v in me.vertices] + ([v[0] for v in CARDS[0]] if CARDS else [])
ys = [v.co.y for v in me.vertices] + ([v[1] for v in CARDS[0]] if CARDS else [])
zs = [v.co.z for v in me.vertices] + ([v[2] for v in CARDS[0]] if CARDS else [])
cx, cy, z0 = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, min(zs)
size = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))


def upstream_image(socket):
    """The first image texture feeding a socket (through normal-map, separate and mix nodes)."""
    seen, todo = set(), [socket]
    while todo:
        s = todo.pop()
        for link in s.links:
            n = link.from_node
            if n in seen:
                continue
            seen.add(n)
            if n.type == "TEX_IMAGE" and n.image:
                return n.image
            todo.extend(i for i in n.inputs if i.is_linked)
    return None


def pixels(img, n):
    c = img.copy()
    c.scale(n, n)
    a = np.empty(n * n * 4, np.float32)
    c.pixels.foreach_get(a)
    bpy.data.images.remove(c)
    return a.reshape(n, n, 4)


subs = {}
for t in me.loop_triangles:
    sub = subs.setdefault(t.material_index, {"v": [], "i": [], "map": {}})
    for li in t.loops:
        co = me.vertices[me.loops[li].vertex_index].co
        nr = normal_of(li)
        uv = uvs[li].uv if uvs else (0.0, 0.0)
        key = (round(co.x, 5), round(co.y, 5), round(co.z, 5), round(nr[0], 3), round(nr[1], 3), round(nr[2], 3),
               round(uv[0], 5), round(uv[1], 5))
        idx = sub["map"].get(key)
        if idx is None:
            idx = len(sub["v"])
            sub["map"][key] = idx
            sub["v"].append((co.x - cx, co.y - cy, co.z - z0, nr[0], nr[1], nr[2], uv[0], 1.0 - uv[1]))
        sub["i"].append(idx)

os.makedirs(out_dir, exist_ok=True)
order = sorted(subs)
card_sub = None
if CARDS:
    card_sub = {"v": [(v[0] - cx, v[1] - cy, v[2] - z0) + tuple(v[3:]) for v in CARDS[0]], "i": CARDS[1]}
with open(os.path.join(out_dir, name + ("_lod.mdl" if LOD else ".mdl")), "wb") as f:
    f.write(b"FPSM" + struct.pack("<II3f", 1, len(order) + (1 if card_sub else 0), *size))
    for k, mi in enumerate(order):
        sub = subs[mi]
        mat = me.materials[mi] if mi < len(me.materials) else None
        cut = has_n = png = 0
        if mat and mat.use_nodes:
            bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
            if bsdf and LOD:
                cut = 1 if bsdf.inputs["Alpha"].is_linked else 0
                has_n = 1 if upstream_image(bsdf.inputs["Normal"]) else 0
                col = upstream_image(bsdf.inputs["Base Color"])
                png = 1 if col else 0
            elif bsdf:
                col = upstream_image(bsdf.inputs["Base Color"])
                nor = upstream_image(bsdf.inputs["Normal"])
                rgh = upstream_image(bsdf.inputs["Roughness"])
                cut = 1 if bsdf.inputs["Alpha"].is_linked else 0
                if col:
                    png = 1
                    dst = os.path.join(out_dir, "%s_%d_c.%s" % (name, k, "png" if png else "jpg"))
                    c = bpy.data.images.new("albedo", COLOR_SIZE, COLOR_SIZE, alpha=True)
                    c.pixels.foreach_set(pixels(col, COLOR_SIZE).ravel())
                    c.file_format = "PNG"
                    c.filepath_raw = dst
                    c.save()
                    bpy.data.images.remove(c)
                if nor:
                    n = pixels(nor, NORMAL_SIZE)
                    out = np.ones((NORMAL_SIZE, NORMAL_SIZE, 4), np.float32)
                    out[:, :, 0] = n[:, :, 0]
                    out[:, :, 1] = n[:, :, 1]
                    if rgh:
                        r = pixels(rgh, NORMAL_SIZE)
                        # Poly Haven packs AO, roughness, metal in R, G, B ("arm"); a plain roughness map is grey.
                        out[:, :, 2] = r[:, :, 1]
                    else:
                        out[:, :, 2] = 0.7
                    img = bpy.data.images.new("pack", NORMAL_SIZE, NORMAL_SIZE, alpha=False)
                    img.pixels.foreach_set(out.ravel())
                    img.file_format = "JPEG"
                    img.filepath_raw = os.path.join(out_dir, "%s_%d_n.jpg" % (name, k))
                    img.save(quality=92)
                    has_n = 1
        f.write(struct.pack("<4BII", cut, has_n, png, 0, len(sub["v"]), len(sub["i"])))
        f.write(np.asarray(sub["v"], np.float32).tobytes())
        f.write(np.asarray(sub["i"], np.uint32).tobytes())
if card_sub:
    # Last: cut-out, no normal map, PNG; its picture takes the sub-mesh's number like the others.
    baked = os.path.join(out_dir, "%s_cards.png" % name)
    if os.path.exists(baked):
        os.replace(baked, os.path.join(out_dir, "%s_%d_c.png" % (name, len(order))))
    with open(os.path.join(out_dir, name + ("_lod.mdl" if LOD else ".mdl")), "ab") as f:
        f.write(struct.pack("<4BII", 1, 0, 1, 0, len(card_sub["v"]), len(card_sub["i"])))
        f.write(np.asarray(card_sub["v"], np.float32).tobytes())
        f.write(np.asarray(card_sub["i"], np.uint32).tobytes())
print("per material:", {(me.materials[m].name if m < len(me.materials) else m): len(subs[m]["i"]) // 3 for m in order})
print("wrote %s: %d sub-meshes, %d triangles, size %.2f x %.2f x %.2f m" %
      (name, len(order), sum(len(subs[m]["i"]) for m in order) // 3, *size))
