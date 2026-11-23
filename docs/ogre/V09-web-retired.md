# V09 · The web build retired (branch)

S26 dropped the web build at cutover: the web target, the committed browser build and the Vercel deployment go in the
same release as V15. The owner chose (2026-11-23) to remove the build from `ogre-migration` now and to leave the
Vercel deployment live until PR #223 merges and releases with V15, so the web game stays up while `main` still ships
the legacy game.

## V09a · Removed on the branch

- `Makefile`: the `web` and `web-serve` targets, the web raylib download and em++ rules, their `.PHONY` entries and
  the header line.
- `web/shell.html` and `web/vercel.json`, the committed browser shell and its Vercel configuration (the only
  committed browser-build files; the built `.js`/`.wasm`/`.data` were never committed).
- Dead browser-only code (`unifdef -U__EMSCRIPTEN__ -U__EMSCRIPTEN_PTHREADS__`): `src/main.cpp`,
  `src/platform/GameLaunch.cpp` (forced raycaster), `src/core/Parallel.h` (single-threaded pool),
  `src/gfx/AttachModels.cpp` and `src/gfx/GunModels.cpp` (no preload thread), `src/gfx/World3D.cpp` (GLES headers,
  no GPU timer, no border colour).
- `README.md`: the `make web` / `make web-serve` lines and the two browser-build paragraphs (one now says the
  browser version is retired).

**Nothing depends on Emscripten any more:** no `emscripten`, `em++` or `__EMSCRIPTEN__` remains in `Makefile`,
`tools/*.sh` or `src/` (`grep -rli`), and `make web` reports "No rule to make target `web'". `make`, `make ogre` and
`make test` build and pass after the change.

## V09b · The Vercel deployment (open)

Delete the Vercel project and deployment when PR #223 merges and the V15 release is cut (owner's choice: not before).
