# M4A1 source

The body, magazine, trigger and folding iron sights come from [M4A1 Assault Rifle](https://opengameart.org/content/m4a1-assault-rifle) by nisu / 3DModelsCC0, distributed under CC0. The original `M4A1.fbx` and `M4A1_Base_Color.png` are in `tools/modelgen/source/m4a1_cc0`. Run `tools/blender/convert_m4_cc0.py` with Blender to rebuild the four game parts. The source charging handle and open ejection-port pieces were left out because they sat visibly away from the assembled receiver in game.

The converter bakes the source colour texture to face colours because the viewmodel rasterizer does not sample UV textures. It retains separate reload parts and assigns steel, polymer and rubber roughness. The extended magazine and optional muzzle attachment remain from the existing procedural asset set.
