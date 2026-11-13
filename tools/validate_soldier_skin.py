"""Check the shipped MPFB GPU-skin asset's binary layout and bind weights."""
import math
import os
import struct
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "assets/models/soldier/body.mhsk"
data = open(path, "rb").read()
assert data[:4] == b"MHSK"
version, count = struct.unpack_from("<II", data, 4)
assert version == 1 and 0 < count < 300000 and count % 3 == 0
assert len(data) == 12 + 15 * 12 + count * 52
pivots = struct.unpack_from("<45f", data, 12)
assert all(math.isfinite(v) for v in pivots)
skin_weights = 0
for i in range(count):
    values = struct.unpack_from("<3f3f4Bf4B4f", data, 12 + 15 * 12 + i * 52)
    pos, normal, ids, weights = values[:3], values[3:6], values[11:15], values[15:]
    assert all(math.isfinite(v) for v in pos + normal + weights)
    assert all(-0.7 < v < 1.9 for v in pos)
    assert all(b < 15 for b in ids)
    assert abs(sum(weights) - 1.0) < 0.002
    assert all(-0.001 <= w <= 1.001 for w in weights)
    skin_weights += sum(w > 0.01 for w in weights) > 1
assert skin_weights > 100, "expected blended weights across joints"
print(f"{path}: {count // 3} triangles, {skin_weights} blended vertices, {len(data)} bytes")
