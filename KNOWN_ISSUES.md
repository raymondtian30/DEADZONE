# KNOWN ISSUES

## Open
- Camera (requested, not started): look much further up and down (about 80 degrees) with a real tilt, so walls lean in perspective and you can see down a stairwell and up through it. Today the view only slides (shifted lens, `PITCH_MAX` 0.7 rad in `core/Config.h`, `cameraHorizon()` in GameWorld.cpp). Needs: a pitched view in the GPU renderer (`fillWorldView`, World3D projection), soldiers drawn with the same pitch (`drawSoldier3D` camera), every 2D sprite and marker projected through one pitched world-to-screen function, bullet hit tests (`projectHeight`, `bulletHitsEnemyY`) kept on that same projection, and the `--classic` raycaster kept on the slide at 0.7.
- Gunsmith rails (requested, not started): the rail kit should always be fitted on the gun, so remove it as a choice from the menu. All 3 handguard rails (both sides and bottom) should take a flashlight or a laser; a grip goes on the bottom rail only. A rail can carry more than one attachment if there is room for them along its length.
- Stairs (v11.7.0): soldiers on the other floor shoot through the well (hit chance roll, no physical round or tracer) but otherwise stay frozen and never walk the flight (they use transits). The shifted-lens camera (pitch at most 0.7 rad) cannot look straight down, so the treads right below you in a well are out of view. With `--classic` the view on a flight stays inside one storey.
- Windows (v11.3.1) are laid out per wall (whole windows, centred). The second-storey windows painted on a ground facade come from the ground wall's own row, so they need not line up with the real windows of the upper floor (its walls have their own door gaps and partitions).
- Upper-floor windows (v11.2.0): the ground floor is frozen while you are upstairs, so soldiers outside never shoot back at the window (they only come up the stairs after hearing gunfire). Grenades bounce off upper windows (cannot be thrown out). Ground doors are missing from the view below, closed ground doors do not stop rounds from above, and `groundWallHit` scans every ground wall (no grid). `hearThroughWindows` measures from the shot, not the nearest broken pane. `buildBelowMesh` runs on every arrival upstairs (possible hitch), even with no pane broken. With `--classic` the view out is flat and ground soldiers are not drawn. Ground-floor lamps do not light the street seen from above at night, and ground floor paint (road lines, blood) is not drawn below. Soldiers behind intact glass are not drawn (same as the ground floor). Not seen on screen (no display).
- From batch 2 review (unfixed, low): Profile `mount_<w>_<k>` accepts k outside 0..2; no test for appearance clamping; flashlight floor beam ignores pitch; blood droplets can land through a wall; `enemyCullAngle` is only depth-safe while FOV < ~110 degrees; `surrenders` counter is never displayed.
- Enemies behind a broken window pane may look hidden while aiming (user report; not reproduced). Needs a map and seed.
- Floor blood and other decals are 16-unit squares: blocky at close range.
- `drawLastEnemies` ignores soldiers on other floors (marker missing when the last ones are upstairs).
- `saveProfile()` is called more than once per frame on multi-kills (atomic now, still synchronous).
- `buildShading` runs on the main thread at load (measured fine: whole startup under 2 s).
- Visual verification needs a display; sessions sometimes have none, so rendering changes may be unverified (say so).
- (Applied, kept for context) **Batch 1 review fixes** (reviewer verdict: acceptable with fixes):
  - `revealHostile` resets health to 60, healing a wounded hidden gunman (P2).
  - Civilians are still listeners in `deliverSound`, hunters in `updateSquad`, radio recipients in `radioReport`, candidates in the "squad mate sees the body" loop, and pullable across floors by `hearAcrossFloors`. Bystanders can therefore get Alert state, squad roles and radio chatter (P1; pre-existing).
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
- Civilians blocked stage clearing; markers leaked hidden gunmen; dormant sections revealed gunmen (all fixed in batch 1).
- Fireballs and shake survived restarts and floor changes; blood survived restarts (fixed).
- Corpses spinning and sinking (fixed earlier; `ragdollAngle` no longer accumulates).
- Profile/settings could be left half-written by a crash (atomic save now).

- Staged maps: a long divider wall can cross a doorway of a building standing beside it (seen as a 3330-unit concrete wall over an opening on layout 5, seed 1 in the arch test). Not fixed.
