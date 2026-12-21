#!/usr/bin/env python3
"""Procedural natural prop and Estate paving generator for DEADZONE (CC0, zero external assets).

Generates game-ready FPSM v1 world models (.mdl + _lod.mdl) and PBR textures in
assets/models/world/ and assets/textures/, plus refreshed foliage card atlases
for the existing scanned deciduous trees (without touching their .mdl meshes).

Usage (from wt/props):
    source ../../env.sh
    "$MODELGEN_PYTHON" tools/generate_natural_props.py
"""

import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
WORLD_DIR = os.path.join(REPO, "assets", "models", "world")
TEX_DIR = os.path.join(REPO, "assets", "textures")


# ---------------------------------------------------------------------------
# Noise & image helpers (tileable, deterministic, numpy only)
# ---------------------------------------------------------------------------

def _hash2(ix, iy, seed):
    with np.errstate(over="ignore"):
        h = (ix.astype(np.uint32) * np.uint32(374761393)
             + iy.astype(np.uint32) * np.uint32(668265263)
             + np.uint32(seed) * np.uint32(2246822519))
        h = ((h ^ (h >> np.uint32(13))) * np.uint32(1274126177))
        h = h ^ (h >> np.uint32(16))
    return (h & np.uint32(0xFFFFFF)).astype(np.float32) / np.float32(16777216.0)


def tileable_value_noise(size, period_x, period_y, seed):
    xs = np.linspace(0, period_x, size, endpoint=False, dtype=np.float32)
    ys = np.linspace(0, period_y, size, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(xs, ys)
    ix = np.floor(gx).astype(np.int32)
    iy = np.floor(gy).astype(np.int32)
    fx = gx - ix
    fy = gy - iy
    ux = fx * fx * (3.0 - 2.0 * fx)
    uy = fy * fy * (3.0 - 2.0 * fy)
    ix0 = np.mod(ix, period_x)
    ix1 = np.mod(ix + 1, period_x)
    iy0 = np.mod(iy, period_y)
    iy1 = np.mod(iy + 1, period_y)
    v00 = _hash2(ix0, iy0, seed)
    v10 = _hash2(ix1, iy0, seed)
    v01 = _hash2(ix0, iy1, seed)
    v11 = _hash2(ix1, iy1, seed)
    a = v00 + (v10 - v00) * ux
    b = v01 + (v11 - v01) * ux
    return a + (b - a) * uy


def tileable_fbm(size, px, py, seed, octaves=5, persistence=0.5):
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    for i in range(octaves):
        acc += amp * tileable_value_noise(size, px << i, py << i, seed + i * 31)
        norm += amp
        amp *= persistence
    return acc / norm


def height_to_normal(height, strength, directx=False):
    """Wrap-aware central-difference height-to-normal conversion.

    directx=False -> OpenGL (+Y up, used by .mdl _n.jpg)
    directx=True  -> DirectX (+Y down image, used by assets/textures/_normal.png)
    """
    dhdx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * (0.5 * strength)
    dhdy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * (0.5 * strength)
    nx = -dhdx
    ny = -dhdy if directx else dhdy
    nz = np.ones_like(height)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-12)
    out = np.stack([
        np.clip((nx * inv_len) * 0.5 + 0.5, 0.0, 1.0),
        np.clip((ny * inv_len) * 0.5 + 0.5, 0.0, 1.0),
        np.clip((nz * inv_len) * 0.5 + 0.5, 0.0, 1.0),
    ], axis=-1)
    return (out * 255.0 + 0.5).astype(np.uint8)


def save_packed_normal_rough(path, height, rough, strength):
    """Write FPSM _n.jpg: R/G OpenGL tangent normal, B roughness (matching convert_world_model.py)."""
    nrm = height_to_normal(height, strength, directx=False)
    packed = np.empty_like(nrm)
    packed[..., 0] = nrm[..., 0]
    packed[..., 1] = nrm[..., 1]
    packed[..., 2] = (np.clip(rough, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    Image.fromarray(packed, mode="RGB").save(path, quality=92)


def dilate_rgb_into_transparent(rgba, passes=12):
    """Bleed opaque leaf RGB outward into alpha==0 pixels to prevent mip/bilinear halos."""
    arr = np.asarray(rgba, dtype=np.float32).copy()
    alpha = arr[..., 3]
    valid = alpha > 16.0
    rgb = arr[..., :3]
    # Zero out RGB where invalid so neighbor averaging ignores white/black background
    rgb[~valid] = 0.0
    w = valid.astype(np.float32)
    for _ in range(passes):
        if valid.all():
            break
        num = np.zeros_like(rgb)
        den = np.zeros_like(w)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                rw = np.roll(np.roll(w, dy, axis=0), dx, axis=1)
                rr = np.roll(np.roll(rgb, dy, axis=0), dx, axis=1)
                num += rr
                den += rw
        fill = (~valid) & (den > 0.0)
        if not fill.any():
            break
        rgb[fill] = num[fill] / den[fill, None]
        w[fill] = 1.0
        valid[fill] = True
    # Fall back any remaining pixels to average valid color
    if (~valid).any() and valid.any():
        mean_c = rgb[valid].mean(axis=0)
        rgb[~valid] = mean_c
    arr[..., :3] = np.clip(rgb, 0.0, 255.0)
    return Image.fromarray(arr.astype(np.uint8), mode="RGBA")


def apply_edge_alpha_fade(img, margin_px=24):
    arr = np.asarray(img, dtype=np.float32).copy()
    h, w = arr.shape[:2]
    ys = np.arange(h, dtype=np.float32)
    xs = np.arange(w, dtype=np.float32)
    wy = np.clip(np.minimum(ys, h - 1 - ys) / margin_px, 0.0, 1.0)
    wx = np.clip(np.minimum(xs, w - 1 - xs) / margin_px, 0.0, 1.0)
    mask = (wy[:, None] * wx[None, :])
    mask = mask * mask * (3.0 - 2.0 * mask)
    arr[..., 3] *= mask
    return Image.fromarray(arr.astype(np.uint8), mode="RGBA")


# ---------------------------------------------------------------------------
# FPSM v1 mesh builder and writer
# ---------------------------------------------------------------------------

def _norm3(v):
    v = np.asarray(v, dtype=np.float64)
    l = np.linalg.norm(v)
    return v / l if l > 1e-10 else np.array([0.0, 0.0, 1.0])


class SubMesh:
    def __init__(self, cut=False, has_normal=True, png=True):
        self.cut = bool(cut)
        self.has_normal = bool(has_normal)
        self.png = bool(png)
        self.verts = []   # (x, y, z, nx, ny, nz, u, v)
        self.idx = []     # flat uint32 triangle indices

    def add_vert(self, p, n, uv):
        u = float(np.clip(uv[0], 0.004, 0.996))
        v = float(np.clip(uv[1], 0.004, 0.996))
        nn = _norm3(n)
        self.verts.append((
            float(p[0]), float(p[1]), float(p[2]),
            float(nn[0]), float(nn[1]), float(nn[2]),
            u, v,
        ))
        return len(self.verts) - 1

    def add_tri(self, a, b, c):
        self.idx.extend((int(a), int(b), int(c)))

    def add_quad(self, a, b, c, d):
        self.idx.extend((int(a), int(b), int(c), int(a), int(c), int(d)))

    def add_card(self, c, u_vec, v_vec, normal, u0=0.005, u1=0.995, v0=0.005, v1=0.995):
        c = np.asarray(c, dtype=np.float64)
        u_vec = np.asarray(u_vec, dtype=np.float64)
        v_vec = np.asarray(v_vec, dtype=np.float64)
        p0 = c - u_vec - v_vec
        p1 = c + u_vec - v_vec
        p2 = c + u_vec + v_vec
        p3 = c - u_vec + v_vec
        i0 = self.add_vert(p0, normal, (u0, v1))
        i1 = self.add_vert(p1, normal, (u1, v1))
        i2 = self.add_vert(p2, normal, (u1, v0))
        i3 = self.add_vert(p3, normal, (u0, v0))
        self.add_quad(i0, i1, i2, i3)


def write_mdl(path, submeshes, recenter=True, shift=None):
    """Write FPSM v1 .mdl. Returns (sx, sy, sz, shift_used)."""
    all_pts = []
    for sm in submeshes:
        for v in sm.verts:
            all_pts.append(v[:3])
    pts = np.asarray(all_pts, dtype=np.float64)
    if shift is None:
        if recenter:
            cx = 0.5 * (pts[:, 0].min() + pts[:, 0].max())
            cy = 0.5 * (pts[:, 1].min() + pts[:, 1].max())
            z0 = pts[:, 2].min()
            shift = np.array([cx, cy, z0], dtype=np.float64)
        else:
            shift = np.zeros(3, dtype=np.float64)
    pts_s = pts - shift
    sx = float(max(1e-3, pts_s[:, 0].max() - pts_s[:, 0].min()))
    sy = float(max(1e-3, pts_s[:, 1].max() - pts_s[:, 1].min()))
    sz = float(max(1e-3, pts_s[:, 2].max() - pts_s[:, 2].min()))

    with open(path, "wb") as f:
        f.write(b"FPSM")
        f.write(struct.pack("<II3f", 1, len(submeshes), sx, sy, sz))
        for sm in submeshes:
            nv = len(sm.verts)
            ni = len(sm.idx)
            f.write(struct.pack("<4BII", int(sm.cut), int(sm.has_normal), int(sm.png), 0, nv, ni))
            arr = np.asarray(sm.verts, dtype=np.float32)
            arr[:, 0] -= np.float32(shift[0])
            arr[:, 1] -= np.float32(shift[1])
            arr[:, 2] -= np.float32(shift[2])
            f.write(arr.tobytes())
            f.write(np.asarray(sm.idx, dtype=np.uint32).tobytes())
    return (sx, sy, sz), shift


def add_tube(sm, points, radii, radial_segs, uv_v0=0.01, uv_v1=0.99, rib_fn=None, cap_end=False,
             uv_u_reps=1.0, base_flare=0.0, root_lobes=5, seed=0):
    """Build a smooth oriented tube along a 3D polyline with seam-duplicated UVs."""
    pts = [np.asarray(p, dtype=np.float64) for p in points]
    n_rings = len(pts)
    # Compute smooth parallel-transport frames
    tangents = []
    for i in range(n_rings):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == n_rings - 1:
            t = pts[-1] - pts[-2]
        else:
            t = pts[i + 1] - pts[i - 1]
        tangents.append(_norm3(t))

    t0 = tangents[0]
    ref = np.array([1.0, 0.0, 0.0]) if abs(t0[0]) < 0.85 else np.array([0.0, 1.0, 0.0])
    e1 = _norm3(np.cross(t0, ref))
    e2 = _norm3(np.cross(t0, e1))
    frames = [(e1, e2)]
    for i in range(1, n_rings):
        prev_t = tangents[i - 1]
        cur_t = tangents[i]
        axis = np.cross(prev_t, cur_t)
        sin_a = np.linalg.norm(axis)
        if sin_a > 1e-6:
            axis /= sin_a
            cos_a = float(np.clip(np.dot(prev_t, cur_t), -1.0, 1.0))
            angle = math.atan2(sin_a, cos_a)
            def rot(v):
                return (v * math.cos(angle)
                        + np.cross(axis, v) * math.sin(angle)
                        + axis * np.dot(axis, v) * (1.0 - math.cos(angle)))
            e1 = _norm3(rot(e1))
            e2 = _norm3(np.cross(cur_t, e1))
        frames.append((e1, e2))

    # Cumulative arc length for even UV V
    arc = [0.0]
    for i in range(1, n_rings):
        arc.append(arc[-1] + float(np.linalg.norm(pts[i] - pts[i - 1])))
    total_arc = max(arc[-1], 1e-5)

    rings = []
    for i in range(n_rings):
        p = pts[i]
        r_base = float(radii[i])
        t_frac = arc[i] / total_arc
        v_coord = uv_v1 + (uv_v0 - uv_v1) * t_frac   # v=1 bottom, v=0 top
        e1, e2 = frames[i]
        ring_pos = []
        ring_uv = []
        for s in range(radial_segs + 1):
            theta = 2.0 * math.pi * (s % radial_segs) / radial_segs
            rad_mul = 1.0
            if rib_fn is not None:
                rad_mul = rib_fn(theta, t_frac)
            if base_flare > 0.0 and t_frac < 0.28:
                f = (1.0 - t_frac / 0.28)
                f = f * f
                flute = 0.55 + 0.45 * math.cos(root_lobes * theta + seed * 0.7)
                rad_mul += base_flare * f * flute
            r = max(1e-4, r_base * rad_mul)
            pos = p + (e1 * math.cos(theta) + e2 * math.sin(theta)) * r
            u_raw = (s / radial_segs) * uv_u_reps
            if uv_u_reps == 1.0:
                u_coord = 0.005 + 0.990 * u_raw
            else:
                u_coord = 0.005 + 0.990 * (u_raw if u_raw <= 1.0 else (u_raw - math.floor(u_raw)))
            ring_pos.append(pos)
            ring_uv.append((u_coord, v_coord))
        rings.append((ring_pos, ring_uv))

    # Compute vertex normals from local grid (finite differences across ring & theta)
    base_idx = []
    for i in range(n_rings):
        row = []
        rp, ruv = rings[i]
        for s in range(radial_segs + 1):
            s_prev = (s - 1) % radial_segs
            s_next = (s + 1) % radial_segs
            d_th = rp[s_next] - rp[s_prev]
            i_prev = max(0, i - 1)
            i_next = min(n_rings - 1, i + 1)
            d_z = rings[i_next][0][s] - rings[i_prev][0][s]
            n = np.cross(d_th, d_z)
            if np.linalg.norm(n) < 1e-10:
                n = rp[s] - pts[i]
            # Ensure normal points outward from tube axis
            if np.dot(n, rp[s] - pts[i]) < 0:
                n = -n
            row.append(sm.add_vert(rp[s], n, ruv[s]))
        base_idx.append(row)

    for i in range(n_rings - 1):
        for s in range(radial_segs):
            a = base_idx[i][s]
            b = base_idx[i][s + 1]
            c = base_idx[i + 1][s + 1]
            d = base_idx[i + 1][s]
            sm.add_quad(a, b, c, d)

    if cap_end:
        tip = pts[-1] + tangents[-1] * (radii[-1] * 0.35)
        ci = sm.add_vert(tip, tangents[-1], (0.5, uv_v0))
        for s in range(radial_segs):
            sm.add_tri(base_idx[-1][s], base_idx[-1][s + 1], ci)


def compute_box_bounds(submeshes):
    pts = np.asarray([v[:3] for sm in submeshes for v in sm.verts], dtype=np.float64)
    return (
        float(pts[:, 0].max() - pts[:, 0].min()),
        float(pts[:, 1].max() - pts[:, 1].min()),
        float(pts[:, 2].max() - pts[:, 2].min()),
    )


# ---------------------------------------------------------------------------
# 1. Conifer Bark & Dense Needle Bough Textures + Models (#893, #1162)
# ---------------------------------------------------------------------------

def generate_pine_bark_textures(prefix, size=512, seed=101):
    # Crisp flaky pine/spruce bark plates with sharp dark vertical fissures — zero horizontal banding.
    plates = tileable_fbm(size, 8, 3, seed, octaves=5, persistence=0.60)
    fissures = tileable_fbm(size, 24, 5, seed + 19, octaves=4, persistence=0.62)
    flakes = tileable_fbm(size, 40, 14, seed + 37, octaves=4, persistence=0.64)
    micro = tileable_fbm(size, 96, 48, seed + 47, octaves=2, persistence=0.55)
    xs = np.linspace(0, 1, size, endpoint=False, dtype=np.float32)
    ys = np.linspace(0, 1, size, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(xs, ys)

    # Wandering vertical fissures (ridge noise: abs(noise - 0.5) sharpened into deep narrow cracks)
    warp_x = (tileable_fbm(size, 5, 4, seed + 71, octaves=3) - 0.5) * 0.065
    ridge1 = np.abs(np.sin((gx + warp_x) * 2.0 * math.pi * 13.0 + flakes * 1.4))
    ridge2 = np.abs(np.sin((gx - warp_x * 0.7) * 2.0 * math.pi * 27.0 + plates * 2.2))
    crack = np.clip((np.minimum(ridge1, 0.35 + 0.65 * ridge2) - 0.09) / 0.24, 0.0, 1.0)
    crack = crack * crack * (3.0 - 2.0 * crack)

    # Irregular flaky bark plate edges (stronger horizontally broken crevices at varied scales, never periodic bands)
    plate_step = np.clip((fissures - 0.32) * 3.4, 0.0, 1.0)
    plate_step = np.where(plate_step < 0.25, plate_step * 0.4, 0.10 + (plate_step - 0.25) * 1.2)
    fine_grain = np.clip(0.5 + (micro - 0.5) * 1.8, 0.0, 1.0)
    height = np.clip(0.14 + 0.50 * crack * plate_step + 0.22 * flakes + 0.14 * fine_grain, 0.0, 1.0)

    # Flaky warm grey-brown / russet pine bark colour
    plate_tint = np.clip(flakes * 1.3 - 0.15, 0.0, 1.0)
    base_r = 0.24 + 0.19 * plates + 0.10 * plate_tint + 0.07 * (fine_grain - 0.5)
    base_g = 0.19 + 0.13 * plates + 0.07 * plate_tint + 0.06 * (fine_grain - 0.5)
    base_b = 0.15 + 0.09 * plates + 0.04 * plate_tint + 0.05 * (fine_grain - 0.5)
    crevice = 0.30 + 0.70 * np.clip(crack * 0.7 + plate_step * 0.45, 0.0, 1.0)
    rgb = np.stack([base_r * crevice, base_g * crevice, base_b * crevice], axis=-1)

    # Subtle weathered grey lichen flecks and basal soil/moss darkening near z = 0 (v near 1)
    lichen = np.clip((tileable_fbm(size, 18, 12, seed + 88, octaves=3) - 0.67) * 5.0, 0.0, 1.0) * crack * 0.35
    rgb[..., 0] = rgb[..., 0] * (1.0 - lichen) + 0.46 * lichen
    rgb[..., 1] = rgb[..., 1] * (1.0 - lichen) + 0.48 * lichen
    rgb[..., 2] = rgb[..., 2] * (1.0 - lichen) + 0.40 * lichen

    basal = np.clip((gy - 0.76) / 0.24, 0.0, 1.0)
    basal_noise = tileable_fbm(size, 12, 6, seed + 93, octaves=3)
    moss = basal * np.clip((basal_noise - 0.34) * 2.4, 0.0, 1.0) * 0.58
    rgb[..., 0] = rgb[..., 0] * (1.0 - 0.40 * basal) * (1.0 - moss) + 0.13 * moss
    rgb[..., 1] = rgb[..., 1] * (1.0 - 0.35 * basal) * (1.0 - moss) + 0.19 * moss
    rgb[..., 2] = rgb[..., 2] * (1.0 - 0.42 * basal) * (1.0 - moss) + 0.09 * moss

    rgb_u8 = (np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    Image.fromarray(rgb_u8, mode="RGB").save(f"{prefix}_0_c.png")

    rough = 0.84 + 0.12 * (1.0 - height) + 0.05 * (micro - 0.5)
    save_packed_normal_rough(f"{prefix}_0_n.jpg", height, rough, strength=9.5)


def generate_needle_bough_texture(path, size=512, seed=202, cool_shift=0.0):
    """Feathery evergreen pine/spruce needle spray with ~60% center coverage, transparent margins."""
    rng = np.random.default_rng(seed)
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Draw branching woody core hidden beneath dense radiating needles
    cx, cy = size * 0.5, size * 0.82
    sub_branches = []
    main_tip = (size * 0.5 + rng.uniform(-10, 10), size * 0.17)
    draw.line([cx, cy, main_tip[0], main_tip[1]], fill=(54, 42, 30, 255), width=6)

    # 13 pairs of angled side shoots forming a full lush teardrop pine bough
    n_pairs = 13
    for i in range(n_pairs):
        t = i / (n_pairs - 1)
        by = cy - t * (cy - main_tip[1])
        bx = cx + t * (main_tip[0] - cx)
        spread = (1.0 - 0.72 * t) * size * 0.36 * (0.85 + 0.3 * math.sin(t * math.pi))
        for side in (-1, 1):
            ang = math.radians(-90 + side * (56 - 24 * t) + rng.uniform(-9, 9))
            blen = spread * rng.uniform(0.72, 1.15)
            tx = bx + math.cos(ang) * blen
            ty = by + math.sin(ang) * blen
            tx = max(32.0, min(size - 32.0, tx))
            ty = max(30.0, min(size - 34.0, ty))
            draw.line([bx, by, tx, ty], fill=(56, 44, 30, 255), width=max(2, int(4 - 2 * t)))
            sub_branches.append((bx, by, tx, ty, t, side))

    # Helper to paint dense feather needles along any shoot
    def paint_needles(x0, y0, x1, y1, n_count, n_len, width_px, light_bias):
        dx = x1 - x0
        dy = y1 - y0
        length = math.hypot(dx, dy)
        if length < 1e-3:
            return
        ang_b = math.atan2(dy, dx)
        for k in range(n_count):
            t = (k + rng.uniform(0.0, 1.0)) / n_count
            px = x0 + dx * t
            py = y0 + dy * t
            for side in (-1, 1):
                spread_ang = ang_b + side * rng.uniform(0.32, 1.08)
                nl = n_len * rng.uniform(0.65, 1.28) * (0.75 + 0.35 * (1.0 - t * 0.45))
                nx = px + math.cos(spread_ang) * nl
                ny = py + math.sin(spread_ang) * nl
                # Rich dark conifer evergreen with sunlit olive-spruce tips
                tone = 0.52 + 0.48 * (0.5 * t + 0.5 * light_bias) + rng.uniform(-0.12, 0.16)
                r = int(np.clip((38 + 22 * tone - 6 * cool_shift) + rng.uniform(-5, 6), 18, 120))
                g = int(np.clip((64 + 34 * tone + 4 * cool_shift) + rng.uniform(-6, 8), 32, 155))
                b = int(np.clip((36 + 18 * tone + 12 * cool_shift) + rng.uniform(-4, 6), 18, 115))
                draw.line([px, py, nx, ny], fill=(r, g, b, 255), width=width_px)

    # First pass: deep shadowed inner bed of needles so branch cores never show bare
    for bx, by, tx, ty, t, _ in sub_branches:
        paint_needles(bx, by, tx, ty, 38, 32, 3, t * 0.25)
    paint_needles(cx, cy, main_tip[0], main_tip[1], 56, 38, 3, 0.18)

    # Second pass: dense layered mid needles
    for bx, by, tx, ty, t, _ in sub_branches:
        paint_needles(bx, by, tx, ty, 44, 26, 2, 0.25 + 0.55 * t)
    paint_needles(cx, cy, main_tip[0], main_tip[1], 52, 30, 2, 0.55)

    # Third pass: fine brighter outer shoots/tips for feathery silhouette
    for bx, by, tx, ty, t, _ in sub_branches:
        mx = 0.35 * bx + 0.65 * tx
        my = 0.35 * by + 0.65 * ty
        paint_needles(mx, my, tx, ty, 28, 19, 2, 0.72 + 0.28 * t)
    paint_needles(0.45 * cx + 0.55 * main_tip[0], 0.45 * cy + 0.55 * main_tip[1],
                  main_tip[0], main_tip[1], 32, 20, 2, 0.94)

    img = apply_edge_alpha_fade(img, margin_px=14)
    img = dilate_rgb_into_transparent(img, passes=14)
    img.save(path)


def build_conifer(name, height, base_radius, crown_radius, seed=1, lod=False):
    rng = np.random.default_rng(seed)
    trunk = SubMesh(cut=False, has_normal=True, png=True)
    foliage = SubMesh(cut=True, has_normal=False, png=True)

    n_rings = 9 if lod else 16
    radial_segs = 8 if lod else 14
    lean_x = rng.uniform(-0.10, 0.10)
    lean_y = rng.uniform(-0.10, 0.10)
    pts = []
    radii = []
    for i in range(n_rings):
        t = i / (n_rings - 1)
        z = t * (height * 0.96)
        wx = lean_x * math.sin(t * math.pi) + rng.uniform(-0.02, 0.02) * t
        wy = lean_y * math.sin(t * math.pi) + rng.uniform(-0.02, 0.02) * t
        r = base_radius * ((1.0 - t) ** 0.88) + 0.028 * (1.0 - t) + 0.015
        pts.append((wx, wy, z))
        radii.append(r)

    add_tube(trunk, pts, radii, radial_segs, uv_v0=0.01, uv_v1=0.99,
             base_flare=0.48, root_lobes=5, seed=seed, cap_end=True)

    # Golden-angle spiraled boughs (no horizontal pancake bands!)
    golden = 2.399963229728653
    n_boughs = 28 if lod else 68
    z_start = height * 0.17
    z_end = height * 0.94
    crown_center = np.array([0.0, 0.0, height * 0.56])

    for i in range(n_boughs):
        t = i / max(1, n_boughs - 1)
        z = z_start + t * (z_end - z_start) + rng.uniform(-0.05, 0.05) * (height * 0.06)
        z = max(z_start * 0.92, min(z_end, z))
        # Taper profile: slight lower swell, smooth conical upper spire
        profile = ((1.0 - t) ** 0.82) * (0.90 + 0.18 * math.sin(min(1.0, t * 1.4) * math.pi))
        reach = crown_radius * (0.24 + 0.80 * profile) * rng.uniform(0.84, 1.14)
        angle = i * golden + rng.uniform(-0.18, 0.18)
        cos_a, sin_a = math.cos(angle), math.sin(angle)
        dir_xy = np.array([cos_a, sin_a, 0.0])
        side_xy = np.array([-sin_a, cos_a, 0.0])

        # Sample trunk centre at z
        ti = (z / (height * 0.96)) * (n_rings - 1)
        idx0 = min(n_rings - 2, max(0, int(ti)))
        frac = ti - idx0
        origin = np.array(pts[idx0]) * (1.0 - frac) + np.array(pts[idx0 + 1]) * frac

        # Short concealed interior stub ONLY (20-26% of reach — hidden deep inside cards, fixes #893)
        if not lod and (i % 2 == 0) and t < 0.82:
            stub_len = reach * rng.uniform(0.18, 0.25)
            stub_end = origin + dir_xy * stub_len + np.array([0.0, 0.0, -stub_len * 0.18])
            stub_r = max(0.018, base_radius * (0.34 - 0.22 * t))
            add_tube(trunk, [origin, stub_end], [stub_r, stub_r * 0.55], 5, uv_v0=0.2, uv_v1=0.6)

        # Droop flattens toward top where boughs lift toward the sun
        droop = -0.34 + 0.42 * t
        fwd = _norm3(dir_xy + np.array([0.0, 0.0, droop]))
        up_n = _norm3(np.cross(side_xy, fwd))

        # Primary outer drooping frond (wide feathery bough)
        card_len = reach * 0.66
        card_wid = reach * (0.58 if not lod else 0.72)
        c_pos = origin + dir_xy * (reach * 0.42) + np.array([0.0, 0.0, reach * droop * 0.42])
        # Outward + upward volumetric normal
        n_vec = _norm3((c_pos - crown_center) * np.array([1.0, 1.0, 0.5]) + np.array([0.0, 0.0, 1.2]))
        foliage.add_card(c_pos, side_xy * card_wid, fwd * card_len, n_vec)

        # Crossed volume fronds (eliminate flat-card look from eye level / side / above)
        for roll_sign in (-1.0, 1.0):
            if lod and roll_sign < 0:
                continue
            pitch = math.radians(38.0 + rng.uniform(-8.0, 8.0)) * roll_sign
            u_c = _norm3(side_xy * math.cos(pitch) + up_n * math.sin(pitch))
            v_c = _norm3(fwd * 0.94 + up_n * (0.28 * roll_sign))
            off = origin + dir_xy * (reach * 0.34) + np.array([0.0, 0.0, 0.05 * roll_sign * reach])
            foliage.add_card(off, u_c * (card_wid * 0.85), v_c * (card_len * 0.88), n_vec)

    # Dense crown spire leader tuft at the top (wraps z = 0.88..1.0 * height)
    n_spire = 4 if lod else 6
    spire_base = np.array([0.0, 0.0, height * 0.91])
    spire_h = height * 0.115
    spire_w = crown_radius * 0.28
    for k in range(n_spire):
        ang = math.pi * k / n_spire
        u_s = np.array([math.cos(ang) * spire_w, math.sin(ang) * spire_w, 0.0])
        v_s = np.array([0.0, 0.0, spire_h])
        foliage.add_card(spire_base, u_s, v_s, np.array([0.0, 0.0, 1.0]))

    return [trunk, foliage]


# ---------------------------------------------------------------------------
# 2. Ribbed Saguaro / Columnar Cactus Texture + Models (#894)
# ---------------------------------------------------------------------------

def generate_cactus_textures(prefix, size=512, seed=303):
    xs = np.linspace(0, 1, size, endpoint=False, dtype=np.float32)
    ys = np.linspace(0, 1, size, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(xs, ys)
    mottle = tileable_fbm(size, 10, 6, seed, octaves=4)
    speck = tileable_fbm(size, 32, 32, seed + 23, octaves=3)

    # Align subtle painted ribs & areole/spine rows with 14 geometry ribs across U
    ribs = 14
    u_phase = (gx - 0.005) / 0.990 * ribs
    rib_cos = np.cos(u_phase * 2.0 * math.pi)
    ridge = np.clip(rib_cos * 0.5 + 0.5, 0.0, 1.0)

    # Sun-weathered desert sage-olive green: darker in troughs, waxy lighter green on ridges
    weather = tileable_fbm(size, 6, 10, seed + 51, octaves=4)
    r = 0.21 + 0.12 * ridge + 0.08 * (mottle - 0.5) + 0.05 * (weather - 0.5) + 0.03 * (speck - 0.5)
    g = 0.33 + 0.16 * ridge + 0.09 * (mottle - 0.5) + 0.05 * (weather - 0.5) + 0.03 * (speck - 0.5)
    b = 0.17 + 0.08 * ridge + 0.05 * (mottle - 0.5) + 0.04 * (weather - 0.5)

    # Natural woody corking near the base (v near 1) with irregular patchy edge
    cork = np.clip((gy - 0.80) / 0.16 + (mottle - 0.5) * 0.38, 0.0, 1.0)
    r = r * (1.0 - cork) + (0.46 + 0.09 * speck) * cork
    g = g * (1.0 - cork) + (0.40 + 0.08 * speck) * cork
    b = b * (1.0 - cork) + (0.28 + 0.06 * speck) * cork

    height = 0.22 + 0.52 * ridge + 0.14 * mottle + 0.06 * speck
    rough = (0.64 + 0.16 * (1.0 - ridge) + 0.06 * (mottle - 0.5)) * (1.0 - cork) + 0.90 * cork

    rgb = np.stack([np.clip(r, 0, 1), np.clip(g, 0, 1), np.clip(b, 0, 1)], axis=-1)
    img = Image.fromarray((rgb * 255.0 + 0.5).astype(np.uint8), mode="RGB")
    draw = ImageDraw.Draw(img)

    # Subtle vertical rows of wooly tan-grey areoles + fine delicate golden-grey spines along each rib crest
    rng_c = np.random.default_rng(seed)
    for ri in range(ribs):
        u_px = (0.005 + 0.990 * (ri / ribs)) * size
        for vi in range(30):
            v_frac = 0.04 + 0.83 * (vi / 29.0) + float(rng_c.uniform(-0.005, 0.005))
            v_px = v_frac * size
            if v_frac > 0.84:
                continue
            rad = 1.25
            for dx in (0.0, float(size)) if ri == 0 else (0.0,):
                px = u_px + dx
                draw.ellipse([px - rad, v_px - rad, px + rad, v_px + rad], fill=(168, 160, 134))
                for sp in range(5):
                    sa = sp * (2.0 * math.pi / 5.0) + ri * 0.4 + vi * 0.9 + float(rng_c.uniform(-0.2, 0.2))
                    sl = 2.6 + (sp % 2) * 1.4
                    draw.line([px, v_px, px + math.cos(sa) * sl, v_px + math.sin(sa) * sl],
                              fill=(182, 174, 146), width=1)

    img.save(f"{prefix}_0_c.png")
    save_packed_normal_rough(f"{prefix}_0_n.jpg", np.clip(height, 0, 1), np.clip(rough, 0, 1), strength=5.0)


def _cactus_arm_curve(attach_pos, azimuth, out_len, rise_h, n_pts=14):
    """Smooth realistic Saguaro elbow curve: exits horizontally, curves smoothly straight up."""
    dir_xy = np.array([math.cos(azimuth), math.sin(azimuth), 0.0])
    pts = []
    radii = []
    for i in range(n_pts):
        t = i / (n_pts - 1)
        if t < 0.48:
            # Smooth quarter-circle elbow bending outward -> upward
            ang = (t / 0.48) * (math.pi * 0.5)
            out = out_len * math.sin(ang)
            up = out_len * 0.72 * (1.0 - math.cos(ang))
        else:
            # Vertical upper column
            u = (t - 0.48) / 0.52
            out = out_len
            up = out_len * 0.72 + u * rise_h
        pts.append(attach_pos + dir_xy * out + np.array([0.0, 0.0, up]))
        # Narrow neck right at trunk junction, fuller mid-arm, rounded dome tip
        if t < 0.18:
            r_mul = 0.62 + 0.38 * (t / 0.18)
        elif t < 0.85:
            r_mul = 1.0 + 0.08 * math.sin((t - 0.18) / 0.67 * math.pi)
        else:
            u = (t - 0.85) / 0.15
            r_mul = max(0.08, math.sqrt(max(0.0, 1.0 - u * u)))
        radii.append(r_mul)
    return pts, radii


def build_cactus(variant=1, lod=False):
    sm = SubMesh(cut=False, has_normal=True, png=True)
    main_ribs = 14
    rib_segs = main_ribs * (1 if lod else 2)   # sharp crests & deep troughs when 2 segs per rib
    if variant == 1:
        height = 2.60
        base_r = 0.24
        arms = [
            (0.95, 0.18, 0.42, 0.92, 0.175),    # taller right arm
            (1.22, math.pi + 0.22, 0.36, 0.68, 0.16),  # higher left arm
        ]
    else:
        height = 2.35
        base_r = 0.23
        arms = [
            (0.85, 0.10, 0.40, 0.82, 0.165),
            (1.08, 2.25, 0.36, 0.70, 0.155),
            (1.28, 4.30, 0.33, 0.56, 0.145),
        ]

    n_main = 12 if lod else 22
    pts = []
    radii = []
    for i in range(n_main):
        t = i / (n_main - 1)
        z = t * height
        # Subtle basal taper, plump mid-column, ribbed rounded dome top
        if t < 0.86:
            r = base_r * (0.86 + 0.20 * math.sin(min(1.0, t / 0.86) * math.pi * 0.75))
        else:
            u = (t - 0.86) / 0.14
            r = base_r * 0.96 * max(0.08, math.sqrt(max(0.0, 1.0 - u * u)))
        pts.append((0.02 * math.sin(t * math.pi), 0.015 * math.cos(t * math.pi * 0.5), z))
        radii.append(r)

    def main_rib(theta, t_frac):
        fade = 1.0 if t_frac < 0.90 else max(0.15, (1.0 - t_frac) / 0.10)
        return 1.0 + fade * (0.16 * math.cos(main_ribs * theta) + 0.03 * math.cos(2 * main_ribs * theta))

    add_tube(sm, pts, radii, rib_segs, uv_v0=0.01, uv_v1=0.99, rib_fn=main_rib, cap_end=True)

    arm_ribs = 10
    arm_segs = arm_ribs * (1 if lod else 2)
    for az_z, az, out_l, rise_h, arm_r in arms:
        attach = np.array([0.0, 0.0, az_z])
        apts, amuls = _cactus_arm_curve(attach, az, out_l, rise_h, n_pts=9 if lod else 16)
        arads = [arm_r * m for m in amuls]

        def arm_rib(theta, t_frac):
            fade = 1.0 if t_frac < 0.88 else max(0.15, (1.0 - t_frac) / 0.12)
            return 1.0 + fade * (0.16 * math.cos(arm_ribs * theta) + 0.03 * math.cos(2 * arm_ribs * theta))

        add_tube(sm, apts, arads, arm_segs, uv_v0=0.03, uv_v1=0.80,
                 rib_fn=arm_rib, cap_end=True, uv_u_reps=1.0)

    return [sm]


# ---------------------------------------------------------------------------
# 3. Natural Multi-Stem Bushes (#1162 — replaces bubbly low-poly spheres)
# ---------------------------------------------------------------------------

def generate_shrub_leaf_texture(path, size=512, seed=404, style="shrub"):
    """Rich organic leaf-cluster card texture with ~60% center coverage and dilated RGB.

    style="shrub": mixed forest/olive oval broadleaf sprigs
    style="jacaranda": feathery bipinnate compound leaflets
    style="broadleaf": lush cluster of pointed glossy-matte canopy leaves
    """
    rng = np.random.default_rng(seed)
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx, cy = size * 0.5, size * 0.52

    # Hidden dark twig skeleton radiating from base/center
    n_twigs = 9 if style == "shrub" else 11
    twig_pts = []
    for i in range(n_twigs):
        ang = rng.uniform(0, 2.0 * math.pi) if style != "shrub" else math.radians(-165 + 150 * i / max(1, n_twigs - 1))
        rad = size * rng.uniform(0.24, 0.37)
        x0 = cx + rng.uniform(-16, 16)
        y0 = cy + (size * 0.16 if style == "shrub" else rng.uniform(-14, 14))
        x1 = cx + math.cos(ang) * rad
        y1 = cy + math.sin(ang) * rad
        draw.line([x0, y0, x1, y1], fill=(64, 52, 38, 255), width=3)
        twig_pts.append((x0, y0, x1, y1))

    def draw_leaf(px, py, ang, length, width, col_rgb, vein_rgb):
        pts = []
        steps = 12
        ca, sa = math.cos(ang), math.sin(ang)
        for k in range(steps):
            t = k / steps * 2.0 * math.pi
            u = math.cos(t) * length * 0.5
            # Pointed tip, slightly broader base
            s_fac = 1.0 - 0.30 * math.cos(t)
            v = math.sin(t) * width * 0.5 * s_fac
            pts.append((px + u * ca - v * sa, py + u * sa + v * ca))
        draw.polygon(pts, fill=col_rgb + (255,))
        # Subtle midrib vein
        bx = px - length * 0.42 * ca
        by = py - length * 0.42 * sa
        tx = px + length * 0.42 * ca
        ty = py + length * 0.42 * sa
        draw.line([bx, by, tx, ty], fill=vein_rgb + (255,), width=1)

    if style == "jacaranda":
        # Fill interior softly so twigs never show as a bare ring in the middle
        for i in range(18):
            ang = rng.uniform(0, 2.0 * math.pi)
            rr = rng.uniform(0.0, size * 0.14)
            px, py = cx + math.cos(ang) * rr, cy + math.sin(ang) * rr
            la = rng.uniform(0, 2.0 * math.pi)
            draw_leaf(px, py, la, rng.uniform(28, 42), rng.uniform(13, 19), (42, 68, 30), (58, 84, 40))
        # Lush compound fern-like fronds of tiny paired oval leaflets
        for i in range(44):
            ang = rng.uniform(0, 2.0 * math.pi)
            rr = math.sqrt(rng.uniform(0.0, 1.0)) * size * 0.28
            bx = cx + math.cos(ang) * rr * 0.55
            by = cy + math.sin(ang) * rr * 0.55
            fang = ang + rng.uniform(-0.7, 0.7)
            flen = rng.uniform(80, 130)
            ex = bx + math.cos(fang) * flen
            ey = by + math.sin(fang) * flen
            ex = max(40, min(size - 40, ex))
            ey = max(40, min(size - 40, ey))
            draw.line([bx, by, ex, ey], fill=(60, 68, 38, 255), width=2)
            tone = rng.uniform(0.65, 1.15)
            for k in range(9):
                t = (k + 0.5) / 9.0
                px = bx + (ex - bx) * t
                py = by + (ey - by) * t
                ll = (26 + 10 * math.sin(t * math.pi)) * rng.uniform(0.85, 1.15)
                lw = ll * 0.42
                for side in (-1, 1):
                    la = fang + side * 1.12
                    r = int(np.clip(58 * tone + rng.uniform(-8, 10), 28, 130))
                    g = int(np.clip(92 * tone + rng.uniform(-8, 14), 48, 175))
                    b = int(np.clip(40 * tone + rng.uniform(-6, 8), 22, 105))
                    draw_leaf(px + math.cos(la) * ll * 0.45, py + math.sin(la) * ll * 0.45,
                              la, ll, lw, (r, g, b), (min(255, r + 16), min(255, g + 18), min(255, b + 10)))
    else:
        n_leaves = 195 if style == "shrub" else 190
        for i in range(n_leaves):
            depth = i / n_leaves  # paint dark interior first, sunlit outer tips last
            if style == "shrub" and i < 120:
                tx0, ty0, tx1, ty1 = twig_pts[i % len(twig_pts)]
                t = rng.uniform(0.10, 1.05)
                px = tx0 + (tx1 - tx0) * t + rng.uniform(-34, 34)
                py = ty0 + (ty1 - ty0) * t + rng.uniform(-34, 34)
            elif style == "broadleaf" and i < 45:
                ang = rng.uniform(0, 2.0 * math.pi)
                rr = math.sqrt(rng.uniform(0.0, 1.0)) * size * 0.16
                px = cx + math.cos(ang) * rr
                py = cy + math.sin(ang) * rr
            else:
                ang = rng.uniform(0, 2.0 * math.pi)
                rr = math.sqrt(rng.uniform(0.0, 1.0)) * size * 0.37
                px = cx + math.cos(ang) * rr
                py = cy + math.sin(ang) * rr
            px = max(46, min(size - 46, px))
            py = max(46, min(size - 46, py))
            la = rng.uniform(0, 2.0 * math.pi)
            if style == "shrub":
                ll = rng.uniform(44, 72)
                lw = ll * rng.uniform(0.42, 0.56)
                tone = 0.62 + 0.56 * depth + rng.uniform(-0.10, 0.12)
                r = int(np.clip(56 * tone + rng.uniform(-6, 8), 26, 128))
                g = int(np.clip(82 * tone + rng.uniform(-6, 12), 40, 160))
                b = int(np.clip(42 * tone + rng.uniform(-5, 6), 20, 100))
            else:
                ll = rng.uniform(54, 86)
                lw = ll * rng.uniform(0.36, 0.48)
                tone = 0.65 + 0.55 * depth + rng.uniform(-0.10, 0.14)
                r = int(np.clip(64 * tone + rng.uniform(-6, 10), 28, 136))
                g = int(np.clip(90 * tone + rng.uniform(-6, 14), 44, 166))
                b = int(np.clip(42 * tone + rng.uniform(-5, 6), 20, 105))
            draw_leaf(px, py, la, ll, lw, (r, g, b),
                      (min(255, r + 18), min(255, g + 22), min(255, b + 12)))

    img = apply_edge_alpha_fade(img, margin_px=18)
    img = dilate_rgb_into_transparent(img, passes=14)
    img.save(path)


def build_bush(variant=1, lod=False):
    rng = np.random.default_rng(500 + variant * 17)
    stems = SubMesh(cut=False, has_normal=True, png=True)
    foliage = SubMesh(cut=True, has_normal=False, png=True)

    rx = 0.90 if variant == 1 else 0.80
    ry = 0.84 if variant == 1 else 0.82
    h = 1.28 if variant == 1 else 1.40
    center = np.array([0.0, 0.0, h * 0.46])

    n_stems = 5 if lod else 8
    golden = 2.399963229728653
    for i in range(n_stems):
        ang = i * golden + rng.uniform(-0.22, 0.22)
        reach = rng.uniform(0.32, 0.58)
        p0 = np.array([math.cos(ang) * 0.05, math.sin(ang) * 0.05, 0.0])
        p1 = np.array([math.cos(ang) * rx * reach * 0.55, math.sin(ang) * ry * reach * 0.55, h * rng.uniform(0.28, 0.42)])
        p2 = np.array([math.cos(ang) * rx * reach * 0.85, math.sin(ang) * ry * reach * 0.85, h * rng.uniform(0.50, 0.72)])
        add_tube(stems, [p0, p1, p2], [0.036, 0.025, 0.013], 5 if lod else 6, uv_v0=0.1, uv_v1=0.95)

    # Dense crossed foliage cards from z = 0.02*h up to top — zero spheres!
    n_clusters = 28 if lod else 68
    for k in range(n_clusters):
        t = k / max(1, n_clusters - 1)
        ang = k * golden + rng.uniform(-0.3, 0.3)
        # Concentrate density in lower/mid grounded skirt and natural asymmetric dome
        elev = rng.uniform(0.08, 0.96)
        radial_shell = (0.35 + 0.65 * math.sqrt(rng.uniform(0.05, 1.0))) * math.sin(elev * math.pi * 0.85 + 0.25)
        px = math.cos(ang) * rx * 0.68 * radial_shell
        py = math.sin(ang) * ry * 0.68 * radial_shell
        pz = h * (0.19 + 0.60 * elev * rng.uniform(0.75, 1.08))
        pos = np.array([px, py, max(0.20, min(h * 0.82, pz))])
        s = rng.uniform(0.32, 0.48) * (1.16 if lod else 1.0)
        yaw = rng.uniform(0, 2.0 * math.pi)
        tilt = rng.uniform(-0.65, 0.65)
        u_vec = np.array([math.cos(yaw) * s, math.sin(yaw) * s, 0.0])
        v_vec = np.array([-math.sin(yaw) * math.sin(tilt) * s, math.cos(yaw) * math.sin(tilt) * s, math.cos(tilt) * s])
        n_vec = _norm3((pos - center) * np.array([1.0, 1.0, 0.65]) + np.array([0.0, 0.0, 0.7]))
        foliage.add_card(pos, u_vec, v_vec, n_vec)
        if not lod and k % 2 == 0:
            # Orthogonal crossed partner card
            u2 = np.array([-math.sin(yaw) * s * 0.92, math.cos(yaw) * s * 0.92, 0.0])
            v2 = np.array([math.cos(yaw) * math.sin(tilt * 0.8) * s * 0.92,
                           math.sin(yaw) * math.sin(tilt * 0.8) * s * 0.92,
                           math.cos(tilt * 0.8) * s * 0.92])
            foliage.add_card(pos, u2, v2, n_vec)

    # Extra grounded base skirt cards so no bare ground gap appears under the bush
    n_skirt = 8 if lod else 14
    for k in range(n_skirt):
        ang = 2.0 * math.pi * k / n_skirt + rng.uniform(-0.18, 0.18)
        px = math.cos(ang) * rx * 0.46
        py = math.sin(ang) * ry * 0.46
        s = rng.uniform(0.32, 0.42)
        pos = np.array([px, py, s * 0.68])
        u_vec = np.array([-math.sin(ang) * s, math.cos(ang) * s, 0.0])
        v_vec = np.array([math.cos(ang) * s * 0.25, math.sin(ang) * s * 0.25, s * 0.88])
        n_vec = _norm3(np.array([math.cos(ang), math.sin(ang), 0.7]))
        foliage.add_card(pos, u_vec, v_vec, n_vec)

    return [stems, foliage]


# ---------------------------------------------------------------------------
# 4. High-Resolution 1024x1024 Estate Courtyard Flagstone Paving (#894)
# ---------------------------------------------------------------------------

def generate_estate_pavers(out_dir, size=1024, seed=707):
    """Seamless 1024x1024 running-bond cut limestone/travertine Estate flagstones.

    - 4 courses of varied-width stones (~4x more texels per stone than legacy 512x512).
    - DirectX normal map (+Y down image) matching fetch_textures.py _NormalDX.
    """
    rng = np.random.default_rng(seed)
    n_rows = 4
    row_h = size // n_rows

    # Tileable stone layout: each row has varied widths summing exactly to `size`
    course_splits = []
    for r in range(n_rows):
        n_cols = 4 if (r % 2 == 0) else 3
        weights = rng.uniform(0.80, 1.22, size=n_cols)
        widths = np.round(weights / weights.sum() * size).astype(np.int32)
        widths[-1] += size - int(widths.sum())
        offset = (r * size // 2 + int(rng.integers(-60, 60))) % size
        splits = [offset]
        acc = offset
        for w in widths[:-1]:
            acc = (acc + int(w)) % size
            splits.append(acc)
        splits.sort()
        course_splits.append(splits)

    # Crisp multi-scale stone grain, sedimentary strata, and mineral flecks (avoid soft cloudy blobs)
    macro = tileable_fbm(size, 6, 6, seed + 1, octaves=4, persistence=0.45)
    strata = tileable_fbm(size, 8, 48, seed + 11, octaves=4, persistence=0.58)
    strata_v = tileable_fbm(size, 48, 8, seed + 17, octaves=4, persistence=0.58)
    grain = tileable_fbm(size, 64, 64, seed + 29, octaves=4, persistence=0.62)
    micro = tileable_fbm(size, 128, 128, seed + 53, octaves=3, persistence=0.62)
    # Fine limestone pitting / mineral speckle
    speck_raw = rng.random((size, size), dtype=np.float32)
    pits = np.clip((0.028 - speck_raw) / 0.028, 0.0, 1.0)
    speck_light = np.clip((speck_raw - 0.965) / 0.035, 0.0, 1.0)

    xs = np.arange(size, dtype=np.float32)
    ys = np.arange(size, dtype=np.float32)
    gx, gy = np.meshgrid(xs, ys)

    # Subtle hand-dressed edge chipping along mortar joints
    warp_x = (tileable_fbm(size, 24, 24, seed + 71, octaves=3) - 0.5) * 2.4
    warp_y = (tileable_fbm(size, 24, 24, seed + 83, octaves=3) - 0.5) * 2.4
    wx = np.mod(gx + warp_x, size)
    wy = np.mod(gy + warp_y, size)

    row_idx = np.floor(wy / row_h).astype(np.int32) % n_rows
    y_in_row = wy - row_idx * row_h
    dist_y = np.minimum(y_in_row, row_h - y_in_row)

    stone_id = np.zeros((size, size), dtype=np.int32)
    dist_x = np.full((size, size), float(size), dtype=np.float32)
    for r in range(n_rows):
        mask = row_idx == r
        splits = course_splits[r]
        n_s = len(splits)
        for sx in splits:
            d = np.abs(wx - sx)
            d = np.minimum(d, size - d)
            dist_x[mask] = np.minimum(dist_x[mask], d[mask])
        for s_i in range(n_s):
            s0 = splits[s_i]
            s1 = splits[(s_i + 1) % n_s]
            if s0 < s1:
                in_s = mask & (wx >= s0) & (wx < s1)
            else:
                in_s = mask & ((wx >= s0) | (wx < s1))
            stone_id[in_s] = r * 16 + s_i

    edge_dist = np.minimum(dist_x, dist_y)
    joint_half = 3.2   # crisp ~6.4 px recessed mortar joint
    bevel_w = 5.0      # tight realistic cut-stone chamfer (not puffy)

    # Per-stone natural limestone/sandstone variation (restrained desaturated Estate stone tones)
    n_ids = n_rows * 16
    stone_luma = rng.uniform(0.86, 1.11, size=n_ids).astype(np.float32)
    stone_warm = rng.uniform(-0.028, 0.032, size=n_ids).astype(np.float32)
    stone_dir = rng.choice([0, 1], size=n_ids).astype(np.int32)
    stone_shift = rng.uniform(0.0, 1.0, size=n_ids).astype(np.float32)

    lum = stone_luma[stone_id]
    warm = stone_warm[stone_id]
    sdir = stone_dir[stone_id]
    shift = stone_shift[stone_id]
    # Sample strata in each stone's own orientation so neighbouring stones never share a continuous streak
    stone_strata = np.where(sdir == 0, strata, strata_v)
    subtle_band = 0.5 + 0.5 * np.sin((np.where(sdir == 0, gy, gx) / size * 18.0 + shift * 6.28 + stone_strata * 1.8))
    band_tex = 0.94 + 0.11 * (0.55 * stone_strata + 0.45 * subtle_band)

    # Anti-aliased joint & tight bevel profile
    t_joint = np.clip((edge_dist - joint_half) / 1.8, 0.0, 1.0)
    t_joint = t_joint * t_joint * (3.0 - 2.0 * t_joint)
    t_bevel = np.clip((edge_dist - joint_half) / bevel_w, 0.0, 1.0)
    t_bevel = t_bevel * t_bevel * (3.0 - 2.0 * t_bevel)

    # Stone color: crisp finely textured warm grey-limestone matching courtyard aesthetic
    detail = 0.035 * (macro - 0.5) + 0.085 * (grain - 0.5) + 0.060 * (micro - 0.5) - 0.09 * pits + 0.045 * speck_light
    sr = (0.63 + detail + warm) * lum * band_tex
    sg = (0.61 + detail + warm * 0.6) * lum * band_tex
    sb = (0.57 + detail - warm * 0.4) * lum * band_tex

    # Subtle grime/AO right next to mortar joints
    ao = 0.84 + 0.16 * np.clip((edge_dist - joint_half) / 9.0, 0.0, 1.0)
    sr *= ao
    sg *= ao
    sb *= ao

    # Sandy granular mortar joint colour
    m_var = 0.09 * (micro - 0.5) + 0.06 * (grain - 0.5)
    mr = 0.38 + m_var
    mg = 0.36 + m_var * 0.95
    mb = 0.33 + m_var * 0.88

    rgb = np.stack([
        mr * (1.0 - t_joint) + sr * t_joint,
        mg * (1.0 - t_joint) + sg * t_joint,
        mb * (1.0 - t_joint) + sb * t_joint,
    ], axis=-1)
    rgb_u8 = (np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    Image.fromarray(rgb_u8, mode="RGB").save(os.path.join(out_dir, "pavers_color.png"))

    # Height map -> crisp DirectX normal map
    stone_h = (0.76 + 0.12 * t_bevel + 0.08 * (grain - 0.5)
               + 0.06 * (micro - 0.5) + 0.05 * (stone_strata - 0.5) - 0.14 * pits)
    mortar_h = 0.22 + 0.10 * micro + 0.06 * grain
    height = mortar_h * (1.0 - t_joint) + stone_h * t_joint
    nrm = height_to_normal(height, strength=7.0, directx=True)
    Image.fromarray(nrm, mode="RGB").save(os.path.join(out_dir, "pavers_normal.png"))

    # Roughness map (grayscale L): matte cut limestone faces with subtle wear, rougher sandy joints
    stone_r = 0.68 + 0.16 * (1.0 - grain) + 0.07 * (micro - 0.5) + 0.12 * pits
    mortar_r = 0.92 + 0.05 * micro
    rough = mortar_r * (1.0 - t_joint) + stone_r * t_joint
    rough_u8 = (np.clip(rough, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    Image.fromarray(rough_u8, mode="L").save(os.path.join(out_dir, "pavers_rough.png"))


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

def main():
    os.makedirs(WORLD_DIR, exist_ok=True)
    os.makedirs(TEX_DIR, exist_ok=True)

    # 1. Conifer trees
    for idx, (name, h, br, cr, seed, cool) in enumerate([
        ("conifer_01", 8.5, 0.24, 1.85, 111, 0.0),
        ("conifer_02", 8.0, 0.26, 2.05, 223, 0.65),
    ]):
        prefix = os.path.join(WORLD_DIR, name)
        generate_pine_bark_textures(prefix, size=512, seed=seed)
        generate_needle_bough_texture(f"{prefix}_1_c.png", size=512, seed=seed + 50, cool_shift=cool)
        full = build_conifer(name, h, br, cr, seed=seed, lod=False)
        fsz, shift = write_mdl(f"{prefix}.mdl", full, recenter=True)
        lod = build_conifer(name, h, br, cr, seed=seed, lod=True)
        lsz, _ = write_mdl(f"{prefix}_lod.mdl", lod, recenter=True)
        print(f"{name}: full {sum(len(s.idx)//3 for s in full)} tris {tuple(round(v,2) for v in fsz)} | "
              f"lod {sum(len(s.idx)//3 for s in lod)} tris {tuple(round(v,2) for v in lsz)}")

    # 2. Ribbed cacti
    for variant, name, seed in [(1, "cactus_01", 311), (2, "cactus_02", 347)]:
        prefix = os.path.join(WORLD_DIR, name)
        generate_cactus_textures(prefix, size=512, seed=seed)
        full = build_cactus(variant=variant, lod=False)
        fsz, _ = write_mdl(f"{prefix}.mdl", full, recenter=True)
        lod = build_cactus(variant=variant, lod=True)
        lsz, _ = write_mdl(f"{prefix}_lod.mdl", lod, recenter=True)
        print(f"{name}: full {sum(len(s.idx)//3 for s in full)} tris {tuple(round(v,2) for v in fsz)} | "
              f"lod {sum(len(s.idx)//3 for s in lod)} tris {tuple(round(v,2) for v in lsz)}")

    # 3. Natural multi-stem bushes
    for variant, name, seed in [(1, "bush_01", 419), (2, "bush_02", 457)]:
        prefix = os.path.join(WORLD_DIR, name)
        generate_pine_bark_textures(prefix, size=512, seed=seed)
        generate_shrub_leaf_texture(f"{prefix}_1_c.png", size=512, seed=seed + 31, style="shrub")
        full = build_bush(variant=variant, lod=False)
        fsz, _ = write_mdl(f"{prefix}.mdl", full, recenter=True)
        lod = build_bush(variant=variant, lod=True)
        lsz, _ = write_mdl(f"{prefix}_lod.mdl", lod, recenter=True)
        print(f"{name}: full {sum(len(s.idx)//3 for s in full)} tris {tuple(round(v,2) for v in fsz)} | "
              f"lod {sum(len(s.idx)//3 for s in lod)} tris {tuple(round(v,2) for v in lsz)}")

    # 4. Fuller foliage card textures for existing scanned trees (no .mdl edits)
    generate_shrub_leaf_texture(os.path.join(WORLD_DIR, "jacaranda_tree_2_c.png"), size=512, seed=601, style="jacaranda")
    generate_shrub_leaf_texture(os.path.join(WORLD_DIR, "island_tree_02_2_c.png"), size=512, seed=613, style="broadleaf")
    print("Refreshed jacaranda_tree_2_c.png and island_tree_02_2_c.png")

    # 5. High-resolution 1024x1024 Estate courtyard pavers
    generate_estate_pavers(TEX_DIR, size=1024, seed=707)
    print("Generated 1024x1024 pavers_color.png, pavers_normal.png, pavers_rough.png")


if __name__ == "__main__":
    main()
