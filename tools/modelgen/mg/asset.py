"""An asset: named parts, each a set of solids with a material, written as one .glb per part.

Each part is tessellated per material (B-rep faces keep their own vertices, so CAD creases stay sharp and curved faces
stay smooth), coarsened until it fits its triangle budget, unwrapped with xatlas and given the material's baked
texture. The game reads the base colour factor (it ignores textures); other engines get colour times texture.
"""

import io
import json
import math
import os

import numpy as np
import trimesh
from PIL import Image

from .textures import texture_for

# name: (base colour RGB 0..255, metallic, roughness, texture pattern)
MATERIALS = {
    "steel_black": ((44, 46, 52), 0.85, 0.45, "brushed"),      # parkerized / nitrided steel
    "steel_dark": ((58, 60, 66), 0.85, 0.40, "brushed"),
    "steel": ((132, 136, 146), 0.9, 0.30, "brushed"),           # bright steel: bolts, pins
    "steel_bright": ((172, 178, 188), 0.95, 0.20, "brushed"),   # blades, polished parts
    "stainless": ((150, 154, 160), 0.9, 0.28, "brushed"),       # revolver
    "alu_black": ((38, 40, 45), 0.7, 0.50, "anodized"),         # anodized aluminium receivers
    "alu_grey": ((150, 154, 162), 0.8, 0.40, "anodized"),
    "polymer": ((30, 31, 35), 0.0, 0.75, "stipple"),            # furniture, grips
    "polymer_dark": ((22, 23, 26), 0.0, 0.80, "stipple"),
    "polymer_od": ((74, 78, 58), 0.0, 0.75, "stipple"),         # olive drab
    "polymer_tan": ((138, 118, 86), 0.0, 0.75, "stipple"),      # flat dark earth
    "alu_tan": ((134, 116, 84), 0.6, 0.50, "anodized"),         # FDE anodized aluminium (SCAR)
    "plum": ((92, 48, 36), 0.0, 0.6, "stipple"),                # AK-74 plum polymer
    "bakelite": ((112, 52, 32), 0.0, 0.55, "stipple"),
    "wood": ((140, 88, 48), 0.0, 0.6, "wood"),
    "wood_dark": ((98, 60, 32), 0.0, 0.6, "wood"),
    "rubber": ((20, 20, 22), 0.0, 0.95, "stipple"),
    "brass": ((184, 146, 70), 0.9, 0.35, "brushed"),
    "copper": ((176, 110, 72), 0.9, 0.35, "brushed"),
    "glass": ((70, 120, 150), 0.1, 0.05, "plain"),              # lenses
    "glass_amber": ((170, 120, 50), 0.1, 0.05, "plain"),
    "red": ((170, 30, 28), 0.0, 0.5, "plain"),
    "red_paint": ((150, 36, 32), 0.3, 0.5, "plain"),
    "yellow": ((220, 180, 40), 0.0, 0.5, "plain"),
    "od_paint": ((72, 80, 56), 0.3, 0.6, "stipple"),            # grenade body
    "grey_paint": ((128, 132, 138), 0.5, 0.5, "anodized"),
    "fabric": ((52, 54, 46), 0.0, 1.0, "stipple"),
}

# Game axes from the modelling frame: glTF x = model y (left), glTF y = model z (up), glTF z = model x (forward).
_TO_GLTF = np.array([[0, 1, 0], [0, 0, 1], [1, 0, 0]], dtype=float) * 0.001


class Part:
    def __init__(self, name, budget):
        self.name = name
        self.budget = budget
        self.items = []  # (solid, material)

    def add(self, shape, material):
        if material not in MATERIALS:
            raise KeyError(f"unknown material {material!r}")
        if shape is not None:
            self.items.append((shape, material))
        return self


def _tessellate(shape, tol, ang):
    verts, tris = shape.tessellate(tol, ang)
    if not tris:
        return np.zeros((0, 3)), np.zeros((0, 3), dtype=np.int64)
    v = np.array([(p.X, p.Y, p.Z) for p in verts], dtype=float)
    t = np.array(tris, dtype=np.int64)
    return v, t


def _mesh_part(part, tol0):
    """Tessellates every item, coarsening the tolerance until the part fits its budget."""
    tol, ang = tol0, 0.4
    for _ in range(8):
        groups = {}
        total = 0
        for shape, mat in part.items:
            v, t = _tessellate(shape, tol, ang)
            if len(t) == 0:
                continue
            g = groups.setdefault(mat, [[], [], 0])
            g[0].append(v)
            g[1].append(t + g[2])
            g[2] += len(v)
            total += len(t)
        if total <= part.budget:
            break
        tol *= 1.7
        ang = min(1.0, ang * 1.4)
    meshes = {}
    for mat, (vs, ts, _) in groups.items():
        meshes[mat] = (np.vstack(vs), np.vstack(ts))
    return meshes, total


def _simplify(v, t, target):
    import fast_simplification
    m = trimesh.Trimesh(v, t, process=True)
    if len(m.faces) <= target:
        return m.vertices, m.faces
    ratio = 1.0 - target / len(m.faces)
    v2, t2 = fast_simplification.simplify(m.vertices.astype(np.float32), m.faces.astype(np.int32), ratio)
    # Split the vertices again wherever faces meet at a crease, so the simplified part still has sharp edges.
    sm = trimesh.graph.smooth_shade(trimesh.Trimesh(v2.astype(float), t2.astype(np.int64), process=False),
                                    angle=np.radians(35))
    return np.asarray(sm.vertices, dtype=float), np.asarray(sm.faces, dtype=np.int64)


def _uv(v, t):
    try:
        import xatlas
        vmap, idx, uvs = xatlas.parametrize(v.astype(np.float32), t.astype(np.uint32))
        return v[vmap], idx.astype(np.int64), uvs, vmap
    except Exception:
        # Box projection fallback.
        n = trimesh.Trimesh(v, t, process=False).vertex_normals
        a = np.abs(n).argmax(axis=1)
        uv = np.where(a[:, None] == 0, v[:, [1, 2]], np.where(a[:, None] == 1, v[:, [0, 2]], v[:, [0, 1]])) * 0.01
        return v, t, uv % 1.0, np.arange(len(v))


def _smooth_normals(v, t):
    """Area-weighted per-vertex normals. Vertices are split per CAD face, so creases between faces stay sharp."""
    fn = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    vn = np.zeros_like(v)
    for k in range(3):
        np.add.at(vn, t[:, k], fn)
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    return vn


class Asset:
    """kind: 'gun', 'attachment', 'melee' or 'grenade'. out_dir: the folder under assets/models it is written into."""

    def __init__(self, kind, name, out_dir, tolerance=0.15):
        self.kind = kind
        self.name = name
        self.out_dir = out_dir
        self.tolerance = tolerance
        self.parts = []
        self.align = {}
        self.notes = []

    def part(self, name, budget=3000):
        p = Part(name, budget)
        self.parts.append(p)
        return p

    def write(self, clean=True):
        os.makedirs(self.out_dir, exist_ok=True)
        written = []
        if clean:
            for f in os.listdir(self.out_dir):
                if os.path.splitext(f)[1].lower() in (".gltf", ".glb", ".bin") and not f.startswith("_"):
                    os.remove(os.path.join(self.out_dir, f))
        report = {"name": self.name, "kind": self.kind, "parts": {}}
        for p in self.parts:
            if not p.items:
                continue
            meshes, total = _mesh_part(p, self.tolerance)
            scene = trimesh.Scene()
            tris = 0
            for mat, (v, t) in meshes.items():
                if len(meshes) and total > p.budget:
                    share = max(8, int(p.budget * len(t) / total))
                    v, t = _simplify(v, t, share)
                vn = _smooth_normals(v, t)
                v2, t2, uv, vmap = _uv(v, t)
                vn2 = vn[vmap]
                rgb, metal, rough, pattern = MATERIALS[mat]
                material = trimesh.visual.material.PBRMaterial(
                    name=mat, baseColorFactor=[c / 255.0 for c in rgb] + [1.0], metallicFactor=metal,
                    roughnessFactor=rough, baseColorTexture=texture_for(pattern))
                gv = v2 @ _TO_GLTF.T
                gn = vn2 @ _TO_GLTF.T * 1000.0
                mesh = trimesh.Trimesh(vertices=gv, faces=t2, vertex_normals=gn, process=False,
                                       visual=trimesh.visual.TextureVisuals(uv=uv, material=material))
                scene.add_geometry(mesh, geom_name=f"{p.name}_{mat}")
                tris += len(t2)
            path = os.path.join(self.out_dir, f"{p.name}.glb")
            scene.export(path, file_type="glb")
            written.append(path)
            report["parts"][p.name] = tris
        if self.align:
            with open(os.path.join(self.out_dir, "align.txt"), "w") as f:
                for k, v in self.align.items():
                    f.write(f"{k} {v:g}\n")
        elif os.path.exists(os.path.join(self.out_dir, "align.txt")):
            os.remove(os.path.join(self.out_dir, "align.txt"))
        with open(os.path.join(self.out_dir, "_generated.json"), "w") as f:
            json.dump(report, f, indent=1)
        return report
