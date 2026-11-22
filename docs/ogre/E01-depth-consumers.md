# E01 — World-depth consumers

Source inventory at `697a897`. Reproduce with `rg -n '\b(occluded|depthFor|restoreNearer|pixelHidden)\(' src tests`. Entries below group repeated calls in the same draw function. The classic and legacy GPU renderers retain their existing paths while OGRE uses its scene depth.

| Legacy consumer | Depth use | OGRE replacement and owner |
| --- | --- | --- |
| GameScene · drawItemDrops | Column and pixel rejection of magazines, ammo boxes, medkits and utilities; nearest-item prompt | E03 places recognizable pickup geometry on its owning floor. Keep the interaction text in the HUD and check reach and visibility. |
| GameScene · drawDoorHints | Column rejection before drawing HUD text and lock progress | E03 uses the interaction ray that must hit the selected door first; door panels themselves already use dynamic scene geometry. |
| GameScene · drawGrenades | Column and pixel rejection for thrown utility bodies and shadows | E03 depth-tested world sprite at simulated height. C08 owns the detailed moving model. |
| GameScene · drawFireballs, drawSmoke, drawParticles | Column rejection of explosions, smoke puffs and debris; particles also test one pixel | E04 depth-tested expanding billboards and particle meshes. E06 covers blended intersections. |
| GameGunRender · drawStreak, drawTracers | Column test for flying/spent streaks, enemy projectiles and impact rings; impact also tests one pixel | E04 depth-tested segments, impact billboards and rings. |
| GameGunRender · drawTrajectory | Column tests for throw path segments, bounce markers and the landing ring | E04 world-space line segments and markers using the predicted game points. |
| GameScene · drawWeather | Pixel checks for rain streaks and ground splashes | Weather geometry sharing scene depth in F (weather); retain roof/shelter simulation checks. |
| GameScene · drawThirdPersonPlayer | Column rejection and two restoreNearer paths for the player/shadow | C skinned player and ground shadow sharing scene depth. |
| GameActorRender · drawOneEnemy, drawSoldier3D | Restore pixels around shadow; column checks for sniper glint/laser and awareness label; CPU rasterizer takes depthFor(otherFloor) | C actor meshes and shadows with the adjacent-floor transform. Attach awareness marker to the actor and depth-test it; E04 glint/beam uses its actor anchor. |
| GameHeliRender · drawHeli, drawRopes | CPU mesh rasterizer takes depthFor(false); rope segments sample that buffer at their midpoint | C08 helicopter mesh and rope strips in scene space. Rappelling actors share the C actor path. |
| GameScene · restoreNearer | Selects depthFor(otherFloor) before repainting nearer scene pixels over sprites | E07 removes the OGRE need for restoration. Solid floors and walls themselves write depth. |

`Game::occluded` reads a screen column; `pixelHidden` reads a tilted pixel. `depthFor` selects pixel depth or the minimum of pixel and ground depth for another floor. The remaining test-only call in `tests/GameTest.h` exercises that legacy contract. These visibility helpers are distinct from simulation raycasts for interaction, damage, and AI.

E03 categories are dropped items (four kinds), door interaction/panels, and live thrown-utility sprites. Actor-bound markers follow their actor poses in C. E04 owns transient particles and trails, and E05 owns persistent ground marks.

## E08 additions

- `drawWeather` also reads `pixDepth` directly to place rain splashes, besides calling `pixelHidden`. Both move to F02.
- `occluded` reads `zbuffer`, which only the legacy renderers fill.
- `renderWorldCpu` (the legacy path and `tools/lensview`) and `applyAimFocus` (`worldRgba`; the ADS blur is F05) are kept on the legacy path only.
- The legacy GPU wait and readback (`renderWorldGpu`/`finishWorldGpu`) are covered in [E07](E07-readback.md).
- The enemy awareness marker is now block C09a. See [E08](E08-audit.md).
