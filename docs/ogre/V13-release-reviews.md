# V13 · Release reviews

Two independent `game-reviewer` subagents (read-only), 2026-11-23, on `ogre-migration` at V11 plus the then
uncommitted V12 work: an **architecture** review and a **regression** review. Both read the plan, the handoff and the
V-phase records, and the code behind the recent changes. Their findings and the disposition of each are below; V14
carries out the repairs.

## Architecture review

| # | Sev. | Finding | Disposition |
| --- | --- | --- | --- |
| 1 | P1 | `main.mm` takes `argv[1]` as a diagnostic mode for **any** two-argument launch (`argc == 3`): `--seed 5`, `--screenshot out.png`, `--renderer ogre --layout 3` run without the lens frame, so night vision, hurt look, optics and aim focus are off for that run. Confirmed by reading `main()`. | **V14a** repair |
| 2 | P2 | The OGRE link depends on `-dead_strip`: `GameScene.cpp` calls legacy-only functions (`renderWorldGpu`, `finishWorldGpu`, `drawHeli`, `drawRopes`) whose files are not linked; GNU ld/lld would fail. | **V15** input (split GameScene.cpp before Linux) |
| 3 | P2 | Seam types (`w3d::MeshData`, `View`) live in the legacy `World3D.h`; `Game` still owns legacy members; `Canvas` changes layout under `DEADZONE_METAL_CANVAS` (ODR hazard), shared by GL. | **V15** input |
| 4 | P2 | Removal inventory: `make test` needs raylib-linked `uitests`/`soundtests`; `ogre-canvas-test` uses the legacy Canvas as reference; the mesh-manifest gate keys on raylib flags; viewers link `LIB_OBJS`; `--classic` sibling launch; default `make` target is legacy. | **V15** input |
| 5 | P2 | The GL Canvas still blends in linear light (V04a fixed Metal only); GLSL drift only checked by `make ogre-gl`. | Release risk with F06c/V11, **#238**; `--check` added to `make ogre` in **V14b** |
| 6 | P2 | Bundle detection depends on the working directory: a folder with `assets/` turns bundle mode off and the plugin then fails to load. | **V14b** repair |
| 7 | P2 | `LSMinimumSystemVersion 13.0` while the binaries carry the build host's minimum. | **V14b** repair (read the real minimum) |
| 8 | P2 | No HLMS disk cache; P6 (first frame with an empty cache) never measured. | **V14e** measure P6; cache is a follow-up if over budget |
| 9 | P3 | Texture cache files rewritten in place; two instances can read a half-written PNG. | **V14c** repair |
| 10 | P3 | Bundle argv handling misses `--renderer ogre --gunview out`, fixture directories; `--classic` in the bundle execs a missing sibling. | **V14b** repair |
| 11 | P3 | Diagnostics in the player binary, one non-incremental compile, no warnings. | Follow-up (V15/V17) |
| 12 | P3 | Stale docs: handoff "next block", no V12 record at review time, V04 parent unchecked. | **V14d** (V12 record now committed; V04 stays open by design) |

## Regression review

| # | Sev. | Finding | Disposition |
| --- | --- | --- | --- |
| P1-1 | P1 | Nobody has played or listened to the OGRE build: A09's interactive and listening parts unexercised (A10 V5/V6); `make ogre-ui-test`, `ogre-input-test`, `ogre-audio-test` not run in V05. | Owner session **open**; the three test targets run in **V14e** |
| P2-1 | P2 | Performance cases are idle frames (no combat), 2.3 ms GPU headroom; P2/P3 checked on 10 of 108; P6 unmeasured; M3 one run of five over 5 %. | **V14e**: P6 and a combat case; M3 for the owner |
| P2-2 | P2 | `--rebuild-check` runs without soldiers; soldier looks stay resident for the session. | Follow-up (bounded by looks; owner to accept or V15) |
| P2-3 | P2 | Packaging: minimum OS claim; "dependencies absent" without hiding Homebrew; README linked a missing V12 doc. | **V14b** (minimum OS); dyld log shows SDL3 loaded from the bundle, not Homebrew; V12 doc now committed |
| P2-4 | P2 | GL Canvas linear blending; `GameHud.cpp` comment now wrong. | #238; comment in **V14d** |
| P2-5 | P2 | Evidence predates later changes: `--flashbang`, `--hud`, `--hud-recovery` not re-run after V04a; V04 stills predate V03j; V03 per-row tables show pre-V03j values. | **V14e** re-run; **V14d** notes |
| P3-1 | P3 | `enterBundle` edge cases (as architecture #6, #10). | **V14b** |
| P3-2 | P3 | Shared texture cache between instances. | **V14c** |
| P3-3 | P3 | `--lensview --scale` unbounded; drop conversion duplicated with `GameView.cpp`. | Clamp in **V14b**; duplication noted |
| P3-4 | P3 | README says sky, weapon and soldier rendering are "scheduled for later"; the user's uncommitted `cargo_truck_*_lod.mdl` deletions. | README in **V14d**; the deletions are the owner's, left alone |

Checked by the reviewers and found sound: the V03j F04a formula (Metal and GLSL alike), V04a's non-sRGB view, the
V09 removal, read-back and threading paths (E07 audit), Canvas completion handlers and scissors.

## Open for the owner (from both reviews)

1. A09 interactive and listening parts (F1–S2), U1 pointer hit areas, S1/S2 audio: A10 V5/V6.
2. Accepted differences to sign off: W09 day shadows (lowest luma 0.903), T2 smoke (1.067), soldier viewer figure,
   C06 surface grain, M3's noisy run.
3. Linux: F06c, V10, V11 (#238), including the GL Canvas blending.
4. V09b (Vercel deployment), V15–V17.

## V14f · Focused re-review of V14a–e

A third `game-reviewer` read V14a–e. Resolved: architecture #1, #5 (drift check), #6, #7, #9, #10, #12; regression
P2-3, P2-4 (comment), P2-5, P3-1, P3-2, P3-3, P3-4; P2-1 measured. Its new findings, all repaired in V14f:

- P2: `writeCached` returned success when the rename failed (the cleanup reused the error code); now it keeps the
  result and also removes a partial temporary file when the PNG write fails.
- P3: packaged, `--gunview`/`--soldierview` with no output path would write inside the signed bundle; refused now.
- P3: `--lensview --scale nan` passed the clamp; non-finite scales fall back to 1 (checked: writes 1200 x 800).
- P3: the mode test now also checks every listed mode has a handler in `main.mm` (203 checks).
- P3: V14e's "41 ms GPU" was the command buffer's GPU span, which overlaps the next frame on Apple GPUs; the record
  now says so instead of claiming the frame is GPU-bound.
