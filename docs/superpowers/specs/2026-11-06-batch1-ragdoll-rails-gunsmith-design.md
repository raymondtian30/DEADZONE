# Batch 1 design: ragdoll, rail system, gunsmith rework

Date: 2026-11-06. Part of the 10-item overhaul agreed with the user (items 9, 6e, 6a-c of the original request).
Batch 1 ships as up to three version bumps; the user reviews (and checks usage) after the batch, before batch 2.

## Intent

1. **Ragdoll.** Dead soldiers today tip 84 degrees about their feet as one stiff body and slide a little
   (`GameActorRender.cpp` crumple, `GameActors.cpp` death push). The user wants them to *crumple to the floor*:
   knees give, the body folds onto them and slumps, arms go limp. A body that dies next to a wall, crate or stairs
   slumps against it or drapes over it.
2. **Rails.** Attachments do not sit correctly on the rails today, and the slot model (one optic, one laser, one
   light, one grip, `attach::Fit`) cannot hold a magnifier behind a red dot. Each gun gets the rails the real gun
   has, with notches, and attachments clamp to them.
3. **Gunsmith.** The attachment list goes. The only way to fit something is to click a dot on a rail (or on the
   muzzle or magazine) and pick from a dropdown. Clicking a fitted part opens its menu (camo skins, remove) and lets
   you drag it along the rail.

## Goals

- Ragdoll: physics skeleton, every death different, collides with walls, props and stairs, settles and freezes.
- Ragdoll: the shot only nudges (a small push in the shot's direction); no flying bodies. Grenades still throw harder.
- Rails are per gun and match the real gun (an AK-74 has no top rail; it takes optics through a side-mount
  attachment). Picatinny-style notches; parts snap notch to notch.
- Any number of parts per rail, as long as they fit; a red dot plus a flip magnifier behind it works.
- Never two magnifying optics on one gun (ACOG + magnifier, scope + magnifier: refused).
- Dragging a part into another pushes the other one along the rail if there is room; if not, the drop is refused.
- Dots on every rail, on the muzzle and on the magazine. The dropdown lists only what fits that spot.
- Picking an unowned attachment asks "Buy for $X?" first. Owned ones say OWNED.
- Fitted part menu: camo skins (all **$250** each), remove. Skins: the existing `attach::skinDef` set
  (woodland, desert, urban, arctic camo, black, tan, olive drab), bought per attachment type.
- Flip magnifier: **middle mouse** while aiming flips it in and out of the sight line (rebindable).

## Non-goals (this batch)

- New gun or attachment models (batch 2/3). This batch only adds the data (rail definitions, mount points) and the
  magnifier and side mount as attachments, built with the current modelgen quality.
- Soldier model detail (later batch); the ragdoll drives the existing `buildSoldierModel` joints.

## Anti-goals

- Bodies that jitter, explode, stretch, sink through the floor or keep twitching after they settle.
- Frame-rate loss with many bodies on a big map.
- Breaking existing saved loadouts: old profiles must load, with their parts on sensible notches.
- Body placement changes that break existing body-finding (patrols find bodies by position).

## Approaches considered

**Rails / gunsmith**
- *Rail-first rewrite (chosen by the user).* Each gun lists rails (top, left, right, under, plus muzzle and
  magazine spots) with notch counts. A fitted part is {attachment, rail, notch, skin}. Flexible; old profiles need a
  one-time conversion. ~10-14 h.
- *Extend the slot model.* Add a MAGNIFIER slot and notch snapping. Faster, keeps saves, but rigid. Rejected.

**Ragdoll**
- *Physics skeleton (chosen by the user).* About 14 point masses with distance constraints and joint limits
  (Verlet), gravity, collision, sleep when still. Drives the existing soldier model joints.
- *Hand-made crumple animations.* Cheaper, but cannot drape or slump against scenery. Rejected.

## Design

### Ragdoll
- New `src/core/Ragdoll.h/.cpp` (platform independent): points (head, neck, chest, pelvis, 2 shoulders, 2 elbows,
  2 hands, 2 hips, 2 knees, 2 feet), bone length constraints, angle limits at knees, elbows, neck and spine (knees
  and elbows bend one way only), ground friction. Fixed 1/120 s substeps, a few constraint iterations.
- Collision through a callback into `Game`: floor height under a point (`supportAt`-style, includes crate tops and
  stair treads) and wall/prop blocking (`isFree`-style). Points stay outside walls and above props.
- On death: skeleton built from the soldier's current pose (standing, crouched, running), plus a small impulse at the
  hit point in the shot direction (larger for blasts, as today). Knees get an initial buckle so the fall starts as a
  crumple, not a plank.
- Sleep: when every point moves less than a threshold for ~0.5 s the body freezes (no more simulation). A grenade
  near a frozen body wakes it.
- The enemy's `x, y` follows the pelvis so body finding, blood pools and the minimap keep working.
- Render: `SoldierPose` gains optional joint positions; `buildSoldierModel` uses them instead of the walk cycle when
  set. The old `theta`/`buckle` topple is removed.
- Other floors (simulated in a reduced way while you are elsewhere): same skeleton, run at a lower rate; if that is
  too costly, settle instantly to a precomputed slump.

### Rails
- Per gun rail list in data: for model guns from `align.txt` (new keys: rails with start, end and normal) and for
  built-in guns from `builtinRailGeom`. Notch spacing 1 cm-scale Picatinny pitch (about 1 cm, 0.394 in in real life;
  tuned visually).
- Each attachment gets a mount: which rail types it accepts (top, side, under, muzzle, mag), its clamp length in
  notches and its footprint (what it covers), and whether it magnifies.
- New fit model: list of {id, rail, notch, skin} per gun, plus the flip state of a magnifier. Validation: on the
  rail, clamp within the rail, no overlap (footprints), at most one magnifying optic, sight-line order (magnifier
  behind a non-magnifying sight on the same rail).
- Profile migration: old slot fields map to the new list (optic to top rail at the nearest notch of `opticSlide`,
  etc.). A gun without a top rail (AK) gets its old optic on a side mount if one is owned; otherwise the optic is
  taken off but stays owned (no refund). *(Builder's call.)*

### Gunsmith
- Remove the attachment list panel. The gun preview shows a dot on each free notch region of each rail, the muzzle
  and the magazine.
- Click a dot: dropdown of attachments that fit there (name, price or OWNED, short stat line). Unowned: confirm
  "Buy for $X?". Then the part is fitted at the clicked notch (or nearest valid notch).
- Click a fitted part: menu with camo skins ($250 each, owned ones free to switch) and Remove. Press and drag the
  part: it moves notch by notch along its rail, pushing neighbours if there is room; invalid positions show red and
  are not taken on release.
- The existing `railMenu_` / `previewRailMenu` / `--rail-menu` spot menu is the starting point; extend it rather
  than writing a second one.

## Constraints

- `src/core/` stays raylib free (Ragdoll, rail data, fit validation are all there and tested headlessly).
- Tests in `tests/test_main.cpp` through `GameTest`: ragdoll settles, stays above floor, never inside a wall, drapes
  over a crate edge, sleeps; rail validation (overlap, push, magnifier rule, AK has no top rail); migration of an
  old profile; gunsmith clicks via `gunsmithFrameForTest`.
- Screenshots need a display; without one say so.
- Perf: measure with `--perf` with 10+ bodies; target no measurable loss once bodies sleep.

## Left to the builder

- Exact joint limits, masses, friction and impulse sizes (tune until it reads as a crumple).
- Notch pitch and per-gun rail lengths (match reference photos of the real guns where known).
- Dropdown layout and colours (follow the existing menu style).
- Middle mouse conflicts: it orbits the camera in third person only; first-person aiming uses it for the flip.
