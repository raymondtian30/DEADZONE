# V04 · The A09 behavior fixtures

Each of [A09's twelve fixtures](A09-behavior-fixtures.md) on both renderers, recorded three ways and kept apart:

- **Stills (observed by Claude):** the fixture's paired command-line stills, captured on legacy and OGRE with
  `tools/ogre_capture.py --case-file build/v04/cases.json --backend both --fixed-step` (V01; common arguments
  `--layout 3 --seed 7 --time 0 --weather 0`, A09's), compared with `tools/ogre_compare.py --run` (V02) and looked at
  side by side. [All stills](V04-stills.jpg) (each pair: legacy left, OGRE right).
- **Automated (headless):** the `tests/test_main.cpp` checks A09 names for the fixture, all passing in
  [V05's full run](V05-headless-tests.md) (483 tests, 0 failures). They test the simulation, which both renderers
  share; they say nothing about drawing.
- **Interactive and listening:** walking, clicking, dragging and hearing in the running game. Not done in this
  session (Claude does not drive the live game or listen); each is recorded as **unexercised**, for the owner.

Revision: `ogre-migration` after V06 (`f698a5f`) plus V04a's Canvas change; macOS 26.6.2, Apple M3, 2400 x 1600
captures.

## V04a · Repair: the Canvas blends in display values

U1 and U2 failed their first run: the four menu tabs came out at 1.52–1.74 x legacy's luma and the backpack at 1.27.
Everything the Canvas draws translucently (the panels' dark fills, the dimmed world behind the menu) was lighter:
the backpack panel over black 23 against 15 levels. Cause: the Canvas drew into the window's sRGB target, so the GPU
blended in linear light (F04's recorded limit), while legacy blends display values.

`MetalCanvasPass::drawFrame` (`MetalCanvas.mm`) now draws through a plain `BGRA8Unorm` view of the same drawable
(Metal allows an sRGB / non-sRGB view without a usage flag) and its shader returns display values as they are, so
colours are written and blended as bytes, as legacy's. The window's clear and OGRE's own passes are untouched.

| | Before | After |
| --- | --- | --- |
| U1 tabs 0–3, luma OGRE / legacy | 1.524, 1.665, 1.671, 1.737 | 0.995, 0.995, 0.999, 0.994 |
| U2 backpack | 1.267 | 1.000 (edges 1.000) |
| Every other V04 still | 0.96–1.07 | unchanged (0.963–1.067) |

Metal fixtures after the change, all exit 0: `--canvas-state`, `--canvas-shapes`, `--canvas-text`,
`--canvas-text-1x`, `--lens-check`, `--ramp-check`, `--fog-check`, `--sky-check`, `--rain-check`, `--wet-check`,
`--glow-check`, `--glass-check`, `--transparency-check`, `--viewmodel-check`, `--gun-check`, `--soldier-check`,
`--effects-check`, `--light-check`.

**GL3Plus is not changed.** The same fix on GL (encoding off for the Canvas, or a copy of the frame drawn over in
display values and written back) turned the whole test frame's background from 89, 108, 121 to the unencoded 26, 38,
48 on Apple's GL 4.1, even with the sRGB state restored after the Canvas: Apple's GL harness does not keep the window
encoded once the Canvas pass switches `GL_FRAMEBUFFER_SRGB`. So GL keeps F06b's Canvas (opaque shapes match Metal to
0.007 levels; translucent fills still blend in linear light), to be settled on a Linux host with F06c (#238).

## V04b · F1 · Stair transition

| | |
| --- | --- |
| Stills | `F1-stairs`: luma 0.963, edges 0.962; `F1-floor`: luma 0.986, edges 0.915. Same stairwell on both: treads rising into an open well, the upper floor's ceiling light and a soldier on the landing above; `--floor` shows the same floor and opening. Pass. |
| Automated | `stairs_change_floors_in_place_without_a_jump`, `stairs_are_climbed_gradually_and_walking_back_undoes_it`, `a_staircase_needs_a_moment_and_does_not_bounce_you_back`, `stairwells_are_open_and_show_the_other_floor`. |
| Interactive / listening | Walking halfway up, reversing and climbing to the landing: **Unexercised**: needs the owner in the running game. |

## V04c · F2 · Floor occlusion

| | |
| --- | --- |
| Stills | `F2-floor-enemy`: luma 0.986, edges 0.915. The `--floor --frame-enemy` still matches on both, but on this seed no soldier is in frame through the opening, so the still does not show the occlusion itself (A09: record another seed on the baseline if needed). The F1 still shows a soldier on the floor above through the well on both renderers. Matches; occlusion not shown by a still. |
| Automated | `a_floor_hides_a_soldier_on_another_floor_but_not_one_on_it`; the OGRE fixture `--other-floor-soldier-check` (C-phase) exits 0. |
| Interactive / listening | Following a soldier on the floor below through the well: **Unexercised**: needs the owner in the running game. |

## V04d · T1 · Window pane

| | |
| --- | --- |
| Stills | `T1-outside`: luma 0.984, edges 0.916; `T1-shatter`: luma 0.984, edges 0.915. The two-storey building, its frames, sills and panes match on both renderers, intact and after `--shatter`; at this framing the opened panes read the same on both. Pass. |
| Automated | `gpu_world_mesh_opens_broken_window_panes`, `right_at_a_window_a_round_aimed_a_little_up_or_down_still_breaks_the_glass`; `--glass-check` exits 0. |
| Interactive / listening | Breaking a pane at window height: **Unexercised**: needs the owner in the running game. |

## V04e · T2 · Smoke and cover

| | |
| --- | --- |
| Stills | `T2-smoke`: luma 1.067, edges 0.938. The cloud hides the background on both; OGRE's is a little lighter and denser on the right (luma 1.067, inside +-20 %). Pass, with that note. |
| Automated | None named by A09; `--transparency-check` and `--effects-check` (ordering of veils and effects) exit 0. |
| Interactive / listening | Moving so a wall passes in front of the cloud: **Unexercised**: needs the owner in the running game. |

## V04f · C1 · Live soldier

| | |
| --- | --- |
| Stills | `C1-enemy`: luma 0.983, edges 0.96. Same soldier, pose, rifle and position by the lamp post on both. Pass. |
| Automated | `a_soldier_coming_down_or_up_the_stairs_is_seen_walking_the_flight`; `--soldier-check` and `--soldier-pose-check` (C-phase) exit 0. |
| Interactive / listening | Watching a soldier walk near low cover: **Unexercised**: needs the owner in the running game. |

## V04g · C2 · Ragdoll

| | |
| --- | --- |
| Stills | `C2-standing`: luma 1.013, edges 0.959; `C2-killed`: luma 1.013, edges 0.937. Standing soldier, then after `--kill` a crumpled body with blood on the ground in the same place on both. Pass. |
| Automated | `a_killed_soldier_crumples_and_his_body_rests`, `ragdoll_crumples_and_settles_on_flat_ground`, `ragdoll_never_ends_inside_a_wall`, `ragdoll_drapes_over_a_crate_edge`; `--ragdoll-check` exits 0. |
| Interactive / listening | Watching a downed soldier settle: **Unexercised**: needs the owner in the running game. |

## V04h · W1 · Reload

| | |
| --- | --- |
| Stills | `W1-reload-0.25`: luma 0.996, edges 0.983; `W1-reload-0.75`: luma 0.994, edges 0.944. Both phases match: the support hand away with the magazine at 0.25, seating it at 0.75, same rifle pose. Pass. |
| Automated | `reload_animation_moves_the_hand_and_the_magazine`; `--gun-check` and `--viewmodel-check` exit 0. |
| Interactive / listening | Firing and reloading a magazine-fed rifle: **Unexercised**: needs the owner in the running game. |

## V04i · W2 · Sight picture

| | |
| --- | --- |
| Stills | `W2-hip`: luma 0.992, edges 0.978; `W2-aim`: luma 0.997, edges 0.988; `W2-aim-fire`: luma 0.999, edges 0.983. Hip and aimed framing match; aimed, the scope sits at the centre on both; firing shows the flash and recoil frame on both. Pass. |
| Automated | `iron_sights_line_up_on_the_aim_line`, `aiming_zooms_both_axes_instead_of_stretching`, `every_attachment_builds_a_sensible_model_and_keeps_the_sights_on_the_aim_line`, `a_round_aimed_up_lands_on_the_crosshair_line`. |
| Interactive / listening | Firing while aimed and the view settling: **Unexercised**: needs the owner in the running game. |

## V04j · U1 · Menu tabs and pointer

| | |
| --- | --- |
| Stills | `U1-tab0`: luma 0.995, edges 0.987; `U1-tab1`: luma 0.995, edges 0.993; `U1-tab2`: luma 0.999, edges 0.977; `U1-tab3`: luma 0.994, edges 0.993. Map, Loadout, Character and Gunsmith panels and their highlighted tabs agree on both. Failed first at 1.52–1.74 x legacy's luma; passes after V04a. |
| Automated | `build/uitests` (menus) is outside the split target and was not part of V05. |
| Interactive / listening | Clicking the four tab labels at this display scale: **Unexercised**: needs the owner in the running game. |

## V04k · U2 · Backpack round trip

| | |
| --- | --- |
| Stills | `U2-pack`: luma 1.0, edges 1.0. Same backpack screen, slots, counts and buttons on both. Failed first at 1.27 x legacy's luma; passes after V04a (1.000). |
| Automated | `backpack_belt_slots_take_equip_unequip_swap_and_drop`, `pack_capacity_and_sanitize`, `dropped_backpack_items_land_on_the_floor_and_can_be_picked_up`. |
| Interactive / listening | Moving a spare utility to the belt, closing and reopening: **Unexercised**: needs the owner in the running game. |

## V04l · S1 · Positional sound

| | |
| --- | --- |
| Stills | No still: a listening fixture. |
| Automated | `positional_audio_pans_and_attenuates`, `sound_flood_goes_around_and_doors_muffle`. Audio is the same code (`src/audio/`) on both renderers. |
| Interactive / listening | Listening on headphones for direction, distance and a wall: **Unexercised**: needs the owner in the running game. |

## V04m · S2 · Rain and volume controls

| | |
| --- | --- |
| Stills | `S2-rain`: luma 0.995, edges 0.993. The rainy mission's opening still matches on both (streaks, wet ground, sky). Pass for the picture; the fixture itself is about sound. |
| Automated | `rain_and_thunder_hide_footsteps_but_not_gunfire`. |
| Interactive / listening | Rain outdoors and under a roof, Weather and Master Volume: **Unexercised**: needs the owner in the running game. |
