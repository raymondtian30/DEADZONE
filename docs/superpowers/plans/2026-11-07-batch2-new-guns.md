# Batch 2: 21 new guns — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Add HK416, SCAR-H, Steyr AUG, G36C, AKM, MP7, UMP45, P90, Vector, M110, SVD, Mk14 EBR, AWM, Barrett M82, M1014, Saiga-12, PKM, RPK, Desert Eagle, Five-seveN, USP: each with a modelgen model built from real dimensions, real rails, its own stats, in groups that ship as their own versions.

**Spec:** `docs/superpowers/specs/2026-11-06-batches2-4-design.md` (Batch 2).

## Global Constraints
- Weapon ids are appended after `MACHINE_PISTOL` (saved kits store ids). `WEAPON_COUNT` grows per group.
- Every gun has a model folder (`modelFolder`), a modelgen script `tools/modelgen/assets/guns/<name>.py` (frame: mm, +X muzzle, +Y left, +Z up, bore on X, trigger at x = 0; handguns via `_pistol.py`), an `a.align` with rail keys, budgets (body 3k-9k tris).
- Rails per real gun (`attach::nativeRails`), mounts per real gun (`attach::mountable(weapon)` replaces the style test for OPTIC_MOUNT / RAIL_KIT).
- Behaviour that hung on style moves to WeaponDef data: `action` (Auto, Bolt, Pump), `stockOptic` (0 none, 1 red dot, 2 scope), `shellFed` (one shell at a time). Existing guns keep identical behaviour.
- Stats: real calibre/rate/magazine drive damage, fireDelay, magSize; menu bars 0..1; no two guns with identical numbers.
- Reference: real published dimensions (overall length, barrel length, height) — no image download (no display to compare; logged as an overnight call).
- Check every model by eye with `build/gunview <dir> --bare <id>` PNGs.

## Cycle 2.0 (v11.29.0): data refactor + scrolling gun lists
- [ ] Test `gun_behaviour_comes_from_its_data_not_its_class` (M24 bolt, 870 pump + shell fed, 686 shell fed, M4 stockOptic 1, M24 stockOptic 2, others 0).
- [ ] WeaponDef fields + replace `boltAction()`, pump checks (`GameCombat.cpp:345`, `GameGunRender.cpp:512`), `shellReload` (`GameCombat.cpp:759`), stock optic in GunModels (`s.optic`) and `fits(IRON_SIGHTS/RED_DOT)`.
- [ ] `attach::mountable(int weapon)` table; fits(RAIL_KIT/OPTIC_MOUNT) use it.
- [ ] Scrolling: loadout primary/secondary lists and gunsmith gun list use `core/ListScroll.h` when rows exceed the panel; tests `every_gun_can_be_reached_in_the_loadout_and_gunsmith_lists` (wheel / keys bring the last gun into view and it can be picked).
- [ ] Ship.

## Cycles 2.1-2.5: guns in groups (each v11.30.0 ... v11.34.0)
2.1 rifles: HK416, SCAR-H, G36C, AKM, Steyr AUG
2.2 SMGs: MP7, UMP45, P90, Vector
2.3 marksman/sniper: M110, SVD, Mk14 EBR, AWM, Barrett M82
2.4 shotguns + LMGs: M1014, Saiga-12, PKM, RPK
2.5 pistols: Desert Eagle, Five-seveN, USP
Each cycle:
- [ ] Tests first: `the_<group>_guns_are_in_with_their_own_numbers` (ids exist, class, magSize/fireDelay match real values, rails match the table, model loads with body + mag parts under budget).
- [ ] Weapons.h entries, nativeRails/mountable entries, modelFolder entries, fits by style where needed.
- [ ] modelgen scripts, `tools/modelgen/run.sh <names>`, gunview check by eye, iterate.
- [ ] `make test` green, README guns table, PROGRESS, version, commit, push.
