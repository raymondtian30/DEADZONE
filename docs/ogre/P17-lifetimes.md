# Context, event and resource lifetimes on Metal

Read-only review of the native OGRE-Next/Metal path by the `game-reviewer` subagent on 2026-11-20. Scope: `src/platform/ogre/`, `src/platform/GameLaunch.*`, `RendererSelection.h`, `CaptureReport.h` and the miniaudio adapter in `src/audio/`. The lead session confirmed findings 1 to 3 in the source. Every finding is accepted and has a repair block (P17a to P17f) in [OGRE-PLAN.md](../../OGRE-PLAN.md). Each repair block ends with a re-review of its change.

No object is destroyed twice, and no OGRE or Metal object outlives its owner. `render()` in `main.mm` tears down in this order: SdlInput, canvas pass, UI, game, audio, then Root. `main()` then destroys the SDL window and calls `SDL_Quit`.

| # | Severity | Status | Finding | Location | Repair |
|---|---|---|---|---|---|
| 1 | High | Confirmed | Quitting through the window close or the pause menu returns without `saveProfile()`, so experience and money earned since the last save are lost. The legacy loop saves after it ends (`src/main.cpp:358`). | `main.mm:171`, `:177` | P17a |
| 2 | Low–medium | Confirmed | On focus loss, `SdlInput` reports the fire release, but `GameUi::update` returns before `releaseTrigger()`. A cooked utility stays held. | `GameUi.cpp:32` | P17b |
| 3 | Low | Confirmed | The same early return skips `audio_.update()`. Synthesized fallback rain stops about 3 s after focus loss, and finished voices are not reaped. | `GameUi.cpp:32-41` | P17b |
| 4 | Medium | Plausible | C++ exceptions thrown inside `workspacePosUpdate` unwind through `Root::renderOneFrame` mid-frame, leaving the drawable and the in-flight semaphore held. `~Root` may then hang. | `MetalCanvas.mm:224-254` | P17c |
| 5 | Medium | Plausible | Each `drawPixels` or `drawPixelsRegion` call allocates a new `MTLTexture`, and each batch allocates a new vertex buffer, every frame. The objects are released correctly, but allocations churn every frame. | `MetalCanvas.mm:133-137`, `:252` | P17d |
| 6 | Low | Plausible | `OgreMetalView` remains a subview of the SDL content view after `~Root`. This is harmless while the window dies with Root, but it breaks reuse of the window. | OGRE `OgreMetalWindow.mm:440-480` | P17e |

Checked and clean: the screenshot listener's `Restore` guard, removal of the canvas listener before `~Root`, the per-frame autorelease pools, the miniaudio teardown order and aliases, recorded rain through pause and restart, the cross-backend `exec` (nothing alive or unflushed), invalid options and failed exports, and controller unplug and relative mouse release.

Not checked: ARC inside OGRE beyond the cited files, `CanvasDiagnostics.h` beyond its `drawPixels` calls, and `tests/ogre_audio.cpp`.

## Repairs · 2026-11-20

- **P17a:** `~GameUi()` saves the profile. `render()` destroys the UI before the game, so every exit path saves, including window close, menu quit, renderer failure and exception unwinding. Scripted runs have an empty profile path, so they write nothing.
- **P17b:** `GameUi::update` pumps `audio_.update()` before it checks focus. On the frame that loses focus during play, it forwards the fire release to `releaseTrigger()` and clears held input.
- **P17c:** `MetalCanvasPass` catches everything inside the OGRE listener, stores the first exception and stops drawing. `main.mm` calls `rethrowPending()` after every `renderOneFrame` and `readComposedFrame`. `main()` also catches non-standard exceptions. `--canvas-fail PATH` forces a listener failure.
- **P17d:** Textures from `drawPixels` are pooled, with sizes rounded up to a multiple of 64. One extra texel repeats the last column and row, so linear filtering never samples stale pixels. The pool keeps at most 4 spares per size and 64 MiB in total. Vertex buffers are pooled with at most 3 spares. A pooled object returns to the pool only after the completion handler of its command buffer has run. The completion record is allocated before encoding, so nothing can throw after commands are encoded. Captures print `Canvas allocations: N total, M in the second half`. `--canvas-churn PATH` draws a sprite whose bounds change every frame for 120 frames.
- **P17e:** `DetachOgreViews` is declared before `Ogre::Root`, so it runs after `~Root` and removes every `OgreMetalView` from the SDL content view. `main()` prints `OGRE views left in the SDL window: N`.

**Re-review.** The `game-reviewer` re-review accepted P17a, P17b, P17c and P17e. It accepted P17d once three issues were fixed: a texture pool keyed by exact size grew with sprite bounds, a throw after encoding could recycle textures the GPU was still reading, and `main` did not catch non-standard exceptions. All three are fixed.

**Evidence:**

- `make test` passed: 422 tests and 0 failures, then 13/0 and 3/0.
- `make ogre-ui-test` passed 2 tests and 11 checks. It failed against the unrepaired `GameUi` with 5 failures.
- `tests/check_ogre_capture.py all` passed all 23 scenes and the readback batch. The readback batch now also requires these results:
  - 0 allocations in the second half for `--hud`, `--hud-recovery`, the warmed performance capture and `--canvas-churn` (8 allocations in total).
  - 0 remaining OGRE views.
  - `--canvas-fail` exits 1 in 0.28 s.
- `make ogre-canvas-test` still matches the legacy text metrics.
- In the churn capture, the interior and the bottom-right texel of the linear-filtered quad are both the fill color (247,128,48).
- One full capture run stopped with `Capture window closed` because SDL delivered a quit event during the `outside` case. Two complete reruns passed, so this is treated as an environmental event.
