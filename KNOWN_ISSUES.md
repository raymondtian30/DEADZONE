# KNOWN ISSUES

## Open
- v11.50.0 facades: the gutter breaks over doorways and archways (the header boxes get none); while you are upstairs the stripped ground walls may still show a gutter at the storey line; AC units and signs may differ between the drawn second storey and the real upper floor. Not seen on screen.
- v11.48.0: a hard horizontal band crosses the 3D frame at dusk and in fog (darker below it, about a third up from the bottom with the view level), present with the new mist and dust turned off too, so older than v11.48.0; cause not found yet. The mist, dust and the floodlight mast's own look are drawn by the 3D renderer only (`--classic` shows a floodlight as an ordinary lamp post). Soldiers on another floor (`simulateOtherFloors`) ignore mist, which only lies on the ground floor anyway.
- v11.47.0 hills: soldiers do not climb them (the rings block the nav grid; a goal on a hilltop snaps to the nearest walkable cell within 10 cells, so they come to the foot). The navigability test uses a path budget of 120000; the game still uses `MAX_PATH_EXPAND` 9000, so very long outdoor routes round several hills may fail in play. Small hills have 11 px rings: sprinting below about 35 fps may stutter on them. Not seen on screen (no display).
- v11.22.0: a soldier on the floor below may be clipped slightly at the feet; rail popup list can overhang the screen bottom; `railMenu_` may stay open when leaving the tab; car glass height gates (parked 0.52, driving 0.19) not checked against the cabin; unseen on screen: mouse drag of parts, car glass, new props.
- Sounds (v11.16.0), none heard by ear (picked by title, tags, length and spectrum): `flashbang` is an explosion recording (Openverse has no real flashbang); `hit_marker_1..3` are one recording at three pitches; the suppressed rifle set cuts all six takes from one XM2010 recording; `gun_*_in_*` and `_out_*` reuse the same recordings with different tails; jjcunning's "identify weapon" AK files were skipped because each mixes several weapons. The suppressed classes have no far set (the game logs the four missing `gun_supp_*_far_*` files at start, as before). Listen to the gun classes, thunder and the rain loop level first.
- M24 model files (v11.14.0): `m24-trigger.gltf` was exported in its own part-studio frame (about 1.8 m from the body, lying flat), so it is left out; re-export it from the assembly (Limit to selected, keep the assembly position) to use it. The bolt only slides (no lift). The built-in scope is drawn on the model's rail. The model has no magazine (the M24 has an internal one), so nothing moves out on reload. The 62 MB body costs about 1.3 s to read, on a background thread at start-up.
- Batch v11.12.0: cars are silent (no engine noise to mask footsteps), do not brake for people ahead, and drive through each other where roads cross; they do not stop rounds; soldiers cannot be killed by a car (by design, 1 health left). Ground-floor traffic freezes while you are upstairs. Bullet holes can float on low or round props (barrels, hedges, parked-car props above the waistline). See-through glass is visual only (an intact pane still blocks soldiers' sight) and the glass split uploads the whole static vertex list twice. Car bodies are rebuilt every frame. The sound-asset test fails because upstream deleted assets/gunshot.wav and gun-reload.wav.
- Model-file guns (v11.10.0): rail parts (optic, laser, light, grip) and muzzle devices are placed for the built-in gun, so on the AK model they float near, not on, its rails and handguard. The trigger does not move. One-colour files get a colour per part (dark steel body, brown magazine). The firing hand is fitted to the built-in grip. The AK body is 12k triangles (frame time about 28 ms against about 20-27 ms). Model sources are in assets/models/CREDITS.md.
- Camera tilt (v11.9.0): 2D sprites (impacts, particles, blasts, drops, grenades, shadows) are moved and scaled by their anchor point in the tilted view, not reshaped: a flat shadow or a blood pool keeps its level-view shape. Sprites behind the eye in level terms (right under your feet when looking straight down) are not drawn. The muzzle tracer runs from the gun to the crosshair in screen space as before. The flashlight cone now follows the pitch in the GPU view.
- Gunsmith rails (v11.8.0): the shotgun's rails stay still while the pump moves under them, and its under rail sits close to the magazine tube. Under-rail parts slid far back can be covered by the support hand. Pistols draw no side or under rails (parts sit on the frame). Old rail-kit buyers are not refunded ($90). A left-rail part's drag handle shows through the gun in the side view.
- Stairs (v11.7.0): soldiers on the other floor shoot through the well (hit chance roll, no physical round or tracer) but otherwise stay frozen and never walk the flight (they use transits). With `--classic` the view on a flight stays inside one storey and the slid camera cannot look straight down.
- Windows (v11.3.1) are laid out per wall (whole windows, centred). The second-storey windows painted on a ground facade come from the ground wall's own row, so they need not line up with the real windows of the upper floor (its walls have their own door gaps and partitions).
- Upper-floor windows (v11.2.0): the ground floor is frozen while you are upstairs, so soldiers outside never shoot back at the window (they only come up the stairs after hearing gunfire). Grenades bounce off upper windows (cannot be thrown out). Ground doors are missing from the view below, closed ground doors do not stop rounds from above, and `groundWallHit` scans every ground wall (no grid). `hearThroughWindows` measures from the shot, not the nearest broken pane. `buildBelowMesh` runs on every arrival upstairs (possible hitch), even with no pane broken. With `--classic` the view out is flat and ground soldiers are not drawn. Ground-floor lamps do not light the street seen from above at night, and ground floor paint (road lines, blood) is not drawn below. Soldiers behind intact glass are not drawn (same as the ground floor). Not seen on screen (no display).
- From batch 2 review (unfixed, low): Profile `mount_<w>_<k>` accepts k outside 0..2; no test for appearance clamping; flashlight floor beam ignores pitch; blood droplets can land through a wall; `enemyCullAngle` is only depth-safe while FOV < ~110 degrees.
- Enemies behind a broken window pane may look hidden while aiming (user report; not reproduced). Needs a map and seed.
- Floor blood and other decals are 16-unit squares: blocky at close range.
- `drawLastEnemies` ignores soldiers on other floors (marker missing when the last ones are upstairs).
- `saveProfile()` is called more than once per frame on multi-kills (atomic now, still synchronous).
- `buildShading` runs on the main thread at load (measured fine: whole startup under 2 s).
- Visual verification needs a display; sessions sometimes have none, so rendering changes may be unverified (say so).
- (Applied, kept for context) **Batch 1 review fixes** (reviewer verdict: acceptable with fixes):
  - `revealHostile` resets health to 60, healing a wounded hidden gunman (P2).
  - The soldier-suspicion test is too weak (passes on `hasHeard` alone).
  - README stage text (line ~167) still says "kill everyone in the section".
  - A section can read clear while an undrawn hidden gunman is alive (design side effect; document it).

- Seen on screen now: intimidate hint/crosshair, flashlight floor beam. Still unseen: flashlight on walls and soldiers (looks faint at night), no visible flashlight body on the first-person gun, second-storey exteriors, LOOK page, hands-up pose, crumple.
- (older note) Many rendering changes in the latest batch were not seen on screen (no display): flashlight beam, second-storey exteriors, gunsmith view controls, LOOK page, crumple animation, hands-up pose. See PROGRESS.md.
- `CLAUDE.md` has a stray `r` before its first heading (accidental IDE edit).

## Environment traps
- Project folder name contains U+202F before "AM". Normal-space paths in file tools create a stray sibling folder; if one exists, `cd ~/Downloads/FPS*/` fails (two matches).
- Custom agents register at session start only.

## Fixed recently (context)
- Markers leaked hidden gunmen; dormant sections revealed gunmen (all fixed in batch 1).
- Fireballs and shake survived restarts and floor changes; blood survived restarts (fixed).
- Corpses spinning and sinking (fixed earlier; `ragdollAngle` no longer accumulates).
- Profile/settings could be left half-written by a crash (atomic save now).

- Staged maps: a long divider wall can cross a doorway of a building standing beside it (seen as a 3330-unit concrete wall over an opening on layout 5, seed 1 in the arch test). Not fixed.

## Generated models (v11.15.0)
- Grenade models (drawGrenadeSprite) use a default light: no scene brightness, fog or depth test, and the blink glow stays at a fixed spot while the model rolls.
- Melee and grenade loaders honour `FPS_MODELS=off` but not `FPS_MODELS=<dir>`.
- The real-length rails hold fewer parts than the old oversized built-in rails (e.g. AK: a laser and a light do not fit on one side rail; light under goes behind the grip). Old saved slides are re-placed by clampMounts.
- Revolver cylinder does not spin per shot (no parameter for it); M24 bolt slides but does not lift.
- Shotgun ADS: the stock fills the lower left of the view (as before).
