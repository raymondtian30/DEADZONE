# A02 · World renderer inputs, outputs and ownership

Source baseline: `77ffd70105bc83351da625cd435dc5db2754b1b0`. The game uses two
depth representations in the same GPU frame. A CPU raycast supplies the first
full wall in each screen column. GPU readback supplies the visible surface at
each pixel. Several effects consult both.

## What the game submits

| Input | Producer and lifetime | Renderer responsibility |
| --- | --- | --- |
| Asset paths and readiness | On first use, `Game::renderWorldGpu` sets the texture directory and soldier skin path, then constructs the game-owned renderer. | `ready()` gates the GPU path. `skinReady()` gates the skinned body separately. Classic mode or an unavailable GPU renderer selects the CPU raycaster. |
| Static geometry | The game retains `gpuStatic`. A changed world signature or invalidated floor geometry triggers a rebuild. `MeshData` holds indexed triangles in map coordinates (Z up), normals, vertex RGBA, material, glow, UV and model texture selector. | `setStatic` uploads separate solid, alpha-tested leaf and blended glass batches. Leaf cards pack UVs into glow and alpha. |
| Moving geometry and atmosphere | Each frame the game builds `gpuDynamic` for moving objects and soldier attachments, plus `gpuVeil` for atmosphere. | `setDynamic` and `setVeil` upload the game-owned mesh contents into renderer-owned buffers. |
| Soldiers | The game builds a temporary list of `SkinActor` values with world transform, 15 bone matrices and six RGB appearance colors. It tracks actors already drawn in the GPU pass. | `setSoldiers` copies the list. The renderer owns the bind mesh. When skinning is unavailable, nearby enemy body geometry goes into the dynamic mesh. |
| Floor grids | `uploadFloorGrids` packs the current and other floor vertically and caches keys to detect changes. Paint uses RGBA with coverage in alpha. Zones encode interior and lighting in red and green. | `setPaint` and `setZones` upload the texels, dimensions and cell scale. The caller can reuse the source memory after upload. |
| Camera, environment and quality | `fillWorldView` builds a frame-local `View` with output dimensions, eye, yaw/pitch, focal length, projection center and near/far planes. It also supplies sun, ambient light, sky, fog, weather, time, flashlight, point lights, storey height and map dimensions. The game passes its smoothing scale to `setSupersample`. | `submit` draws offscreen, resolves to the requested output size and inserts a fence. The renderer retains the dimensions and projection coefficients needed by `finish`. |

Sources: [interface](../../src/gfx/World3D.h), [game frame assembly](../../src/game/GameWorld3D.cpp), [renderer implementation](../../src/gfx/World3D.cpp).

## What comes back

`Game::renderWorldPixels` prepares the held viewmodel while the GPU works.
`finishWorldGpu` passes three game-owned arrays to `Renderer::finish`. The
renderer waits on the fence, reads color and depth into its own staging buffers,
flips the rows and writes the caller's arrays. Each output has one element per
output pixel, top row first. The convenience method `render` combines submit and
finish. A standalone `finish` returns false when there is no pending frame.

| Output | Meaning and first use |
| --- | --- |
| `worldRgba` | Opaque RGBA8 packed as `0xAABBGGRR`. The scene can apply CPU night vision and aim-focus blur, then uploads the image through `Canvas::drawPixels`. The game also retains it to repaint foreground scenery over sprites. |
| `pixDepth` | Distance along the camera's view axis. Sky and pixels tagged as ground receive the open-distance sentinel `1e9f`. This lets same-floor overlays extend to the ground. |
| `groundDepth` | Optional renderer output requested by the game. For ground-tagged pixels it contains the reconstructed distance. Other pixels receive `1e9f`. The tag comes from the read-back color alpha before output alpha is forced opaque. |
| `floorDepth` | Derived on the CPU when `depthFor(true)` is first requested for a frame. The per-pixel minimum of `pixDepth` and `groundDepth` includes the intervening floor. `depthFor(false)` returns `pixDepth` directly. |

The classic path fills `worldPx` and generates wall depth on the CPU. Both paths
feed the scene compositor through game-owned `worldRgba`. See [scene composition](../../src/game/GameScene.cpp) and [buffer ownership](../../src/game/Game.h).

## CPU depth consumers

| Depth source and operation | Callers and visible use |
| --- | --- |
| Column raycasts → `zbuffer` → `occluded` | Both rendering paths populate this game-owned array. On GPU frames the game raycasts after submission and handles broken panes. The helper compares corrected column distance with object distance minus 25. Callers include fireballs, smoke, particles, third-person player, door hints, item drops and grenades. Weapon streaks, impacts, tracers, throw trajectories, sniper glints and enemy alert markers also use it. |
| `pixDepth` → `pixelHidden` | On GPU frames the helper transforms the projected point and depth into the tilted camera frame and samples one pixel with a 10-unit tolerance. Used by particles, item drops, grenades, weapon impacts, rain streaks and splash rings. Rain and splashes read the CPU depth array directly on the classic path. |
| `depthFor` + `worldRgba` → `restoreNearer` | Third-person player and enemy drawing restore nearer scenery in a clipped rectangle. The helper builds an RGBA patch from the original scene color and submits it through `drawPixelsRegion`. Other-floor enemies use the combined floor depth. |
| `depthFor` → software rasterizer or rope sampling | `drawSoldier3D` passes the appropriate floor's depth to the CPU rasterizer. `drawHeli` passes same-floor depth. `drawRopes` samples it at segment midpoints. The first-person held-model rasterizer takes a null scene-depth pointer and can run before readback. |

Trace the consumers in [scene and weather](../../src/game/GameScene.cpp), [column occlusion](../../src/game/GameWorld.cpp), [actors](../../src/game/GameActorRender.cpp), [weapon effects](../../src/game/GameGunRender.cpp) and [helicopter and ropes](../../src/game/GameHeli.cpp).

This inventory comes from source inspection. To reproduce the consumer search
from the repo root, run:

```sh
rg -n 'pixDepth|groundDepth|floorDepth|depthFor|restoreNearer|pixelHidden|occluded|zbuffer' src
rg -n 'gpu->|Renderer::(render|submit|finish)|glReadPixels' src/game/GameWorld3D.cpp src/gfx/World3D.cpp
```
