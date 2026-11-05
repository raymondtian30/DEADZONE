"""Small tileable textures baked with numpy, near white so the material's base colour factor sets the colour."""

import numpy as np
from PIL import Image

_CACHE = {}


def _noise(rng, n, scale):
    """Tileable value noise: a coarse random grid, upsampled with wraparound."""
    g = rng.random((scale, scale))
    reps = n // scale
    up = np.kron(g, np.ones((reps, reps)))
    # Blur by averaging rolled copies (keeps it tileable).
    out = np.zeros_like(up)
    k = max(1, reps // 2)
    for dx in range(-k, k + 1):
        for dy in range(-k, k + 1):
            out += np.roll(np.roll(up, dx, 0), dy, 1)
    return out / out.max()


def texture_for(pattern, n=128):
    if pattern in _CACHE:
        return _CACHE[pattern]
    rng = np.random.default_rng(sum(ord(c) * 131 ** i for i, c in enumerate(pattern)) % (2 ** 32))  # same every run
    x = np.linspace(0, 1, n, endpoint=False)
    xx, yy = np.meshgrid(x, x)
    if pattern == "brushed":
        streaks = rng.random((n, 1)) * 0.5 + _noise(rng, n, 16)[:, :1] * 0.5
        v = 0.88 + 0.12 * np.repeat(streaks, n, axis=1)
    elif pattern == "anodized":
        v = 0.92 + 0.08 * _noise(rng, n, 32)
    elif pattern == "stipple":
        v = 0.86 + 0.08 * rng.random((n, n)) + 0.06 * _noise(rng, n, 16)
    elif pattern == "wood":
        warp = _noise(rng, n, 8) * 0.6
        rings = 0.5 + 0.5 * np.sin((yy * 18 + warp * 3) * 2 * np.pi)
        v = 0.78 + 0.16 * rings + 0.06 * rng.random((n, n))
    else:
        v = np.full((n, n), 1.0)
    img = Image.fromarray((np.clip(v, 0, 1) * 255).astype(np.uint8), "L").convert("RGB")
    _CACHE[pattern] = img
    return img
