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
    "steel_black": ((48, 51, 58), 0.82, 0.44, "brushed"),      # parkerized / nitrided steel
    "steel_dark": ((66, 70, 78), 0.85, 0.38, "brushed"),
    "steel": ((124, 129, 138), 0.88, 0.32, "brushed"),           # bright steel: bolts, pins
    "steel_bright": ((172, 178, 188), 0.95, 0.20, "brushed"),   # blades, polished parts
    "stainless": ((132, 137, 145), 0.86, 0.34, "brushed"),       # satin bead-blasted stainless
    "alu_black": ((44, 47, 54), 0.72, 0.46, "anodized"),         # anodized aluminium receivers
    "alu_grey": ((150, 154, 162), 0.8, 0.40, "anodized"),
    "polymer": ((44, 46, 52), 0.0, 0.68, "stipple"),            # furniture, grips
    "polymer_dark": ((34, 36, 41), 0.0, 0.74, "stipple"),
    "polymer_od": ((64, 70, 54), 0.0, 0.72, "stipple"),         # muted olive drab
    "polymer_tan": ((138, 118, 86), 0.0, 0.75, "stipple"),      # flat dark earth
    "alu_tan": ((134, 116, 84), 0.6, 0.50, "anodized"),         # FDE anodized aluminium (SCAR)
    "plum": ((86, 50, 42), 0.0, 0.58, "stipple"),                # AK-74 plum polymer
    "bakelite": ((118, 58, 34), 0.0, 0.54, "stipple"),
    "wood": ((126, 80, 44), 0.0, 0.56, "wood"),
    "wood_dark": ((96, 60, 34), 0.0, 0.58, "wood"),
    "rubber": ((32, 33, 37), 0.0, 0.88, "stipple"),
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
        self.items = []  # (solid, material, tol, ang)

    def add(self, shape, material, tol=None, ang=None):
        if material not in MATERIALS:
            raise KeyError(f"unknown material {material!r}")
        if shape is not None:
            self.items.append((shape, material, tol, ang))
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
    for step in range(8):
        groups = {}
        total = 0
        for item in part.items:
            shape, mat, it_tol, it_ang = item
            if it_tol is not None or it_ang is not None:
                use_tol = (it_tol if it_tol is not None else tol0) * (1.0 + 0.35 * step)
                use_ang = min(1.0, (it_ang if it_ang is not None else 0.4) * (1.0 + 0.20 * step))
            else:
                use_tol, use_ang = tol, ang
            v, t = _tessellate(shape, use_tol, use_ang)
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


def _bake_wear_colors(v, n, mat, base_rgb, bounds_lo, bounds_hi):
    """Computes subtle per-vertex edge wear, crevice/underside AO, and natural wood/polymer patina (uint8 RGBA)."""
    cnt = len(v)
    if cnt == 0:
        return np.zeros((0, 4), dtype=np.uint8)
    base = np.asarray(base_rgb, dtype=float)
    col = np.broadcast_to(base, (cnt, 3)).copy()

    # Weld spatially co-located vertices (0.05 mm grid) to detect hard creases / bevel edges.
    keys = np.round(v * 20.0).astype(np.int64)
    _, inv = np.unique(keys, axis=0, return_inverse=True)
    avg_n = np.zeros((inv.max() + 1, 3), dtype=float)
    np.add.at(avg_n, inv, n)
    avg_len = np.maximum(np.linalg.norm(avg_n, axis=1, keepdims=True), 1e-12)
    avg_n /= avg_len
    crease_dot = np.sum(n * avg_n[inv], axis=1)
    edge = np.clip((0.88 - crease_dot) / 0.42, 0.0, 1.0)

    span = np.maximum(bounds_hi - bounds_lo, 1.0)
    z_norm = np.clip((v[:, 2] - bounds_lo[2]) / span[2], 0.0, 1.0)
    y_abs = np.abs(v[:, 1])
    y_max = max(1.0, float(np.max(np.abs([bounds_lo[1], bounds_hi[1]]))))
    y_outer = np.clip(y_abs / y_max, 0.0, 1.0)
    exposed = np.clip(0.35 + 0.45 * y_outer + 0.35 * z_norm, 0.0, 1.0)

    # Smooth deterministic variation so wear isn't mechanical or uniform.
    wave = (0.5 + 0.5 * np.sin(v[:, 0] * 0.075 + v[:, 2] * 0.115)) * 0.65 + (
        0.5 + 0.5 * np.sin(v[:, 0] * 0.19 - v[:, 1] * 0.23 + v[:, 2] * 0.14)
    ) * 0.35

    # Smooth directional AO only: gently darken downward-facing surfaces and lift upward bevels.
    # Avoid hard per-vertex boolean cutoffs that cause diagonal shading splits across large flat receiver triangles.
    ao = np.ones(cnt, dtype=float)
    ao -= np.clip((-n[:, 2] - 0.15) / 0.85, 0.0, 1.0) * 0.16
    ao += np.clip((n[:, 2] - 0.35) / 0.65, 0.0, 1.0) * 0.06

    # Restrict metallic edge wear to bevels/chamfers/top/underside faces (|n.y| < 0.96) so large flat receiver
    # sides stay evenly lit without diagonal vertex-color averaging seams in GltfLoader.
    bevel_mask = np.clip((0.97 - np.abs(n[:, 1])) / 0.12, 0.0, 1.0)

    if mat in ("steel_black", "steel_dark", "alu_black", "steel", "stainless", "steel_bright"):
        wear_rgb = np.array([168.0, 173.0, 182.0]) if mat in ("stainless", "steel_bright") else np.array([148.0, 153.0, 163.0])
        strength = 0.22 if mat in ("steel_black", "alu_black") else 0.16 if mat == "steel_dark" else 0.14
        wear_t = np.clip(edge * bevel_mask * exposed * (0.55 + 0.45 * wave) * strength, 0.0, 0.30)[:, None]
        col = col * (1.0 - wear_t) + wear_rgb * wear_t
        col *= ao[:, None]
    elif mat in ("wood", "wood_dark"):
        warp = np.sin(v[:, 0] * 0.025 + v[:, 1] * 0.04) * 1.8 + np.cos(v[:, 0] * 0.061 - v[:, 2] * 0.03) * 0.9
        grain = 0.5 + 0.5 * np.sin((v[:, 1] * 0.18 + v[:, 2] * 0.26) + warp + v[:, 0] * 0.015)
        fine = 0.5 + 0.5 * np.sin((v[:, 1] * 0.62 + v[:, 2] * 0.78) + warp * 0.5)
        patina = 0.90 + 0.14 * grain + 0.04 * fine
        # Slight darkening on worn edges/corners and undersides.
        edge_darken = 1.0 - edge * 0.06
        col *= (patina * edge_darken * ao)[:, None]
    elif mat in ("polymer", "polymer_dark", "polymer_od", "rubber", "plum", "bakelite"):
        mod = 0.96 + 0.06 * wave
        edge_lift = edge * exposed * (0.08 if mat == "rubber" else 0.10)
        scuff_rgb = np.minimum(base * 1.45 + 14.0, 140.0)
        col = col * (mod * ao)[:, None]
        col = col * (1.0 - edge_lift[:, None]) + scuff_rgb * edge_lift[:, None]
    else:
        col *= ao[:, None]

    out = np.empty((cnt, 4), dtype=np.uint8)
    out[:, :3] = np.clip(np.round(col), 0, 255).astype(np.uint8)
    out[:, 3] = 255
    return out


class Asset:
    """kind: 'gun', 'attachment', 'melee' or 'grenade'. out_dir: the folder under assets/models it is written into."""

    def __init__(self, kind, name, out_dir, tolerance=0.15, wear=False):
        self.kind = kind
        self.name = name
        self.out_dir = out_dir
        self.tolerance = tolerance
        self.wear = wear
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
            all_verts = [v for v, _ in meshes.values() if len(v) > 0]
            if all_verts:
                merged_v = np.vstack(all_verts)
                bounds_lo, bounds_hi = merged_v.min(axis=0), merged_v.max(axis=0)
            else:
                bounds_lo, bounds_hi = np.zeros(3), np.ones(3)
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
                visual = trimesh.visual.TextureVisuals(uv=uv, material=material)
                if self.wear:
                    visual.vertex_attributes["color"] = _bake_wear_colors(v2, vn2, mat, rgb, bounds_lo, bounds_hi)
                mesh = trimesh.Trimesh(vertices=gv, faces=t2, vertex_normals=gn, process=False, visual=visual)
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
