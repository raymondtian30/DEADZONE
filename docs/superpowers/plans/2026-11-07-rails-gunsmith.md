# Rails + Gunsmith Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Real-gun rails with 1 cm notches, mounts that add rails, a flip magnifier behind a red dot, push-aside dragging, paid camo skins, and a gunsmith with no parts tray (dots on the gun only, buy confirmation).

**Architecture:** Keep `attach::Fit`'s one-part-per-kind slots (one sight, one magnifier, one laser, one light, one grip, muzzle, magazine, mounts) as the uniqueness rule; every rail part has a rail side and a whole-notch position. Rail availability comes from a per-gun table plus mount attachments (`RAIL_KIT` reused as the handguard rail, new `OPTIC_MOUNT`). The existing gunsmith spot menu / part menu / drag code is reworked, not replaced.

**Spec:** `docs/superpowers/specs/2026-11-06-batch1-ragdoll-rails-gunsmith-design.md` (Rails, Gunsmith).

## Global Constraints
- Skins: `bal::SKIN_PRICE = 250`, bought once per attachment type per skin; "AS MADE" free.
- Never two magnifying optics: magnifier only with a non-magnifying sight (red dot, holo, the M4's stock dot) ahead of it on the top rail.
- Notch pitch 1 cm: every saved/dragged slide is a whole number of cm.
- Real rails (native): M4A1 top+sides+under; AK-74 none; MP5A3 none; 870 none; M24 top+under; M249 top+sides+under; M9 none; 686 none; Glock 18 under. `OPTIC_MOUNT` adds top (AK, MP5, 870); `RAIL_KIT` ("HANDGUARD RAIL") adds sides+under (AK, MP5, 870).
- Old profiles load: parts on rails a gun no longer has come off but stay owned; slides round to notches.
- Ids and slots are appended only (saved profiles index them). `attOwned` widens to 64 bits.
- Middle mouse flips the magnifier while aiming.

## Review Focus
- Old profile with an AK optic / laser: loads, parts removed, still owned (Task 1 test).
- Dragging a part into a neighbour with no room on that side: refused, nothing moves (Task 1 test).
- Removing the red dot under a magnifier: magnifier comes off too (Task 1 test).
- Removing a mount with parts on its rails: those parts come off (Task 1 test).
- Buying a skin without the money: refused, money unchanged (Task 1 test).

---

### Task 1: Core rules (Attachments.h, Profile, Balance)
Produces: `attach::MAGNIFIER` slot + `MAGNIFIER_3X` id, `MOUNT` slot + `OPTIC_MOUNT` id; `attach::nativeRails(int weapon) -> unsigned` (bits `RAIL_TOP=1, RAIL_SIDES=2, RAIL_UNDER=4`); `Fit::rails(int weapon) -> unsigned` (native + mounts); `Fit::magnifierSlide`; notch rounding in `clampMounts` and `slideTo`; `Fit::slideTo` pushes the neighbour on the same rail when it has room; `attach::magnifies(int id)`; `effective(weapon, fit, bool magnified = false)`; `Profile::skinsOwned[attach::COUNT]` (bit per skin), `Profile::buySkin(int id, int skin) -> bool`; `attOwned` `uint64_t`.
Tests: `real_rails_decide_what_fits`, `mounts_add_rails_and_take_their_parts_with_them`, `parts_snap_to_whole_notches`, `dragging_a_part_pushes_its_neighbour_when_there_is_room`, `a_magnifier_needs_a_red_dot_or_holo_ahead_of_it`, `the_magnifier_zooms_only_when_flipped_in`, `skins_cost_250_once_per_attachment`, `an_old_profile_loads_onto_the_real_rails`; update old tests that used fractional slides or rails the gun no longer has.

### Task 2: Render (GunModels, AttachModels)
Magnifier (tube on a flip mount behind the sight; flipped aside when off), optic mount (AK side-rail mount / claw mount block with a top rail), handguard rail kit (rails along the handguard); rails drawn only where the gun has them. Checked with `build/gunview` PNGs.
Test: `the_magnifier_and_mounts_add_geometry` (poly count grows, magnifier behind the optic in z).

### Task 3: Gunsmith UI (Menus)
Remove the parts tray (`trayParts`, chips, held part). Dots (not "+") on every spot the gun can take something, including mount spots. Spot dropdown rows: name, price or OWNED; picking an unowned part opens "BUY <NAME> FOR $X?" with BUY / CANCEL. Part menu: skins with $250 or OWNED, REMOVE. Dragging moves whole notches and pushes neighbours.
Tests via `gunsmithFrameForTest`: `the_gunsmith_has_no_parts_tray`, `picking_an_unowned_part_asks_before_buying`, `a_skin_is_bought_from_the_part_menu`.

### Task 4: Magnifier in play
`Player::magnifierIn` toggled by middle mouse while aiming (when one is fitted); `effective(..., magnified)`; HUD/scope unchanged otherwise. Test `middle_mouse_flips_the_magnifier_while_aiming` (via a Game wrapper).

### Task 5: Ship
README gunsmith section, PROGRESS, v11.28.0, commit, push.
