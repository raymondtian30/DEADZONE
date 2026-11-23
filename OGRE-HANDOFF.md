# OGRE migration handoff

Updated: 2026-11-23. Cutover PR: [#223](https://github.com/raymondtian30/DEADZONE/pull/223).
Plan: [OGRE-PLAN.md](OGRE-PLAN.md).
Issue: [#222](https://github.com/raymondtian30/DEADZONE/issues/222).

## Top priority and required completion tracking

The owner's top project priority for the next code agent is this OGRE work.
Read [AGENTS.md](AGENTS.md), resume the next incomplete eligible plan block
(initially A01), and prioritize OGRE over unrelated backlog work unless the user
explicitly redirects the session. Keep all spike, decision and review gates.

**When a block is finished and verified, immediately change its checkbox in
`OGRE-PLAN.md` from `- [ ]` to `- [x]`.** Record its evidence and the next eligible
block here before starting another block or handing off. Partial or blocked work
must stay unchecked with its remaining steps recorded.

## Current state

P00 through P15 are complete. Gate R passed after R12g and A12 is complete.

The user also requested an organized plan made of blocks that can each be
completed in roughly 30 minutes. Preserve that structure when revising the plan.
If a block outgrows that time, record progress and split its remaining work into
named child blocks rather than silently extending the task.

## Repository snapshot

- Planning base: `0e0aae511cd7ce9b76c23958afc227d71852c531`, version 11.73.1.
- `origin/main` was fetched and confirmed up to date before branching.
- A pre-existing local change to `CLAUDE.md` was preserved. Exclude it from this
  PR and from future staging unless the user explicitly requests that file.
- The native build uses Make/C++17/raylib; tests currently link renderer objects
  and raylib. The renderer-seam work in #208 must separate those dependencies.
- `w3d::MeshData`/`View`/`SkinActor` provide a useful starting boundary, but world
  drawing still feeds CPU-clipped sprites/effects through scene readback.
- OGRE-Next with Metal is the candidate, not an approved engine decision.
- This planning work does not bump the game version or create a release.

## Read before continuing

1. `AGENTS.md` and `CLAUDE.md`, then this file and `OGRE-PLAN.md`.
2. Current #222 and [#208](https://github.com/raymondtian30/DEADZONE/issues/208).
3. `PROGRESS.md`, `IMPROVEMENTS.md` and `KNOWN_ISSUES.md` for existing behavior,
   limitations and completed work. Historical descriptions can be stale; inspect
   the current source before relying on them.
4. `.claude/agents/game-reviewer.md` before assigning a reviewer subagent.

## Next execution block

W12 (a–d) and W13 (a–d) are complete, so the W phase is done. E01–E08 (with E06a), E08a and C01–C10 are complete. In F, F01–F05 (with F04a), F06a, F06b and F07 (with F07a–h) are complete; only F06c remains: deferred by the owner (no Linux machine), tracked in #238. V01–V03 (with V03a–j), V04a–m, V05–V08, V09a, V12 and V13 are complete; V10 and V11 are deferred with F06c (#238); V09b waits for the merge. V14 is in progress (V14a–f by Claude; V14g needs the owner: the A09 interactive and listening session and sign-off on accepted differences). V15–V17 are complete. V14g needs the owner, V09b is the post-release deployment cleanup, and #238 needs a Linux host. Full legacy removal is a separate follow-up.

## Dependency order and review checkpoints

- A01–A11 establish baseline evidence. Baseline captures need a display.
- S01–S25 evaluate the engine; S26 records the owner's decision. Use completed
  baseline cases for comparisons and wait for baseline review before the report.
- R01–R12 follow Gate S; R12 must verify the seam before production integration.
- P establishes platform/Canvas ownership before W's production world frame.
- W precedes E/C/F integration. Independent feature blocks can run in parallel
  once their shared data, lifetime and shader interfaces are agreed.
- V needs the integrated features and resolves final review findings before
  removing the desktop legacy renderer. Revalidate after removal.
- Within a phase, follow the data/build dependency implied by each block; repeat
  instances and repair blocks must be enumerated explicitly before ticking their
  parent category complete.

Planned subagent reviews: A11, S23/S24, R12, P17, W12, E08, C10, F07 and V13.
Use independent architecture/platform and validation reviewers at the spike and
release gates. Give each reviewer exact scope, commit/diff, artifacts, commands
run and known limits. Every accepted finding needs a repair and focused re-review.
No subagent reviews were run as part of creating these planning documents.

## Working commands

Run from the repository root. These are restart/reference commands, not claims
that the build, tests or screenshot were run during planning.

```sh
git status --short --branch
git log -1 --format='%H %s'
gh pr view ogre-migration --json url,state,headRefName,baseRefName
gh issue view 222
gh issue view 208
make
make test
mkdir -p build/ogre-baseline
build/fpsgame --screenshot build/ogre-baseline/layout0-day-clear.png --layout 0 --seed 1 --time 0 --weather 0 --frames 240 --perf
```

The screenshot command requires a working display. Choose and record identical
camera, output resolution, seed, frame count and warm-up for backend comparisons.
Inventory the complete supported screenshot flags in `src/main.cpp`; the command
above is only a baseline example. Do not use future renderer flags until they exist.

## Evidence and open decisions

Planning verification: current issue and relevant source/build boundaries read;
plan and handoff checked for block structure, relative links and whitespace.
No game build, tests, captures, performance measurements or audio checks were
performed for this documentation-only change. Historical test totals are not
current verification. The PR description records final repository checks.

Still open: platform/font/image choices;
accepted performance/memory budgets; engine choice; web divergence policy;
Linux backend/custom-shader coverage; tooling replacement decisions.

The previous conversational AI-assisted estimate is provisional. Re-estimate
after the measured spike and review repairs; there is no verified conversion
from these seed blocks to a completion date.

## Update after every work block

Append one entry per approximately 30-minute block, including unsuccessful or
partial blocks. As soon as a completion check passes, mark that block done with
`- [x]` in the plan and update this handoff before moving on. Leave incomplete
blocks unchecked.

```text
Date/session:
Block ID and instance (for example W04-brick):
Branch/worktree and starting commit:
Result: complete | partial | blocked
Files changed / running commands or process IDs:
Verification commands and actual results:
Evidence: capture/log/report paths, hardware, display and limitations
Review: reviewer, findings, repairs, re-review status (or not reviewed)
Open decisions / blocker:
Next eligible block, or new 30-minute child blocks:
```

Keep the next action precise enough for another session to start immediately.
Preserve source/build/runtime distinctions, review findings and unresolved gates.


## A01 completion record · 2026-11-17

Completed on `ogre-migration` from `02eff78`. The environment manifest records
the host, compiler, native build flags and display access, with commands to repeat
each check. Make dry runs confirmed the compile and link settings. CoreGraphics
reported one active display. A01 required no reviewer. A02 awaits the owner's
instruction. [A01 environment manifest](docs/ogre/A01-environment.md)

## A02 completion record · 2026-11-17

Completed on `ogre-migration` from `77ffd70`. Traced the renderer interface
through game frame assembly, submission, readback and CPU consumers. Verified
the column-raycast and per-pixel paths by searching their definitions and
callers across `src`. Source inspection only. No subagent review for this
block. A03 awaits owner direction. [A02 renderer inventory](docs/ogre/A02-renderer-inventory.md)

## A03 completion record

Completed on `ogre-migration` from `2f3ac25`. Compared the checklist against
the option names in all four parsers and inspected positional arguments, value
consumption, defaults and output paths. This was a source inventory. Runtime
parity checks remain open. A04 awaits owner direction.
[A03 CLI compatibility checklist](docs/ogre/A03-cli-checklist.md)

## A04 completion record · 2026-11-17

Rebuilt the native game and launched the full test target from `e423eba`. The native link succeeded. A05 inspects the suite result. [A04 commands and log locations](docs/ogre/A04-native-run.md)

## A05 completion record · 2026-11-17

Inspected A04's native build and full suite logs. Both commands exited 0. Matched all 427 test starts to passes and verified 2,124,517 checks with zero failures. A06 is next. [A05 test results](docs/ogre/A05-test-results.md)

## A06 completion record · 2026-11-17

Ran the A04 native binary for 240 frames with a fixed seed and camera. Visually inspected the exported 2400 × 1600 frame and saved all 28 section timings. The 210-frame reporting window produced 17.287 ms/frame for the wall timer. A07 awaits owner direction. [A06 capture, settings and timings](docs/ogre/A06-capture.md)

## A07 completion record

Created the [108-case capture manifest](docs/ogre/A07-capture-manifest.md) from
`3c4245a`. Verified the complete 9 × 3 × 4 product, unique case names,
labels against the map and environment definitions, and common CLI arguments
against A06. A08 is the next block for running capture batches.

## A08 completion record · 2026-11-17

Inspected all 108 A07 cases in nine layout batches, reusing the A06 reference and running 107 new captures. Verified PNG dimensions and hashes, commands and GPU profiler output for every case. Codex captured all cases and inspected layouts 0–6. Claude Code took over the handoff, built and inspected the Border and Complex sheets and generated `cases.jsonl` with the timing summary. Complex and the other center views that face a near wall need extra camera positions in later comparisons. See the [review sheets and per-case timings](docs/ogre/A08/README.md). A09 is next.

## A09 completion record · 2026-11-17

Defined 12 behavior fixtures across six areas. Verified the setup flags, source links and named headless tests. Runtime comparisons and listening checks are pending. See the [fixture catalog](docs/ogre/A09-behavior-fixtures.md). A10 awaits owner direction.

## A10 completion record · 2026-11-17

Drafted [performance, memory and visual thresholds](docs/ogre/A10-acceptance-thresholds.md) from A06, A08 and nine new runs (three cases, three repeats each, under `/usr/bin/time -l`). Re-runs showed the A08 single-run timings vary by up to about 2× per case, so the draft requires five interleaved runs per case and per-frame timing (a small `--perf` change, not yet made) before any budget applies. Proposed budgets: no case more than 5 % slower than its baseline; median of cases at or under 16.7 ms; p95 of cases at or under 20 ms; p99 frame at or under 33.3 ms. Memory: peak footprint at or under 2.5 GB (baseline 1.5 to 2.0 GB). Per-case mean luma is in [A10-luma.jsonl](docs/ogre/A10-luma.jsonl). The baseline is not always darker at dusk than by day, so visual checks compare each case with its own baseline. All numbers are proposals until S26. Not reviewed; A11 is the review block. A11 awaits owner direction.

## A11 completion record · 2026-11-17

Independent reviewer inspected 6cabeb9 and verified the original PNG hashes and perf logs for all 108 unique A08 cases. Three high-priority gaps affect comparisons. GameWorld3D.cpp applies smoothGov_.scale while main.cpp requests HiDPI, MSAA and vsync. Wall-clock updateGame(dt) lets actors and weather diverge even at the same seed and frame count. The final perf report runs inside the final wall timer scope. Lower-priority gaps include wall-facing views in three layouts and the empty A09 observation sheet. A11a–f track repairs and focused re-review. This review included no new gameplay, visual or listening test. S26 remains open. Next eligible block: **S01**.

## S01 completion record · 2026-11-17

Pinned the v3.0.0 release and dependency package by full Git revision. Verified remote refs and inspected upstream build guidance, package inventory and COPYING. See [source selection](docs/ogre/S01-source-selection.md). Next eligible block: **S02**.

## S02 completion record · 2026-11-17

Fetched engine, dependency package and SDL gitlink outside the repository and installed scratch-local CMake 3.31.6. Verified all three checkout IDs. [Scratch build recipe](docs/ogre/S02-scratch-build.md) records source locations, generator and flags. Next eligible block: **S03**.

## S03 completion record · 2026-11-17

Ran both configure commands from S02 on arm64. Each exited 1 before project generation with “Could not create named generator Xcode”. xcode-select points to CommandLineTools, and xcodebuild -version reports that it requires Xcode. CMake’s “Xcode 1.5 not supported” is a failed version probe. Full logs are S03-deps.log and S03-engine.log in the S02 scratch root. The first failure is isolated under the S03 completion criterion. Dependency installation, Metal target generation, build and sample execution remain pending. Next eligible block: **S03a**.

## S03a completion record · 2026-11-17

Installed the S02 dependencies under the scratch prefix using Unix Makefiles, arm64, RelWithDebInfo and `-DCMAKE_SHARED_LINKER_FLAGS="-framework Foundation"` to resolve Remotery's Objective-C symbols. Installed Ninja 1.11.1.4 into the scratch venv. Used the S02 engine options with Ninja, RelWithDebInfo and build directory `metal-ninja`. The scratch-only `S03a-generator.patch` preserves CMake's resolved SDK path and guards the Xcode framework-header copying command that produced invalid Ninja syntax. Apply it from the engine checkout with `git apply ../S03a-generator.patch` when reproducing from the clean pin. Export the scratch tools/bin on PATH first.

Verified the generated compiler flags specify arm64 and the Command Line Tools SDK. Ninja parsed the graph and listed RenderSystem_Metal and Sample_Tutorial00_Basic. Logs under the S02 scratch root include S03a-deps-retry.log, S03a-engine-final.log and S03a-targets.log. Next eligible block: **S04**.

## S04 completion record · 2026-11-17

Launched `tools/bin/cmake --build metal-ninja --parallel 6` from the S02 scratch root as detached PID 82603. Verified the live CMake process and 39 of 1155 Ninja build steps logged, including compiled OgreMain objects. Build output streams to `S04-build.log` and the launch PID is in `S04-build.pid` beside it. Next eligible block: **S05**. Inspect the log for the final result before launching the supplied Metal sample.

## S05 completion record · 2026-11-17

S04-build.log reached 1155/1155. Ran the supplied Sample_Tutorial00_Basic executable with DYLD_LIBRARY_PATH pointing to metal-ninja/lib/macosx. The generated bundle's Hlms directory was empty. After copying engine/Samples/Media/Hlms into Contents/Resources/Hlms with ditto, the same executable selected Apple M3 in the Metal backend and rendered the tutorial's blue clear color. Visually verified the window capture S05-basic.png. Closed the window and observed exit 0. S05-basic.log records the first failure and S05-render.log the successful run in the S02 scratch root. Next eligible block: **S06**.

## S06 completion record · 2026-11-17

Built a standalone arm64 C++17/Objective-C++ application from s06/main.mm using bash s06/build.sh in the S02 scratch root. It links the S01 engine build, selects Metal explicitly, creates a window, camera and clear-color workspace, and pumps native events. Ran s06/s06-window with DYLD_LIBRARY_PATH pointing to metal-ninja/lib/macosx. Captured and inspected the green window in S06-window.png. Clicking its native close button produced `frames=1142 windowClosed=1`, unloaded RenderSystem_Metal and exited 0. Evidence: S06-build.log, S06-run.log, S06-ogre.log and S06-exit.txt. Next eligible block: **S07**.

## S07 completion record · 2026-11-17

Recorded the byte layout, units, axis conversion, ownership and validation rules in [the temporary format](docs/ogre/S07-map-format.md). Checked field order against w3d::Vert and the static submission against GameWorld3D.cpp. Next eligible block: **S08**.

## S08 completion record · 2026-11-17

Exported layout 0, seed 1 using the S07 arguments from the unmodified arm64 game (binary SHA-256 5ec504cb8c3402b52033fb9f0a267a814f9541ffea161709e490a2f56a098cd1; src and assets match e423eba). LLDB stopped at the first instruction of setStatic, measured the two libc++ vectors and scanned their in-process position bounds before copying the payload. The game resumed and exited 0. A separate reader validated file length, floats, indices and exact agreement with the live counts and bounds: 466837 vertices, 921900 indices, min (−6000, −6000, −15.958105087280273), max (14000, 14784, 543.4757690429688). Scratch s08 contains export.lldb, export.py, source.json, source.png, validate.py, validated.log and compound.dzm (SHA-256 a39eca430ff3aa9ed27175b7291ebe9346e27c510a161f0b8f16482be8b71036). The histogram includes 2240 mixed plastic/rubber triangles; retain per-vertex materials for later grouping. Next eligible block: **S09**.

## S09 completion record · 2026-11-17

Selected opaque, untextured-layer kBrick triangles wholly within game-space box (1915,1948,0)–(2062,1978,340). Uploaded 32 compacted vertices and 16 triangles to an OGRE ManualObject. On upload, compared geometric cross products with all three mapped normals and reversed eight opposing triangles. Enabled clockwise-face culling. The diagnostic Metal vertex shader reads VES_NORMAL directly; RGB indicates OGRE X/Y/Z, with negative directions dimmer. From camera (1720,400,−1560) the capture shows a dim red left end (−X), green top (+Y, game +Z) and bright blue broad face (+Z, game −Y), as predicted. Verified the upright proportions and all three front faces visually on Apple M3. The native window closed and the application exited 0. Scratch s09/brick.png, wall.txt, select.py, Metal/, main.mm, build.sh, selection.log and run.log preserve the capture and reproduction inputs. Source winding remains intact in the S08 export. S10 must handle remaining geometry, mixed-material vertices and degenerates separately. Next eligible block: **S10**.

## S10 completion record · 2026-11-17

Uploaded the full opaque Compound snapshot to Metal using S08 indices, source vertex color and separate per-vertex material/layer attributes. Batched by original material triplet, including mixed plastic/rubber. Matched Renderer::setStatic cutout and glass rules. Independent scratch s10/check.py compared actual VAO index counts with the export: 290358 opaque triangles across 19 groups, 12886 cutouts and 4056 glass excluded. Corrected 32303 opposing windings during upload. Submitted bounds in OGRE coordinates were (−6000,−15.95810509,−14784) to (14000,543.475769,6000), matching the transformed S08 bounds. Visually inspected s10/map.png. This is a vertex-color diagnostic. Scratch s10 contains build.sh, main.mm, upload.h, check.py and run.log. Next eligible block: **S11**.

## S11 completion record · 2026-11-17

Applied the three shipped 512×512 brick maps to the exported S09 wall using HLMS PBS. Inspected the albedo, tangent normal and varying roughness images (s11/inputs.png). Used explicit tangent and projected UVs repeating every 96 units, converted the DirectX green channel for the chosen tangent basis, and selected wrap addressing after the initial clamp test flattened the pattern. With white directional lighting (power 2.6) and neutral 0.16 ambient, inspected tiled brick and mortar in s11/brick.png. Resident Metal formats were RGBA8_UNORM_SRGB for albedo, RG8_SNORM for normals and R8_UNORM for roughness (s11/run.log). Scratch s11 contains the textures, application and build command. Next eligible block: **S12**.

## S12 completion record · 2026-11-17

Adapted the directional PCF/PSSM configuration from the pinned official Samples/2.0/ApiUsage/ShadowMapFromCode/ShadowMapFromCode.cpp. The exported brick wall casts onto a neutral diagnostic ground plane. White sun power 2.6, direction normalize(0.85,−1,0.4), neutral ambient 0.16. Three atlas regions: 2048 square at (0,0), 1024 square at (0,2048), 1024 square at (1024,2048). Used helper lambda 0.95 and shadow distance 2400 map units. Live PSSM boundaries were 1, 52.7526, 250.31 and 2400. Visually verified the wall casts a directional silhouette on the plane in s12/shadow.png; repeated the same camera and lighting with only the shadow node disabled (s12/no-shadow.png). The control clears the ground shadow. Sources and build recipe are in scratch s12; sun.log and control.log record the runs. The fixed camera verifies the cast shadow; camera motion across split boundaries remains untested. Next eligible block: **S13**.

## S13 completion record · 2026-11-17

Verified 24 simultaneous RGB pools of light on the neutral plane, arranged in four rows of six. The same perspective camera with the 24 point lights removed gave a dark plane (scratch s13/lit.png and off.png). Used Apple M3 Metal, OGRE-Next 3.0.0 HLMS PBS, 16×8 screen tiles, 24 depth slices, 96 lights per cluster, depth range 5–2000 map units, no decals or probes. Point lights have power 5, radius parameter 18, threshold 0.05, height 19 and spacing 140. The initial orthographic diagnostic showed only four clipped pools; perspective rendering passed. Source, build script and renderer logs are in scratch s13. Next eligible block: **S14**.

## S14 completion record · 2026-11-17

Registered an additional PBS shader-library archive with HeightFog_piece_ps.metal defining custom_ps_posExecution. The stock Metal PixelShader_ps.metal expands this hook after DefaultBodyPS and before return. The colour-only piece writes constant magenta to outPs_colour0.xyz and excludes shadowcaster/depth-only permutations. Verified the assignment in two generated Metal fragment shaders, successful Apple M3 shader compilation in s14/diagnostic.log, and magenta geometry with unaffected background in s14/diagnostic.png. Scratch s14/pieces, generated and main.mm preserve the hook and shader evidence. Next eligible block: **S15**.

## S15 completion record · 2026-11-17

Ported the legacy opaque-surface fog integral and forward sun-scattering term from World3D.cpp to the S14 PBS hook. Used 260-unit scale height, −50 height floor, 1-unit near-horizontal branch, eye-density normalization and the weather cap. Reconstructed world-space ray from the view rotation and mixed in legacy display space before writing linear RGB to the sRGB target. Weather coefficients and eye height are fixed to the comparison fixture. LLDB sampled the unmodified renderer at frame 240: layout 0, seed 1, day/fog, eye (4020,4380,85), yaw 0.6, pitch 0, focal 781.935 at 1200×800, centered projection, near/far 2/9000. Matched vertical FOV and 3:2 aspect on Metal. Removed window chrome and horizontally mirrored both Metal images to account for the legacy screen-right convention. [Comparison](docs/ogre/S15-fog-comparison.jpg) shows the same crate, building and car silhouettes. Fog lifts the distant fence toward the blue-gray horizon while retaining foreground contrast. The opaque PBS fixture uses neutral materials and a solid sky; weapon, HUD, glass, cutouts, atmosphere and post effects differ from the legacy frame. This is a fixed-camera visual check. Scratch s15 contains view.json, prepare.py, pieces, generated shaders, full-resolution captures and renderer logs. Next eligible block: **S16**.

## A11a · 2026-11-18 · complete

Live CGL and Metal target probes verified dimensions, scale transitions, samples and presentation. [Settings and observations](docs/ogre/A11a-targets.md). Next eligible block: **A11b**.

## A11b · 2026-11-18 · complete

Added opt-in fixed-step screenshot replay. Two independent rain runs matched in submitted camera, posed actor, weather and final PNG. [Replay evidence](docs/ogre/A11b-replay.md). Next eligible block: **A11c**.

## A11c · 2026-11-18 · complete

Closed wall timing after EndDrawing and before PNG export. Verified 210 frame IDs and agreement between their mean and the section report. [Run details](docs/ogre/A11c-wall-time.md). Next eligible block: **A11d**.

## A11d · 2026-11-18 · complete

Captured and visually inspected day/clear and day/fog from the default spawn on seed 1, layouts 3, 4 and 8, with --fixed-step --frames 240. The clear/fog pairs show distant buildings behind the Town trees, the Harbor perimeter beyond rocks and an open Complex approach with shrubs. [Six alternate views](docs/ogre/A11d-alternate.jpg). Full 2400 × 1600 PNGs are in build/ogre-baseline/followup/{Town,Harbor,Complex}-{clear,fog}.png. Next eligible block: **A11e**.

## A11e · 2026-11-18 · partial

Exercised all twelve A09 cases. Inspected ten visual sequences and logged both live audio fixtures. The listening device reported MacBook Air Speakers. Headphone observations and end-output Master Volume confirmation remain open (one listening block). [Fixture results and evidence](docs/ogre/A11e-fixtures.md). Next eligible block: **A11f**.

## A11f · 2026-11-18 · complete

Independent read-only game reviewer inspected 646f37d..fd3381b, the raw logs, images and pose arrays. Recomputed the 210-frame mean (20.333730 ms) and inspected the alternate views and ten interaction strips. Added the native CAMetalLayer settings alongside OGRE flags and clarified S2 relocation, settings calls and unresolved C1/W2 visual details. Focused re-review passed. A11a–d are accepted for their documented uses. A11e remains partial pending headphone/device-output listening. Full parity and budget acceptance remain open. Next eligible block: **S16**.

## S16 · 2026-11-18 · complete

S17 requires the scratch timing prerequisite. In ~/Developer/deadzone-ogre-spike/s17/main.mm, steady_clock spans messagePump, renderOneFrame and autorelease-pool drainage. Buffer all timings and print after the loop. Verified protocol.log and calibration.log each contain consecutive frame IDs 1–240, positive finite samples, 30 warm-up and 210 measured frames. Protocol frame 1 (240.637916 ms) includes first-use work and is excluded. No fence forces GPU completion; this measures host submission cadence. Next eligible block: **S17**.

## S17 · 2026-11-18 · complete

Measured five interleaved pairs on AC, with the A06 camera and Retina dimensions, after validating the S16 timer. Verified 210 warm samples for each of ten processes. Documented presentation settings and the omitted Metal features. [Per-run median, p95, p99, maximum and raw frames](docs/ogre/S17-compound.md). Next eligible block: **S18**.

## S18 · 2026-11-18 · complete

Checked official OGRE-Next v3.0.0 and November 15 master source plus the maintainer WebGPU discussion. Emscripten selects GLES2, whose target registration is explicitly skipped on both revisions. No browser runtime claim. [Dated findings and pinned upstream links](docs/ogre/S18-emscripten.md). A11e listening remains open independently. Next eligible block: **S19**.

## A11e application-output follow-up · 2026-11-18

Captured S1 and S2 again through ScreenCaptureKit restricted to the game PID.
[Two stereo recordings and gain verification](docs/ogre/A11e-fixtures.md#application-output-recording).
Measured output-to-mixer gain 1.000 before and 0.200 after reducing Master.
Independent focused re-review verified the PID filter, FLAC files and gain measurements.
A11e remains partial pending headphone listening. The full native suite completed
with 427 tests, 2,124,517 checks and zero failures. Next eligible spike block is S19.

## S19 · 2026-11-18 · complete

Traced window/input, audio, CPU image, text and screenshot consumers and the pinned SDL2 integration. A scratch executable decoded two shipped assets and passed an exact RGBA PNG round trip. [Platform proposal, ownership and remaining integration checks](docs/ogre/S19-platform.md). Next eligible block: **S20**.

## S20 · 2026-11-18 · complete

Assessed pinned GL3Plus/GLX and Vulkan/XCB build paths, GLSL fog insertion and pass guards, shader parity cases, Linux package contents and clean-host checks. [Linux assessment and verification scope](docs/ogre/S20-linux.md). Linux runtime is untested. S21 is conditional and stays unchecked: the Metal/customization spike has not shown a disqualifying result. A11e headphone listening is still open. Next eligible block: **S22**.

## S21 · 2026-11-18 · comparison specified

Added conditional S21a–c to the plan with separate build, failing-fixture and decision checks. S05/S06 presented on M3 Metal and S14/S15 exercised the PBS hook and matched-camera fog. No concrete failure currently triggers a 1.x run. The specification is complete and the comparison blocks remain dormant pending a reproducible blocker. Next eligible block: **S22**.

## S22 · 2026-11-18 · complete

The [spike report](docs/ogre/S22-spike-report.md) collects the working Metal build path, paired shadow/light/fog captures, host timings, platform findings and remaining risks. Checked the report’s local links, heading anchors and scratch capture files. Recomputed all six reported timing ranges from the 210 measured frames in each of ten S17 runs. This documentation pass used the recorded experiments. S23 architecture/platform review is next, followed by independent S24 validation/performance review. S26 owner acceptance remains open.

## S23 · 2026-11-18 · complete

An independent read-only architecture/platform reviewer traced S22 at `2ef718f` to game, OGRE and scratch sources. [S23 findings](docs/ogre/S23-architecture-review.md) identify build-target isolation, Metal drawable readback and access to scratch build inputs. Verdict: acceptable with fixes for the decision packet. S25 owns disposition. Next eligible block: **S24**.

## S24 · 2026-11-18 · complete

A second independent read-only reviewer, separate from S23, checked the validation and performance claims in S22 at `c601b22` against S17 data, A-series documents, scratch logs and captures, and game source. [S24 findings](docs/ogre/S24-validation-review.md) list 11 items. The P1 finding: the Metal S17 interval is paced by the 60 Hz display (each run's 210 intervals sum to about 1,750 ms), so it gives no render-cost estimate. The P2 findings cover the unused legacy GPU-pass timing, the unmatched combined workload, the missing A10 budget mapping, Metal memory, cold shader compile, the differing legacy baseline mode and the overstated parity references. Every reported number recomputed exactly. The session independently rechecked the per-run Metal sums and the 0.593 ms legacy GPU pass. Verdict: acceptable with fixes. S25 owns disposition. Next eligible block: **S25**.

## S21a–c · 2026-11-18 · not triggered

The plan runs the OGRE 1.x comparison only if a review identifies a reproducible Metal or customization blocker. [S23](docs/ogre/S23-architecture-review.md) found build-target isolation, drawable readback and scratch-input gaps; it states that none triggers the comparison. [S24](docs/ogre/S24-validation-review.md) found measurement and reporting gaps, not Metal failures: every S10–S15 fixture rendered and both custom shader pieces compiled. The owner chose to record the blocks as not triggered rather than run them. No OGRE 1.x revision was pinned or built. If an S25 measurement exposes a Metal or customization failure, record the failing fixture and reopen S21a. S26 has no OGRE 1.x evidence to weigh. Next eligible block: **S25**.

## S25 · 2026-11-18 · complete

Child blocks S25a (measurements) and S25b (documents and plan). A new scratch app `s25` records per-frame GPU command-buffer time, thread CPU time, peak footprint and Metal allocation, with serial and paced modes, a combined fixture (cutouts, glass, PSSM, 32 lights, fog) and salted cold compiles. Cooled, interleaved runs on AC with Low Power Mode off: legacy 19.82–20.18 ms median; Metal opaque GPU 2.14–2.23 ms; combined GPU 9.39–14.72 ms (light contribution not visually confirmed); cold first frame 427–582 ms against 108–138 ms warm. Two earlier sessions were discarded: legacy medians of 34–64 ms coincided with back-to-back runs and, later, with Low Power Mode (observed with `pmset`, not logged) and heavy background load. The owner turned Low Power Mode off and closed Chrome before the valid run. `displaySyncEnabled = NO` did not remove pacing and was dropped. [Dispositions, measurements and revised estimate](docs/ogre/S25-dispositions.md) · [Summary data](docs/ogre/S25-measurements.json) · [Versioned scratch inputs](docs/ogre/spike-inputs/README.md)

All 14 S23/S24 findings have dispositions. S22, S17 and A10 were corrected. R04, P02, P06, P16, W08, W09, F01 and F02 were amended, and A12 (fixed-step A08 recapture with scale logging) was added. The estimate is revised to about 150–175 remaining blocks, 90–210 hours of agent-assisted work, 4–10 weeks. A focused re-review of the repairs follows before S26. No Metal blocker was found, so S21a–c remain not triggered. Next eligible block: **S26**.

## S26 · 2026-11-18 · complete

Presented the [decision packet](docs/ogre/S26-decision.md) and recorded the owner's choices: OGRE-Next v3.0.0 with Metal; conditional go (R01–R12 and A12 may start; new checkpoint P00 before P02); drop the web build at cutover (V09 retires `make web`, the committed browser build and the Vercel deployment together with V15; until then web stays buildable and live); A10 budgets accepted with changes (A12 rebase, P1 +5 % or +1 ms, P6 ≤ 1 s cold first frame, M4 report-only). Plan updated: Gate S passed, P00 added, P15, V09 and V15 reworded. Next eligible blocks: **R01** and **A12**.

## A11e · 2026-11-18 · complete (owner acceptance)

The owner launched the game manually, listened and accepted A11e as complete. The output device was not recorded; no headphones were connected at the time. No per-item observations were recorded. Detailed audio evidence remains the logged S1 mixer values, the two application-output recordings and the measured Master gain of 0.200. Recorded in [A11e fixtures](docs/ogre/A11e-fixtures.md#owner-acceptance). V04 audio parity should include a headphone check. Next eligible blocks: **R01** and **A12**.

## R01 · 2026-11-18 · complete

With the owner's approval, created one issue per implementation phase from the plan text, each listing its blocks with their completion checks, its dependencies and done-when conditions: P [#224](https://github.com/raymondtian30/DEADZONE/issues/224), W [#225](https://github.com/raymondtian30/DEADZONE/issues/225), E [#226](https://github.com/raymondtian30/DEADZONE/issues/226), C [#227](https://github.com/raymondtian30/DEADZONE/issues/227), F [#228](https://github.com/raymondtian30/DEADZONE/issues/228), V [#229](https://github.com/raymondtian30/DEADZONE/issues/229). Phase R stays on [#208](https://github.com/raymondtian30/DEADZONE/issues/208), which received a comment adding the S23-1 and R12 checks. #222 received the Gate S summary and the phase list. Plan section headings now link their issues. Next eligible block: **R02**.

## R02 · 2026-11-18 · complete

Relinked `build/tests` with raylib or chosen objects removed ([probe script](docs/ogre/R02-link-probe.py)) and classified the 427 tests. Raylib is called directly by eight objects; `World3D.h` exposes no raylib types. `Game` reaches the renderer through its `unique_ptr<w3d::Renderer>` and through Canvas-drawing functions spread into seven simulation files; simulation and tests also need pure helpers that live in presentation files. 260 tests construct `Game`; 12 use the menus; none calls `Canvas` or `Renderer`. [Inventory and proposed split](docs/ogre/R02-test-linkage.md): `SIM`, `MESH`, `AUDIO`, `RENDER` and `UI` object sets; `build/tests` links `SIM`+`MESH`+`AUDIO` (raylib audio as a documented exception until P13); menu tests move to `build/uitests`. Added child blocks R03a–d. No game code changed. Next eligible block: **R03**.

## R03 · 2026-11-18 · complete

`SoldierLook` and `SoldierPose` moved verbatim from `Game.h` into `src/game/SoldierTypes.h` (includes only `core/Rgba.h` and `gfx/Model3D.h`); `SoldierGpu.cpp` includes it instead of `Game.h`, so no file under `src/gfx/` includes `Game.h`. New test `gfx_sources_do_not_include_the_game_class` guards it; it failed with the old include restored and passes now. Built the game, tests and three viewers; full suite 428 tests, 2,124,519 checks, 0 failures. Game-reviewer: acceptable; its two test-robustness notes were applied, and the move was checked line-for-line. Landed on `main` as v11.73.2 through [#230](https://github.com/raymondtian30/DEADZONE/pull/230) with release v11.73.2, then merged `main` into `ogre-migration` (suite re-run on the merge: same result). Next eligible block: **R03a**.

## R03a · 2026-11-18 · complete

Moved the pure helpers out of the drawing files, code unchanged: `viewmodelCamera`, `viewmodelParams`, `aimBarrelAtCrosshair`, `viewmodelDrop`, `viewmodelPose`, `heldGun` (with `gunKey`) and `viewmodelSetup` into `src/game/GameViewmodel.cpp`; `partlyVisible`, `enemyWallHeight`, `enemyCullAngle`, `glassOnRay`, `lensParams` and `depthFor` into `src/game/GameView.cpp`; `lookFromProfile` and `lookForEnemy` into `src/game/SoldierLooks.cpp`. The private `rayBox` became `raymath::rayBoxSpan` in `RayMath.h` (also used by `tintBehindGlass`); `viewmodelCamera` is declared in `Game.h` for `drawMelee`. Check: the third R02 probe (presentation objects removed) went from 63 to 50 undefined symbols and reports none of the 13 helpers; what is left is Canvas drawing in simulation files and `drawSoldier3D` from `drawRopes` (R03b), `~Renderer` (R03c) and the menu tests (R03d). A removed-against-added line diff showed only the intended differences. Built the game, tests and three viewers; full suite 428 tests, 2,124,519 checks, 0 failures. Game-reviewer: no bugs; its comment, include and `rayBoxSpan` documentation notes were applied. Landed on `main` as v11.73.3 through [#231](https://github.com/raymondtian30/DEADZONE/pull/231) with release v11.73.3, then merged `main` into `ogre-migration`. Next eligible block: **R03b**.

## R03b · 2026-11-18 · complete

Moved the drawing out of the simulation files, bodies unchanged: `drawFlashOverlay`, `applyVignette`, `drawInjuryFallback` and `applyLeanRoll` into `src/game/GameOverlays.cpp`; `drawWristCompass` and `drawGps` (with their helpers `lit`, `gpsZone`, `ease`) into `GameNavigationRender.cpp`; `drawObjective`, `drawBanner`, `drawLastEnemies` and `drawExtractionMarker` into `GameStagesRender.cpp`; `drawHeli` and `drawRopes` into `GameHeliRender.cpp`. The helicopter model, used by both the flight (`heliDropOne`'s rope points) and the drawing, is `helimodel::get` in `src/game/HeliModel.h`, still defined in `GameHeli.cpp`. `loadVisualAssets` (classic photo textures through `loadPixelImage`) moved to `GameScene.cpp`, is public, and is called by `main.cpp` and `tools/lensview.cpp` after they make the `Game` instead of by the constructor; the texture files are not in the repo, so the load fails before and after and the procedural material is used. Check: the R02 probe with every presentation object removed (the four new files included) shows no simulation object referencing `Canvas`, `loadPixelImage` or `drawSoldier3D`; only `w3d::Renderer` (R03c) and the menu symbols (R03d) remain. New test `simulation_sources_do_not_draw_or_load_images` failed with `gfx/Canvas.h` put back into `GameInjury.cpp` and passes now. Built the game, tests and three viewers; full suite 429 tests, 2,124,537 checks, 0 failures. Not seen on screen (no display). Game-reviewer: no bugs; comment fixes and test hardening applied. Landed on `main` as v11.73.4 through [#232](https://github.com/raymondtian30/DEADZONE/pull/232) with release v11.73.4, then merged `main` into `ogre-migration`. Next eligible block: **R03c**.

## R03c · 2026-11-18 · complete

Separate world GPU submission from mesh generation. Built the native game and three viewers. The suite passed all 429 tests and 2,124,537 checks. The object symbol audit found no concrete renderer references in simulation or mesh objects. Inspected a five-frame compound capture. Independent game review accepted the split. Landed through [#233](https://github.com/raymondtian30/DEADZONE/pull/233). Next eligible block: **R03d**.

## R03d · 2026-11-18 · complete

Move the menu tests into a separate UI test executable. Compared all 429 test bodies byte-for-byte. All 417 simulation tests and 12 menu tests passed, preserving the combined 2,124,537 checks. The independent review accepted the split. After making the shared registry safe across translation units, rebuilt and rechecked all UI tests and the voice-limiter filter. Landed through [#234](https://github.com/raymondtian30/DEADZONE/pull/234). Next eligible block: **R04**.

## R04 · 2026-11-18 · complete

Partition the legacy build into explicit source groups. Compared all compile and link inputs for the game, three viewers, two test binaries and web. Each compiled 57 intended files and excluded two temporary platform probes. Built all seven targets, including WebAssembly with a missing native raylib prefix and the cached web raylib. Native and mixed goals rejected the missing prefix. UI and source-boundary tests passed. The optional OGRE target has no rule until P02. Independent review accepted the partition. Landed through [#235](https://github.com/raymondtian30/DEADZONE/pull/235). Next eligible block: **R05**.

## R05 · 2026-11-18 · complete

Isolate WAV decoding in a standalone sound test executable. The three original sound tests passed 559 checks using the game decoder without opening a window or audio device. They decoded 54 listed assets and 125 synthesized fixtures. Missing spectral fixtures failed all five comparisons as expected. The simulation test object has no WAV or trace-log references. Built all native targets and independently reviewed the move. Landed through [#236](https://github.com/raymondtian30/DEADZONE/pull/236). Next eligible block: **R06**.

## R06 · 2026-11-18 · complete

Link simulation tests without the game renderer or menu objects. A clean simulation build compiled and linked 41 objects. Independent symbol and incremental-build checks confirmed the rendering and UI code is excluded. Raylib and its native frameworks remain through Audio until P13. The full make test run passed 429 tests and 2,124,537 checks across simulation, menu and sound binaries. Built the native game and three viewers. See [target inputs and verification commands](docs/ogre/R06-targets.md). Landed through [#237](https://github.com/raymondtian30/DEADZONE/pull/237). Next eligible block: **R07**.

## R07 · 2026-11-18 · complete

Added test-only FNV-1a serialization of both counts, every vertex scalar and each ordered index. The focused mesh_hash test passed all 16 mutation checks. R08 is next.

## R08 · 2026-11-18 · complete

Captured the original builder at e25e3fb for layouts 0–8, seed 1, from a fresh process in ascending order. A second process passed all 27 hash and count assertions. Seed 1 already exceeds 400,000 triangles on ESTATE (433,970) and BORDER (407,885); the established budget fixture uses seed 3. R09 is next.

## R09 · 2026-11-18 · complete

Extracted the ordered surface, wall/material, opening, light and adjacent-floor emitters. The world_mesh_ filter passed 113 checks across eight tests, including all nine R08 references and the seed-3 budgets. The stairwell test passed seven vertical bounds/count checks. The extraction also leaves a 14-line dispatcher and satisfies the R10 completion check without a separate implementation change. R11 is next in the requested sequence.

## R11 · 2026-11-18 · complete

Launched the full suite and the sequential five-pair fixed-step capture. [Commands, workload and local artifact paths](docs/ogre/R11-capture.md). R12 is next.

## R12 · 2026-11-18 · complete (repairs open as R12a–g)

Inspected the R11 artifacts. The Codex session ended during pair 5, which killed its first launch (empty log, no PNG), so pair 5 was re-run alone with the same protocol. Pair 1 was re-run as `1b` because after-1 ran locked at about 30 Hz (wall median 33.27 ms with a normal CPU average of 22.98 ms). All twelve PNGs are byte-identical. With after-1 set aside, per-run wall medians are 19.4–22.5 ms before and 19.7–21.0 ms after, so there is no regression above about 5 %; the host also moved from battery to AC during the series. Moved the R08 hash check out of the in-process suite, because scanned-texture layers are assigned on first use and the in-suite test depended on running first: `build/mesh_reference` prints the manifest from a fresh process and `make test` diffs it against `docs/ogre/R08-mesh-reference.txt` on the R08 toolchain. `make test` passed (418 + 12 + 3 tests, 2,124,621 checks, 0 failures) with an exact manifest match; a one-digit change to a copy of the manifest made it fail. Built the game and three viewers. The game-reviewer subagent found no defect in the extraction and six verification gaps, now child blocks R12a–f with re-review R12g. See the [R12 record](docs/ogre/R12-review.md).

## R12a · 2026-11-18 · complete

`make test` now runs the simulation, UI and sound suites before the mesh manifest, so a manifest mismatch no longer hides their results. `MESH_REFERENCE_REQUIRED=1` turns a skipped comparison (no manifest for this toolchain) into a failure; Gate R and P runs set it. Checked four cases: the default run on the R08 toolchain passed with an exact manifest match (418 + 12 + 3 tests, 2,124,621 checks, 0 failures); with `CXXFLAGS="-O2 -g0"` and the flag set, the suites passed and `make test` failed with the toolchain message; the same without the flag passed with the invariants note; a manifest with one changed hash digit failed after all three suites had passed. Next eligible block: **R12b**.

## R12b · 2026-11-18 · complete

Added `tools/mesh_reference_compare.sh [BASE]`: it checks out BASE (default dcdbbc0, the last commit before the R09 extraction) in a temporary `git worktree` under `build/mesh-base`, builds this checkout's `tests/mesh_reference.cpp` and `tests/MeshHash.h` against it with the current compiler and flags (`tools/mesh_reference.mk` supplies the link rule the older Makefile lacks), builds the same program from the current sources, runs both from the repository root and diffs the manifests. `tests/mesh_reference.cpp` now defines its own minimal `GameTest` (the friend name `Game` grants) so it compiles against the older sources, and its rows name the case (`ground`); `docs/ogre/R08-mesh-reference.txt` was rewritten in that format with unchanged hashes. The script reported all nine ground meshes matching dcdbbc0 in about 24 s. Changing one ceiling-light colour in the current source made it exit 1 with all nine rows differing; the change was reverted and the worktree removed itself. Next eligible block: **R12c**.

## R12c · 2026-11-18 · complete

`tests/mesh_reference.cpp` now adds three multi-floor cases per layout after the nine ground rows: `ground-adjacent` (the player at the middle of the first flight up, then `buildBelowMesh` and `refreshUpperMeshes`, so the floor up the well and the live upper floors near it are merged), `upper` (`switchLevel` up the first flight that reaches an upper floor, then `buildBelowMesh`: the ground below, storey branches and the upper-floor clip) and `basement` (the same down to a basement). All nine layouts have both an upper floor and a basement. A temporary print showed the floor below merged on every layout and one or two other upper floors merged in layouts 2, 3, 7 and 8. `tools/mesh_reference_compare.sh` reported all 36 cases matching dcdbbc0 (about 57 s); `docs/ogre/R08-mesh-reference.txt` now holds the 36 rows. The multi-floor hashes depend on the row order until R12d, because scanned-texture layers are numbered on first use within the process. Next eligible block: **R12d**.

## R12d · 2026-11-18 · complete

`meshHash` (`tests/MeshHash.h`) now hashes a scanned-model texture layer as its path from `worldmodel::texturePaths()` plus a cutout flag (decoding `modelTex` as `layer`, `-(layer + 2)` for a cutout, `-1` for the world material), so a slot number handed out in first-use order no longer leaks into the hash; values outside the registry hash raw. An overload takes an explicit path list. New test `mesh_hash_names_texture_layers_by_path` (7 checks) shows the same texture in different slots hashes equal and a different texture, a cutout or the world material does not; it and the R07 mutation test pass (23 checks). `build/mesh_reference --reverse` builds the layouts in descending order, and `make test` now checks that its sorted output equals the forward run's: it does, while under the R12c hash the multi-floor rows changed with build order. `tools/mesh_reference_compare.sh` reported all 36 cases matching dcdbbc0; the manifest was regenerated (vertex and index counts unchanged, hashes new). Note for OGRE material binding: look textures up by `texturePaths()[layer]`, never treat layer numbers as stable IDs. Next eligible block: **R12e**.

## R12e · 2026-11-18 · complete

Tightened the focused mesh tests in `tests/test_main.cpp`. `world_mesh_material_helpers_cover_the_wall_footprint` now pins, for all twenty materials beyond scanned range, the exact bounds (footprint plus each helper's overhang, within 0.01), the set of world materials, glow (zero except a car's 0.4/0.6 lights), leaf cards as four corners with the card's u in glow and v in alpha (`MeshData::card`), and no scanned texture layer. New `world_mesh_material_helpers_use_scanned_models_up_close` covers the scanned branch of every helper that has one (rack, crate, desk, planter, lamp, barrel, cardboard, tree, the low barrier and small rock, the site cabin and the truck): triangle count, bounds, scanned vertices on `kPlastic` with zero glow and in-range layers, and cutout layers only on the lamp and tree. New `world_mesh_openings_carry_the_storey_and_gutter` covers a doorway and an arch in one- and two-storey facades: the storey over the door, the arch wall to the right roof and both `gutterAcross` bars on the street face, and no gutter without a street face. Disabling the arch's `gutterAcross` call made the new test fail (reverted). `make test MESH_REFERENCE_REQUIRED=1` passed: 421 + 12 + 3 tests, 2,124,813 checks, 0 failures, manifest and build-order checks matched. Next eligible block: **R12f**.

## R12f · 2026-11-18 · complete

Added `build/mesh_reference --triangles N`, which prints the triangle count of every manifest case for seeds 1..N. Recorded seeds 1–5 for all nine layouts in [the R12f record](docs/ogre/R12f-triangle-budget.md), which took 98 s. 25 of 177 cases reach 400,000 triangles or more, almost all on ESTATE and BORDER. The largest drawn mesh is 481,743 triangles (ESTATE, seed 5, standing on a flight with the adjacent floors merged). Made it an explicit OGRE requirement in the W section: the world frame must draw the full static mesh at up to 500,000 triangles within the A10 budgets. The seed-3 ground-mesh test stays as a regression guard. The manifest output is unchanged, and `tools/mesh_reference_compare.sh` still compiles against dcdbbc0. Next eligible block: **R12g**.

## R12g · 2026-11-18 · complete

The game-reviewer subagent re-reviewed R12a–f: acceptable with fixes, no Gate R blocker. All six new findings were repaired in this block. The repairs: a rebase rule for the compare script and Gate R text naming `MESH_REFERENCE_REQUIRED=1` and the script; `make test` enforcing the 500,000-triangle cap over seeds 1–5; `git worktree prune`; a `Makefile` prerequisite and flag note; rejection of out-of-range `modelTex`; test clean-ups; and the W02 texture-binding rule. `make test MESH_REFERENCE_REQUIRED=1` passed (421 + 12 + 3 tests, 2,124,813 checks). See the [R12g section](docs/ogre/R12-review.md#r12g-re-review-game-reviewer-subagent), which also corrects the R12 claim about why pair 5 failed: the cause was not established. R12 and its children are complete, so Gate R's seam checks are in place. Next eligible block: **A12**.

## Gate R · 2026-11-18 · passed

The owner marked Gate R passed after R12g: the behavior-neutral seam is verified (36-case mesh manifest matching dcdbbc0, order-independent hashes, tightened helper tests, 500,000-triangle cap enforced by `make test`). A12 is running; P00 is the next checkpoint before P02.

## A12 · 2026-11-18 · complete

`--perf` now prints `world_scale frames_at_2 N frames_at_1 M` and a `scale_sample` line per measured frame (`Game::worldScale`, `src/main.cpp`). The 108 A08 cases were recaptured with `--fixed-step`, five interleaved runs each, on mains power with Low Power Mode off. The idle was 3 s, with a thermal guard (never triggered). Memory was recorded through `/usr/bin/time -l`. All 540 runs are valid and the world stayed at 2× scale throughout. Results: median of case medians 17.745 ms (A08 variable step: 20.829), p95 23.027 ms, worst p99 34.0 ms (one case above the P4 limit, caused by a 30 Hz pacing-lock run), worst frame 39.7 ms, peak footprint 1,964 MB. 105 of 108 cases produced byte-identical screenshots in all runs; three differ in one run by at most 2 levels on up to 130 pixels. Record: [A12 fixed-step baseline](docs/ogre/A12-fixed-step-baseline.md); per-case data in `docs/ogre/A12-cases.jsonl`; scripts in `docs/ogre/A12/`. A10 now points to it. Stages A, S and R are complete. Next eligible block: **P00**.

## P01 completion record · 2026-11-19

Defined the window/input, image, font and composed-frame capture interfaces. The existing Audio facade supplies the audio contract. Moved the original InputState definition into a shared core header. [Ownership and shutdown order](docs/ogre/P01-platform.md) covers failed startup, capture lifetime, DPI and audio callbacks. Verified the platform and audio headers together using clang++ in C++17 mode with only src on the include path, and built the native game. Next eligible block: **P00**.

## P00 completion record · 2026-11-19

The [S25 fixture with eight soldiers and a held rifle](docs/ogre/P00-checkpoint.md) passed the GPU checkpoint with at least 2.495 ms median headroom and a worst warmed frame of 20.319 ms. All twelve cooled runs produced valid serial timings. P01 verification also finished: 436 tests passed and the mesh manifest matched. Next eligible block: **P02**.

## P02 completion record · 2026-11-19

The [optional build](docs/ogre/P02-build.md) checked the pinned v3.0.0 source revision and matching Metal build tree, linked the executable and loaded its Metal plugin. With the host OGRE and SDL SDKs unreadable, a fresh legacy build produced the game, three viewers and web bundle. All 436 tests, exact mesh manifest, reverse-order comparison and triangle limit passed. Next eligible block: **P03**.

## P03 verification record · 2026-11-19

[SDL/Metal window](docs/ogre/P03-window.md) rendered at 2400 × 1600, resized to 1480 × 960 and exited cleanly after a native close. Injected Cocoa focus notifications reached SDL. The OS session was locked, so actual foreground transfer remains open. P03 stays unchecked. P04 can use the running window and its SDL events.

## P04 completion record · 2026-11-19

The [SDL input adapter and checks](docs/ogre/P04-input.md) map keyboard and mouse events through the same InputState mapping as the legacy game. The integration test moved the real simulated player 100 units and checked mouse capture, look accumulation, overlapping Shift keys, focus loss and short clicks. The Metal entry point captured on click and released on Escape and focus loss. The optional executable, legacy native game and web bundle built; the final full suite passed 437 tests and 2,124,816 checks, including the new headless rebinding regression. The exact mesh manifest, reverse-order comparison and triangle limit passed. Next eligible work: **P03** native foreground verification when unlocked, or **P05**.

## P03 completion record · 2026-11-19

Verified real focus transfer to Finder and back, drawable resize from 2400 × 1600 to 1480 × 960, native close and status 0 on the unlocked desktop. See [window evidence](docs/ogre/P03-window.md). Next eligible block: **P05**.

## P05 completion record · 2026-11-19

Built the Metal executable and passed the [binding and virtual-controller checks](docs/ogre/P05-input.md), including hotplug, held input across devices and release on disconnect. Physical controller hardware was untested. Next eligible block: **P06**.

## P06 completion record · 2026-11-19

The [image and screenshot checks](docs/ogre/P06-images.md) passed the RGBA round-trip and PNG/JPEG asset decode. Inspected both the 2400 × 1600 native frame and an asymmetric S25 scene captured after a failed export. The renderer synchronously downloads the composed drawable before presentation. Next eligible block: **P07**.

## P07 completion record · 2026-11-19

The optional Metal build loads the same Arial faces and project font overrides through stb_truetype. The live raylib comparison in tests/ogre_fonts.cpp matched regular and bold widths, glyph bounds and the H baseline at 1×, 1.5× and 2× DPI. Next eligible block: **P08**.

## P08 completion record · 2026-11-19

Shared the Canvas affine operations and added a Metal compositor pass with screen-space scissoring and source-over blending. The --canvas-state capture at 2400 × 1600 passed tests/check_ogre_canvas.py: the transformed triangle occupied exactly [120,160) × [100,160) and blended to RGB (196,77,87). Both native executables built. Next eligible block: **P09**.

## P09 completion record · 2026-11-19

Both backends now use the same shape tessellation. Inspected the --canvas-shapes Metal capture and passed pixel checks on rectangles, ovals, rounded outlines, polygon, line, gradient, nearest RGBA upload and bilinear subregion, under rotation, 2× scale and clipping. The P08 state capture still passed. Next eligible block: **P10**.

## P10 completion record · 2026-11-19

The display-backed [Canvas comparison](docs/ogre/P10-canvas.md) passed for native Retina 2× and a 1× logical viewport. Inspected menu and HUD label placement. Both Metal captures matched the raylib ink bounds, with relative coverage differences of 0.110% and 0.175% respectively. make ogre-canvas-test also passed P07–P09 regressions. Next eligible block: **P11**.

## P11 completion record · 2026-11-19

The running OGRE executable draws the production map menu and Game HUD. Verified deployment in the SDL window and inspected both Retina Metal exports. See [capture commands and results](docs/ogre/P11-frame.md). Next eligible block: **P12**.

## P12 completion record · 2026-11-19

Exercised P12a–h in the native SDL/Metal window, including scroll, selection, rail hit targets, a backpack drop, a saved keybind and both Settings return paths. [Per-screen evidence and reproduction](docs/ogre/P12-screens.md). Next eligible block: **P13**.

## P13 completion record · 2026-11-19

`src/audio/MiniDevice.{h,cpp}` adapts miniaudio directly (engine, decoded s16 buffers, shared-PCM aliases). `Audio.cpp` builds against it under `DEADZONE_MINIAUDIO`; the raylib game keeps its existing device. Headless tests, `build/mesh_reference`, `ogre-input-test` and `make ogre` now link miniaudio instead of raylib. `tools/audio-dependency.sh` supplies the SHA-256-checked `miniaudio.h` and `stb_vorbis.c` from raylib 6.2. The Metal executable owns one `Audio`, opened only when interactive, and `GameUi` now pumps `Audio::update()` and fire/reload input.

Evidence: `make test` passed. `make miniaudio-test` played `mag_click.wav` to completion through an alias after its source was released, rejected a missing file, and passed two `Audio` init/load/play/shutdown cycles with shutdown during playback. `make ogre` linked `build/fpsgame-ogre` with `OGRE_SOURCE`/`OGRE_BUILD` set as in [P02-build](docs/ogre/P02-build.md). No in-game listening check and no captures were taken in this block. Next eligible block: **P14**.

## P14 completion record · 2026-11-20

Matched miniaudio's stereo gains to the legacy pan curve, looped the seamless recorded rain on the audio device and shared the gameplay action dispatch so SDL input can trigger the same feedback. `make ogre-audio-test` exercises the production Game, GameUi pause/restart handlers and hardware device with isolated saves. Both native executables built. The owner listened to the sequence and reported that it sounded right.

[Recorded stereo mix](docs/ogre/P14-audio.ogg), 48 kHz, Apple M3. The first four shots are left, right, distant left and occluded left. Measured left/right RMS was 0.0521/0.0039 for the first shot and reversed for the second. Distant left measured 0.0282. The UI click, spoken Hold and radio Cover Me had centered signal. Rain continued across its 22-second wrap while paused. Clear-weather restart was silent, Warehouse rain returned and Compound clear was silent. The recording came from a bounded mixer tap on the device run. No headphone-specific claim. Next eligible block: **P15**.

## P15 completion record · 2026-11-20

Added the leading `--renderer legacy|ogre` option to both native entry points and the launcher. A cross-backend request executes the sibling binary before graphics or model initialization. The launcher builds just the selected backend. Tested both launcher choices and both cross-executable directions on macOS. All four produced 2400 × 1600 PNGs and exited 0. Inspected the legacy daylight Town scene and Metal placeholder HUD. All three entry points rejected an invalid renderer with status 2. The native link lists from `otool -L` retain the existing OpenGL or Metal dependencies. `make web` rebuilt the legacy Emscripten bundle and the map menu rendered in local headless Chrome. Captures and logs are under `build/p15/`. Next eligible block: **P16**.

## P16 completion record · 2026-11-20

Implemented the shared A03 game parser and setup, final-frame Metal loop, performance output and failed-export recovery. `make test` passed (422 tests, 0 failures) and `build/uitests scripted_capture` passed 28 checks. With the display available, `tests/check_ogre_capture.py all` (Pillow from `tools/modelgen/.venv`) passed 6 screen, 7 camera and 10 simulation captures, then the readback batch: default and minimum frame counts, short and warmed performance ranges, CLI errors, and the asymmetric HUD whose frame-120 pixels after a failed frame-119 export equal an independent capture. Inspected `build/p16/hud.png`: compass, minimap upper right, amber ammo lower left. The `--classic` capture is near black at frame 2 because of the legacy scene fade-in; a direct legacy capture is equally dark at frame 2 (mean luma 3.2) and lit at frame 60 (114.7). Captures and logs are under `build/p16/`. Next eligible block: **P17**.

## P17 completion record · 2026-11-20

The `game-reviewer` subagent reviewed context, event and resource lifetimes on the Metal path ([record](docs/ogre/P17-lifetimes.md)). It found no object destroyed twice and no context that outlives its owner. The lead session confirmed three bugs in the source. Quitting skips `saveProfile()`. Focus loss skips both the trigger release and audio pumping. The reviewer also reported three plausible issues: exceptions thrown inside the canvas listener, per-frame Metal allocations, and a lingering `OgreMetalView`. Every finding is accepted, and repair blocks P17a to P17e are in the plan. Next eligible block: **P17a**.

## P17a–P17e completion record · 2026-11-20

All five P17 repairs passed re-review. The changes, re-review fixes and evidence are in the [P17 record](docs/ogre/P17-lifetimes.md#repairs--2026-11-20).

- **P17a:** the Metal build saves the profile on every exit.
- **P17b:** focus loss finishes a held throw, clears held input and keeps audio pumping.
- **P17c:** an exception thrown in the Canvas listener is rethrown after `renderOneFrame`, and the program exits 1 with no hang.
- **P17d:** steady-state Canvas allocations are zero, using bucketed pooled textures and pooled vertex buffers.
- **P17e:** no OGRE view remains in the SDL window after shutdown.

New checks: `make ogre-ui-test`, which is headless, and the readback additions in `tests/check_ogre_capture.py`. Those additions need the P02 environment, a display, and Pillow; `tools/modelgen/.venv/bin/python` has Pillow. The plan contains no P18. The next unchecked block is **W01**.

## W01 completion record · 2026-11-20

The rules for converting game space to OGRE space are in `src/platform/ogre/OgreSpace.h` ([W01 record](docs/ogre/W01-space.md)). The game is Z-up and mirrored, so (x, y, z) maps to OGRE (x, z, y). This is a reflection: it keeps legacy screen right on the right. The S07 spike rule (x, z, −y) mirrored the picture and must not be reused. `orient()` orders each triangle counter-clockwise as seen from the side its vertex normals point to and drops zero-area triangles. Culling stays off, as in legacy. The camera uses the legacy yaw/pitch basis, and the off-centre pinhole becomes `FET_TAN_HALF_ANGLES` extents.

Evidence: five new headless tests, plus `build/fpsgame-ogre --axis-fixture build/w01-axis.png`. The fixture's three 40-unit boxes matched the legacy projection within 0.23 logical px (tolerance 2), and the capture was inspected. `tools/build_ogre.sh` now links `OgreHlmsUnlit` and compiles in the Hlms template folder (`DEADZONE_OGRE_MEDIA`). Next eligible block: **W02**.

## W02 completion record · 2026-11-20

The Metal build now draws the real level ([W02 record](docs/ogre/W02-world-upload.md)). `w3d::WorldMeshSink` (`setStatic`/`setDynamic`) is split out of `w3d::WorldRenderer`. `Game::syncStaticMesh(sink)` holds the static rebuild logic that `renderWorldGpu` used to contain, and the legacy path calls it unchanged (the mesh-reference manifest is unchanged). `platform::OgreWorld` is a sink: `WorldGroups.h` splits the level by datablock key (glass, foliage, model cutout or model texture by `texturePaths()` path, world material), and each group becomes an immutable v2 `Mesh` and `Item` with its own HlmsUnlit vertex-colour datablock. The submesh must name its datablock. Otherwise `Item` asks the unregistered PBS Hlms for a default and crashes.

Evidence: `build/fpsgame-ogre --world-check` reads back counts, bounds and the bound datablock for layouts 0–8 at seed 1, and all nine pass, with 234,790–433,970 triangles each (under the 500k budget). The headless test `ogre_world_groups_keep_every_triangle_vertex_and_bound_of_the_level` passes. The legacy/OGRE layout 0 comparison (docs/ogre/W02-compare.jpg) was inspected and the geometry lines up. Doors, cars and bullet holes (`setDynamic`) are not drawn yet. Next eligible block: **W03**.

## W03 completion record · 2026-11-20

Doors, cars and bullet holes now reach OGRE every frame through `Game::syncDynamicMesh` and `OgreWorld::setDynamic` ([W03 record](docs/ogre/W03-rebuilds.md)). Each dynamic group has pooled `BT_DYNAMIC_DEFAULT` buffers that only grow, so steady frames create no buffers. `build/fpsgame-ogre --rebuild-check` sends 11 levels through one world: layouts 0–8, layout 0, then layout 0 with panes broken. The footprint grew +1.17% (946 → 957 MB), and +0.68% on a second run, against the A10 M3 limit of 5%. GPU buffers and the MeshManager count return to the level-1 values, and no mesh outlives its Item. A new headless test covers the pane rebuild and the per-frame door mesh. The `--car --fixed-step` comparison with legacy was inspected. The game-reviewer subagent reviewed W01–W03. Its rebuild-check findings were fixed in W03: real scene Item counts, a moving dynamic mesh, and exact GPU-pool and count comparisons between level 1 and level 10. Its other findings became W03a (the static re-upload on every 400-unit cell, a likely frame spike), W03b (`--world-check` partly compares the split with itself) and W03c (orientation edge cases and missing tests). Next eligible block: **W03a** (performance risk), then **W04**. (PBS datablocks per material family; register HlmsPbs, which also removes the need for `SubMesh::mMaterialName` as a crash guard).

## W03a completion record · 2026-11-20

Walking re-sends the level on every 400-unit cell because scanned models change LOD with distance, so the position term in `worldSignature` stays ([W03a record](docs/ogre/W03a-walk-rebuilds.md)). `build/fpsgame-ogre --walk-check` measured 824 and 664 re-sends. The OGRE side cost 10.1 ms (layout 0) and 15.0 ms (layout 5) per re-send, on top of the game's own 4.4–6.6 ms build. Two changes brought it to 4.5 ms and 7.1 ms: `worldgroups::split` now runs on the worker pool, and `OgreWorld::setStatic` keeps byte-identical groups (`memcmp`), so it re-uploads a median of 7–9 groups instead of about 45. Pool use stays level, and capacity grew by one 32 MB pool. Moving the build off the frame thread waits for V07 to show a remaining spike. Next eligible block: **W03b**.

## W03b completion record · 2026-11-20

`--world-check` no longer only compares the grouping with itself ([W03b record](docs/ogre/W03b-independent-check.md)). A separate serial pass, `worldgroups::reference`, counts triangles and sums positions per group key, and counts exact-zero-area triangles. `OgreWorld::readBackChecksums` reads every static vertex and index buffer back from the GPU. All nine layouts match within 1e-15 relative, and only exact-zero-area triangles are dropped (2 on layouts 4 and 6). A headless test runs the same comparison on layouts 0, 4 and 5. Two mutations, wrong axes and a coarser degenerate threshold, made it fail. Next eligible block: **W03c**.

## W03c completion record · 2026-11-20

`orientTriangle` now reports triangles whose summed vertex normal is near zero or lies in the face's plane as undecided (|cos| ≤ 0.001), and keeps them in source order ([W03c record](docs/ogre/W03c-orientation-edges.md)). `--world-check` shows 1–3 undecided triangles per layout. New headless tests cover a 900 × 0.05 sliver at x ≈ 9000 (kept), a 0.002-unit triangle (kept), a collinear triangle (dropped), cancelling and in-plane normals (undecided, unflipped), and a door swung open between two dynamic frames (same triangle count, positions changed). The W04, W05 and W07 entries now carry the review's notes on foliage UVs in `glow`/alpha, double-sided cards and glass, and the precondition for culling. W01–W03c are done. Next eligible block: **W04**.

## W04 (W04a and families) completion record · 2026-11-20

The Metal preview now draws the world with PBS materials ([W04 record](docs/ogre/W04-materials.md)). The legacy material table is shared through `gfx/WorldMaterialTable.h`. Vertices carry legacy's projected UVs, a reflection-correct tangent, and white colour where legacy shows the texture untinted. OGRE-Next 3.0's PBS ignores vertex colours, so pieces in `assets/ogre/hlms` add the tint and legacy's glow term. Textures load through OGRE's resource system; manual `Image2` uploads sampled as a single colour on world materials and were dropped. Captures wait for texture streaming before the final readback.

Evidence: `--material-board` (inspected), legacy comparisons on layouts 0–3 outdoors and indoors, three new headless tests, and the `--axis-fixture`, `--world-check`, `--walk-check` and `--rebuild-check` runs, all passing. `--rebuild-check` now warms the texture cache first: GPU pools, textures, Items and Meshes come back exactly after ten rebuilds. Still open: W04b (procedural textures for plastic, studs, leaves and water), W04c (legacy's de-tiling, variation and grass/gravel terms), glass (F03) and leaf cards (W05). Lighting is a fixed test light until W07. Next eligible block: **W04b**.

## W04b

The legacy and Metal renderers share the procedural albedo and normal/gloss generator. Metal extracts roughness as one minus gloss. Compared every output byte for plastic, studs, leaves and water against the pre-extraction implementation at 512 × 512. Both native builds passed. The Metal material board showed the stud relief and leaf texture (build/w04b-board.png). Next eligible block: **W04c**.

## W04c

Metal PBS now samples eligible materials at two scales, varies brightness in world space, and blends gravel into upward-facing grass below z = 1. Scanned models bypass the surface terms. Captured the material board and layout 0 in Metal. On the board, independently disabling each term changed the readback. Disabling only gravel changed 239,422 pixels, all on the ground swatch, leaving the raised grass box unchanged. Next eligible block: **W05**.

## W05

Decoded leaf-card UVs during upload, cleared the packed emission and opacity, and applied the shared foliage albedo and alpha mask. The Metal camera pass uses the legacy distance-dependent cutoff and orients the normal toward the eye. The shadow caster uses the fixed 0.45 cutoff. Inspected opposite-facing cards and the holes in both cast shadows with `--foliage-fixture`. The fixture uses a directional shadow map. Gameplay shadow setup and cascade tuning belong to W09. GPU world-upload checks passed for all nine layouts. The full suite passed (437 game, 13 UI and 3 sound tests, exact mesh manifest), along with both OGRE UI tests. The rebuild check exceeded its 5% process-footprint limit on the first run (+13.7%) and passed on rerun (−3.4%). Both runs retained exactly 108 textures, 57 Items, 57 Meshes and 61,371 KB of GPU pools. [Captured evidence](docs/ogre/W04-materials.md#w05). Next eligible block: **W06**.

## W06 implementation record · 2026-11-20 (branch `ogre-w05-w07`, worktree `~/Developer/deadzone-w06`)

Floor paint and zone grids reach the OGRE world through `Game::syncFloorGrids` and `platform::WorldListener`, a PBS listener that binds two extra pass textures. Legacy's paint code is ported to the Metal pieces ([W06 record](docs/ogre/W06-floor-grids.md)). The headless tests and the suite pass. Rebased onto Codex's W04b, W04c and W05. The shared shader pieces were merged: one helper block, and paint applied after Codex's surface terms and tint. The merged pieces compile on Metal. The stairwell, blood and road-paint captures match legacy, and the Metal checks and the merged suite pass. W06 is complete.

## W07 implementation record · 2026-11-20 (branch `ogre-w05-w07`)

The OGRE sun and hemisphere ambient now follow the game's View each frame (`worldlighting::fromView`, `OgreWorld::setLighting`), replacing W04's fixed test light ([W07 record](docs/ogre/W07-sun.md)). The headless test records the day, dusk and night values. The Metal day, dusk and night fixtures were compared with legacy. Ambient ×1 (not ×π) matches legacy's ground brightness at day and night. Dusk is still brighter until shadows (W09) and occlusion (W08) arrive. W07 is complete. Next eligible block: **W08**.

## W08 · Clustered room and street lamps and flashlight

The Metal renderer uses the game's nearest 32 lamps and samples each surface's floor zone to select room or street lighting. The flashlight follows the view through the doorway. Both camera positions passed the pixel checks for lamp isolation, flashlight coverage and switching off. All 3,072 GPU cluster counts were recorded. Compound peaked at 13 lamps per cluster, and the overlap fixture reached 32. The [W08 record](docs/ogre/W08-clustered-lights.md) includes the doorway captures and GPU timings for all eight light, shadow and fog combinations. Next eligible block: **W09**.

## W09 completion record · 2026-11-20

The sun now casts three PSSM shadow splits out to legacy's 1,900 units, with 3×3 PCF and legacy's `sunShadow` strength (`dzGrid1.z`, set by W08's `WorldListener::setView`). Static glass casts none. `--shadow-splits N` selects 0–4 splits, and `--perf` prints the per-frame GPU time ([W09 record](docs/ogre/W09-shadows.md)).
- **Fixtures:** near, far, indoor and foliage were compared with legacy. The shadow darkness matches (0.80 against legacy's 0.84).
- **Acne:** PSSM's acne rings were fixed with three times the per-material constant bias, with no detachment.
- **Split boundaries:** moving across them left no seams.
- **Cost:** the splits cost 1.35, 0.90 and 0.81 ms of GPU time (3.07 ms in all) on layout 0's A07 view. A later series was bimodal, so a controlled measurement belongs to V07.

## W10 completion record (scanned world models) · 2026-11-20

Scanned models are now instanced: one mesh set per model file shared by every placement, through scaled nodes with PBS's accurate non-uniform-scale normals ([W10 record](docs/ogre/W10-instancing.md)).
- **Metal checks:** `--world-check`, `--rebuild-check` and the visual comparison pass. Layout 0 has 383 placements of 16 models and about 50 draws per frame.
- **Walking:** the OGRE side of a re-send fell from 5.4 to 3.3 ms (layout 0) and from 8.2 to 4.6 ms (layout 5).
- **Follow-up:** the built-in repeated-prop family moved to W13a.

## W11 completion record (terrain, buildings, vegetation) · 2026-11-20

The nine layouts' A07 day/clear views were compared with legacy (`tools/ogre_w11_compare.sh`). The structural edge score is in `tools/ogre_edge_alignment.py` ([W11 record](docs/ogre/W11-world-vs-baseline.md)).
- **Buildings and vegetation:** above the shifted control in every layout, by +0.10 to +0.48.
- **Terrain:** margins are smaller because ground texture and shadow edges dominate.
- **Inspection:** all nine pairs were inspected.
- **Collision alignment:** it follows from W03b, W10 and the R12e builder tests.
- **Findings:** they became W13b (white car tyres), W13c (layout 6's lit ceiling) and W13d (a band on layout 0's ground).

W10 and W11 are marked complete. Their open follow-ups are block W13 (W13a–d), to be done before W12's review. Next eligible block: **W13**.

## W13a decision · 2026-11-21

Keep generated props in static material batches. Exact translated duplicates represented 13,174 of 219,442 triangles across five prop families on nine seed-1 layouts. The W10 geometry parity test passed (1,096 checks). See the [census and decision](docs/ogre/W13a-built-in-props.md). W13 remains partial. Next requested block is W12, with W13b–d deferred by the owner.

## W12 independent review · 2026-11-21

The [material and lighting review](docs/ogre/W12-material-lighting-review.md) is complete. The reviewer accepted the implementation with four required fixes. W12a–d track instance coordinates, paint normalization, path encoding and the cluster diagnostic, each with a focused re-review. The Metal target built, all 19 OGRE headless tests passed, and the shadow diagnostic wrote 360 samples. The other lighting diagnostic passed its doorway checks, then crashed during cluster readback. Next eligible repair is W12a. W13b–d remain deferred.

## W13b repair · 2026-11-21

The white tyres came from mixed-material triangles. Each wheel cap fans from a plastic hub centre to the rubber rim. Legacy takes the material from the last (provoking) corner, but `worldgroups::split` used the first. Both `split` and `reference` now key by the last corner, and every corner in a group gets the group's material and texture layer. A new headless test covers this, and the full suite passes. The tyres are dark in the layout 0 capture. See the [W13b record](docs/ogre/W13b-tyres.md).

## W13c repair · 2026-11-21

The stripes on layout 6's ceiling were PBS ambient specular. Fresnel brightens it toward 1 at grazing angles, and legacy has no such term. The world piece now adds diffuse ambient only. Room lights and indoor ambient already matched. Captures show the ceiling dark, as in legacy. See the [W13c record](docs/ogre/W13c-ceiling.md).

## W13d decision · 2026-11-21

The band on layout 0's ground is legacy's broad variation term (a 476-unit value-noise lattice), reproduced exactly. It disappears when that term is set to 1. Legacy shows it at dusk, but clips 80% of this ground to white by day. No renderer change. The exposure difference belongs to F04. See the [W13d record](docs/ogre/W13d-ground.md). With this, W13 is complete. Next eligible block is W12a.

## W12a · 2026-11-21

World grid lookups now receive each instance’s world position and inverse-transpose normal. The Metal fixture `--instance-light-check build/w12a` draws nonuniformly scaled boulders on opposite sides of a room boundary, with alternating ambient bands to exercise the normal offset. Both probes matched baked geometry with zero mean green-channel error. Swapping zones changed their means by 36.73 and 40.15 levels. Restoring the original shader failed the fixture, as did restoring only the local-space normal (4.28 levels of error). The OGRE headless tests passed (20/20), and independent focused re-review accepted W12a. Next eligible block is W12b.

## W12b · 2026-11-21

Floor paint and blood now blend in the same PBS diffuse units as their base surface. Their texture-red modulation uses the display-space sample before tint and gravel, including the legacy de-tiling and variation terms. Run `/usr/bin/python3 tools/ogre_w12b_swatches.py` with Pillow and the Metal build available. Eight swatches (two nonwhite bases, clear/half/full paint and central blood) matched independent precoloured sRGB references within one level per RGB channel. Omitting the paint or blood normalization failed by 69 or 82 levels, respectively; using the old texture-red value also failed. The material board rendered, and Metal world checks passed on all nine layouts. Independent focused re-review accepted the fix. The swatches cover central blood and constant UVs; de-tiling and ragged edges were checked in source. Next eligible block is W12c.

## W12c repair · 2026-11-21

The dirt-path predicates in both renderers now match the paint the game writes, (110, 95, 72, 85). They had tested the colour used before v11.70.0. The one definition is `w3d::kPathPaint` in `src/gfx/FloorPaint.h`, and a headless test checks every path texel and both shader predicates against it. Old-vs-new captures change only along path boundaries in both renderers. The game reviewer accepted it. See the [W12c record](docs/ogre/W12c-path-paint.md).

## W12d repair · 2026-11-21

The lighting diagnostic now takes one shadow plan: `--light-check` renders with 0 splits, and `--light-shadow-check` with the requested splits (default 3). Every label comes from that plan. The cluster logger takes the Forward+ grid inside the scene pass, after `collectLights` and while the pass's shadow node is current. It then reads the grid back after the frame, with a byte-size guard. Both commands exit 0, and all three cluster files hold 3,072 cells: peaks 13 and 32 with shadows off, 13 with shadows on. The game reviewer accepted it with one fix, the byte guard, which has been applied and rerun. See the [W12d record](docs/ogre/W12d-light-diagnostic.md). Next eligible block: E01.

## E01 · Depth-consumer inventory

Traced all source call sites of the three named helpers and the related pixel test, including the actor rasterizer, helicopter ropes, weather and HUD interaction paths. The [inventory](docs/ogre/E01-depth-consumers.md) assigns each a scene-depth or gameplay-visibility replacement. Next block is E02.

## E02 · Shared-depth billboard

`build/fpsgame-ogre --billboard-check build/e02` submitted an upright dynamic quad behind static wall geometry. At 2400 × 1600 its visible green pixel counts (left/right) were 76,800/76,800 unobstructed, 0/0 behind the full wall, and 0/76,800 at the wall edge. The [three Metal captures](docs/ogre/E02-billboard.jpg) show the full, hidden and half-visible sprite. The headless rotation/floor-height check passed (7 checks). Next block is E03.

## E03 · Floor pickups, utilities and doors in shared depth

The Metal build now receives dropped items, thrown utilities and doors as dynamic geometry (`worldsprites::append`/`doors` in `src/game/WorldSprites.h`), so the scene depth hides them instead of CPU clipping. This covers the current floor, the floor seen through a stair opening (with the below-floor material offset) and upper floors seen from the street. The door and pickup prompts on that path are projected with the shared `w3d::project` (`src/gfx/WorldProjection.h`). `build/fpsgame-ogre --floor-sprite-check build/e03` rendered the meshes from above and below a slab. Every probe changed 0 pixels through a solid slab and 49/49 through an opening, in both directions. See the [captures](docs/ogre/E03-floor-sprites.jpg). `make test` passed (446 tests, 0 failures), including the new headless live/stored floor-height test, and `make ogre` links. The Metal check was run by the previous session (Codex) against the committed sources; it was not rerun at handoff. Next block is E04.

## E04 · Depth-tested transient effects · 2026-11-21

OGRE submits player and enemy tracers, spent streaks, impact flashes and rings, debris, blood droplets, blast and smoke puffs, the predicted throw arc and markers, and the aiming sniper’s beam and glint as dynamic scene geometry. The effect material blends vertex opacity, tests opaque scene depth, and leaves depth writes and shadow casting disabled. Smoke uses the same seeded puff positions and inside-cloud veil as the classic renderer.

`build/fpsgame-ogre --effects-check build/e04` captured moving and fading geometry at 2400 × 1600. Covering half the tracer changed its left/right pixel counts from 4,272/4,272 to 0/4,272. A solid wall and the expiry frame each yielded zero changed pixels for both the particle and the tracer. The headless simulation test checks live submission and removal across the effect categories (19 checks). The game, UI and sound suites passed (447, 14 and 3 tests respectively), and the E03 floor-sprite regression retained 0/49 covered/exposed pixels per probe on both floors. The last panel shows the normal game capture with `--layout 0 --seed 1 --frames 8 --blast`. [Metal captures](docs/ogre/E04-effects.jpg).

Next eligible block is E05, ground marks. E06 covers ordering against other transparent surfaces.

## E05 · Ground marks on their owning surfaces · 2026-11-21

All 17 nonempty map paint codes now follow the receiving floor, walkable hill faces and stair treads in Metal. Cracks, tyre scuffs, drain slots and circular manhole covers use world-space detail. The street, adjacent floor and nearby upper buildings sample their own paint. Blood pools and landing droplets can mark walkable hill terrain. The game has no separate boot-print entity.

`build/fpsgame-ogre --ground-mark-check build/e05` rendered all 17 codes on a flat board and a 1:2 incline from two angles. Every code changed at least 33/49 flat probes, 35/49 slope probes and 29/49 side-view probes. All 12 overlap probes isolated the three floor layers and the unpainted prop. The painted slab’s underside matched the bare frame pixel for pixel. A normal layout 0, seed 1 capture shows the generated street cover. The W12b textured paint swatches stayed within one RGB level of the baked references. The game, UI and sound suites passed (448, 14 and 3 tests). The focused E05 test passed 44 checks, including stair treads, guard rails, hill blood and independent upper-floor paint. E03 and E04 Metal regressions passed. [Metal captures](docs/ogre/E05-ground-marks.jpg).

Next eligible block is E06, transparent ordering around glass, water and particles.

## E06 · Transparent ordering around glass, water and particles · 2026-11-21

`build/fpsgame-ogre --transparency-check build/e06` renders a particle and a tracer against glass panes and an opaque water pool. It counts the effect's changed pixels against the same scene without effects. Before the fix, a pane behind another pane changed 0 of 3,840,000 pixels: glass wrote depth, so the nearer pane hid the farther one (and a pane's own far face). Glass now blends without writing depth, as in legacy. Static and dynamic (car window) glass use render-queue sub-group 1, so panes draw after the effects rather than by OGRE's depth sort, which orders the whole glass group against the whole effects group by one AABB distance per item, not per pane or particle. A particle behind a pane must take its tint (green at least 30 below clear); this fails when the effects draw last. With the sub-group set to 0, the case whose effects box encloses the camera (smoke behind the player, as in play) drew the particle untinted (13,255,36) and the check failed; with sub-group 1 it is tinted (26,177,52).

After the fix, the second pane changes 3,072,000 pixels. The particle and tracer stay visible behind one pane (11,487/11,876 and 8,544/8,544 pixels), with a far decoy pane (11,300), in front of a pane (11,406), behind two panes (10,535) through a car-window pane (11,487) and with the effects box around the camera (11,487). A tracer crossing a pane stays whole (8,822/8,822). A particle under the water surface is hidden (0/11,552) and one above it is fully visible (12,519/12,519). The E02–E05 Metal checks repeat their recorded numbers. The game, UI and sound suites passed (448, 14 and 3 tests). The game-reviewer found the sub-group correct with no shadow or compositor side effects; its fixes were applied: the tint assertion and the case with the effects box around the camera, a bounds check on the probe, tighter thresholds, and corrected comments about how OGRE sorts items.

Open: a particle in front of a pane is tinted like one behind it (centre 27,177,55 against 13,255,36 clear). Legacy tints only sprites behind glass. Split into **E06a**. Water is an opaque material in both renderers; its reflections belong to F03. [Metal captures](docs/ogre/E06-transparency.jpg): clear, behind a pane, in front of a pane, behind two panes, a tracer through a pane, and the water pool.

Next eligible block is E06a, then E07.

## E06a · Effects tinted only by glass in front of them · 2026-11-21

`Game::appendWorldEffects` asks `glassOnRayFrom` (the eye computed once a frame, the car and window walls listed once) whether each effect's point lies beyond an intact pane or car window. A tracer is judged by its head, a smoke cloud puff by puff. `worldeffects::Draw::setBehindGlass` stores the answer in the effect vertices' `glow`. The OGRE grouping sends those to `world/effects-behind-glass` (sub-group 0, before the panes) and the rest to `world/effects` (sub-group 2, after them); `gpuVert` zeroes the flag so it is not emission. The new headless test `ogre_effects_beyond_glass_are_flagged_to_draw_before_the_panes` covers car glass, glass shot out, an intact and a broken window pane, a low particle under the car windows, and the group names. The game, UI and sound suites passed (451, 14 and 3 tests). The game-reviewer found no correctness bug; its fixes were applied (the eye-taking glass test, the wide-effects fixture case made to enclose the camera again, a mixed front/behind case, more test cases), and its accepted approximations are in the plan.

Metal: `--transparency-check build/e06` passed. The front-of-pane particle centre is 13,255,36, equal to the clear capture (it was 27,177,55 in E06). Particles behind one pane stay tinted (26,177,52), including the case whose effects box encloses the camera. In the mixed frame the behind-glass particle's green is 177 and the front one's 254. The E02–E05 checks repeat their numbers. [Captures](docs/ogre/E06a-transparency.jpg): clear, in front of a pane, behind a pane, mixed.

## E07 · No continuous scene readback · 2026-11-21

[Inspection record](docs/ogre/E07-readback.md). The OGRE frame (poll, `GameUi::update`, `syncWorld`, `renderOneFrame`, `drawHUD(canvas, true)`) never calls the legacy `render`/`renderScene`, which hold every CPU depth consumer and the legacy GPU wait and readback. The only GPU-to-CPU reads left are the screenshot download, the `--world-check` checksums and the lighting diagnostic. The headless test `ogre_frame_sources_read_nothing_back` keeps read-back APIs out of the other OGRE sources and out of the game loop. `MetalScreenshots::downloads()` counts downloads; `runCapture` prints `Frame downloads: N in F frames` and fails unless N is 1 (2 with the failed-export fixture). Runtime trace: `--screenshot build/e07/layout0.png --layout 0 --seed 1 --frames 120 --blast` printed `Frame downloads: 1 in 120 frames`, and `--hud-recovery` printed `2 in 120 frames` (its deliberate failed export plus the capture).

## E08 · E01 consumer audit · 2026-11-21

[Audit](docs/ogre/E08-audit.md) by the game-reviewer subagent. Every legacy depth consumer is replaced (E03/E04/E06a, the shared-depth HUD hints), deferred to a named block (F02 weather, C02–C04/C08/C09 actors and helicopter) or legacy-only (E07). Gaps: the enemy awareness marker has no OGRE path (new **C09a**); the shared-depth HUD had no guard (new headless test `ogre_hud_does_not_use_the_legacy_depth_buffers`); E01's text gained the missed reads; the Metal view has no lean roll (new **E08a**; the prompts agree with the unrolled view). No capture needed.

Next eligible block is E08a.


## E08a — camera and interaction anchors

The Metal camera and the HUD projection now use the same signed roll and corner-covering zoom as the legacy Canvas. The floor-sprite fixture rendered both lean directions. All six projected probes, including the door, changed 49/49 pixels through the opening and 0/49 through the solid slab. [Leaning door capture](docs/ogre/E08a-lean.png). Next eligible block is C01.

## C01 — soldier bind and pose spaces

[Bone mapping and reference calculation](docs/ogre/C01-soldier.md). The headless test read shipped vertex 4976 and matched its two-joint full-crouch position within 0.000001 on each axis (16 checks passed). Next eligible block is C02.

## C02 — one GPU-skinned soldier

The Metal backend uploads the shipped 6,430-triangle body and its four joint indices and weights once. OGRE PBS skins it with fifteen manually driven bones. Run `build/fpsgame-ogre --soldier-check build/c02` to render the [bind pose](docs/ogre/C02-bind.png) and [running pose](docs/ogre/C02-running.png). The fixture compares every foreground pixel against separately CPU-skinned triangles, with actor rotation, translation and scale. Bind matched 158,044/158,044 pixels and running matched 154,375/154,375. The asset validator counted 9,417 blended vertices. Next eligible block is C03, which connects gameplay poses, appearance and gear.

## C05 · First-person render queue and camera · 2026-11-22

Worked in the worktree `~/Downloads/ogre-c03-c05` (branch `ogre-c03-c05`) while Codex did E08a, C01 and C02 on `ogre-migration`. [Rules](src/platform/ogre/FirstPerson.h): viewmodel items are in render queue 200. The workspace (`main.mm`) is now one node with two scene passes. The world pass draws queues [0, 200) with the sun's shadows. The first-person pass draws [200, 201) through its own camera `viewmodel`, after clearing depth and keeping colour. That camera sits at the world camera's eye and axes, with legacy's fixed 75° viewmodel lens. The held items hang from a node with the same axes, so the lean roll cancels out on screen and the roll zoom is not applied: legacy draws them upright and unscaled, after taking the lean transform back off. `OgreWorld::setViewmodel(mesh, lens)` uploads m3 view-space meshes (x right, y up, z ahead) through the world's grouping, without shadows; unchanged groups keep their meshes. `setViewmodelPose(xf)` moves them every frame through a child node (legacy `viewmodelPose`), so a gun is uploaded once per build.

`build/fpsgame-ogre --viewmodel-check build/c05` used a green stand-in box, low and to the right, 1 to 5 units ahead. Its outline (1263,831 – 1981,1268 at 2400 × 1600) is within 1.5 px of the lens projection (pixel-centre rasterization). It stays at 228,922 pixels with a wall 3 units ahead cutting through it, with the world focal doubled, and with an E06a front effect behind it on screen. Leaning (roll 0.12, zoom 1.1) and the same box posed by the node instead of in the mesh give 228,797 pixels with the same outline (gun centre pixel difference 0; the wall and effect change 3.6 M and 2.5 M pixels around it). The game-reviewer's review found the roll zoom wrongly applied to the gun (fixed above, with the leaning case and the pose API added). Negative runs, done by hand: loading the world depth instead of clearing it left 0 gun pixels in the wall case; putting the items in the world's queue 10 failed the outline, wall and zoom cases. A layout 0 game capture is byte-identical to the E07 one, so the world pass is unchanged. The E02–E06 Metal checks pass with their recorded numbers. The new headless test `ogre_first_person_lens_matches_the_legacy_viewmodel_projection` compares the lens with `m3::project`, the view-space mapping and the roll zoom. [Captures](docs/ogre/C05-first-person.jpg): clear, wall through the gun, world zoomed, effect behind the gun.

For C06 (from the review): the world PBS pieces vary albedo and read zones by world position, which for the held items is the eye, so the gun's shading would drift as the player walks; legacy lights the gun with its own light (`viewmodelSetup`: brightness from the zone), not the sun and lamps, and the first-person pass has no sun shadow. Give the viewmodel its own datablocks or turn those lookups off for it. The muzzle flash (legacy: 2D, behind the gun when aiming) and the laser start (a viewmodel-lens point drawn in the world pass) need a helper that maps a view-space point to the world point on the same pixel. The first-person pass also builds its own Forward+ cluster grid every frame, and its shader variants (no shadow maps) compile on first use.

Next: C03 and C04 (below).

## C03 · Soldiers posed and coloured in the game · 2026-11-22

`Game::appendSoldiers` now collects the GPU world's soldiers for both renderers. Legacy keeps its 850-unit reach and CPU sprites beyond it; a legacy capture is byte-identical before and after. A sink that `wantsSoldiers` (OGRE) gets every living enemy within `VIEW_DIST` and the third-person player as skin actors, with their rifles in the dynamic mesh. `OgreWorld::setSoldiers` keeps one body mesh per appearance (the six region colours baked into the vertex colours, as legacy's `uSkinColor` picks them by `mat / 128`) and a pool of items with manually set bones, hidden when unused. The vertices carry the world's uv0 and uv1 (material `mat % 64`, no glow, world material, no de-tiling), so zones, room light, lamps by side and the flashlight light the body as they light the world.

`build/fpsgame-ogre --soldier-pose-check build/c03` rendered three soldiers per frame against the same palettes skinned on the CPU: crouched, aiming up and leaning unarmed (292,844/292,844 pixels), then walking, running and idle (297,462/297,463). Two appearances (every region red but the green skin, and all blue) showed 89,663 red, 289 green and 90,010 blue pixels. Game captures (layout 0, seed 1, `--frame-enemy`) show the enemy with his rifle by day and, at night, as dark as the street around him. The game, UI and sound suites passed with the new test `ogre_sink_gets_each_nearby_soldier_with_its_look_and_rifle`. The game-reviewer's two findings were fixed: the missing uv1 (soldiers lit like outdoors indoors and at night) and the 850-unit reach (farther enemies invisible on Metal). The game has no surrender pose. [Captures](docs/ogre/C03-soldiers.jpg).

## C04 · Bodies laid along their ragdolls · 2026-11-22

`soldiergpu::ragdoll` builds a palette from the ragdoll's points. Each bone is rigid: OGRE bones take a rotation, a position and a scale along their own axes, so a stretch along a segment cannot reach the GPU. The torso is centred on its pelvis-to-neck segment with its right across the shoulders. Each limb starts where its parent bone puts its joint, so the skin does not tear at shoulders, hips, elbows and knees, and points at its ragdoll segment's far end; bind and ragdoll length differences end up at the hands, feet and head. Limbs turn from the torso's frame, so they keep its twist. The skin's +x side is the ragdoll's right. The game sends dead enemies whose ragdoll is active to the OGRE sink only, placed on the floor under them (`standZ`, so the bind-space bounds stay around a body on a hill), with the dropped rifle (`buildRagdollRifle`, split out of `buildSoldierRagdollModel`) in the dynamic mesh. The physics is only read: `ragdoll` takes the points as `const`.

The headless test `ogre_ragdoll_palette_keeps_the_skin_on_the_physics_joints` steps a pushed ragdoll for 240 frames on a flat floor. At 12 moments the torso is centred on its segment with its right across the shoulders, and every limb starts exactly at its parent's joint and points at its ragdoll point. `ogre_sink_gets_each_nearby_soldier_with_its_look_and_rifle` kills an enemy and checks that the OGRE sink keeps him as a body with his rifle, while legacy's list drops him. `build/fpsgame-ogre --ragdoll-check build/c04` rendered the falling body at steps 0, 20 and 240. GPU and CPU skinning of the same palette matched (103,818/103,818; 105,071/105,071; 94,204/94,204 pixels). The anchored joints (pelvis, chest, neck, shoulders, hips) lay within 6 px of the drawn body every time. The joints the limbs only point at are reported: at most 35 px off (the right elbow at rest, 2400 × 1600), because the ragdoll's proportions differ from the skin's (its forearm reaches 0.45 m to the hand on the rifle, the skin's 0.23 m; its shoulders are 5 cm wider); the check fails beyond 60 px. A `--kill` game capture shows the body lying in its blood with its rifle beside it. A legacy `--kill` capture is byte-identical before and after. Two earlier attempts are recorded: bones stretched along their segments failed this check (85,553/121,974 pixels: OGRE cannot stretch a bone), and bones centred on their segments passed it but left the upper arm about 5 cm off the shoulder. [Captures](docs/ogre/C04-ragdoll.jpg).

The game-reviewer found no handedness, side or physics error. Its fixes were applied: the dropped rifle, the floor height for the bounds, limbs chained to their parents (the centred bones left the upper arm about 5 cm off the shoulder), and a game-level body test. Gaps recorded under C09: the fade-out before a body is cleared, soldiers and bodies on other floors, civilians and rappelling soldiers.

## C06 — one held gun through OGRE · 2026-11-22

`src/gfx/HeldGunMesh.h` (plain C++) turns the legacy gun model (`gunmodel::build`) into a triangle list and places the viewmodel's view space (x right, y up, z forward, metres, left-handed) in game and OGRE space. The mesh is stored with z mirrored and the pose conjugated by the same mirror, so the OGRE node gets a proper rotation and no negative scale. `OgreWorld::setHeldGun` (`src/platform/ogre/OgreGun.mm`) uploads each distinct build (content hash) once into an immutable buffer, keeps the last 8 builds, and only moves the node otherwise. The gun casts no shadow.

`build/fpsgame-ogre --gun-check build/c06` renders the M4 at the hip and aimed. It compares each capture with the same triangles placed on the CPU (static geometry) and with the legacy viewmodel rasteriser at 1200 × 800. Hip: 239,687/239,687 GPU/CPU pixels, legacy overlap 59,654/60,031. ADS: 368,450/368,450, legacy 91,842/92,260. Showing an unchanged build again uploads nothing. The headless test `ogre_held_gun_node_matches_the_viewmodel_projection` checks the node transform against the CPU path (under 1e-5 m), the OGRE camera projection against `viewmodelCamera` (under 1e-6 px), the aimed sight on the crosshair (within 1.5 px) and the hip muzzle low and right. [Hip](docs/ogre/C06-hip.jpg), [ADS](docs/ogre/C06-ads.jpg).

Limits: fixture only. The game frame still draws the gun through the HUD's CPU raster. Wiring it in needs C05's render queue and viewmodel camera (another session is on `ogre-c03-c05`), so it is **C06a**. Lighting is OGRE PBS, not the legacy per-pixel shading; only silhouettes and placement are compared.

## C07a — carbine states · 2026-11-22

The same fixture adds M4 cases built the way `viewmodelParams`/`viewmodelPose` build them: magazine out mid-reload, charging handle racked, ammo check, inspection left and right, recoil at its cap with the trigger held, red dot + suppressor + vertical grip + green laser from the hip, and holo + 3x magnifier + angled grip + flashlight + extended magazine + compensator, aimed. Moving parts are rebuilt into the mesh, so the check fails if a parts-changing state reuses the hip build. Inspection is a pose change only and uploads nothing. Every case matched GPU/CPU (worst 925,352/925,354) and the legacy raster (worst 99.4%, inspect-left 235,377/236,629). 7 uploads for 10 cases. [Captures](docs/ogre/C07a-carbine.jpg), in order: mag out, rack, ammo check, inspect left and right, recoil, the two kits. The other eight families are C07b–C07i.

## C08a — tumbling thrown grenades · 2026-11-22

`worldsprites::utility` turns the thrown utility's body about its middle, round the level axis across its flight, at the legacy sprite's rate (`tumble`: (x + y) · 0.04 + 9 rad/s in the air). On the ground it rests upright, where the legacy sprite kept a fixed tilt. The fuse light stays a camera-facing card on the turned top. The world-sprite path only reaches the OGRE sink (`wantsWorldSprites`). `build/fpsgame-ogre --grenade-check build/c08`: 24,452 and 23,875 pixels at two moments 0.1 s apart, 5,031 pixels changed between them, centroid (1195.0, 789.8) against projected centre (1200, 782.9), 0 pixels through a wall in front. The headless test `ogre_thrown_grenade_tumbles_in_the_air_and_rests_upright` checks the rate, rotation about the middle (distances and normal lengths kept), forward axis, a later moment differing, and a landed grenade upright and still. [Captures](docs/ogre/C08a-grenade.png): two moments, behind the wall. Melee and helicopter are C08b and C08c.

## C06–C08 review and C07b–C07i preparation · 2026-11-22

The game-reviewer found no crash, lifetime bug or legacy-renderer effect, and confirmed the mirror math. Its findings:
1. The OGRE gun is opaque throughout: sight glass panes, emissive reticles, `layer`, skins and gloss are not carried. This becomes the new block **C06b**, which must land before C06a.
2. A grenade resting on a prop top (h above 0.06) kept tumbling. Repaired: `Grenade::spin` advances in `stepGrenadeBody` (`worldsprites::spinStep`) and eases upright at rest, using the trajectory preview's rest test.
3. The orientation snapped on bounces. Repaired: the axis is fixed at the throw (`spinHeading`).
4. Moving parts would cause an upload every frame in the game. This becomes the new block **C06c**.
5. The cache eviction path never ran. `--gun-check` now runs about 90 builds through the 8-entry cache and re-shows an evicted build. This has not been run on Metal yet.
6. The bounding radius was too small. Repaired to the farthest corner from the origin, as in `makeMesh`.
7. The projection test had no point count. Repaired.

C07b–C07i: the family cases now live in `src/gfx/HeldGunCases.h` and are shared by `--gun-check` and the headless suite. Each family gets hip, ADS, its reload (magazine out and rack, or shell by shell with a pump rack for the shotgun and revolver), ammo check (where the magazine can be pulled), inspection left and right, recoil with the family's moving part at its travel (slide, hammer and cylinder, pump), bolt back for the sniper, and two attachment kits. The new headless test `ogre_held_gun_family_states_move_their_parts` passed for all nine families: every parts-moving state differs from the hip build, and every aimed sight is within 1.5 px of the crosshair. Case names are now `<family>-<state>` (C06's `hip` is `carbine-hip`).

Captures are paused by the owner. `build/fpsgame-ogre --gun-check build/c07` (all families plus the eviction check) and `--grenade-check build/c08` still need a Metal run. C07b–C07i and C08a stay unchecked until then. The C08a numbers above came from the code before the repair: the tumble angles at the two moments differ now (9·t instead of (x + y)·0.04 + 9·t).

## C07b–C07i, C08a recheck, C08b, C08c · 2026-11-22

Captures were allowed again.

**Back faces.** The first all-family run failed the shotgun aimed case: legacy overlap was 103,854/127,218. The legacy rasteriser skips back faces (`Raster3D.cpp`). OGRE's world datablocks cull nothing, so with the eye inside the stock it drew the stock's inner faces across the bottom of the screen. Now `heldgun::build` winds each triangle counter-clockwise about its outward face normal (two-sided parts are emitted twice), the `world/gun` datablock culls clockwise, and the fixture's CPU reference keeps only front faces (`heldgun::facesEye`). The fixture also saves the legacy raster as `<case>-legacy.png`, and its near plane is the legacy viewmodel's 0.04 m.

**C07 (all families).** `build/fpsgame-ogre --gun-check build/c07`: all 89 states of the nine families passed. GPU and CPU differ by at most 4 pixels per state, and the worst legacy overlap is 99.33% (revolver kit A). The shotgun aimed case is now 103,811/104,212. After about 90 builds through the 8-entry cache, the evicted carbine hip build came back as upload 64 with 239,685 pixels. [Families](docs/ogre/C07b-i-families.jpg): one row each for AK, SMG, shotgun, sniper, LMG, pistol, revolver and machine pistol; columns are reload, recoil (bolt back for the sniper), inspect left, kit B aimed. [C06 hip](docs/ogre/C06-hip.jpg) and [ADS](docs/ogre/C06-ads.jpg) were refreshed from this run.

**C08a recheck.** After the spin-state repair, `--grenade-check build/c08` gave 23,287 and 25,071 pixels, 5,722 changed between the moments, centroid (1207.5, 777.7) against the projected (1200, 782.9), and 0 through the wall. [Captures](docs/ogre/C08a-grenade.png).

**C08b melee.** `gunmodel::meleePose` (`src/gfx/MeleePose.h`) is the swing's keyframes, moved out of `Game::drawMelee` unchanged, which now calls it. The melee weapon goes through the same viewmodel path as the gun. `--melee-check build/c08b` covers the knife, machete, crowbar and tomahawk at ready, windup, cut and follow-through (t = 0, 0.32, 0.6, 0.8). Every phase matched GPU/CPU and the legacy raster (99.3% or better). Between phases, 320,128 to 638,859 pixels changed. Each weapon is uploaded once; its swing moves only the node. The test `melee_swing_pose_keeps_its_keyframes` covers the pose. [Captures](docs/ogre/C08b-melee.jpg): rows are the weapons, columns the phases. World depth for viewmodel items is C05/C06a.

**C08c helicopter.** `src/game/HeliMesh.h` puts the hull (or wreck), the main and tail rotors at this frame's angles, and the two fast ropes (12 swaying pieces of crossed strips each, as `drawRopes`) into game space. `Game::heliMeshState` (`GameHeli.cpp`) gives position, heading, rotor angles, and the falling or wreck roll and under-way pitch. `drawHeli` now reads its roll and pitch from it. `Game::syncDynamicMesh` adds the helicopter and its ropes to the OGRE sink's dynamic mesh on the ground level, without the legacy outdoor-only rule, because scene depth hides it under a roof. The test `ogre_helicopter_mesh_matches_the_legacy_placement` matches every hull vertex to drawHeli's own transform within 0.01 units at three view angles, checks that a rotor turn moves only rotor vertices, and checks that the ropes run from the door points (`heliLocal`) to the ground. `--heli-check build/c08c`: 52,975 pixels, 13,963 changed between two rotor angles, legacy overlap 12,791/13,263 (96.4%; legacy culls back faces and the world material does not), 1,545 rope pixels with 150 at the projected ground line, and 0 through a wall. [Captures](docs/ogre/C08c-heli.jpg): two rotor angles, hovering with ropes, behind the wall.

**Open.** The soldiers on the ropes are **C08d**; they need C03's actor poses. C06b, C06c and C06a follow C05.

**Second review and merge · 2026-11-22.** The game-reviewer re-checked culling, the family states, the melee pose and the helicopter: no P0 or P1 findings.
- **Cull direction:** silhouette counts cannot show which way culling goes. The new headless test `ogre_held_gun_winding_matches_the_legacy_back_face_test` (shotgun, aimed) checks the winding against every polygon's normal, the two-sided pairs, and `facesEye` against the legacy per-polygon test. `--gun-check` now also draws a one-sided quad: facing the eye it drew 152,100 pixels, turned away 0.
- **Helicopter shadow:** the heli now casts sun shadows in OGRE; legacy has none. Recorded as **C08e** for a decision.
- **Include order:** `game/HeliMesh.h` moved into sorted order in `Game.h`.
- **Accepted for now:** the fixture's hip states skip `aimBarrelAtCrosshair`, and its ADS pose uses the hip build. Both are a few degrees from the in-game pose, but GPU and legacy are compared on the same transform.
- **Older bug, not from this change:** `player.shellReload` is never cleared after a shell reload, so a later ammo check enters the shell branch. Nothing visible today.

Merged `ogre-migration` (C03–C05) into `ogre-c06-c08`. Conflicts in `OgreWorld.h`/`.mm` (pooled soldiers and the held gun kept side by side), the `main.mm` dispatch lists, the plan and this file. C06a now targets C05's `setViewmodel`/`setViewmodelPose` pass. On the merged build these all passed on Metal: `--gun-check`, `--melee-check`, `--grenade-check`, `--heli-check`, `--viewmodel-check`, `--soldier-check`, `--soldier-pose-check` and `--ragdoll-check`.

## C09a–e and C10 · 2026-11-22

Branch `ogre-c09-c10`, from `ogre-migration` a5833bd. A parallel session worked on C06a–c and C08d–e on `ogre-c06-c08-finish`; that session merges both branches into `ogre-migration`.

**C09 coverage.** The OGRE frame never calls `renderScene`, so it misses everything `drawEnemies`/`drawOneEnemy` draws. [C09 record](docs/ogre/C09-actor-coverage.md) maps each legacy path to its OGRE replacement or a documented reason.
- The game has no civilians.
- Every death starts the ragdoll, so no dead soldier lacks one.
- Blob shadows, brightness, fog and the glass tint come from OGRE's own lighting, shadows, fog and glass.

New in this branch:
- **C09a awareness marks.** `Game::worldActorMarks` (`GameWorld3D.cpp`, headless) places each living soldier's mark through `w3d::project`. Only soldiers on this floor that `partlyVisible` leaves partly in sight get one. `drawWorldActorMarks` draws them in `drawHUD`'s shared-depth branch.
- **C09e sniper glint.** The glint and laser use the same marks, through `drawSniperGlint`, which is now shared with legacy.
- **C09c hit flash.** The skin turns white in `appendSoldiers`.
- **C09b body fade.** `SkinActor::alpha` drives a fading copy of `world/soldier` for each slot (PBS `Fade`); the body casts no shadow while it fades.
- **C09d other floors.** `appendSoldiers` is now one `put(enemy, drop, own)` lambda. Its extra loops apply only on the OGRE sink (`bodies`): the street below an upper floor (through whole panes too), the stairwell floor, upper floors seen from the street, and walkers on a flight.

**C10 review.** The `game-reviewer` subagent ran on c2215aa. Results, repairs and deferrals are in the [C10 record](docs/ogre/C10-actor-review.md).
- Bone spaces and C09 correctness were clean.
- Repairs:
  - Other-floor soldiers are drawn only within `kOtherFloorReach` (1500).
  - Marks are clipped to the scope ocular (`kScopeOcularRadius`, 170 px).
  - `~OgreWorld` destroys the fade clones.
  - Fade alpha is quantised to 1/64.
- The viewmodel rebuild finding does not apply after C06c (`setHeldItem` reuses dynamic buffers). Marks behind an unscoped gun are left to the C06 session (`Game::heldItemCovers`, after the merge).

**Verification.**
- `make test`: 465 tests passed, 0 failures (plus 14 UI and 3 sound tests).
- Each new test was checked to fail with its feature switched off: other floors, flash, fade, reach cap and scope clip.
- Metal, 2400 x 1600:
  - The alert "!" shows over a soldier in a game screenshot ([crop](docs/ogre/C09a-marker.jpg)).
  - `--ragdoll-check` fade stage: mean colour distance 318 solid, 166 at alpha 0.5, 34 at alpha 0.1, and 318 again afterwards ([alpha 0.5](docs/ogre/C09b-fade.jpg)).
  - `--soldier-check`, `--soldier-pose-check` and `--viewmodel-check` were rerun after the repairs.

**Open.**
- **C09f:** a Metal fixture for soldiers on other floors. `--floor`, `--stairs` and `--outside` frame none.
- **C10a:** cache the soldier's rifle instead of rebuilding it every frame.
- **C10b:** pre-warm the hit-flash meshes at level load.
- **C08d** (rope soldiers) belongs to the other session.
- C09 stays unchecked until C09f and C08d are done.

## C06b, C06c, C06a, C08d, C08e · 2026-11-22

**What the game showed before.** On the OGRE path, `drawHUD(canvas, true)` never called `drawHeldItems`. The Metal game showed no gun, blade, medkit, throw hand, compass or GPS.

**C06b and C06c: how the gun is drawn.** The world's PBS pieces shade by world position (albedo noise, zones), which is wrong for a held item. Legacy instead lights the gun with its own light fixed in view space. So `heldgun::shade` evaluates legacy's per-pixel viewmodel shading (`Raster3D.cpp`) at each corner, every frame: key light, ambient, a little sky from above, a Blinn highlight and rim from gloss, the two-sided flip, and emissive parts kept as they are.
- `heldgun::build` sends translucent polygons (sight glass) to a separate list, keeping their alpha.
- It cuts camouflaged polygons into triangles of about 6 mm so that `camoBand` rides the corner colours.
- `OgreWorld::setHeldItem` (`OgreGun.mm`) writes the colours as linear floats (the frame is sRGB) into two reused `BT_DYNAMIC_DEFAULT` buffers, one per unlit datablock: `viewmodel/held` culls back faces; `viewmodel/held-glass` alpha-blends without depth writes, after the gun.
- The game rebuilds the mesh only when `heldGun()` rebuilds its model (`heldMeshValid_`). The melee mesh is cached by weapon and sleeve colour.

`--gun-check` now runs 97 cases, including the built-in red dot and holo aimed (the shipped attachment files have no translucent panes) and camouflage on the suppressor and grip. Every case compares the colour of each inside pixel with the legacy raster composited over the empty frame:
- Mean difference 1.5–3.7 RGB levels (tolerance 10).
- Glass panes 2.6–3.5 levels.
- Outlines as before.
- 3 buffer allocations over the first pass through 94 builds, and none in a second pass.

The new test `ogre_held_gun_carries_glass_reticles_and_camouflage` checks the glass list, emissive reticles, and woodland camo colours in the corners. [Glass and camo, OGRE beside legacy](docs/ogre/C06b-glass-camo.jpg).

**Limits.** Legacy's per-pixel surface grain (brushed metal, polymer stipple, wood grain) is not carried. Highlights are interpolated across a face. Glass blends in linear light where legacy blends in sRGB.

**C06a: the gun in the game.** `Game::heldItem` gives the gun, or the melee weapon when it is out, with its pose, `viewmodelCamera()` lens and zone brightness. `syncWorld` (`main.mm`) passes it to `setHeldItem` while `GameUi::showsGameView()`. The node hangs under C05's first-person node, in queue 200, through C05's camera. `drawHUD` on the OGRE path now calls `drawHeldItems` with `heldOnGpu_`:
- `drawViewmodel` and `drawMelee` skip their CPU raster.
- The laser keeps a depth-only raster while its beam shows.
- From the hip, the muzzle flash stays on the canvas over the gun. Aimed, it becomes two emissive discs at the muzzle, behind the gun, as legacy paints it before the gun.
- The OGRE build now links `GameAmmoCheck.cpp` and `GameNavigationRender.cpp`.

The test `ogre_held_item_follows_what_is_in_hand` checks the pose, the lens, the mesh kept between frames, a flash centred on the muzzle only when aimed, the blade, and nothing in third person. Game captures (layout 0, seed 1, 90 frames, hip and `--aim`) show the gun where legacy puts it: [OGRE beside legacy](docs/ogre/C06a-game.jpg). The sky and lens differences are F-phase work.

**C08d: rope soldiers.** `Game::appendRopers` adds the soldiers on the fast ropes to the OGRE dynamic mesh as legacy's CPU soldier model, because the hands-up rope pose exists only there. It is called only on the OGRE sink path, since the legacy renderers draw them in `drawRopes`; both share `roperLook()`. The test `ogre_rope_soldiers_hang_where_the_ropes_put_them` checks feet at the rope height, centred on the rope, hands above the head, and nobody when no one is on a rope. `--heli-check`: 1,529 roper pixels, 0 outside his projected box. [Capture](docs/ogre/C08d-roper.jpg).

**C08e: helicopter shadow.** The owner chose to keep the shadow. The helicopter and ropes now go through `WorldMeshSink::setVehicles` into groups of their own (`OgreWorld::setVehicles`, sharing `writeGroups` with `setDynamic`), so they no longer stretch the shared dynamic groups' bounds. They still cast sun shadows. Not captured: the shadow itself (the fixture has the sun off).

**Checks on this build.** These all pass on Metal: `--gun-check`, `--melee-check`, `--grenade-check`, `--heli-check`, `--viewmodel-check`, `--soldier-check`, `--soldier-pose-check`, `--ragdoll-check`, `--transparency-check` and `--effects-check`.

**Review of C06b, C06c, C06a, C08d and C08e.** The game-reviewer found no crash, no legacy change and no double drawing. Repairs:
- **Hash key:** `heldgun::Vert` hashed padding bytes into `key`; they are now zeroed (with a `static_assert` that the vertex is 36 bytes). The game builds without a key (`build(model, false)`).
- **Smoke veil:** the canvas drew it over the GPU gun; legacy draws it first. Now the first-person pass draws it under the held item (`OgreWorld::setVeil`, sub-group 0; `Game::smokeVeilAlpha` is shared with `drawSmokeVeil`). In `--gun-check`, with a veil at alpha 200, the gun's 239,683 pixels were unchanged and all 3,600,317 background pixels were veiled.
- **Camouflage cost:** measured, then cut. A 6 mm step gave an all-slots camo kit 867,000 corners (12 ms of shading, 13 ms of build). The step is now 12 mm and one step count covers a whole polygon, so its own triangles meet without T-junctions; shading runs in parallel above 16,000 corners. The new all-camo case is 289,833 corners, 1.1 ms of shading, 4.3 ms per rebuild, colour error 3.0 levels. A plain gun is 65,748 corners and 0.6 ms.
- **Aimed muzzle flash:** it gains legacy's five turning rays, and the sight glass now draws over it.
- **Glass threshold:** alpha below 250, as `Raster3D`.
- **Wasted work:** `drawMelee` returns before building the model on the OGRE path.
- **Counters:** vehicle buffer allocations are counted apart from the dynamic ones (`vehicleAllocations()`).
- **Test:** `ogre_held_item_follows_what_is_in_hand` now checks that a reload rebuilds the held mesh.
- **Roper facing:** checked against the code. `soldiergpu::append` maps the model's z to (cos f, sin f), the same direction as `drawSoldier3D`'s `rotY(f - angle)`.

**Still open (not blocking):**
- Neighbouring camouflaged polygons can still meet at T-junctions.
- An all-camo kit uploads about 8 MB a frame. Evaluating `camoBand` in a pixel shader would remove the tessellation and the T-junctions, and restore hard blotch edges.
- The ammo check's rig (`drawGearCheck`) is drawn over the lowered gun; legacy drew the gun over it.
- With the laser beam showing, the depth-only laser raster still costs as much as the legacy raster.
- Legacy's per-pixel surface grain is not carried.

**Marks behind the gun (C10 hand-off to C06).** The OGRE HUD draws over the first-person pass. Legacy draws awareness marks and the sniper glint before the gun, which hides them. `Game::heldItemCovers(x, y)` builds a coverage mask of the gun or blade with the legacy rasteriser, at most once a frame and only when a mark needs it. `drawWorldActorMarks` skips marks and glints it covers. Tested in `ogre_held_item_follows_what_is_in_hand`. C10's other C06 finding (`setViewmodel` re-splitting the mesh every call) does not apply: the game draws held items through `setHeldItem`'s reused buffers.

## C10a

Soldier rifle models are no longer rebuilt per frame. `buildRifleCached` in `src/game/SoldierModel.cpp` memoises the built rifle per exactly what `buildRifle` reads (muzzle flash, detail, weapon kind); it is `thread_local`, bounded (cleared past 32 entries; 18 keys possible) and used by `buildSoldierWeapon`, the body model and the ragdoll rifle. Not cached per whole pose: `idle` (time) and `walk` change every frame, so a pose key would never hit, and quantising them would change the output. The per-pose transform still runs per call, so output is bit-identical.

Evidence:
- New test `soldier_weapon_cache_is_identical_to_a_fresh_build_and_does_not_rebuild`: 3 weapons x 2 muzzle x 6 poses equal (field by field) `buildSoldierWeaponUncached`; the build counter rises by exactly 6 for 6 keys and by at most 1 over 100 more calls.
- Measured in that test (4000 weapon builds, 20 soldiers x 200 frames, detail 1, rifle): uncached 26 to 43 ms, cached 16 to 17 ms. The remainder is the two pose transforms and the poly copies.
- `make test`: 469 tests, 4591997 checks, 0 failures; 14 tests, 216 checks, 0 failures; 3 tests, 559 checks, 0 failures. `make -j10 ogre` links.

## C10b

Soldier body meshes are prewarmed at level load. `w3d::WorldMeshSink::prewarmSoldiers(looks)` (default no-op) takes SkinActor colour arrays. `Game::syncDynamicMesh` calls it once per level (per `curLevel` and per sink) before the first `setSoldiers`, with `Game::soldierLooks()`: the look of every enemy on every floor, plus every type and variant when reinforcements are on, each also with `skin = pal::White` (the C09c hit flash). `soldiergpu::colors(look)` is the shared look-to-colours conversion. `OgreWorld::prewarmSoldiers` builds each body through `soldierMesh`; `soldierMeshBuilds()` counts builds. The fade clone is a datablock copy, not a mesh, so it is unchanged.

Evidence: `build/fpsgame-ogre --soldier-prewarm-check build/x` (in `LightingCheck.mm`) loads a game, syncs once (18 body meshes built, 3 types x 3 variants x plain/flash), then sends 18 plain and flashing actors for 3 rendered frames, including a fade: 0 further builds, exit 0. Headless: `soldier_looks_are_prewarmed_once_per_level_with_their_flash_variants` and `soldier_prewarm_covers_every_reinforcement_type_and_variant`. `--soldier-check`, `--soldier-pose-check` and `--ragdoll-check` still exit 0. `main.mm` got only the flag dispatch for the new check.

## C09f · Soldiers on other floors, on Metal · 2026-11-22

`build/fpsgame-ogre --other-floor-soldier-check build/c09f` builds a real Game (layout 1, seed 1, an upper floor over the ground floor) with check-only helpers (`Game::floorsForCheck`, `climbForCheck`, `placeForCheck`, `putSoldierForCheck`, `clearSoldiersForCheck`, in `GameLevels.cpp`; not used in play). Each stage compares a frame with one soldier against the same frame without him: changed pixels near his projected body ("near him") and away from it ("elsewhere").

| Stage | Near him | Elsewhere | Notes |
|---|---|---|---|
| Street soldier through an upper-floor window | 3,739 | 0 | Top of the change at his projected head (y 684) |
| Same soldier moved under this floor's slab | 0 | 0 | |
| Ground-floor soldier down the stairwell | 22,519 | 0 | Rows 846–1148, head projected at 857 |
| Covered by this floor's floor | 0 | 0 | |
| Upper-floor soldier up the stairwell, from the ground floor | 19,966 | 0 | Head projected at 559 |
| Covered by the ceiling | 0 | 0 | |

[Captures](docs/ogre/C09f-other-floors.jpg). Top row: the window, down the stairwell, up the stairwell. Bottom row: the same views with the soldier covered.

The fixture was started by a subagent that hit the usage limit mid-debugging. The finishing pass loosened the ceiling case's search, which had found no spot: the opening margin went from 60 to 25 units, the frame margin from 8% to 3%, and the search grid now includes positions behind and beside the eye. Debug output was removed. C09 is complete.

## F01 · Height fog in the production backend · 2026-11-22

The game frame on Metal had no fog: only a linear fixture fog (`dz_fixture_fog`) existed for W08's timings. The S15 piece now runs in the production pieces (`DeadzoneWorld_piece_ps.metal`, `custom_ps_posExecution`) with the game's own parameters instead of S15's constants:
- `WorldFog.h` (plain C++) holds the formula: legacy's height integral (scale height 260, floor -50, normalised at eye height), the sun-scatter term and the display-space mix with exact sRGB encode/decode. `worldfog::pack` fills the pass buffer.
- `WorldListener` passes fog colour and density, sun direction (OGRE space) and colour, the eye's game height, an on switch, and the rendering camera's world axes, so the piece turns the view-space position into a world ray. The fog cap stays in `dzGrid1.y`. Pass buffer 64 → 144 bytes.
- Effects (mat 63) stay unfogged, as legacy's sprites. Glass (transparent mode, premultiplied) is unpremultiplied, fogged and multiplied again.
- Fog is off by default in `OgreWorld` (`setFog`), so the colour fixtures recorded without fog keep their numbers; the game path in `main.mm` turns it on. W08's light check toggles it as before (`setFixtureFog` → `setFog`).

**Evidence.**
- `build/fpsgame-ogre --fog-check build/f01/check`: a ground plane and a 2,000-unit wall, sun ahead, rendered fog off and on. Every 8th pixel of the fogged frame is compared with `worldfog::apply` of the unfogged one along the pixel's ray: 44,071 pixels (21,846 ground, 22,225 wall), mean error 0.44 levels, worst 0.97. 2,454 pixels in the clipped sun highlight are skipped (their input is lost at 255). Before that exclusion the highlight alone reached 14 levels.
- S15's camera is the A06 camera (layout 0, seed 1, `--center --yaw 0.6`, eye 85). Game captures at 2400 × 1600, 240 frames, `--fixed-step`, A10 luma (600 × 400 Pillow `L`):

| Case | Legacy | OGRE | Ratio | Below the skyline (rows 133–400) |
|---|---|---|---|---|
| Day fog, before F01 | 124.85 | 81.63 | 0.654 | — |
| Day fog, F01 | 124.85 | 101.41 | 0.812 | 112.91 / 100.88 = 0.893 |
| Day clear, F01 | 120.14 | 92.06 | 0.766 | 111.33 / 90.19 = 0.810 |

Day fog is now inside A10 V3's ±20 %. The rest of the gap is the flat clear-colour sky (F02 sky) and the darker lit ground (legacy's pavement is near white in the sun): day clear is outside ±20 % before and after F01 and is left to F02 and F04. [Captures](docs/ogre/F01-fog.jpg): the street and fences fade into the haze as in legacy.
- Headless: `ogre_height_fog_matches_the_legacy_formula_and_the_game_fog` (the level-line amount equals `env::Look::fogAmount` for all four weathers, the legacy formula at 18 heights/distances, sun term, sRGB round trip, pass-buffer layout). `ogre_frame_sources_read_nothing_back` allows `WeatherCheck.mm`. `make test`: 472 tests, 0 failures.

**Limits.** Soldiers are fogged by the same formula (legacy fogged its CPU soldiers by horizontal or 3D distance without the height term: a small difference low to the ground). Mist veils, lamp glow in the haze and rain sheets are F02 instances.

## F02a · Sky · 2026-11-22

The Metal frame showed OGRE's clear colour (.10, .15, .19) behind the level. F02 is split into F02a–f, one per legacy weather feature (plan).

- `WorldSky.h` (plain C++): legacy's `kSkyFs` without clouds and rain: horizon-to-top gradient (`sqrt` of the height), below the horizon toward the fog colour, sun disc and glow (`View::sunDisc`), stars (`View::stars`). `pack` adds 12 floats to the pass buffer (dzSkyTop, dzSkyHorizon, dzSkyMisc: clouds, time, wrapped cloud time and rain sheet already carried for F02b/c). Pass buffer 144 → 192 bytes.
- `OgreWorld::makeSky`: a 100-unit box (material 62, `worldsky::kSky`, datablock `world/sky`) in render queue 5, without depth test or write, so it draws first and the level covers it. `setCamera` keeps it on the eye. It casts no shadow.
- The world piece colours those pixels with `dzSky` along the pixel's world ray, decodes them to linear (the target is sRGB) and leaves them unfogged, as legacy.
- Like the fog, the sky is off unless set (`OgreWorld::setSky`); the game turns it on, the colour fixtures keep their plain clear colour.

**Evidence.**
- `build/fpsgame-ogre --sky-check build/f02/sky`: every 4th pixel against `worldsky::colour` along its ray. Day with the sun in view: mean 0.37 levels, worst 0.54. Looking down (below the horizon): mean 0.40, worst 0.53. Night with stars: mean 0.61; 235 of 240,000 pixels are over 3 levels, the stars whose hash (a sine of large arguments) lands a cell over; allowed up to 0.2 %.
- Game captures (layout 0, seed 1, A06 camera, 2400 × 1600, 240 frames, `--fixed-step`), A10 luma, legacy / OGRE:

| Case | Full frame | Sky rows (0–133 of 400) | Below |
|---|---|---|---|
| Day clear | 120.14 / 108.06 = 0.900 (F01: 0.766) | 137.80 / 141.98 = 1.030 | 0.819 |
| Day fog | 124.85 / 117.15 = 0.938 (F01: 0.812) | 148.82 / 148.05 = 0.995 | 0.901 |
| Dusk clear | 102.44 / 86.66 = 0.846 | 102.72 / 101.86 = 0.992 | 0.773 |
| Night clear | 61.48 / 50.04 = 0.814 | 28.67 / 22.24 = 0.776 | 0.821 |

Day, fog and dusk are now within A10 V3's ±20 % for the whole frame; night is at −18.6 %. The night sky is darker because legacy's night has grey clouds (F02b). Below the skyline the OGRE frame is still 18–23 % darker (lit windows, lamp heads and the sunlit pavement; F03/F04). [Captures](docs/ogre/F02a-sky.jpg).
- Headless: `ogre_sky_matches_the_legacy_sky_formula` (gradient, below-horizon fog, the disc's 3.43 x sun colour, stars at night only and above the horizon, cloud-time wrap, pass-buffer layout, the box's datablock group).

## F02b · Clouds · 2026-11-22

`dzSky` (piece) and `worldsky::colour` (C++) now add legacy's clouds: five-octave value noise on a plane above the eye (`d.xy / (d.z + 0.08)`), drifting at 0.006 and 0.002 per second of the wrapped cloud time, cover thresholds from `View::clouds` (0.35 clear, 0.75 fog, 0.95 rain), lit by the horizon colour and the sun's strength, faded in from the horizon.

**Evidence.**
- The noise hashes a sine of large arguments, which the CPU and the GPU round differently, so `--sky-check` (renamed log prefix `F02 sky check`) compares exactly only below the cloud line (rays rising under 0.01): every case passes there with mean ≤ 0.40 levels. Above it, the mean colour must be within 15 levels of the CPU's (2.2, 1.7, 11.1 and 5.2 levels in the day, night and two overcast cases) and the overcast view must change a minute later (mean 19.9 levels).
- Parity with legacy uses legacy's own clouds, computed with the same GPU sine: game captures looking up (`--pitch 0.9 --lens 0`, layout 0, seed 1, A06 camera, 240 frames). High-pass luma correlation over the sky left of the gun: clear 0.914, rain 0.795 (rain streaks and lens drops are in legacy only); the same OGRE frame shifted 300 px correlates 0.103 and 0.133. Legacy's frames are darker at the edges: its vignette is F05 work.
- Game captures, A10 luma, legacy / OGRE, full frame (sky rows 0–133 of 400): day clear 0.922 (1.089), day fog 0.984 (1.109), dusk 0.866 (1.052), night 0.839 (0.939). All four are now within ±20 %. The sky is a little brighter than legacy's because legacy's vignette darkens the top corners. [Captures](docs/ogre/F02b-clouds.jpg).
- Headless: `ogre_sky_clouds_cover_more_when_overcast_and_drift_with_time`; `ogre_sky_matches_the_legacy_sky_formula` now probes the gradient just under the cloud line.

## F02c · Rain · 2026-11-23

Legacy rain has three parts; the Metal frame had none.
- **Sheets in the air** (World3D.cpp `rainSheets`): `dzRainSheets` in the world piece, four sheets of streaks at 90–720 units fixed in the world, mixed toward a grey after the fog on the level (not on soldiers or effects, as legacy) and against the sky. A sheet point below 175 units inside a building (the zone grid's indoor flag, this floor) shows none. The pass buffer's camera axes now carry the eye's game position in their w (sheets hang in the world); `View::rainSheet` (0 under a roof) and `View::time` ride in dzSkyMisc.
- **Falling drops and splash rings** (canvas `Game::drawWeather`, hidden by a depth readback): `Game::rainDrops` and `Game::rainRings` (GameFx.cpp, shared with legacy's `drawWeather`, which keeps its own drawing) generate them; `Game::appendRain` (GameWorld3D.cpp) adds them to the OGRE dynamic mesh as effect lines and flecks, legacy's stroke widths converted to world units at each depth. OGRE's depth hides them behind walls and cars.
- **Lightning:** `drawHUD` on the OGRE path draws `drawLightningFlash` after the held items, where legacy draws it after the lens. (Under night vision legacy sends the flash through the tube: F05.)

**Evidence.**
- `build/fpsgame-ogre --rain-check build/f02/rain`: a ground and a 400-unit wall, fog on, sheets off and on. Out of doors the sheets change 18.4 % of the level's pixels and 10.1 % of the sky's. With every zone indoors (compared with the dry indoor frame, since zones also change the light) the level changes 1.5 % (the far sheets above 175 units, over the wall) and the sky still 10.1 %.
- Game captures (layout 0, seed 1, A06 camera, 2400 × 1600, 240 frames): the drops fall at the same places as legacy's ([captures](docs/ogre/F02c-rain.jpg)). Legacy's drops on the lens are F05. A10 luma, legacy / OGRE: rain 79.79 / 86.97 = 1.090, storm 62.54 / 70.20 = 1.123 (sky rows 1.17 and 1.18: legacy's vignette).
- Headless: `ogre_rain_drops_and_rings_become_effect_geometry_out_of_doors` (no rain in clear weather, drop and ring ranges, one quad per drop ahead and 14 per ring, all effect material, heights in range).

**Limits.** The sheet columns hash a sine of world-scaled arguments; on Metal and on legacy's GL they agree only as far as the GPU's sine does (same machine: the streak pattern matches). The drops' screen-space wind slant is approximated by a world offset along the view's right axis.

## F02d · Wet ground · 2026-11-23

`dzWetGround` (world piece) is legacy's wet branch: on ground-facing surfaces out of doors (zone not indoor; leaf cards excluded), in display space before the fog: darker by up to 38 %, puddles from legacy's two-scale noise on the ground (z between -0.1 and 2: car roofs and crates get wet, not puddles), the bump normal smoothed by the water, rain ripples within 700 units (`View::rain`, `dzRipples`), Fresnel reflection of the sky gradient, every street lamp within three reaches (sharper on puddles) and the sun's glint scaled by its shadow and `sunShadow`. `WorldWet.h` packs the wet flag, rain, fog glow and all 32 lamps (position, reach with legacy's room-light sign, colour) into the pass buffer: OGRE's clustered list holds only a pixel's own cluster, and a puddle mirrors lamps far outside it. Pass buffer 192 → 720 bytes.

**Evidence.**
- `build/fpsgame-ogre --wet-check build/f02/wet`: an asphalt ground at night under one street lamp 700 units ahead. Wet against dry: the ground changes by a mean 4.5 levels out of doors and 0 with every zone indoors. The brightest gained ground column of the wet frame is 599 px, under the lamp's 600 px.
- Game captures (layout 0, seed 1, A06 camera): A10 luma below the skyline, legacy / OGRE: rain 70.97 / 70.09 = 0.988 (F02c: 1.034), storm 57.37 / 59.23 = 1.032 (F02c: 1.088). Full frame: rain 1.063, storm 1.089, night rain 0.856. [Captures](docs/ogre/F02d-wet.jpg).
- Headless: `ogre_wet_ground_inputs_carry_every_lamp_and_the_puddles_stay_on_the_ground` (pass-buffer layout, the 32-lamp limit, room-light sign, cleared slots, puddles only on the ground).

## F02e · Lamp glow in the haze · 2026-11-23

In the world piece after the fog and the rain sheets: legacy's glow of every street lamp along the pixel's ray (`exp(-d / (0.22 reach))` of the ray's closest approach, only where the lamp is nearer than the surface, faded in over the first 60 units and near the surface), times `View::fogGlow` (rain, storm, fog; 0 in clear weather) and 0.35. Room lights do not glow; the sky gets none (legacy's sky shader has none). It reads the lamps F02d put in the pass buffer.

**Evidence.**
- `build/fpsgame-ogre --glow-check build/f02/glow`: a wall 1,000 units ahead at night, one lamp in front of it and one beyond it. With glow on, the red channel round the front lamp gains 53.7 levels (±40 px), round the hidden lamp 0, and with both made room lights 0.
- Game captures, A10 luma legacy / OGRE (full frame): night rain 0.948 (F02d 0.856), night fog 0.981, dusk fog 0.957. The large white halos round legacy's lamp heads come from its lens glare (`LensPass.cpp`, F05), not from this haze term. [Captures](docs/ogre/F02e-glow.jpg).

## F02f · Mist banks and lamp dust · 2026-11-23

Legacy draws `Game::addAtmosphere`'s veils (low mist banks in the open country at dusk, night and in bad weather; dust specks under the nearest ceiling lamps) in a pass of their own. On the OGRE path `syncDynamicMesh` now appends them to the dynamic mesh with material `w3d::kVeil` (61): worldgroups puts them in `world/veil`, blended without depth writes like the effects and casting no shadow, and the world piece shades them as legacy's veil pass (the game's lit colour times 1 + glow, plain distance fog without the height term, the vertex alpha as cover). The level's fog skips them.

**Evidence.**
- Headless `ogre_mist_and_dust_veils_reach_the_dynamic_mesh`: at dusk in fog every layout sends veils (328–984 mist vertices); on a clear day none. `tests/GameTest.h` gains `mistBanks()`.
- Game captures in the open country of layout 0 at dusk in fog (`--pos 2950 1150 --yaw 3.14 --pitch -0.1 --lens 0`): A10 luma legacy / OGRE 92.78 / 99.97 = 1.077 (below the skyline 0.988). Against the same OGRE frame without veils, they change 2.9 % of the pixels (the low banks between the rocks). [Captures](docs/ogre/F02f-mist.jpg).

**F02 is complete** (F02a–f).

## F03 · Glass and water · 2026-11-23

Before: `world/glass` was PBS Transparent at a fixed 0.35 with no sky in it; water (17) was a plain opaque PBS surface; lit windows were dull.

The world piece now does legacy's glass and water (kMainFs, mats 15 and 17), in display space before the fog: half the lit colour mixed toward the sky gradient along the reflected ray (dimmed to 0.4 indoors) by `0.3 + 0.6 (1 - N.V)^3`. A pane's cover is `0.22 + 0.6 (1 - N.V)^3 + 0.5 glow` (at most 0.92), so panes are clear head on and mirrors at a glancing angle; like legacy, a pane's far face (seen against its outward normal) is a near-opaque mirror, which is what makes car windows pale. A lit window's glow is taken out of the PBS colour and added back after the mix at full strength in display values (albedo from PBS's diffuse over kD), as legacy adds it. `world/glass` is now Fade with transparency 1 (straight alpha), the piece sets each pixel's cover. PBS keeps its own highlight in the lit colour (legacy adds 2 x its sun highlight).

**Evidence.**
- `build/fpsgame-ogre --glass-check build/f03/glass` (sun off, so a black pane and a black pool show only the mirrored sky):
  - Alpha and reflection: a pane turned 50 degrees over a dark and a bright wall gives each pixel's cover and colour in linear light. 21,626 pane pixels: cover off legacy's formula by a mean 0.004, colour by 1.3 levels (worst 3.4).
  - Fog: the same pane with fog on: colour off `worldfog::apply` of the expected colour by 1.6 levels (worst 4.3). The fogged walls lose contrast, so the formula's cover recovers the colour there.
  - Water: a black pool, compared in 48-pixel block means because the water's normal map ripples each pixel (as in legacy): 3.3 levels clear, 2.8 in fog (worst blocks 17 and 15, near the horizon).
- `--transparency-check` (E06): its panes are now one camera-facing quad each (a 2-unit box's far face is a near-opaque mirror now, which hid what the cases sort). The tint threshold went from 30 to 15 levels below the clear green: at legacy's 0.22 head-on cover a pane in front takes the green from 255 to 231 (OGRE blends in linear light), an effect drawn before the pane stays at 254. The second-pane case counts any change (pale on pale at 0.22 is a few levels). Every case passes. `--effects-check`, `--floor-sprite-check`, `--billboard-check` and `--ground-mark-check` still exit 0.
- Game captures (layout 0, seed 1, A06 camera): the car's windows mirror the dusk sky and the lit windows match legacy's ([captures](docs/ogre/F03-glass.jpg)). A10 luma legacy / OGRE: day 0.943, dusk 0.896, night 0.857.

**Limits.** Glass blends in linear light where legacy blends in display values (F04). PBS's highlight replaces legacy's 2 x sun highlight on glass.

## F04 · Colour pipeline · 2026-11-23

[F04 record](docs/ogre/F04-colour.md): an 8-bit sRGB target, PBS in linear light, legacy's multiplicative inputs linearised with `x^2.2`, legacy's display-space mixes done with exact sRGB encode/decode, direct display colours decoded exactly, exposure fixed at 1 with no HDR target or tone map (legacy has none; A10 V3 compares against its frames). Blending in linear light is the remaining difference.

**Repair found by the ramp.** World effects (`world/effects`, mat 63) decoded their display colours with `x^2.2`; `--ramp-check` read them back up to 9 levels dark in the shadows (8 → 2, 16 → 7, 32 → 26). They now decode exactly.

**Evidence.**
- `build/fpsgame-ogre --ramp-check build/f04/ramp.png` ([capture](docs/ogre/F04-ramp.jpg)): 32 grey steps as world effect geometry and through the Canvas. Every step reads back exactly (worst 0 levels on both paths). A missing decode (128 → 188) or a doubled one (128 → 55) would be at least 5 levels off mid-ramp, and the check fails beyond 1.
- The held item and the Canvas already decoded exactly (`OgreGun.mm srgbToLinear`, `MetalCanvas.mm`).
- `--effects-check`, `--transparency-check` and `--ground-mark-check` still exit 0. Headless: `ogre_colour_ramp_tells_missing_and_doubled_conversions_apart`.

## F04a · Legacy's light sum · 2026-11-23

Found while comparing the F05 lens captures: with the lens off, OGRE's day ground was grey where legacy's is near white, and lamp-lit ground at night was dim. W07 linearised each legacy light term on its own (`x^2.2`) and let PBS add them; legacy adds them in display values. Where two terms overlap that is far darker (sky 0.3 + lamp 0.5: 0.61 linear in legacy, 0.29 here). W07 left this to F04.

The world piece now adds, on opaque level pixels, `albedo x (lin(A + S + L) - (ambient + lin(sun) N.L shadow + lin(lamps)))`: legacy's display-space sum of sky light (hemisphere, zone light, room light indoors, corner occlusion), sun (N.L and shadow) and lamps plus torch, linearised, less what PBS added. PBS's highlights stay. A pass-buffer flag (`dzLook.x`, `OgreWorld::setLegacyLightSum`) turns it on for the game only, so the W-phase fixtures keep their recorded numbers. [F04 record](docs/ogre/F04-colour.md) updated.

**Evidence.** Game captures with the lens off (`--lens 0`), layout 0, seed 1, A06 camera, A10 luma legacy / OGRE, full frame (below the skyline):

| Case | Before (F03) | F04a |
|---|---|---|
| Day clear | 0.943 (0.852) | 1.125 (1.086) |
| Dusk clear | 0.952 lens off (0.855) | 1.137 (1.116) |
| Night clear | 0.883 lens off (0.842) | 1.122 (1.117) |
| Day fog | — | 1.128 (1.085) |
| Day rain | — | 1.127 (1.083) |

OGRE is now a little brighter than legacy everywhere, by about the darkening of legacy's lens-off canvas vignette (`applyVignette`), which the OGRE path does not draw yet (F05e). The ground matches by eye: white pavement by day, lamp pools at night. `--fog-check`, `--glass-check`, `--wet-check` and `--light-check` still exit 0.

## F05a · Lens optics · 2026-11-23

F05 is split into F05a–e (plan): optics, hurt look, night vision, flashbang, aiming.

**How the OGRE frame gets a lens.** The window's drawable is framebuffer-only (it cannot be sampled), so for the game and its screenshots (`main.mm`: no diagnostic, `--hud`, `--hud-recovery`, `--lens-check`) the world node now draws the world and the held item into an offscreen `PFG_BGRA8_UNORM_SRGB` texture, `kLensFrame` ("dz_frame"), and only clears the window. `MetalCanvasPass` (before the Canvas, `drawLens`) hands it to `platform::MetalLens` (`MetalLens.mm`), which:
- copies it into a mipmapped texture and reads it through a non-sRGB view, so the shader works on display values as legacy's GL textures hold them (mipmaps only when the blur or the tube read them);
- keeps its bright parts at half the logical size, mipmapped, when there is glare or dirt (legacy `kBrightFs`, threshold 0.8);
- draws legacy's `kLensFs`, ported line for line to MSL (distortion, fringing, blur, glare and ghost, veiling glare, dirt, drops, the night vision tube, desaturation, dimming, tunnel, grain, vignette, housing), and decodes its display values for the sRGB window. With nothing to do the parameters make it an exact copy.
Fixtures keep drawing into the window directly. The Canvas's own held-item parts (hip muzzle flash, laser, shell) and the HUD draw after the lens; legacy draws the held items under it.

F05a passes the game's optics (`Game::lensParams`: the lens setting, aiming, time); the hurt look and night vision are zeroed until F05b and F05c.

**Evidence.**
- `build/fpsgame-ogre --lens-check build/f05/lens` (the material board under the sky, with a small white square):
  - Distortion, fringing and vignette against `LensReference.h` (the same formulas in C++, Metal's bilinear filter): 426,400 pixels, mean 0.31 levels, worst 0.87.
  - Glare against the C++ reference (bright pass, box-filtered mip chain, halos, ghost, veiling lift): 60,000 pixels, mean 0.47 levels, worst 5.4.
  - Toggles: glare raises the picture by 4.0 levels round the square and 0.7 elsewhere; dirt adds 0.38 round the square and nothing elsewhere; grain changes dark pixels by 2.2; switching the lens off again gives the first frame back byte for byte.
- Game captures with the default lens setting (layout 0, seed 1, A06 camera, 240 frames), A10 luma legacy / OGRE: day clear 0.959, dusk 0.986, night 0.970, night fog 0.995 (all four were 0.75–0.90 before F04a and this block). [Captures](docs/ogre/F05a-lens.jpg).
- Headless: `ogre_lens_reference_keeps_the_middle_darkens_the_corners_and_glares_round_bright_things`. `checkLens` lives in `WeatherCheck.mm` (allowed to read frames back); `main.mm` keeps its two readback calls.

## F05b · The hurt look · 2026-11-23

The game's lens on the OGRE path now carries `Game::lensParams`'s hurt terms (desaturation, blur, dimming, tunnel vision) and every drop on the visor (blood or grime from a hit, sweat, rain out of doors), which the ported shader already draws (F05a). Night vision stays off until F05c.

New screenshot option, both builds: `--hurt D` takes D damage from ahead and to the right at the start (`Game::hurtForShot`, `GameLaunch`; listed in `src/main.cpp`).

**Evidence.**
- `--lens-check` adds: desaturation 0.6, dimming 0.15 and tunnel 0.7 against `LensReference.h` (now with those terms): mean 0.39 levels, worst 0.84. Blur 0.8: the picture's neighbour-to-neighbour detail falls from 1.80 to 0.60 at the edges and from 3.15 to 1.60 in the middle (more at the edges, as legacy). Three drops (blood with a trail, grime, sweat): 11,174 of 29,613 pixels round them change, none elsewhere.
- Game captures `--hurt 60 --lens 2` and rain looking up (`--weather 1 --pitch 0.4 --lens 2`), layout 0, seed 1, A06 camera, 240 frames: the blood drops and the rain drops land where legacy's do ([captures](docs/ogre/F05b-hurt.jpg)). A10 luma legacy / OGRE 0.959 and 0.989.
- Lifetime (OGRE, `--hurt 60` against no hit, same frame): mean difference 14.8 levels 10 frames after the hit, 7.9 after 60 and 6.7 after 400; saturation 3.1, 11.4 and 11.3 against 16–28 unhurt. The pulse fades and the low-health look stays, as `injury::look` gives at 40 health.
- Headless: `hurt_screenshot_option_marks_the_lens_and_drains_the_picture`.

## F05c · Night vision · 2026-11-23

The game's lens on the OGRE path now includes night vision: the ported tube (gain with automatic brightness, halos round lights, noise, scintillation, honeycomb, blemishes, round field of view). `MetalLens` draws the tube into one of two non-sRGB frames, keeping the glow in alpha, and copies it to the window; the next frame reads it for phosphor persistence (`max(v, glow x 0.55^(dt x 60))`), as legacy's `hist` pair. Switching the tube off drops the history.

Lightning under night vision: legacy paints the flash into the picture before the lens so it goes through the tube. `lens::Params::flash` (new, 0..1) carries it: `Game::lensParams` sets it from `flashVisual()` only with the goggles on, the Metal shader mixes legacy's colour (235, 240, 255) into the picture before the lens, and `drawHUD` on the OGRE path skips its own flash then. Legacy's `LensPass` does not read the field (its canvas still draws the flash). The flash is mixed into the sampled picture; the tube's halo and brightness-control reads (`haloL`, `avgL`) do not see it, where legacy's do.

**Evidence.**
- `--lens-check` adds: the tube's mean green is 71.4; with the gain cut to 0 the frame reads 41.30, 40.54 and 40.54 against a settled 40.54 (the persisting glow fades within two frames); lightning at 0.5 takes the tube from 71.4 to 77.9; afterwards the lens switched off gives the first frame back byte for byte.
- Game captures (layout 0, seed 1, A06 camera, night, `--nvg 1 --nvg-on --lens 2`): A10 luma legacy / OGRE 0.985 clear and 0.999 in a storm. [Captures](docs/ogre/F05c-nvg.jpg).
- Headless: `lightning_goes_through_the_night_vision_tube` (`tests/GameTest.h` gains `wearNvgOn`, `setLightning`).

## F05d · Flashbang white-out · 2026-11-23

The white-out is a Canvas overlay (`Game::drawFlashOverlay`) inside `drawHUD`, so the OGRE path already drew it; nothing in the renderer changed. New screenshot option, both builds: `--flashbang` sets one off 150 units ahead at the start (`Game::flashbangForShot`).

**Evidence.** Captures (layout 0, seed 1, A06 camera, day, `--fixed-step --flashbang`), A10 luma legacy / OGRE: 60 frames after 252.0 / 252.0, 150 frames 231.9 / 238.6 (1.029), 300 frames 120.1 / 115.0 (0.958): fully white, then fading as `blindT` runs down. At 5 frames both are a flat fill, but legacy's world frame is not up yet (28 against 101). OGRE looks a little more washed out mid-fade: the Canvas blends in linear light on the sRGB target (F04). [Captures](docs/ogre/F05d-flashbang.jpg). Headless: `flashbang_screenshot_option_blinds_the_player`.

## F05e · Aiming · 2026-11-23

Three legacy effects tied to the sights:
- **The lens's vignette closing in when aimed** was already in `lens::params` (F05a); checked here with `--aim --lens 2`.
- **The old screen vignette with the lens optics off.** Legacy paints it on the Canvas under the gun (`applyVignette`), tighter and darker down the sights. `Game::screenVignette` (GameView.cpp) gives its numbers and says when legacy draws it (optics off, no night vision); `applyVignette` uses it. On Metal `OgreWorld::setVignette` builds the same 24 x 128 ring mesh in the first-person camera's screen space, in the first-person pass under the held item (sub-group 0, with the smoke veil), raising each corner's cover to `1 - (1 - a)^2.2` so black over the linear-light frame darkens a display value as legacy's blend does. It is rebuilt only when its numbers or the first-person lens change. `syncWorld` sets it each frame.
- **The aim focus.** Legacy blurs its world picture outside the sight picture while aiming (`applyAimFocus`: 4 x 4 averages at quarter size, two 3-tap box passes each way, blended by a smoothstep from 0.3 to 0.85 half screens, `ads x 0.6`), before the gun is drawn. `MetalCanvasPass::passPreExecute` runs `MetalLens::focus` on the world frame just before the first-person pass, so the gun stays sharp. `Game::aimFocusStrength` gives the strength. Legacy blurs only its GPU world frame (sprites drawn later stay sharp); on Metal the soldiers and effects are in the world frame and soften with it.

**Evidence.** Game captures (layout 0, seed 1, A06 camera, day), A10 luma legacy / OGRE: lens off from the hip 0.958 (F04a without the vignette: 1.125), lens off aimed 0.923, lens full aimed 0.959. Fine detail over the left of the view (crate and building) when aimed with the lens off: legacy falls from 2.15 to 0.55 (x 0.26), OGRE from 2.92 to 0.69 (x 0.24). [Captures](docs/ogre/F05e-ads.jpg). Headless: `screen_vignette_and_aim_focus_follow_the_sights_and_the_lens`. `--lens-check`, `--gun-check` and `--transparency-check` still pass.

**F05 is complete** (F05a–e).

## F06a · The world pieces in GLSL · 2026-11-23

[F06 record](docs/ogre/F06-linux-shaders.md). GLSL pieces generated from the Metal ones by `tools/ogre_glsl_pieces.py`; a GL3Plus build of the pinned OGRE-Next (separate from the Metal build, `~/Developer/deadzone-ogre-spike/gl3plus-ninja`) runs them on this Mac through Apple's GL 4.1, in `build/gl/bin/fpsgame-ogre-gl` (`GlChecks.mm`, `make ogre-gl`, `OGRE_GL_BUILD`). `checkLens` moved to `LensCheck.mm` so `WeatherCheck.mm` builds without Metal.

**Evidence.** All six world fixtures pass on GLSL with Metal's numbers (fog mean 0.44, sky 0.37–0.40, glass cover 0.004, water 2.3, glow 53.7, wet 4.7 with the lamp column at 598 of 600), and the frames match Metal's to a mean under 1 level (table in the record; [side by side](docs/ogre/F06a-glsl.jpg)). Metal results are unchanged after the portability edits (fog, sky, glass, ramp rerun). `make test`: 483 tests, 0 failures.

**Limits.** The harness defines `const` away and switches off clustered lamps for Apple's GL; the lamp piece, shadows and the lens/Canvas are not covered (F06b, F06c).

## F07 · Shader and compositor review · 2026-11-23

The `game-reviewer` subagent reviewed F01–F06a ([record](docs/ogre/F07-shader-review.md)). Clean: pass-buffer layout, lens uniforms, every sRGB round trip, sampling and orientation, GLSL parity, pass order (focus before the first-person pass, lens before the Canvas), teardown. Five P2 findings (first-person sub-group order, vignette rebuilds while aiming, lightning blended in linear light, Retina bright pass, mist veil sub-group) and four P3 nits became repair blocks F07a–f, then a focused re-review F07g. Finding 10 (rain under the vignette) is accepted. The first review run stopped at the usage limit and was resumed.

## F07a · Draw order inside the queues · 2026-11-23

`FirstPerson.h` names the first-person sub-groups: smoke veil 0, screen vignette 1, held item 2, its glass 3, its effects 4 (the vignette had shared 0 with the veil, so their order was undefined; legacy paints the veil, then the vignette). `OgreGun.mm` and the `setViewmodel` path use them. In the world queue the mist veils get sub-group 1, between the effects behind glass (0) and the panes (now 2); front effects move to 3.

**Evidence.** `--transparency-check`, `--gun-check`, `--viewmodel-check` and `--effects-check` exit 0. Smoke round the player with the lens off (`--smoke 0 --lens 0`, layout 0, A06 camera): corner over middle luma 0.573 on OGRE, 0.602 in legacy (the vignette over the smoke, as legacy).

## F07b · Vignette without rebuilds · 2026-11-23

`OgreWorld::setVignette` now makes one `BT_DYNAMIC_DEFAULT` buffer (18,432 corners) on first use and, when its numbers or the first-person lens change, recomputes the corners once and writes them into each of OGRE's per-frame copies (`getDynamicBufferMultiplier`, 3 here); otherwise it writes nothing. Before, every changed frame while aiming in or out destroyed and rebuilt the Item, Mesh, VAO and buffer. Captures print `Vignette buffers N, frame copies written M`.

**Evidence.** Layout 0, A06 camera, lens off, 240 frames: from the hip 1 buffer and 3 copies written; aimed (`--aim`, the sights coming up over the first frames) 1 buffer and 37 copies. Both final frames are byte-identical to the F05e build's.

## F07c · Lightning in display values · 2026-11-23

Without night vision the OGRE path drew the lightning white as a Canvas fill, which blends in linear light on the sRGB target: about 35 levels brighter than legacy at a dark background. `lens::Params::flashOver` (new; `Game::lensParams` sets it from `flashVisual()` when the goggles are off) is mixed by the Metal lens last, in display values, as legacy's canvas fill after its lens; `drawHUD` on the OGRE path no longer fills. Legacy's `LensPass` does not read the field. With the lens not needed at all (optics off, not hurt) legacy draws the flash under the held item; here it covers the gun too.

**Evidence.** `--lens-check` adds the flash at 0.5 over the identity frame: every 7th pixel within 0.5 levels of `0.5 x picture + 0.5 x (235, 240, 255)`. Headless `lightning_goes_through_the_night_vision_tube` now also checks `flashOver` (set without goggles, 0 with them). Storm captures unchanged in luma (0.964; with night vision 0.999).

## F07d · Bright pass on Retina · 2026-11-23

Checked against legacy rather than changed. `LensPass.cpp` sizes its picture to the drawable (`sizeTo(GetRenderWidth(), ...)`, `LoadRenderTexture(w, h)`) and its bright copy to half the logical size, and fills the copy with one bilinear tap per texel (`kBrightFs`, `quad(I.scene...)`): on a 2x display it reads 2 x 2 of the 4 x 4 drawable pixels under each texel, exactly as `MetalLens` does. The F05a glare check already holds the Metal pass to that sampling (`lensref::brightChain`, mean 0.47 levels). Covering all 16 would make OGRE's glare smoother than legacy's. [Review record](docs/ogre/F07-shader-review.md) updated.

## F07e · Sky after the level · 2026-11-23

The sky was a 100-unit box drawn first (queue 5) without depth, so every pixel ran PBS plus the sky (two five-octave noises, rain sheets) and the level then covered most of it. Now (`WorldSky.h`): the opaque level stays in queue 10; the sky is a unit sphere (64 x 32) scaled to 0.98 of the far plane on the eye, in queue 11, depth tested without writing, so only uncovered pixels shade it (legacy draws its sky last at the far plane too); everything blended moves to queue 12 to draw over it: glass (static, cars, the helicopter's groups), effects, effects behind glass and mist (with their E06/F07a sub-groups), and fading bodies while they fade (`OgreSoldier.mm`). The first-person queue is unchanged. Geometry within 2 % of the far plane (beyond 8,820 of 9,000 units, deep in the fog) is now behind the sky.

`--perf` captures now print the median and 95th percentile GPU time of the warmed frames (`MetalCanvasPass::takeGpuFrameMs`).

**Evidence.** `--sky-check`, `--transparency-check`, `--effects-check`, `--ragdoll-check` (fade), `--glass-check` and `--rain-check` exit 0. Game captures (layout 0, A06 camera), A10 luma legacy / OGRE unchanged: day 0.959, rain 0.975, night fog 0.995. GPU time is not settled: four interleaved runs each of the old sky, the new sky and no sky (day rain, 2400 x 1600) gave medians of 21–37, 23–58 and 14–59 ms, the same binary varying fourfold between runs on this machine tonight. V07's controlled measurement (A12 rules) should settle it.

## F07f · Review nits · 2026-11-23

- The fog block's comment no longer calls glass premultiplied (it is Fade, straight alpha, since F03).
- `tools/ogre_glsl_pieces.py` now refuses, in code with comments stripped, `.sample(`, `get_height`, `fmod(` (truncates where GLSL's `mod` floors), `rsqrt(`, `thread `, `half` types, and `all(`/`any(` of a single comparison. Each was tried on a sample line and rejected; the real pieces pass `--check`.
- Finding 7 (the vignette cover on the power curve) is kept: for black over a display value `d`, legacy gives `d (1 - a)` and the linear blend `lin(d) (1 - a')`; with `lin(x) = x^2.2` the cover `1 - (1 - a)^2.2` is exact at every `d`, and exact sRGB is not multiplicative, so no single cover could be. Recorded in the [review](docs/ogre/F07-shader-review.md).

Metal and GL3Plus `--fog-check`, `--sky-check` and `--glass-check` still pass; regenerated GLSL is current.

## F07g · Re-review · 2026-11-23

The reviewer checked F07a–f ([record](docs/ogre/F07-shader-review.md)): the repairs hold. It withdrew finding 4. Three P3 nits became F07h. Accepted gaps: with the lens optics off and uninjured, lightning whitens the held gun (legacy draws it under the gun), and the Canvas's hip flash, laser and shell sit over the lightning.

## F07h · Re-review nits · 2026-11-23

- The lens clamps the picture before mixing `flashOver`, as legacy blends over a clipped 8-bit picture.
- `setVignette` throws if it would map its dynamic buffer twice in one frame (as `setHeldItem`).
- `WorldSky.h`'s header describes the sphere after the level.
- Found while checking: F07e had moved only static glass to queue 12; `--lens-check`'s white square (an effect quad in the static mesh) was then drawn under the depth-tested sky ("the bright square is not in view"). `setStatic` now sends every blended group (glass, effects, effects behind glass, mist) to queue 12 with its sub-group. The game itself sends only glass in the static mesh.

**Evidence.** `--lens-check` passes again (the F07c flash within 0.5 levels; every earlier figure unchanged). A sweep of 20 Metal fixtures exits 0: heli, melee, grenade, gun, soldier, ground marks, floor sprites, billboard, viewmodel, soldier poses, ragdoll, soldier prewarm, other-floor soldiers, light, fog, sky, rain, wet, glow, glass; plus ramp, transparency and effects. Aimed vignette: 1 buffer, 37 copies written. `make test`: 483 tests, 4,610,542 checks, 0 failures.

**F07 is complete** (review, F07a–h). F-phase state: F01–F05 and F07 done; F06a done; F06b (lens and Canvas on GL/Vulkan) open; F06c needs a Linux host.

## F06b · Canvas and lens on GL · 2026-11-23

[F06 record](docs/ogre/F06-linux-shaders.md). The Canvas logic that does not touch the GPU moved to `CanvasCommon.inl`, shared by `MetalCanvas.mm` and the new `GlCanvas.mm` (`platform::GlCanvasPass`: Canvas, lens, bright, copy and aim focus on raw GL 3.3, state saved and restored round them). On GL the lens reads the world from the window's framebuffer. The GL harness gained `--canvas-shapes`, `--canvas-text`, `--ramp-check`, `--lens-check` and `--focus-check`; `checkLens` now takes an `afterFrame` callback (Metal or GL); `ColourRamp.h` reads ramps back for both.

**Evidence.** GL: ramp worst 0/0, Canvas shapes mean 0.22 levels from Metal, text identical to Metal's 1x text, every lens figure as on Metal (optics 0.31, glare 0.50, hurt 0.39, night vision 71.7, flash 0.5, off again identical), aim focus softens only the edge and switches off cleanly; lens frames within a mean 0.7–1.7 levels of Metal's. Metal unchanged: Canvas frames byte-identical, `--lens-check` and `--ramp-check` pass, day capture luma 0.959. All six world fixtures still pass on GL. `make test`: 483 tests; the readback audit (`ogre_frame_sources_read_nothing_back`) now also allows the GL harness `GlChecks.mm`, the other 482 passed in the same run.

**Limit.** On Apple's GL, OGRE's render-texture writes never landed (a red clear read back 0 with the pass removed); the GL lens therefore reads the window instead, and an offscreen-frame route on GL is untested. F06c (a Linux host) remains.

## F06c deferred · 2026-11-23

The owner has no Linux machine. F06c stays unchecked and is tracked in [#238](https://github.com/raymondtian30/DEADZONE/issues/238), which lists what only a Linux host can check (clustered lamps, GLSL 4.3+ without the `const` workaround, shadows, the offscreen frame on GL, game captures, V10/V11). Section F is otherwise complete.

## V01 · Capture runner · 2026-11-23

`tools/ogre_capture.py` ([record](docs/ogre/V01-capture-runner.md)): runs A07's 108 cases (read from the A07 table) or a JSON case file on the legacy build, the OGRE build or both; passes the game's flags through unchanged after checking each against `GameLaunch.cpp` (unknown flag, missing values or `--screenshot` stop the run with exit 2); writes `manifest.json` and `manifest.md` linking each `frame.png` and `run.log` with exit status, size, SHA-256 and GPU median; fails a run on a non-zero exit, timeout, no saved frame, no PNG or the wrong size, and exits 1 if any run failed. `--self-test` (now in `make test`) checks every A03 flag is still read, argument counts and all 108 A07 cases.

**Evidence (dry run, build/v01).** Two A07 cases on both backends: 4 of 4 ok at 2400 x 1600, exit 0. A case file with aiming, hurt and an attachment, an outside dusk-fog case and `--weapon 5`: 2 ok, the bad slot failed with the game's exit 2, runner exit 1. A typo (`--layuot`): rejected before running, exit 2. A wrong expected size: failed, exit 1. [Frames](docs/ogre/V01-dry-run.jpg).

## V02 · Comparison reports · 2026-11-23

`tools/ogre_compare.py` ([record](docs/ogre/V02-comparison-reports.md)) compares two V01 runs (or the two backends of one) case by case: A10 luma ratio overall and in 3 x 3 regions (flag outside +-20 %), edge alignment with the best shift (flag under 0.85 matched in place, or a shift gaining over 0.05), mean difference; a sheet per case (baseline, candidate, difference, red/cyan/white edge overlay); `report.html`/`.md`/`.json`. A JSON annotations file (glob, status intended/accepted/investigate, note) marks intentional changes; exit 1 while a flagged case lacks an intended/accepted note or a candidate frame is missing. Needs Pillow and numpy.

**Evidence.** V01's two A07 cases, legacy against OGRE: nothing flagged (luma 0.959 and 0.996, edges 0.981 and 0.993, shift 0), exit 0. OGRE captured turned 0.03 rad: flagged (edges 0.71, best shift -28 px), exit 1; with an `intended` note: shown and accepted, exit 0. `--self-test` passes. [Sheets](docs/ogre/V02-sheets.jpg).

## V03a · Layout 0, Compound · 2026-11-23

V03 is split per layout (V03a–i, 12 cases each). [Record](docs/ogre/V03-world-cases.md). Layout 0's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.959–0.997, edges matched 0.976–0.993, no shift). Inspected side by side ([sheet](docs/ogre/V03-layout0.jpg)): every case passes. Differences common to all batches (W09 shadows, warm lamp heads, PBS materials) are listed once at the top of the record.

## V03b · Layout 1, Warehouse · 2026-11-23

Layout 1's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.87–0.978, edges matched 0.959–0.991). Inspected side by side ([sheet](docs/ogre/V03-layout1.jpg)): every case passes; at night the shaded faces of walls and crates are a little darker on OGRE (the W09 shadow difference), within the threshold. [Record](docs/ogre/V03-world-cases.md).

## V03c · Layout 2, Office · 2026-11-23

Layout 2's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.961–0.996, edges matched 0.879–0.996). Inspected side by side ([sheet](docs/ogre/V03-layout2.jpg)): every case passes; the soldier in the far doorway was checked at full size in four cases and matches. [Record](docs/ogre/V03-world-cases.md).

## V03d · Layout 3, Town · 2026-11-23

Layout 3's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.912–0.999, edges matched 0.919–0.998). Inspected side by side ([sheet](docs/ogre/V03-layout3.jpg)): every case passes; the lit windows at dusk and night glow slightly whiter on OGRE (as the lamp heads). [Record](docs/ogre/V03-world-cases.md).

## V03e · Layout 4, Harbor · 2026-11-23

Layout 4's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags `layout4-harbor-night-storm` (luma 0.76 outside +-20 %) (luma 0.763–0.963, edges matched 0.901–0.939). Inspected side by side ([sheet](docs/ogre/V03-layout4.jpg)): 11 cases pass; `layout4-harbor-night-storm` fails. Sampled means show OGRE's walls in shade are darker than legacy's at every time of day (near wall 100 vs 117 of 255 by day, 19 vs 25 at night, 8.8 vs 16 in the storm) while the floor and sky match, so the dark storm frame drops below the threshold. It becomes repair block V03j; the outdoor night cases of layouts 1, 5, 6 and 7 (luma 0.87–0.92) show the same difference more weakly. [Record](docs/ogre/V03-world-cases.md).

## V03f · Layout 5, Estate · 2026-11-23

Layout 5's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.924–0.986, edges matched 0.969–0.993). Inspected side by side ([sheet](docs/ogre/V03-layout5.jpg)): every case passes; the lamp head is warm yellow on OGRE (noted at the top) and its pool of light on the ground matches. [Record](docs/ogre/V03-world-cases.md).

## V03g · Layout 6, Refinery · 2026-11-23

Layout 6's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.919–0.986, edges matched 0.963–0.986). Inspected side by side ([sheet](docs/ogre/V03-layout6.jpg)): every case passes; racks, pillar, ceiling lights and fog layers match. [Record](docs/ogre/V03-world-cases.md).

## V03h · Layout 7, Border · 2026-11-23

Layout 7's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.888–0.974, edges matched 0.963–0.992). Inspected side by side ([sheet](docs/ogre/V03-layout7.jpg)): every case passes; the container's shaded face is darker on OGRE at night (the V03j difference), within the threshold; lit windows match. [Record](docs/ogre/V03-world-cases.md).

## V03i · Layout 8, Complex · 2026-11-23

Layout 8's 12 cases on both renderers with `--fixed-step`: 24 of 24 captures ok; the report flags none (luma 0.99–1.005, edges matched 0.93–0.977). Inspected side by side ([sheet](docs/ogre/V03-layout8.jpg)): every case passes; the interior wall, picture and switch match and weather does not reach indoors on either renderer. [Record](docs/ogre/V03-world-cases.md).

## V05 · Full headless tests on the split target · 2026-11-23

`make -B -j10 build/tests` rebuilt the split target from clean (42 objects, 0 errors, 37.6 s; 10 old warnings), then `/usr/bin/time -l build/tests` ran the whole suite: 483 tests, 4610545 checks, 0 failures, exit 0, 785 s wall, 1.95 GB maximum resident set. Logs copied to `docs/ogre/V05-tests.log` and `V05-build.log`; environment (revision c400ad7, macOS 26.6.2 on an Apple M3 with 8 GiB, Apple clang 21.0.0) in the [record](docs/ogre/V05-headless-tests.md).

## V06 · Headless results and dependencies · 2026-11-23

`build/tests` links only CoreAudio, AudioToolbox, CoreFoundation, libc++ and libSystem; none of its 230 undefined symbols is OGRE, Metal, OpenGL or raylib. Run in full under lldb with breakpoints on `ma_context_init`, `ma_device_init`, `ma_engine_init`, `AudioComponentInstanceNew`, `AudioObjectGetPropertyData`, `MTLCreateSystemDefaultDevice` and `CGLChoosePixelFormat`: none hit, process exit 0, 483 tests and 0 failures. No repair blocks. [Record](docs/ogre/V06-test-independence.md).

## V03j notes · Walls in shade darker on OGRE (open) · 2026-11-23

Investigated, not yet repaired; the shader is unchanged. Measured on `layout4-harbor-*` (wall means of 255, legacy / OGRE):

- **Ambient is not the cause in the game.** F04a already replaces PBS's light sum with legacy's (`albedo x linear(amb + sun + lamps)`); the only error would be its estimate of what PBS added for ambient (`envColourD x albedo`, while PBS's `Rd` also weighs by kD, pi, 1 - Fresnel and the DFG term). Making that estimate exact (ambient added as `dzAmbient x albedo` in `DoAmbientLighting`, subtracted exactly in F04a) changed no game frame (mean pixel difference 5e-7). A first attempt that added a legacy hemisphere ambient on top of F04a raised night-storm to 0.854, but only by adding extra light (interiors +3 %), so it was dropped.
- **By day it is the sun shadow.** With F04a's output forced to `albedo x linear(amb + sun x N.L + lamps)` and no shadow, the far wall matches legacy exactly (111.98 vs 111.97) and the near wall nearly (114.2 vs 117.0). OGRE's shadow maps put these walls (sun at a shallow angle) in shadow where legacy's 3 x 3 PCF with its 0.0015 bias leaves them lit.
- **At night the gap is something else.** Ambient only: 20.9 (legacy total 30.4); plus moon without shadow: 25.4; lamps add nothing here. The normal-mapped and geometric normals agree (no hemisphere bias). Left to check: legacy's fog on tall surfaces at night, legacy's moon shadow and specular, and the night lens.

## V04a · Canvas blends in display values (Metal) · 2026-11-23

V04 is split per A09 fixture (V04b–m) after one repair. [Record](docs/ogre/V04-behavior-fixtures.md). The first V04 run flagged the menu tabs (luma 1.52–1.74 x legacy) and the backpack (1.27): the Canvas blended in linear light on the sRGB window. `MetalCanvasPass::drawFrame` now draws through a `BGRA8Unorm` view of the drawable and returns display values, so it blends as legacy: tabs 0.994–0.999, backpack 1.000, other stills unchanged; 18 Metal fixtures exit 0. GL3Plus keeps its F06b Canvas: on Apple's GL, switching `GL_FRAMEBUFFER_SRGB` for the Canvas left the whole frame unencoded (background 26,38,48 instead of 89,108,121), so the GL fix waits for Linux with F06c (#238).

## V04b · F1 · Stair transition · 2026-11-23

Stills on both renderers (F1-stairs, F1-floor): Same stairwell on both: treads rising into an open well, the upper floor's ceiling light and a soldier on the landing above; `--floor` shows the same floor and opening. Automated: `stairs_change_floors_in_place_without_a_jump`, `stairs_are_climbed_gradually_and_walking_back_undoes_it`, `a_staircase_needs_a_moment_and_does_not_bounce_you_back`, `stairwells_are_open_and_show_the_other_floor`. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04c · F2 · Floor occlusion · 2026-11-23

Stills on both renderers (F2-floor-enemy): The `--floor --frame-enemy` still matches on both, but on this seed no soldier is in frame through the opening, so the still does not show the occlusion itself (A09: record another seed on the baseline if needed). Automated: `a_floor_hides_a_soldier_on_another_floor_but_not_one_on_it`; the OGRE fixture `--other-floor-soldier-check` (C-phase) exits 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04d · T1 · Window pane · 2026-11-23

Stills on both renderers (T1-outside, T1-shatter): The two-storey building, its frames, sills and panes match on both renderers, intact and after `--shatter`; at this framing the opened panes read the same on both. Automated: `gpu_world_mesh_opens_broken_window_panes`, `right_at_a_window_a_round_aimed_a_little_up_or_down_still_breaks_the_glass`; `--glass-check` exits 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04e · T2 · Smoke and cover · 2026-11-23

Stills on both renderers (T2-smoke): The cloud hides the background on both; OGRE's is a little lighter and denser on the right (luma 1.067, inside +-20 %). Automated: None named by A09; `--transparency-check` and `--effects-check` (ordering of veils and effects) exit 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04f · C1 · Live soldier · 2026-11-23

Stills on both renderers (C1-enemy): Same soldier, pose, rifle and position by the lamp post on both. Automated: `a_soldier_coming_down_or_up_the_stairs_is_seen_walking_the_flight`; `--soldier-check` and `--soldier-pose-check` (C-phase) exit 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04g · C2 · Ragdoll · 2026-11-23

Stills on both renderers (C2-standing, C2-killed): Standing soldier, then after `--kill` a crumpled body with blood on the ground in the same place on both. Automated: `a_killed_soldier_crumples_and_his_body_rests`, `ragdoll_crumples_and_settles_on_flat_ground`, `ragdoll_never_ends_inside_a_wall`, `ragdoll_drapes_over_a_crate_edge`; `--ragdoll-check` exits 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04h · W1 · Reload · 2026-11-23

Stills on both renderers (W1-reload-0.25, W1-reload-0.75): Both phases match: the support hand away with the magazine at 0.25, seating it at 0.75, same rifle pose. Automated: `reload_animation_moves_the_hand_and_the_magazine`; `--gun-check` and `--viewmodel-check` exit 0. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04i · W2 · Sight picture · 2026-11-23

Stills on both renderers (W2-hip, W2-aim, W2-aim-fire): Hip and aimed framing match; aimed, the scope sits at the centre on both; firing shows the flash and recoil frame on both. Automated: `iron_sights_line_up_on_the_aim_line`, `aiming_zooms_both_axes_instead_of_stretching`, `every_attachment_builds_a_sensible_model_and_keeps_the_sights_on_the_aim_line`, `a_round_aimed_up_lands_on_the_crosshair_line`. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04j · U1 · Menu tabs and pointer · 2026-11-23

Stills on both renderers (U1-tab0, U1-tab1, U1-tab2, U1-tab3): Map, Loadout, Character and Gunsmith panels and their highlighted tabs agree on both. Automated: `build/uitests` (menus) is outside the split target and was not part of V05. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04k · U2 · Backpack round trip · 2026-11-23

Stills on both renderers (U2-pack): Same backpack screen, slots, counts and buttons on both. Automated: `backpack_belt_slots_take_equip_unequip_swap_and_drop`, `pack_capacity_and_sanitize`, `dropped_backpack_items_land_on_the_floor_and_can_be_picked_up`. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04l · S1 · Positional sound · 2026-11-23

Stills on both renderers (none): No still: a listening fixture.. Automated: `positional_audio_pans_and_attenuates`, `sound_flood_goes_around_and_doors_muffle`. Audio is the same code (`src/audio/`) on both renderers. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V04m · S2 · Rain and volume controls · 2026-11-23

Stills on both renderers (S2-rain): The rainy mission's opening still matches on both (streaks, wet ground, sky). Automated: `rain_and_thunder_hide_footsteps_but_not_gunfire`. Interactive/listening unexercised (owner). [Record](docs/ogre/V04-behavior-fixtures.md).

## V03j · Walls lit by the sky alone · 2026-11-23

Cause found (supersedes the V03j notes above): F04a's `albedo x light^2.2` under the exact-sRGB target is up to a quarter dark near black (legacy albedo x 0.3: 42.7, OGRE 39.3; with ambient only 25.6 vs 20.1). F04a now forms the product in display values and decodes it exactly. All 108 cases: luma 0.903–1.026, none flagged (harbor night-storm 0.762 to 0.971); 16 OGRE fixtures exit 0. By day the W09 sun-shadow difference remains, inside the limit. V03 complete. [Record](docs/ogre/V03-world-cases.md).

## V07a · `--rebuild-check` counts the sky · 2026-11-23

V07 is split per representative case (V07b–k) plus memory (V07l). `--rebuild-check` failed every level with "Item/Mesh count mismatch": the F02a sky sphere (one Item, one Mesh) was missing from its expected counts. Added, and the mismatch now prints the expected numbers; all levels match. [Record](docs/ogre/V07-performance.md).


## V07b · layout0-compound-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.595 ms against A12 21.732 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07c · layout1-warehouse-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.623 ms against A12 17.783 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07d · layout2-office-day-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.617 ms against A12 19.849 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07e · layout3-town-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.603 ms against A12 18.487 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07f · layout4-harbor-night-rain · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.596 ms against A12 17.234 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07g · layout5-estate-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.594 ms against A12 18.86 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07h · layout6-refinery-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.619 ms against A12 17.803 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07i · layout7-border-night-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.612 ms against A12 23.376 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07j · layout8-complex-day-storm · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.609 ms against A12 16.931 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07k · layout1-warehouse-dusk-clear · 2026-11-23

Five interleaved runs on the frozen OGRE binary: median 16.628 ms against A12 16.562 ms; P1, P4, P5 (capture frame excluded), M1 and M2 pass. [Record](docs/ogre/V07-performance.md).

## V07l · Memory and rebuilds · 2026-11-23

M1 peak footprint 800–1,017 MB (limit 2.5 GB), M2 RSS 291–368 MB (limit 1.3 GB). M3 over five `--rebuild-check` runs: −7.7, −1.0, +3.8, +4.7, +8.6 % (median +3.8 %, limit 5 %); Items, Meshes, textures and GPU pools exact every run, so the spread is driver-heap noise, not a leak. V07 complete. [Record](docs/ogre/V07-performance.md).


## V08a · OGRE ports of gunview, soldierview and lensview with shared set-up · 2026-11-23

The three review tools have OGRE ports in build/fpsgame-ogre (--gunview, --soldierview, --lensview, src/platform/ogre/Viewers.mm and main.mm), taking their set-up from gfx/GunViews.h, game/SoldierSheet.h and game/LensPreview.h; tools/gunview.cpp and tools/soldierview.cpp use the same headers with byte-identical output. make test passes (483 + 14 + 3 tests, 0 failures; the E07 read-back audit allows Viewers.mm). [Record](docs/ogre/V08-tools.md).

## V08b · Gun viewer on OGRE matches all 90 legacy views · 2026-11-23

All 90 gun views: identical printed lines, outline IoU 0.983-1.000 (median 1.000), gun brightness within 0.15 levels; OGRE lacks the per-pixel surface grain (C06 limit). [Record](docs/ogre/V08-tools.md).

## V08c · Soldier viewer on OGRE: same sheet with the game's GPU-skinned soldier · 2026-11-23

Same layout, poses, facing, ground line and scale (205 vs 195-200 px); the figure is OGRE's GPU-skinned body as the game draws it, outline IoU 0.39-0.73 per cell. [Record](docs/ogre/V08-tools.md).

## V08d · Lens viewer on OGRE runs the game frame through the Metal lens · 2026-11-23

Hurt (40 health, a hit, sweat) and night-vision cases: same status lines; drops, sweat, desaturation and the tube come through the Metal lens over the real game frame. --in refused. V08 complete. [Record](docs/ogre/V08-tools.md).

## V09a · Web build removed on the branch · 2026-11-23

Owner's choice: branch only now, Vercel deployment deleted when PR #223 merges with V15 (V09b, open). Removed `make web`/`web-serve` and their rules, `web/shell.html`, `web/vercel.json`, the README browser sections and the dead `__EMSCRIPTEN__` code (unifdef) in main.cpp, GameLaunch.cpp, Parallel.h, AttachModels.cpp, GunModels.cpp and World3D.cpp. No `emscripten`/`em++`/`__EMSCRIPTEN__` left in Makefile, tools or src; `make`, `make ogre` build; `make test` passes (483 + 14 + 3 tests, 0 failures). [Record](docs/ogre/V09-web-retired.md).


## V10 · Clean Linux build: deferred · 2026-11-23

No Linux machine (owner). Deferred with F06c to #238 (comment added). The record lists the pinned GL3Plus/GLX engine configure, what to record, and the missing piece: a Linux game build script. [Record](docs/ogre/V10-linux-build.md).

## V11 · Linux runtime: deferred · 2026-11-23

Needs V10 on a Linux desktop; deferred to #238. The record lists the rendering, input, screenshot and audio checks to run, including V04a's display-space Canvas blending on Linux GL. [Record](docs/ogre/V11-linux-runtime.md).

## V12 · macOS package and clean startup · 2026-11-23

`make ogre-package` (tools/package_ogre_mac.sh) stages build/package/DEADZONE.app (137 MB): OGRE libraries, the Metal plugin, SDL2 and SDL3 in Frameworks, assets and OGRE HLMS media in Resources, @rpath only, ad-hoc signed. OgrePaths.h switches the game to the bundle at startup. With ~/Developer/deadzone-ogre-spike renamed away, started from /tmp with an empty environment: exit 0, every non-system image loaded from the bundle (DYLD_PRINT_LIBRARIES), frame identical to the dev build (mean diff 0.0). [Record](docs/ogre/V12-macos-package.md).

## V13 · Release reviews · 2026-11-23

Two independent game-reviewer subagents (architecture, regression). One P1 each: two-argument launches lose the lens (main.mm mode detection); nobody has played or listened to the OGRE build. P2s on bundle detection, minimum macOS, GL Canvas blending, the dead-strip link, seam ownership, stale evidence and performance coverage. Dispositions and V14a–g in the [record](docs/ogre/V13-release-reviews.md).

## V14a · Diagnostic modes only from known flags · 2026-11-23

V13 arch #1 (P1): any two-argument launch (`--seed 5`, `--screenshot out.png`) became a "mode" and ran without the lens frame. `ogremodes::select` (OgreModes.h) now accepts only the listed diagnostic flags; headless test `ogre_modes_come_only_from_known_flags` (121 checks) also checks every mode main.mm compares against is listed. `--fog-check` still runs.

## V14b · Bundle and packaging fixes · 2026-11-23

Bundle mode decided from the executable (Contents/MacOS next to Resources/assets; DEADZONE_DEV=1 overrides), not the working directory; relative outputs made absolute after an optional `--renderer NAME` and for diagnostic modes; `--classic`/`--renderer legacy` refused in the bundle; Info.plist minimum macOS read from the binaries with vtool (26.0: brew and OGRE target the host; arm64 only) plus CFBundleShortVersionString; `--lensview --scale` clamped to 0.1–4; `make ogre` runs `ogre_glsl_pieces.py --check`. Checked: packaged binary run from the repo (which has assets/) still loads the bundle plugin; `--renderer ogre --fog-check build/v14/bfog` writes to the repo, not Resources.

## V14c · Texture cache written atomically · 2026-11-23

OgreWorld writes each cache PNG to a per-process temporary name and renames it into place. Two instances (`--fog-check` and `--wet-check`) run in parallel: both exit 0, no temporary files left.

## V14d · Stale text · 2026-11-23

GameHud.cpp lightning comment (Canvas blending after V04a), README Metal paragraph, a note on V03's first-pass tables, the handoff's next-block line.

## V14e · Evidence after the reviews · 2026-11-23

ogre-ui/input/images/audio tests pass; ogre-canvas-test updated for V04a (translucent pixel now legacy's display blend; text matches the legacy reference exactly). Flashbang/hurt/night re-captured: 0.969–0.993, none flagged. P6 cold launch 3.58 s vs 1.5 s warm: over S26's 1 s (owner). Combat case OGRE 20.5 ms vs legacy 24.8 ms, GPU 41 ms: below 60 Hz under load (owner). [Record](docs/ogre/V14e-evidence.md).

## V14f · Focused re-review · 2026-11-23

A third game-reviewer confirmed V14a–e resolve the V13 findings they target and found one P2 (writeCached reported success on a failed rename) and four P3s (bundle viewer defaults, NaN scale, one-way mode test, the GPU-span claim); all repaired here. ogre_modes test 203 checks pass; `--lensview --scale nan` writes 1200x800. V14 stays open for V14g (owner). [Record](docs/ogre/V13-release-reviews.md).

## V15 · Legacy demoted, not removed · 2026-11-23

Owner's choice. On macOS an interactive `build/fpsgame` hands over to `build/fpsgame-ogre` when built (RendererSelection.h prefersOgre); --renderer, --classic, --screenshot and DEADZONE_RENDERER=legacy stay on legacy; Linux always legacy. run.sh prefers OGRE when OGRE_SOURCE/OGRE_BUILD are set. Removal inventory in the record. make test: 485 + 14 + 3 tests, 0 failures. Next: V16 (matrix), V17 (v12.0.0, docs), PR bug scan, merge. [Record](docs/ogre/V15-legacy-demoted.md).

## V16 · macOS cutover matrix · 2026-11-23

All 13 build, package, viewer and runtime steps exited 0. Two fixed-step legacy/Metal pairs had no comparison flags or alignment shift. Direct and forwarded Metal screenshots were identical. Next: V17 release documentation. [Record](docs/ogre/V16-matrix.md).

## V17 · 12.0.0 cutover documentation · 2026-11-23

README documents the Metal SDK build, app bundle, three review tools, Linux legacy path and retired web build. PR #223 describes the implementation, verification, reviews and deferred work. Next: final PR bug scan, verification, merge and release.

## V17 release review · 2026-11-23

The cutover scan used the full diff against main, with focused checks on renderer selection, Metal object ownership, game flags, generated shaders, build scripts and capture tools. Eight fixes landed separately:

| Commit | Repair and evidence |
| --- | --- |
| 7a15d14 | Forward explicit renderer selection through exec. The Metal entry point previously ran its own fog fixture after selecting legacy. The same invocation now reaches the legacy parser and exits 2. |
| e5cfe8c | Respect the legacy environment override in run.sh. With both SDK variables set, the launcher routes the Metal-only flag to the legacy parser. |
| 12e20a9 | Save and restore the inherited renderer override in the headless test. All six checks pass with the override already set. |
| 4b08b0a | Reject comparisons that select zero baseline cases. An unmatched filter exits 2. |
| 16a9fd4 | Drain GPU timings once so the reported median, p95 and shadow setting describe the same warmed samples. The capture manifest still parses the median. |
| eb406f9 | Resolve output directories before starting capture subprocesses in the repository. Both backends saved both cases from another working directory. |
| 37ad13c | Remove complete LC_RPATH values when packaging from an SDK path containing spaces. A staged binary with a spaced rpath packaged successfully and passed strict signature verification. |
| 40468ae | Report the actual split count. A packaged capture requesting nine reported the four splits used by the renderer. |

The 13 matrix steps passed again, including macOS GL fog. Both legacy/Metal pairs had zero flags. Metal rebuild, walk, lighting, fog, glass, wet surfaces, lens, ground marks, effects, soldier and gun fixtures exited 0. GLSL regeneration produced no change and the drift check passed. The packaged 12.0.0 binary wrote a screenshot and passed strict signature verification. Owner play/listen sign-off and Linux verification remain open.

The final `MESH_REFERENCE_REQUIRED=1 make -j10 test` exited 0: 485 game tests (4,610,766 checks), 14 UI tests (216 checks), 3 sound tests (559 checks), zero failures. All 61 flags and 108 capture definitions validated. Forward/reverse mesh ordering, the triangle budget and the pinned manifest passed. Next actions are merge, tagged release and the post-release tracking issues.
