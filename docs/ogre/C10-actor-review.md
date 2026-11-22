# C10: actor and viewmodel review

Date: 2026-11-22. Reviewer: `game-reviewer` subagent (read-only), on branch `ogre-c09-c10` at c2215aa (C09a–e on
`ogre-migration` a5833bd). Scope: skinned soldiers (`SoldierGpu`, `OgreSoldier.mm`, `appendSoldiers`), the C09 HUD
marks, the first-person viewmodel (`FirstPerson.h`, `setViewmodel`, `OgreGun.mm`), and C08 moving models where
they touch uploads.

## Areas checked

- **Bone spaces: clean.**
  - The column-major palette reaches OGRE as rotation columns plus translation.
  - Every bone is a root with an identity binding pose, so OGRE's final matrix is the palette itself.
  - `modelToOgre` has determinant +1 and matches C01 (model x is world y).
  - Ragdoll bones are rigid and placed from `floorZ`.
  - C09d's `body.z += dz` and the rifle's `floorZ = dz` agree, because `ragdollToModel` joints carry absolute z.
- **LODs and distance: one Important finding (1).**
- **Resource reuse: clean, with Minor findings (3, 4).**
  - Meshes are bounded by the number of looks; slots by the peak number on screen per look.
  - Both are freed in `~OgreWorld`.
- **Repeated uploads: clean on the soldier path.**
  - The bind mesh is uploaded once per look; only the bone palettes change each frame.
  - Exceptions: the per-frame rifle rebuild (1) and the viewmodel rebuild (7, C06-owned).
- **C09 correctness: clean.**
  - `gpuSoldierActors` pointers are only compared, never dereferenced.
  - The legacy GPU path passes `bodies = false`, so nothing is drawn twice.
  - Transits leave their origin floor, so walkers are not duplicated.
  - The street and stairwell loops do not overlap (split by the footprint).
  - The marker gating matches legacy `drawOneEnemy`.

## Findings and repairs

| # | Severity | Finding | Outcome |
|---|---|---|---|
| 1 | Important | No reach cap or LOD: every soldier, including every C09d source, is a full skinned body out to `VIEW_DIST` | Repaired for other floors: `Game::kOtherFloorReach` = 1500. Test: `ogre_sink_shows_soldiers_on_other_floors`. Shadow casters need no flag, because OGRE's shadow far distance (1900, `shadowplan::kFarDistance`) already bounds them. Own-floor reach stays `VIEW_DIST`: legacy also drew far soldiers, as sprites. The per-frame `buildSoldierWeapon` rebuild is open as **C10a** |
| 2 | Important | The canvas HUD draws marks over the 3D gun and scope; scoped, marks on the scope housing give positions away | Repaired for the scope: marks are kept only inside the ocular (`kScopeOcularRadius` = 170 px) while scoped. Test: `ogre_frame_marks_aware_soldiers_and_a_sniper_glint`. Overlap with an unscoped gun: the C06 session adds `Game::heldItemCovers` to `worldActorMarks` after the merge |
| 3 | Minor | The first hit flash of each look builds a new body mesh during combat | Deferred: bounded (about 9 looks × 2). Pre-warming at level load is **C10b** |
| 4 | Minor | Fade datablock clones are never destroyed | Repaired: `~OgreWorld` destroys each slot's clone |
| 5 | Minor | `setTransparency` runs on every frame of a fade | Repaired: alpha is quantised to 1/64 before comparing |
| 6 | Minor | Soldiers on other floors stand at that floor's base height, not on a crate or car | Deferred; legacy does the same |
| 7 | Minor (C06-owned) | `setViewmodel` re-splits the mesh and recreates immutable buffers on any change | Does not apply after C06c: the game frame never calls `setViewmodel`; held items go through `OgreWorld::setHeldItem`, which rewrites two reused `BT_DYNAMIC_DEFAULT` buffers (C06 session: 0 allocations on a second pass through 95 builds) |
| 8 | Minor | Legacy GPU path allocates a `SkinActor` vector every frame | Deferred: legacy path, removed at cutover |

Not checked: frame-time measurements, the vertex count of `body.mhsk`, and motion vectors when a soldier moves to
another slot.
