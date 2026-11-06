"""Procedural model generator for the FPS game (no Blender).

Models are written as Python scripts with build123d (OpenCascade solids: extrude, revolve, loft, fillet, boolean),
tessellated per material, unwrapped with xatlas, given a small baked texture each, cut down to a triangle budget and
written as binary glTF (.glb) into assets/models/. See tools/modelgen/README.md.
"""

from .shapes import *  # noqa: F401,F403
from .asset import Asset, Part, MATERIALS  # noqa: F401
from .gunbits import *  # noqa: F401,F403
from .detail import *  # noqa: F401,F403
