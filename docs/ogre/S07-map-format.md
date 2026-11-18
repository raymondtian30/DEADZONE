# Scratch map mesh v1

Capture the first w3d::Renderer::setStatic input for layout 0, seed 1, ground level, center placement, yaw 0.6, pitch 0, day and clear weather. This snapshots the indexed static submission, including any neighboring-floor geometry the game has merged. Moving actors, GPU resources and renderer-owned buffers are outside this snapshot.

The binary file starts with eight ASCII bytes `DZMAP001`, followed by vertex count and index count (two little-endian uint32 values). Next come all vertices in source order, then all indices in source order, with no padding or trailing bytes. Each 48-byte vertex contains:

| Offset | Storage | Meaning |
| --- | --- | --- |
| 0 | 3 float32 | Game position x, y, z in native map units |
| 12 | 3 float32 | Game-space normal nx, ny, nz |
| 24 | 4 uint8 | Source RGBA bytes |
| 28 | float32 | Material ID from w3d::Mat at the game revision |
| 32 | float32 | Glow |
| 36 | 2 float32 | Model texture coordinates u, v |
| 44 | float32 | Model texture layer, −1 for world materials |

All floats use little-endian IEEE binary32. Preserve foliage's overloaded glow/alpha channels verbatim. Each consecutive three uint32 indices forms one triangle. Each index is zero-based into the file's vertex array. Consumers check file length, finite attributes, index bounds and divisibility by three before upload. Preserve source winding and material IDs, including degenerate triangles, in the file. Derive bounds from all positions. Record the game revision and capture arguments alongside the file.

The game owns the source vectors. The exporter copies them at the static submission boundary. The reader owns the decoded arrays and the Metal application owns its uploaded buffers. For this spike, one OGRE unit equals one map unit. Convert the game’s Z-up coordinates to right-handed Y-up with (x, z, −y) for both positions and normals. This rotation preserves winding. Subset readers can compact vertices if they remap indices consistently.
