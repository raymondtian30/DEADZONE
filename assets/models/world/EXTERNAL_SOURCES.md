# Additional world model sources

These converted meshes and their textures are distributed under CC0. The source pages provide the original GLB or glTF downloads and show the license; the [Innerscene library terms](https://www.innerscene.com/tools/library/terms) and [Poly Haven license](https://polyhaven.com/license) explain reuse.

| Game model | Original | Conversion |
| --- | --- | --- |
| `cargo_truck` and `cargo_truck_y` | [Generic 1940s 2.5 t cargo truck](https://www.innerscene.com/tools/library/3d-parts/generic-1940s-2-5-t-cargo-truck-6e78cb4a), Innerscene CC0 | `convert_world_model.py` with budget 150000; `rot90` for the X-long version. The LOD files currently use the same geometry to preserve the cab and wheel details. |
| `site_cabin` | [Construction site cabin](https://www.innerscene.com/tools/library/3d-parts/construction-site-cabin-6da41273), Innerscene CC0 | `convert_world_model.py` with budget 12000; full geometry is 2272 triangles, so the LOD is identical. |
| `chainlink_panel` and `chainlink_panel_y` | [Modular Chainlink Fence](https://polyhaven.com/a/modular_chainlink_fence), Poly Haven CC0 | `convert_world_model.py` with `only=modular_chainlink_fence_double`; `rot90` for the Y-long version; reduced 77-triangle LOD. |
| `mountainside_n`, `mountainside_s`, `mountainside_e`, and `mountainside_w` | [Mountainside](https://polyhaven.com/a/mountainside), Poly Haven CC0 | `convert_world_model.py` with each quarter-turn rotation; 19,000-triangle full meshes and 228-triangle LODs for the repeated perimeter cliffs. Colour and normal maps are converted from the source. |

The game keeps the previous procedural geometry as a fallback when a converted file is missing. The scanned assets render in the GPU world renderer; the browser and `--classic` paths use their existing CPU geometry.
