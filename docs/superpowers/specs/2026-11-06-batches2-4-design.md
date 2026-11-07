# Batches 2-4 design: new guns, remodels and attachments, soldiers and maps

Date: 2026-11-06. Brainstormed with the user in one sitting so the work can run overnight. The user approved going
through every batch without stopping: each item ships as its own version (bump, commit, push), and every call made
without them is written in PROGRESS.md under "Overnight calls".

## Batch 2: about 20 new guns (original item 5a)

- List (approved): rifles HK416, SCAR-H, Steyr AUG, G36C, AKM; SMGs MP7, UMP45, P90, Vector; DMRs M110, SVD
  Dragunov, Mk14 EBR; snipers AWM, Barrett M82; shotguns M1014, Saiga-12; LMGs PKM, RPK; pistols Desert Eagle,
  Five-seveN, USP.
- Each gun: a modelgen script (`tools/modelgen/assets/guns/<name>.py`) built from real dimensions and reference
  photos, its rails per the batch 1 rail system (real rails only), stats in `src/core/Weapons.h` matching its class
  and real traits (calibre, rate of fire, magazine), a price, a firing sound (api.openverse.org if a fitting one is
  missing), tests (stats sane, model loads, rails valid).
- Anti-goal: guns that are reskins of each other with identical numbers.
- Builder's calls: prices scale with class like the existing guns; order of work goes class by class, about 5 a cycle.

## Batch 3: remodel the original 9 guns, better and new attachments (items 4, 6d, 5b)

- Remodel M4A1, AK-74, MP5A3, M24, M249, Remington 870, Glock 18, Beretta M9, S&W 686 from reference photos to the
  same standard as batch 2.
- Rebuild the existing 16 attachments in more detail; add about 15: flip magnifiers (3x; middle mouse flips while
  aiming; never with another magnifying optic), offset/canted red dot, LPVO, AK side mount, PEQ-style laser box,
  more grips, muzzle devices, stocks where the gun has a stock interface.
- Checks: `make gunview` renders headless; compare against references.

## Batch 4: detailed soldiers, bigger outside, map detail (items 3, 1, 8)

- Soldiers: about 10x the triangles (modelgen-quality body parts, gear, faces), distance LODs if frame time rises
  (user's choice), ragdoll keeps working (joints unchanged).
- Outside area: about 2x the area (user's choice), terraced hills you can climb, ridges, tree lines and groves,
  sniping spots that see into the compound.
- Map detail: all four the user picked: lighting and atmosphere (more light sources, dust, fog patches), clutter and
  props (pallets, tyres, sandbags, debris, furniture), building detail (window frames, trim, pipes, signs, roof
  edges, broken walls), ground detail (grass tufts, rocks, puddles, tyre tracks, paths).
- Constraint: measure with `--perf` where a display exists; otherwise keep counts bounded and say it was not measured.
