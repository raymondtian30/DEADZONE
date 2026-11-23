# OGRE migration plan

Planning snapshot: 2026-11-17. Branch: `ogre-migration`.
Tracking: [#222](https://github.com/raymondtian30/DEADZONE/issues/222),
[renderer seam #208](https://github.com/raymondtian30/DEADZONE/issues/208).
Session state and restart instructions: [OGRE-HANDOFF.md](OGRE-HANDOFF.md).

## Top project priority for the next code agent

The owner has designated this OGRE work as the top project priority. At the start
of the next development session, read [AGENTS.md](AGENTS.md) and the handoff, then
resume the next incomplete block whose dependencies are satisfied (initially
A01). Continue eligible OGRE blocks before unrelated features, cleanup or backlog
work unless the user explicitly redirects the session. Preserve the decision and
review gates below; priority does not authorize skipping them.

## Scope and decision gates

Evaluate OGRE-Next on Apple Silicon with Metal first. OGRE 1.x is an alternative
if the spike exposes a concrete reason to compare it. Development stays C++17,
code-first in VS Code, with procedural maps. Preserve simulation, AI, collision,
navigation, combat, settings and save compatibility.

This PR contains the plan and baseline environment evidence. The engine decision is pending.
Per #222, build the evaluation in a scratch project outside this repository;
no migration implementation reaches `main` until the spike is accepted. Record
the owner's engine and web-build decisions before starting implementation.
If the decision is go, create follow-up phase issues with acceptance criteria;
complete the renderer seam first. A no-go still produces a useful spike report.

Keep the legacy renderer available during validation. Initially propose retaining
the existing CPU raycaster for web, subject to the owner's decision. S26 decided to drop the web build at cutover; it stays buildable and deployed until then. Linux follows
the macOS prototype. Do not assume OGRE improves assets or guarantees better speed.

## How the 30-minute blocks work

**Each checkbox below is one approximately 30-minute work block.** Select one
eligible block, work on that specific result, verify it, and update the handoff.
The IDs are stable so another session can resume without reconstructing the plan.

- **When you finish a block and its completion check passes, immediately mark it
  done:** change its checkbox here from `- [ ]` to `- [x]`. Record the block ID,
  evidence, limits and next eligible block in the handoff before starting another
  block or ending the session. Do not leave finished blocks unchecked. Partial or
  blocked blocks stay unchecked.
- At about 30 minutes, record the exact state. If unfinished, leave the parent
  unchecked and add named child blocks such as `S08a` and `S08b`, each with its own
  small output. Do not quietly turn one block into a multi-hour task.
- Dependency builds may run longer than a block. Separate configure, launch,
  inspect and repair blocks; record the running command/process before switching
  tasks. Keep communicating while builds and tests run.
- Entries marked **repeat** are templates: create a separate checkbox and evidence
  record for every named material, effect, weapon family, platform or scenario.
  Completing one instance does not complete the category.
- Review blocks include reporting only. Each accepted finding becomes a separate
  repair block, followed by a focused re-review. Add blocks as evidence reveals
  work; the list is a starting decomposition, not a fixed price or total duration.
- Use separate implementation branches/worktrees for parallel work. Assign one
  writer per file/interface. Subagents read `CLAUDE.md` first; reviewers also read
  `.claude/agents/game-reviewer.md`. Parallelize after interfaces are agreed.
- Persist phase evidence under `docs/ogre/` when implementation begins; keep large
  captures, logs, dependencies and build products outside tracked source and link
  their artifact location. Do not commit credentials or machine-specific paths.

The earlier AI-assisted schedule was provisional, not a measured delivery rate.
Issue #222 estimates 3–6 weeks for its spike and 6–12 months for a solo full
migration. Re-estimate from completed blocks, compiler/runtime findings and review
repairs after the spike. Include integration, repeat instances and verification;
counting the seed checkboxes below is not an estimate for the whole migration.

## A — Baseline and acceptance agreement

These blocks prepare evidence; they do not change rendering behavior.

- [x] **A01** Record commit, compiler, OS, GPU, build flags and display access → baseline manifest is reproducible.
- [x] **A02** Inventory renderer inputs/outputs in `World3D.h` and `GameScene.cpp` → data ownership and CPU depth consumers listed.
- [x] **A03** Inventory all CLI/screenshot flags in `main.cpp` and the three viewer tools → compatibility checklist saved.
- [x] **A04** Launch the existing native build and test suite → commands and log paths recorded; failures remain explicit.
- [x] **A05** Inspect A04 results → actual pass/fail totals and pre-existing failures recorded without claiming GUI validation.
- [x] **A06** Capture one fixed seed/camera with `--perf` → image, resolution, warm-up and section timings saved.
- [x] **A07** Expand the baseline manifest for layouts 0–8, times 0–2 and weather 0–3 → 108 labeled cases with identical capture settings specified.
- [x] **A08 — repeat per small capture batch** Run and inspect a subset of A07 → every completed case has its command, capture and timings.
  - [x] A08-compound: inspect the 12 time/weather cases for layout 0.
  - [x] A08-warehouse: inspect the 12 time/weather cases for layout 1.
  - [x] A08-office: inspect the 12 time/weather cases for layout 2.
  - [x] A08-town: inspect the 12 time/weather cases for layout 3.
  - [x] A08-harbor: inspect the 12 time/weather cases for layout 4.
  - [x] A08-estate: inspect the 12 time/weather cases for layout 5.
  - [x] A08-refinery: inspect the 12 time/weather cases for layout 6.
  - [x] A08-border: inspect the 12 time/weather cases for layout 7.
  - [x] A08-complex: inspect the 12 time/weather cases for layout 8.
- [x] **A09** List behavior fixtures for floors/stairs, transparent objects, actors, weapons, UI and audio → each has an observable expected result.
- [x] **A10** Draft performance and visual acceptance thresholds from A06/A08 → proposed median/tail frame-time budgets, memory limits and intended visual changes documented.
- [x] **A11** Have a subagent review the baseline and scope → missing cases, assumptions and blockers reported with evidence.

Follow-up blocks from the independent A11 review. S01–S03 may proceed.

- [x] **A11a** Record actual offscreen dimensions, dynamic scale, presentation settings and MSAA for each backend before S17.
- [x] **A11b** Freeze or replay simulation state and verify camera, actor and weather state match across captures.
- [x] **A11c** Instrument through EndDrawing and verify exactly 210 post-warmup wall intervals, excluding screenshot export, before applying A10 budgets.
- [x] **A11d** Capture unobstructed alternate views for Town, Harbor and Complex.
- [x] **A11e** Exercise A09 interaction and listening fixtures and record observations before claiming parity. Accepted by the owner 2026-11-18 after listening in a manually launched game; see the handoff record.
- [x] **A11f** Independently re-review the evidence from A11a–e before accepting baseline comparisons.

Follow-up block from S25 (findings S24-7, S24-8 and S24-9).

- [x] **A12** Add the dynamic world scale to `--perf` output, then recapture the 108 A08 cases with `--fixed-step` on AC power with Low Power Mode off → per-case medians from at least five interleaved runs replace the variable-step A08/A10 numbers before V07 applies any budget, and the captures become the parity references.

## S — Isolated OGRE/Metal evaluation

Use a scratch project outside this repo. No production renderer changes.

- [x] **S01** Choose and pin an OGRE-Next revision; inspect official build/license guidance → revision, dependency list and source links recorded.
- [x] **S02** Fetch scratch dependencies and write explicit CMake options → source locations and configuration command recorded.
- [x] **S03** Configure the Apple Silicon Metal build → configure log saved, or first failure isolated into a repair block.
- [x] **S03a** Restore a working macOS generator (select full Xcode or validate a Command Line Tools generator), install the scratch dependencies and re-run the Metal configure. Verify generated arm64 Metal and sample targets before S04.
- [x] **S04** Launch the OGRE build → build log and process recorded; long-running compilation continues separately.
- [x] **S05** Inspect build results and run a supplied Metal sample → actual rendered output and backend log verified, or blocker recorded.
- [x] **S06** Build a minimal scratch application using the pinned revision → window lifecycle and clean shutdown observed.
- [x] **S07** Specify a temporary generated-map export format → explicit fields, indices, units and ownership documented.
- [x] **S08** Export one fixed map in the scratch workflow → counts and bounds match the unmodified game's generated data.
- [x] **S09** Upload one opaque mesh subset → winding, normals and coordinate axes verified in a capture.
- [x] **S10** Upload the remaining opaque subsets → map bounds and material grouping match S08.
- [x] **S11** Apply one PBS material with correct color spaces → albedo/normal/roughness inputs inspected under neutral lighting.
- [x] **S12** Add a sun and PSSM shadows from an official sample → one captured scene shows valid shadows and recorded settings.
- [x] **S13** Add 20+ point lights with clustered/Forward+ settings → actual visible lights and GPU configuration recorded.
- [x] **S14** Identify the custom HLMS insertion point for height fog → minimal MSL piece compiles with a constant diagnostic output.
- [x] **S15** Port the height-fog calculation into that piece → matched-camera fog capture inspected against the baseline.
- [x] **S16** Add frame timing and a warm-up protocol to the scratch app → timing source and sample collection validated.
- [x] **S17** Measure one map using A06's resolution/camera → median and tail times, hardware and feature differences recorded.
- [x] **S18** Verify current OGRE-Next Emscripten support from official sources → dated evidence and limitations recorded, not inferred from absence of a sample.
- [x] **S19** Inspect SDL/windowing, direct miniaudio, image decoding, fonts and PNG export options → proposed platform ownership and dependencies documented.
- [x] **S20** Assess Linux shader/backend work and packaging → untested items distinguished from verified support.
- [x] **S21 — conditional** If Metal/customization is unsuitable, specify a small OGRE 1.x comparison → added 30-minute comparison blocks and decision questions listed.
  - **Not triggered, 2026-11-18.** S23 and S24 found no reproducible Metal or customization blocker, and the owner chose not to run the comparison. Reopen S21a–c only if S25 measurements expose one. See the handoff S21a–c record.
  - Comparison specified at the owner's request. Run the following blocks only if a review identifies a reproducible Metal or customization blocker. Record the failing fixture and required behavior first. Each block is approximately 30 minutes.
  - [x] **S21a — conditional, not triggered (2026-11-18)** Pin an OGRE 1.x revision, identify its supported macOS backend, and build/run a minimal arm64 window in a separate scratch directory. Which backend actually presents on the same M3? Save configure flags, log and capture, or the first blocking error.
  - [x] **S21b — conditional, not triggered (2026-11-18)** Reproduce the failing case using the S08 geometry subset and S15 camera where applicable. Does 1.x satisfy the same requirement through a supported shader or backend interface? Save paired captures, shader sources and required engine patches.
  - [x] **S21c — conditional, not triggered (2026-11-18)** Compare both paths on that fixture. What build, shader maintenance and platform costs would switching introduce? Record differences in workload and presentation before interpreting timings. Deliver a retain/switch/defer recommendation for S26, including any unresolved evidence.
- [x] **S22** Write the spike report → build steps, captures, lights, custom fog, timings, web findings and remaining risks linked.
- [x] **S23** Ask one subagent to review architecture/platform conclusions → findings reference the report and source evidence.
- [x] **S24** Ask an independent subagent to review validation/performance claims → unsupported claims and missing comparisons listed.
- [x] **S25** Resolve review findings through child blocks and revise the estimate → each finding has a disposition and evidence.
  - [x] **S25a** Measure Metal GPU and CPU time per frame, serial and paced, an opaque and a combined fixture, memory and cold compile against cooled legacy runs.
  - [x] **S25b** Version the scratch inputs, correct S17/S22/A10, amend R04/P02/P06/P16/W08/W09/F01/F02, add A12 and write the dispositions and revised estimate.
- [x] **S26** Present the report for the owner's decision → engine choice, accepted budgets, web policy and go/no-go recorded.
  - **Decided 2026-11-18** ([record](docs/ogre/S26-decision.md)): OGRE-Next v3.0.0 with Metal; conditional go; drop the web build at cutover; A10 budgets accepted with changes.

**Gate S:** S26 must record acceptance before implementation blocks below begin. **Passed 2026-11-18 as a conditional go:** R01–R12 and A12 may start. Checkpoint P00 must pass before P02 or any later block adds OGRE to the game build.
Publishing a planning PR does not satisfy this gate or close #222.

## R — Renderer seam, first implementation phase (#208)

- [x] **R01** Create one follow-up issue per implementation phase → issue links and scoped acceptance checks added to this plan/handoff. R uses #208; P #224, W #225, E #226, C #227, F #228, V #229.
- [x] **R02** Inventory test linkage and renderer calls reachable from tests → proposed simulation/mesh versus renderer target split documented. [Inventory and proposal](docs/ogre/R02-test-linkage.md).
- [x] **R03** Extract `SoldierPose`/`SoldierLook` into a small plain-data header → `src/gfx/` no longer needs `game/Game.h` for those types. Done in v11.73.2 ([#230](https://github.com/raymondtian30/DEADZONE/pull/230)).
- [x] **R03a** Move the pure helpers that tests and simulation need out of `GameGunRender`, `GameScene` and `GameActorRender` into non-drawing files → the R02 presentation-removed probe no longer reports them.
- [x] **R03b** Move drawing functions out of `GameHeli`, `GameInjury`, `GameNavigation`, `GameWorld`, `GameStages`, `GameCombat` and `GameFx`, and the classic texture loading out of `GameFx` → simulation objects reference no `Canvas` or `loadPixelImage` symbol.
- [x] **R03c** Put `w3d::Renderer` behind a small interface created by the render library, and move `renderWorldGpu` and the GPU uploads into `GameWorldGpu.cpp` → no simulation or mesh object references a `w3d::Renderer` symbol.
- [x] **R03d** Move the 12 menu tests into a `build/uitests` binary run by `make test` → test counts add up and both binaries pass.
- [x] **R04** Partition source lists for simulation, mesh generation and rendering → dry-run build shows deliberate target membership. Per S23-1, inspect compile inputs, link inputs and dependency checks separately for the web, viewer, test, legacy native and optional OGRE targets; the web build must not discover OGRE or SDL sources.
- [x] **R05** Isolate the tests' WAV decoding dependency → sound tests retain coverage without requiring a graphics context.
- [x] **R06** Wire the headless test target to the partitioned sources → linker inputs exclude GPU renderer objects or document unavoidable exceptions.
- [x] **R07** Add a field-by-field `MeshData` hash utility for tests → vertices/indices/material fields covered without hashing struct padding.
- [x] **R08** Record pre-refactor hashes for layouts 0–8, seed 1 → all nine reference hashes saved before builder edits.
- [x] **R09 — repeat per helper** Extract one category from `buildWorldMesh` → helper is about 200 lines or less and has focused bounds/count coverage.
  - [x] **R09a** World surfaces — stairwell and ceiling bounds.
  - [x] **R09b** Perimeter panels — isolated panel count and footprint.
  - [x] **R09c** Facade — isolated wall triangle count, index range and bounds.
  - [x] **R09d** Container — isolated wall triangle count, index range and bounds.
  - [x] **R09e** Crate — isolated wall triangle count, index range and bounds.
  - [x] **R09f** Car — isolated wall triangle count, index range and bounds.
  - [x] **R09g** Sandbag — isolated wall triangle count, index range and bounds.
  - [x] **R09h** Desk — isolated wall triangle count, index range and bounds.
  - [x] **R09i** Planter — isolated wall triangle count, index range and bounds.
  - [x] **R09j** Barrier — isolated wall triangle count, index range and bounds.
  - [x] **R09k** Lamp — isolated wall triangle count, index range and bounds.
  - [x] **R09l** Barrel — isolated wall triangle count, index range and bounds.
  - [x] **R09m** Dumpster — isolated wall triangle count, index range and bounds.
  - [x] **R09n** Hedge — isolated wall triangle count, index range and bounds.
  - [x] **R09o** Cardboard — isolated wall triangle count, index range and bounds.
  - [x] **R09p** Cooler — isolated wall triangle count, index range and bounds.
  - [x] **R09q** Water — isolated wall triangle count, index range and bounds.
  - [x] **R09r** Rock — isolated wall triangle count, index range and bounds.
  - [x] **R09s** Tree — isolated wall triangle count, index range and bounds.
  - [x] **R09t** Rack — isolated wall triangle count, index range and bounds.
  - [x] **R09u** Openings — door-frame bounds and count.
  - [x] **R09v** Ceiling lights — panel bounds/count and stairwell exclusion.
  - [x] **R09w** Adjacent floors — stairwell heights and tread counts.
- [x] **R10** Turn `buildWorldMesh` into a dispatcher → all nine hashes match R08, including foliage attribute encodings.
- [x] **R11** Launch the full suite and a matched performance capture → commands and artifacts recorded.
- [x] **R12** Inspect R11 and obtain a renderer-seam subagent review → tests, hash checks, mesh budgets and review findings resolved through child blocks. [Record](docs/ogre/R12-review.md).
- [x] **R12a** Make the mesh-reference check fail instead of skip when required: `MESH_REFERENCE_REQUIRED=1` errors on a toolchain mismatch, Gate R/P runs set it; run the three suites before the manifest diff so a diff failure does not hide them.
- [x] **R12b** Add a toolchain-agnostic mesh comparison: build `tests/mesh_reference.cpp` at dcdbbc0 in a `git worktree` with the current toolchain and diff its output against the current build.
- [x] **R12c** Pin the multi-floor paths: manifest rows for ground level after `refreshUpperMeshes()`, an upper floor and a basement, captured from dcdbbc0 as in R12b.
- [x] **R12d** Hash `texturePaths()[layer]` and the cutout flag instead of the raw `modelTex` slot, so a new scanned model in one layout does not change the hashes of later layouts.
- [x] **R12e** Tighten the focused helper tests: bounds to footprint ± documented overhang, one scanned-model case per helper, `mat`/`glow`/foliage `modelTex` assertions, and arch, storey-over-door and `gutterAcross` coverage.
- [x] **R12f** Record the triangle budget on the full drawn mesh (ground plus uppers and floor below) for several seeds, or make it an explicit OGRE requirement, before the W blocks.
- [x] **R12g** Independently re-review R12a–f before Gate R.

**Gate R:** behavior-neutral seam verified before introducing the production OGRE backend. **Passed 2026-11-18:** R12 and R12a–g complete; the owner marked the gate passed. Gate R and every P/W block that touches the world mesh run `make test MESH_REFERENCE_REQUIRED=1` (a missing manifest for this toolchain fails; recapture it with `build/mesh_reference` after an OS or compiler update, once `tools/mesh_reference_compare.sh` shows no change) and `tools/mesh_reference_compare.sh`. A block that changes the mesh on purpose follows the rebase rule in that script's header. `make test` also fails when any case in seeds 1–5 reaches 500,000 triangles (R12f).

## P — Platform, Canvas and first production frame

Tracking: [#224](https://github.com/raymondtian30/DEADZONE/issues/224).

- [x] **P01** Define platform interfaces for window/input, audio, images, fonts and screenshots → ownership and shutdown order written down.
- [x] **P00 — S26 checkpoint** Before P02, extend the S25 combined fixture with stand-in actor and held-weapon loads and time it as in S25 → GPU time per frame fits the accepted budget with recorded headroom, or the owner revisits the go decision.
- [x] **P02** Add an optional pinned OGRE build target → existing native and web targets remain independently buildable. Per S23-1, `make web`, `make test`, the viewers and the legacy native build succeed on a host without OGRE or SDL installed.
- [x] **P03** Wire the chosen window layer to OGRE Metal → resize, focus, close and clean shutdown observed.
- [x] **P04** Map keyboard/mouse events into the existing `InputState` → movement, mouse capture and focus-loss behavior checked.
- [x] **P05** Map controller and configurable bindings → input parity checklist exercised, or unsupported devices explicitly recorded.
- [x] **P06** Implement image decoding and PNG writing adapters → known image round-trip and screenshot output inspected. Per S23-2, read the final composed frame either before present from a drawable created with downloads enabled and retained until the copy completes, or from a readable offscreen target that is then presented. Record which.
- [x] **P07** Implement font loading and measurement → regular/bold text baselines and widths compared with Canvas expectations.
- [x] **P08** Implement Canvas transforms, clipping and alpha blending → a small diagnostic capture checks all three.
- [x] **P09 — repeat per primitive family** Port Canvas fills/strokes/images → diagnostic captures verify scale, rotation and clipping.
- [x] **P10** Port Canvas text drawing → menu text and HUD labels render with correct positioning and DPI.
- [x] **P11** Connect HUD and one menu to the OGRE frame → native Metal capture contains the world placeholder and usable UI.
- [x] **P12 — repeat per remaining screen** Exercise a menu/inventory/settings flow → text, scrolling, selection and pointer hit targets agree.
  - [x] **P12a** Map strip scroll and selection
  - [x] **P12b** Loadout list and preview
  - [x] **P12c** Character gear and look
  - [x] **P12d** Gunsmith list and rail menu
  - [x] **P12e** Settings sliders and return navigation
  - [x] **P12f** Keybind selection and persistence
  - [x] **P12g** Backpack item hit targets and drop
  - [x] **P12h** Pause actions and return to map
- [x] **P13** Add a direct miniaudio device/asset adapter → one sound plays and releases cleanly.
- [x] **P14 — repeat per sound category** Port positional/looping/UI/voice behavior → audible checks include pause, restart and level transitions.
  - [x] P14a Positional shots, distance and wall filtering
  - [x] P14b Recorded rain through pause, restart and map changes
  - [x] P14c Local UI feedback
  - [x] P14d Spoken callout and radio squelch/voice
- [x] **P15** Add an explicit renderer selector and isolated legacy path → each backend starts/shuts down; web keeps the legacy renderer until cutover (S26).
- [x] **P16** Wire every existing screenshot/setup flag into the OGRE entry path → flag checklist from A03 passes in repeatable small batches. Per S23-2, capture an asymmetric HUD on a known frame and verify dimensions, orientation, channel order and recovery after a failed export.
- [x] **P17** Have a subagent review context, event and resource lifetimes → all accepted findings get repair/re-review blocks ([P17 record](docs/ogre/P17-lifetimes.md)).
  - [x] P17a Save the profile on every Metal quit path (window close, pause-menu quit) → a headless test or scripted quit shows experience persisted; re-review.
  - [x] P17b On focus loss, release the trigger, clear held input and keep pumping `audio_.update()` → a test shows a cooked utility released and fallback rain still scheduled; re-review.
  - [x] P17c Catch exceptions inside the canvas listener and rethrow after `renderOneFrame` → a forced font failure exits cleanly without a hang; re-review.
  - [x] P17d Pool canvas textures by size and ring three vertex buffers → per-frame allocation count drops to zero in steady state and captures still match; re-review.
  - [x] P17e Remove `OgreMetalView` from the SDL content view before `~Root`, or document that one SDL window serves exactly one Root; re-review.

The first usable OGRE production frame needs its own HUD/menu drawing. Do not
assume raylib's OpenGL Canvas can draw inside OGRE's Metal rendering context.
Use separate backend lifecycles or executables while comparing renderers.

## W — World, materials and lighting

Tracking: [#225](https://github.com/raymondtian30/DEADZONE/issues/225).

**Mesh budget (R12f):** the world frame must draw the full static mesh, adjacent floors included, at up to 500,000 triangles within the A10 budgets; see [the R12f record](docs/ogre/R12f-triangle-budget.md).

- [x] **W01** Define units, Z-up conversion, winding, projection and normal rules → one axis/size reference fixture passes. [W01 record](docs/ogre/W01-space.md).
- [x] **W02** Upload world geometry as OGRE v2 meshes grouped by datablock → bounds/counts agree with the source mesh. Bind scanned-model textures by `worldmodel::texturePaths()[layer]` (decode `modelTex`: layer, `-(layer + 2)` cutout, `-1` world material); layer numbers are first-use slots, never stable IDs (R12d). [W02 record](docs/ogre/W02-world-upload.md).
- [x] **W03** Support level rebuild/unload and destructible updates → one broken pane/door and level change release stale resources. [W03 record](docs/ogre/W03-rebuilds.md).
  - [x] **W03a** Time `OgreWorld::setStatic` under `--perf` and walk the player across about 200 of `worldSignature`'s 400-unit cells on one layout. Every crossing re-splits and re-uploads the whole level (235k–434k triangles), so record the spike and the VaoManager pool growth. Then decide whether to keep the position term out of the OGRE path's static signature, to move near-player LOD into its own group, or to reuse buffers. [W03a record](docs/ogre/W03a-walk-rebuilds.md).
  - [x] **W03b** Make `--world-check` independent of `worldgroups::split`: count exact-zero triangles in the source separately and checksum each group's positions against the source triangles, so a wrong degenerate threshold or grouping key fails. [W03b record](docs/ogre/W03b-independent-check.md).
  - [x] **W03c** Count triangles whose vertex normals do not decide their winding (sum about zero or in the face plane) in `OrientStats`. Add threshold tests for large-coordinate slivers and tiny triangles, and a dynamic-mesh test with a door opening between frames. Note for W05/W07: leaf cards, glass and one-sided faces rely on `CULL_NONE`, and foliage UVs ride in `glow`/alpha. [W03c record](docs/ogre/W03c-orientation-edges.md).
- [x] **W04 — repeat per material family** Convert current textures/tints to PBS datablocks → albedo, normal, roughness, alpha and emissive behavior checked. Do not read `glow` as emission for `world/foliage`: leaf cards carry their own u in `glow` and v in alpha (W03c).
  - [x] **W04a** PBS for the world: shared material table, legacy UV/tangent projection, vertex colour and glow pieces for PBS, datablock per group, textures through OGRE's resource system, fixed test light, material board. [W04 record](docs/ogre/W04-materials.md).
  - [x] W04 brick, planks, grass, asphalt, diamond, tiles, gravel, pavers, rubber, bark, rocksoil: photo albedo, normal and roughness maps.
  - [x] W04 concrete, corrugated, fabric, carpet, ceiling, plaster: painted grey photo under the game's colour.
  - [x] W04 scanned models and cutouts: model texture, alpha test.
  - [x] W04 glow: emission as legacy.
  - [x] **W04b** Port the procedural textures for plastic, studs, leaves and water (`World3D.cpp` `buildMaterials`) into a shared generator so both renderers use the same pixels.
  - [x] **W04c** Port legacy's extra surface terms as a PBS piece: the de-tiling second sample (`kDetile`), the broad light/dark variation, and gravel mixed into grass.
  - Glass's Fresnel alpha belongs to F03; leaf cards to W05.
- [x] **W05** Decode foliage's packed glow/alpha UV fields explicitly → leaf cards retain their correct silhouette and shadow cutouts. Leaf cards are one quad with one normal and are seen from both sides. Keep them double-sided (no culling) and light the face toward the eye, as legacy does (W03c).
- [x] **W06** Port floor paint and zone-grid inputs → two floors display their own overlays without bleeding. [W06 record](docs/ogre/W06-floor-grids.md).
- [x] **W07** Connect sun/time-of-day state → day, dusk and night fixtures have recorded exposure and sun direction. [W07 record](docs/ogre/W07-sun.md). Culling stays off (W01). Before any block turns it on for opaque groups, compare captures and check the triangles `--world-check` reports as undecided (1–3 per layout). Glass, leaf cards and other one-sided faces must stay double-sided (W03c).
- [x] **W08** Connect room lights, flashlight and clustered settings → crossing a doorway preserves indoor/outdoor visibility. Per S24-3/S24-9, log per-cluster light counts at the game's 32-light limit and time lights with shadows and fog both on and off. [W08 record](docs/ogre/W08-clustered-lights.md).
- [x] **W09** Tune shadow cascades and bias → near/far, indoor and foliage fixtures inspected for acne and detachment. Per S24-3, record shadow-pass GPU time per cascade and move the camera across split boundaries. [W09 record](docs/ogre/W09-shadows.md).
- [x] **W10 — repeat per repeated prop family** Add instancing with explicit lifetime/bounds rules → draw/instance counts and visibility checked.
  - [x] W10 scanned world models (crates, barrels, rocks, trees, vehicles, panels, mountains): one mesh set per model file, scaled instances. [W10 record](docs/ogre/W10-instancing.md).
- [x] **W11 — repeat per terrain/building/vegetation category** Check the generated world against baseline → geometry and collision alignment recorded.
  - [x] W11 terrain, buildings and vegetation: nine layouts against legacy, structural edge alignment and collision alignment recorded. [W11 record](docs/ogre/W11-world-vs-baseline.md).
- [x] **W13** Follow-ups from W10 and W11 (owner deferred W13b–d past the W12 review) → each child fixed or decided, with evidence.
  - [x] **W13a** Built-in repeated props (desks, sandbags, lamps, barriers and other generated boxes): decide whether instancing them pays, given their per-placement sizes and materials (from W10). [Decision and nine-layout census](docs/ogre/W13a-built-in-props.md).
  - [x] **W13b** Trace why car tyres (`kRubber`) are white on OGRE. Mixed-material triangles now take legacy's provoking (last) corner. [W13b record](docs/ogre/W13b-tyres.md).
  - [x] **W13c** Layout 6 indoor ceiling lit on OGRE, dark on legacy: check W08 indoor ambient and room lights on ceilings. Cause: PBS Fresnel-weighted ambient specular, which legacy does not have; removed. [W13c record](docs/ogre/W13c-ceiling.md).
  - [x] **W13d** The lighter rectangular band on layout 0's near ground: check W04c's per-vertex variation and gravel weights on large ground triangles. Decided: it is legacy's own variation term, which legacy's daylight clipping hides; no change (exposure is F04). [W13d record](docs/ogre/W13d-ground.md).
- [x] **W12** Obtain a material/lighting subagent review → color spaces, transparency, units and per-frame uploads examined. [Review, evidence and verification criteria](docs/ogre/W12-material-lighting-review.md).
  - [x] **W12a** Correct world-space grid lookups for placed model instances. Verify against baked geometry and obtain focused re-review.
  - [x] **W12b** Correct PBS normalization for paint and blood. Verify controlled swatches and obtain focused re-review.
  - [x] **W12c** Match dirt-path predicates to the generated paint encoding. Verify boundary samples on both backends and obtain focused re-review. [W12c record](docs/ogre/W12c-path-paint.md).
  - [x] **W12d** Repair lighting diagnostic shadow selection and cluster readback. Verify both fixture modes and obtain focused re-review. [W12d record](docs/ogre/W12d-light-diagnostic.md).

## E — World effects and shared GPU depth

Tracking: [#226](https://github.com/raymondtian30/DEADZONE/issues/226).

- [x] **E01** Inventory every `occluded`, `depthFor` and `restoreNearer` consumer → each has an assigned 3D replacement. [Consumer inventory](docs/ogre/E01-depth-consumers.md).
- [x] **E02** Implement one depth-tested billboard fixture → solid-wall occlusion and partial coverage captured.
- [x] **E03 — repeat per pickup/door/sprite category** Replace one CPU-clipped drawing path → fixture verifies visibility above/below floors. [Captures](docs/ogre/E03-floor-sprites.jpg).
- [x] **E04 — repeat per tracer/particle category** Port one effect to GPU geometry/particles → motion, lifetime and depth checked. [Metal captures](docs/ogre/E04-effects.jpg).
- [x] **E05 — repeat per footprint/decal category** Port one ground mark → floor attachment, slope and overlap inspected. [Metal captures](docs/ogre/E05-ground-marks.jpg).
- [x] **E06** Test transparent ordering around glass, water and particles → representative near/far intersections recorded. [Metal captures](docs/ogre/E06-transparency.jpg).
  - [x] **E06a** Effects in front of a pane are tinted by it, because panes draw after all effects. Legacy tints only sprites behind glass (`tintBehindGlass`). Split per effect (not per item): effects a pane covers (`glassOnRay`) draw before the glass, the rest after. Implemented in v11.74.3; Metal check passed ([captures](docs/ogre/E06a-transparency.jpg)). Accepted approximations: each effect is judged at one point (a tracer by its head, a smoke puff by its centre, the sniper laser by its scope); effects behind glass take every pane's tint, not only the first; glass on another floor is not considered. Verify with `--transparency-check`: the front-of-pane particle centre matches the clear capture.
- [x] **E07** Remove continuous scene color/depth readback from the OGRE frame path → code inspection and runtime trace show no per-frame readback dependency. [Record](docs/ogre/E07-readback.md).
- [x] **E08** Have a subagent audit the E01 consumer list against source → every replaced or intentionally retained path accounted for. [Audit](docs/ogre/E08-audit.md).
  - [x] **E08a** Port lean roll to the OGRE camera. Legacy rolls the whole picture when leaning (`applyLeanRoll`). `w3d::View`, `fillWorldCamera` and `OgreWorld::setCamera` have no roll, so the Metal view stays level; the door and pickup prompts (`drawWorldInteractionHints`) are unrolled too, and so agree with it today. Add the roll to the view, `w3d::project` and the prompts together. Verify with a leaning capture next to a door.

One-shot screenshot readback is allowed. Gameplay must not depend on reading
the complete scene back to the CPU every frame.

## C — Characters, weapons and moving models

Tracking: [#227](https://github.com/raymondtian30/DEADZONE/issues/227).

- [x] **C01** Document skeleton/bone mapping and inverse-bind transforms → source pose matches a reference fixture.
- [x] **C02** Upload one soldier body and skin weights → bind pose and one animated pose captured correctly.
- [x] **C03 — repeat per actor pose/appearance** Connect animation and gear transforms → walk/crouch/surrender and appearance fixtures inspected. Walk, run, idle, crouch, aim and lean, unarmed, and appearance checked ([captures](docs/ogre/C03-soldiers.jpg)). Surrender: not applicable, the game has no surrender pose (`handsUp` is the fast rope, C08/C09).
- [x] **C04** Drive OGRE bones from the existing ragdoll simulation → one death fixture has stable alignment with unchanged physics. `soldiergpu::ragdoll`, `--ragdoll-check` ([captures](docs/ogre/C04-ragdoll.jpg)).
- [x] **C05** Add the first-person render queue/camera rules → weapon FOV, world depth and wall intersections explicitly tested. Use a later render queue ID, not the default queue: front effects (E06a) are in sub-group 2 of the default queue and would draw over a viewmodel there. Done: `FirstPerson.h`, `OgreWorld::setViewmodel`, `--viewmodel-check` ([captures](docs/ogre/C05-first-person.jpg)).
- [x] **C06** Upload one gun and its attachment transforms → hip/ADS captures agree with alignment metadata.
  - [x] **C06b** Carry the gun's see-through sight glass (alpha 36–44 panes), emissive reticles, `layer` (hands under an aimed gun), weapon-skin patterns and gloss into the OGRE gun: split it into opaque, glass (blended, no depth write, like `world/glass`) and emissive submeshes. Add aimed red-dot and holo cases that compare colour inside the sight window. Must land before C06a drops the CPU raster (C06 review finding 1).
  - [x] **C06c** Stop per-frame uploads while parts move: key builds on `Game::heldGunKey_` and keep the `heldgun::Mesh` next to `heldGun_`, and send one-off builds (reload, rack, slide) through one reused `BT_DYNAMIC_DEFAULT` buffer, keeping immutable cache entries for steady states (C06 review finding 4). Done differently: the corners are lit on the CPU each frame (legacy's light is fixed in view space, so colours change with the pose), so the item lives in two reused `BT_DYNAMIC_DEFAULT` buffers written every frame and reallocated only when a build outgrows them; the game rebuilds the mesh only when `heldGun()` rebuilds (`heldMeshValid_`).
  - [x] **C06a** After C06b and C06c, put the gun into the game frame through C05's pass: submit each `heldGun()` build once with `OgreWorld::setViewmodel` (model space, `viewmodelCamera()` as the lens; reuse `heldgun::build`'s winding and back-face culling, which the shotgun needs when aimed), pose it every frame with `setViewmodelPose(viewmodelPose(...))`, light it like legacy (its own light, not world albedo noise or zones; see the C05 handoff), and drop the HUD's CPU raster of the gun on that path. Add a view-space-to-screen helper for the muzzle flash and laser start. Keep the muzzle flash, laser beam and shell (still Canvas) aligned with it. Done with the held item's own node under C05's first-person node and queue (not `setViewmodel`), so it keeps its unlit, culled datablocks; `drawHUD` on the OGRE path now draws `drawHeldItems` (it drew none of it before).
- [x] **C07 — repeat per weapon family** Port reload, inspection, recoil and moving parts → representative states and attachment combinations captured.
  - [x] **C07a** Carbine (M4).
  - [x] **C07b** AK.
  - [x] **C07c** SMG.
  - [x] **C07d** Shotgun (shell-by-shell reload, pump).
  - [x] **C07e** Sniper (bolt, scope).
  - [x] **C07f** LMG.
  - [x] **C07g** Pistol (slide).
  - [x] **C07h** Revolver (cylinder, hammer).
  - [x] **C07i** Machine pistol.
- [x] **C08 — repeat per grenade/melee/helicopter category** Port one moving model → animation, placement and depth fixture checked.
  - [x] **C08a** Thrown grenades (tumble in flight).
  - [x] **C08b** Melee weapons (`drawMelee`).
  - [x] **C08c** Helicopter and ropes (`drawHeli`, `drawRopes`).
  - [x] **C08e** Decide the helicopter's shadow. In OGRE the hull and ropes go into the dynamic plastic/fabric groups and cast sun shadows; legacy draws no heli shadow. Keep it (document it) or give the heli its own group with shadows off; the heli also stretches that group's bounds across the map (C08 review).
  - [x] **C08d** The soldiers sliding down the fast ropes (`drawRopes` ropers) on the OGRE actor path (C03 poses, `roperPlace`).
- [x] **C09** Check third-person/civilian/distant/dead actor coverage → every prior CPU fallback has a verified OGRE path or documented blocker. Known OGRE gaps after C03/C04: civilians, soldiers and bodies on other floors (`appendSoldiers` reads only `enemies`), rappelling soldiers, the fade-out of bodies (they pop out; `SkinActor` has no alpha), the hit flash, and per-region materials beyond the material id. Coverage table: [C09 record](docs/ogre/C09-actor-coverage.md); all closed (C08d and C09f done).
  - [x] **C09a** Port the enemy awareness marker (`drawAlertMarker`; legacy draws it only after an `occluded` check) to OGRE. Attach it to the actor pose, depth-test it or gate it with line of sight, and hide it for actors on other floors (legacy `GameActorRender.cpp`, `drop == 0`). It is a stealth-readability gap: the Metal preview shows no awareness marker. Done: `Game::worldActorMarks`/`drawWorldActorMarks` in the shared-depth HUD (head point through `w3d::project`, `partlyVisible` gate, this floor only); [Metal capture](docs/ogre/C09a-marker.jpg).
  - [x] **C09b** Fade bodies out over their last seconds: `SkinActor::alpha`, a per-slot fading copy of `world/soldier` (PBS `Fade`, no shadow while fading). `--ragdoll-check` measures it ([capture](docs/ogre/C09b-fade.jpg)).
  - [x] **C09c** The hit flash (skin white while `enemy.flash > 0`) in `appendSoldiers`.
  - [x] **C09d** Soldiers and bodies on other floors in `appendSoldiers` (street below an upper floor, the stairwell floor, upper floors from the street, walkers on a flight), as legacy `drawEnemies`. Headless test only; Metal capture is C09f.
  - [x] **C09e** The sniper's scope glint and laser on the OGRE HUD (`drawSniperGlint`, shared with legacy).
  - [x] **C09f** Metal capture of C09d: a fixture that stands a soldier in the street below an upper-floor window and one on the stairwell floor, and checks each is drawn at its storey and hidden by this floor's floor and ceiling. The existing `--floor`/`--stairs`/`--outside` flags frame no soldier. Done: `--other-floor-soldier-check` ([captures](docs/ogre/C09f-other-floors.jpg)).
- [x] **C10** Obtain an actor/viewmodel subagent review → bone spaces, LODs, resource reuse and repeated uploads checked. [Review and repairs](docs/ogre/C10-actor-review.md): other-floor soldiers capped at 1500, marks clipped to the scope ocular, fade clones destroyed, fade alpha quantised; the viewmodel rebuild finding does not apply after C06c; marks behind an unscoped gun go to the C06 session (`heldItemCovers`).
  - [x] **C10a** Stop rebuilding each soldier's rifle (`buildSoldierWeapon`) on the CPU every frame: cache the model per (weapon, raise step, muzzle), or make it a second submesh on the wrist bone. Done: the rifle model (the expensive part) is memoised in `SoldierModel.cpp` per (muzzle, detail, weapon kind) and reused by `buildSoldierWeapon`, the body model and the ragdoll rifle; the pose transform still runs per call, so output is unchanged.
  - [x] **C10b** Pre-warm each enemy look's body mesh and its hit-flash variant at level load, so the first flash in a fight builds no mesh. `Game::syncDynamicMesh` hands `WorldMeshSink::prewarmSoldiers` every enemy look (all floors, plus every reinforcement type and variant) with its white-skin flash variant once per level; `OgreWorld` builds those bodies then, and `--soldier-prewarm-check` shows 0 further builds.

## F — Fog, weather and compositor

Tracking: [#228](https://github.com/raymondtian30/DEADZONE/issues/228).

- [x] **F01** Bring the proven MSL fog piece into the production backend → S15's fixture still passes. Per S24-11, compare against the legacy capture with the A10 luma check at the A06 target size, not by eye alone. Done: `WorldFog.h`, `--fog-check` ([captures](docs/ogre/F01-fog.jpg)).
- [x] **F02 — repeat per sky/cloud/rain/wet-surface feature** Port one feature with explicit parameters → matched-weather capture inspected. Per S24-11, apply the A10 luma check to each matched-weather pair.
  - [x] **F02a** Sky: gradient, sun disc and glow, stars (`WorldSky.h`, a box round the eye in queue 5, `--sky-check`). [Captures](docs/ogre/F02a-sky.jpg).
  - [x] **F02b** Clouds (legacy's fbm, drifting with time, cover from `View::clouds`). [Captures](docs/ogre/F02b-clouds.jpg).
  - [x] **F02c** Rain: sheets in the air (on the level and the sky; none indoors), the falling drops and splash rings (legacy's canvas `drawWeather`, now depth-tested effect geometry) and the lightning flash. `--rain-check`, [captures](docs/ogre/F02c-rain.jpg).
  - [x] **F02d** Wet surfaces: darker ground, puddles, sky and lamp reflections, rain ripples (`View::wet`, `rain`). `WorldWet.h`, `--wet-check`, [captures](docs/ogre/F02d-wet.jpg).
  - [x] **F02e** Lamp glow in the haze (`View::fogGlow`). `--glow-check`, [captures](docs/ogre/F02e-glow.jpg).
  - [x] **F02f** Mist banks and lamp dust (legacy's veil pass: `Game::addAtmosphere`), as `world/veil` in the dynamic mesh. [Captures](docs/ogre/F02f-mist.jpg).
- [x] **F03** Port glass/water custom material behavior → alpha, reflection and fog interactions verified in one fixture each. `--glass-check`, [captures](docs/ogre/F03-glass.jpg).
- [x] **F04** Define linear lighting, HDR exposure and output conversion → a reference ramp detects missing/double gamma conversion. [Record](docs/ogre/F04-colour.md), `--ramp-check`.
  - [x] **F04a** Sum legacy's light terms before linearising them (W07 deferred this to F04): sunlit and lamp-lit ground came out much darker than legacy.
- [x] **F05 — repeat per lens/NVG/flash/ADS effect** Port one compositor effect → capture and toggle/lifetime checks recorded.
  - [x] **F05a** Lens optics: barrel distortion, colour fringing, vignette, glare and ghost, lens dirt, sensor grain (legacy `LensPass.cpp`), in `MetalLens.mm` over the game's offscreen frame. `--lens-check`, [captures](docs/ogre/F05a-lens.jpg).
  - [x] **F05b** The hurt look: desaturation, blur, dimming, tunnel vision, blood/sweat/grime and rain drops on the lens. `--lens-check`, `--hurt D`, [captures](docs/ogre/F05b-hurt.jpg).
  - [x] **F05c** Night vision: the tube (gain, halos, noise, honeycomb, round view), phosphor persistence across frames, the lightning flash through the tube. `--lens-check`, [captures](docs/ogre/F05c-nvg.jpg).
  - [x] **F05d** Flashbang white-out (canvas, `drawFlashOverlay`): shown and fading over its lifetime on the OGRE path. `--flashbang`, [captures](docs/ogre/F05d-flashbang.jpg).
  - [x] **F05e** Aiming (ADS): the vignette closing in down the sights, legacy's canvas vignette with the lens optics off (`applyVignette`), and the aim focus (`applyAimFocus`). [Captures](docs/ogre/F05e-ads.jpg).
- [ ] **F06 — repeat per custom shader on Linux** Implement/compile the chosen backend equivalent → output compared with the accepted Metal fixture.
  - [x] **F06a** World PBS pieces in GLSL (generated, `tools/ogre_glsl_pieces.py`), run on GL3Plus on this Mac (`make ogre-gl`): every world fixture passes as on Metal. [Record](docs/ogre/F06-linux-shaders.md).
  - [x] **F06b** The lens pass and the Canvas on GL (`GlCanvas.mm`, shared `CanvasCommon.inl`): run on GL3Plus and matched against Metal. [Record](docs/ogre/F06-linux-shaders.md).
  - [ ] **F06c** On a Linux host (with V10/V11): clustered lamps, shadows and game captures against Metal. **Deferred: no Linux machine (owner, 2026-11-23); tracked in [#238](https://github.com/raymondtian30/DEADZONE/issues/238).**
- [x] **F07** Obtain a shader/compositor subagent review → output encoding, pass order, sampling and shader-language parity checked. [Review](docs/ogre/F07-shader-review.md).
  - [x] **F07a** First-person sub-groups: veil, then vignette, then the held item; mist veils in a sub-group between effects behind glass and glass (findings 1, 5).
  - [x] **F07b** Rewrite the vignette in one dynamic buffer instead of rebuilding its mesh while aiming (finding 2).
  - [x] **F07c** Lightning in the lens pass in display values, under the HUD, instead of a linear Canvas fill (finding 3).
  - [x] **F07d** Bright pass covers each texel's drawable pixels on Retina (finding 4). Not changed: legacy samples the same way (one tap per half-logical texel from the drawable-size picture); see the handoff.
  - [x] **F07e** Sky drawn after the opaque level at the far plane with the depth test (finding 6).
  - [x] **F07f** Nits: exact-sRGB vignette cover, glass comment, converter guards (findings 7–9).
  - [x] **F07g** Focused re-review of F07a–f. Three nits became F07h; two gaps accepted (see the review record).
  - [x] **F07h** Re-review nits: clamp before the lightning mix, once-per-frame guard in `setVignette`, `WorldSky.h` comment.

## V — Validation, tools and cutover

Tracking: [#229](https://github.com/raymondtian30/DEADZONE/issues/229).

- [x] **V01** Add a capture runner that preserves the A03 flags → small dry run produces manifest-linked images and failure exit codes. `tools/ogre_capture.py`, [record](docs/ogre/V01-capture-runner.md).
- [x] **V02** Add baseline/candidate comparison reports → alignment differences are visible and intentional changes can be annotated. `tools/ogre_compare.py`, [record](docs/ogre/V02-comparison-reports.md).
- [x] **V03 — repeat per small A07 batch** Run and inspect the 108 world cases → each case has a pass/fail/disposition, not just an image diff score. [Record](docs/ogre/V03-world-cases.md).
  - [x] **V03a** Layout 0 (Compound).
  - [x] **V03b** Layout 1 (Warehouse).
  - [x] **V03c** Layout 2 (Office).
  - [x] **V03d** Layout 3 (Town).
  - [x] **V03e** Layout 4 (Harbor).
  - [x] **V03f** Layout 5 (Estate).
  - [x] **V03g** Layout 6 (Refinery).
  - [x] **V03h** Layout 7 (Border).
  - [x] **V03i** Layout 8 (Complex).
  - [x] **V03j** Repair (from V03e): walls lit only by the sky were darker on OGRE (harbor night-storm luma 0.763). Cause: F04a linearised legacy's light with x^2.2 under an exact-sRGB target, a quarter dark near black. F04a now forms albedo x light in display values and decodes it exactly: all 108 cases 0.903–1.026, none flagged. By day OGRE's sun shadow on walls legacy leaves lit remains (W09, inside +-20 %).
- [ ] **V04 — repeat per A09 behavior fixture** Exercise gameplay, input, collision and audio → observed outcomes recorded separately from automated checks. [Record](docs/ogre/V04-behavior-fixtures.md).
  - [x] **V04a** Repair (from V04j/k): the Metal Canvas blends in display values, as legacy (menus and the backpack were 1.27–1.74 x legacy's luma).
  - [x] **V04b** F1 · Stair transition.
  - [x] **V04c** F2 · Floor occlusion.
  - [x] **V04d** T1 · Window pane.
  - [x] **V04e** T2 · Smoke and cover.
  - [x] **V04f** C1 · Live soldier.
  - [x] **V04g** C2 · Ragdoll.
  - [x] **V04h** W1 · Reload.
  - [x] **V04i** W2 · Sight picture.
  - [x] **V04j** U1 · Menu tabs and pointer.
  - [x] **V04k** U2 · Backpack round trip.
  - [x] **V04l** S1 · Positional sound.
  - [x] **V04m** S2 · Rain and volume controls.
- [x] **V05** Launch full headless tests on the split target → test log path and environment recorded. [Record](docs/ogre/V05-headless-tests.md).
- [x] **V06** Inspect V05 results and target dependencies → tests pass without OGRE/GPU initialization; failures become repair blocks. [Record](docs/ogre/V06-test-independence.md).
- [x] **V07 — repeat per representative performance case** Compare warmed frame times and memory → accepted budgets from S26 are met or deviations resolved. [Record](docs/ogre/V07-performance.md).
  - [x] **V07a** Repair: `--rebuild-check` expected counts include the F02a sky sphere.
  - [x] **V07b** `layout0-compound-night-storm`.
  - [x] **V07c** `layout1-warehouse-night-storm`.
  - [x] **V07d** `layout2-office-day-storm`.
  - [x] **V07e** `layout3-town-night-storm`.
  - [x] **V07f** `layout4-harbor-night-rain`.
  - [x] **V07g** `layout5-estate-night-storm`.
  - [x] **V07h** `layout6-refinery-night-storm`.
  - [x] **V07i** `layout7-border-night-storm`.
  - [x] **V07j** `layout8-complex-day-storm`.
  - [x] **V07k** `layout1-warehouse-dusk-clear`.
  - [x] **V07l** M1–M3 memory and rebuild footprint.
- [x] **V08 — repeat per gunview/soldierview/lensview tool** Port the tool or provide an explicitly accepted replacement → equivalent review output verified. [Record](docs/ogre/V08-tools.md).
  - [x] **V08a** OGRE ports: `fpsgame-ogre --gunview`, `--soldierview`, `--lensview` (shared set-up headers; legacy tools byte-identical).
  - [x] **V08b** Gun viewer verified.
  - [x] **V08c** Soldier viewer verified.
  - [x] **V08d** Lens viewer verified.
- [ ] **V09** Retire the web build at cutover (S26: drop web) → remove `make web`, the committed browser build and the Vercel deployment in the same release as V15, update README, and confirm no remaining target depends on Emscripten. [Record](docs/ogre/V09-web-retired.md).
  - [x] **V09a** On `ogre-migration`: `make web`/`web-serve`, `web/`, the browser-only code and README text removed; nothing depends on Emscripten.
  - [ ] **V09b** Delete the Vercel deployment when PR #223 merges with V15 (owner, 2026-11-23: not before).
- [ ] **V10** Configure and launch a clean Linux build → commands and logs recorded, followed by separate build-result/runtime blocks as needed. **Deferred: no Linux machine (owner, 2026-11-23); tracked in [#238](https://github.com/raymondtian30/DEADZONE/issues/238). [Planned commands](docs/ogre/V10-linux-build.md).**
- [ ] **V11** Exercise Linux rendering, input, screenshots and audio → actual runtime evidence saved; cross-compilation alone does not count. **Deferred: no Linux machine (owner, 2026-11-23); tracked in [#238](https://github.com/raymondtian30/DEADZONE/issues/238). [What to run](docs/ogre/V11-linux-runtime.md).**
- [x] **V12** Test clean macOS packaging/startup with dependencies absent → resource/shader paths and dependency delivery verified. `make ogre-package`, [record](docs/ogre/V12-macos-package.md).
- [x] **V13** Ask independent subagents for architecture and regression release reviews → reports cover all phase evidence and open risks. [Record](docs/ogre/V13-release-reviews.md).
- [ ] **V14** Resolve final findings through repair/re-review blocks → no unresolved release-blocking findings or unverified required fixtures. [Findings](docs/ogre/V13-release-reviews.md).
  - [x] **V14a** Repair (V13 arch #1, P1): diagnostic modes only from known flags; two-argument launches keep the lens.
  - [x] **V14b** Repair (arch #5–7, #10; regr P2-3, P3-1, P3-3): bundle detection by the executable's location, argv paths after `--renderer`, fixture directories, `--classic` refused in the bundle, real minimum macOS, `--scale` bound, GLSL drift check in `make ogre`.
  - [x] **V14c** Repair (arch #9, regr P3-2): texture cache written atomically.
  - [x] **V14d** Docs (arch #12, regr P2-4, P2-5, P3-4): stale comment and README text, V03 table note, handoff.
  - [x] **V14e** Evidence (regr P1-1, P2-1, P2-5; arch #8): `--flashbang`, `--hud`, `--hud-recovery` after V04a; P6 cold start; a combat perf case; `ogre-ui-test`, `ogre-input-test`, `ogre-audio-test`. [Record](docs/ogre/V14e-evidence.md).
  - [x] **V14f** Focused re-review of V14a–e.
  - [ ] **V14g** Owner: A09 interactive and listening session (V04), sign-off on accepted differences (V13 record).
- [x] **V15** Remove legacy rendering → tools that still need it retain the required code, the web target is retired with V09, and headless tests remain independent. **Owner (2026-11-23): demoted, not removed — OGRE default on macOS, legacy behind `--renderer legacy` and on Linux.** [Record](docs/ogre/V15-legacy-demoted.md).
- [x] **V16** Recheck the affected build/runtime matrix after V15 → no missing legacy dependencies or screenshot regressions. [Record](docs/ogre/V16-matrix.md).
- [x] **V17** Update build/user documentation and perform the repository PR/release workflow → versioned implementation releases contain verified behavior descriptions.

## Completion rules

For #222, completion means an accepted spike report, recorded engine/web decisions
and, if go, linked implementation issues. The migration itself is complete only
after all expanded implementation/validation blocks pass and the desktop cutover
is reviewed. Keep these two outcomes separate when reporting progress.

Every implementation PR states what changed, what was built/tested, which GUI
behavior was actually observed, which subagents reviewed it and which findings
were repaired. A source review, successful compile or green headless suite does
not substitute for seeing rendering and hearing audio in the running game.

Official sources to verify against the selected engine revision:
[OGRE-Next](https://github.com/OGRECave/ogre-next),
[OGRE-Next manual](https://ogrecave.github.io/ogre-next/api/latest/),
[OGRE 1.x](https://github.com/OGRECave/ogre).
