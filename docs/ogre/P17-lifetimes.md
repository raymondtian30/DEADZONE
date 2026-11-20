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
