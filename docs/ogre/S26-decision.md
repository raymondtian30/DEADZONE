# S26 · Owner decision packet

Prepared November 18, 2026 from the [spike report](S22-spike-report.md), the [S23](S23-architecture-review.md) and [S24](S24-validation-review.md) reviews and the [S25 dispositions](S25-dispositions.md). Gate S requires the owner's decisions below before any implementation block (R onwards) starts.

## Evidence in brief

- **Works on Metal.** The pinned OGRE-Next v3.0.0 built with Command Line Tools on the M3 and rendered the exported Compound map. It showed PSSM shadows, 24 clustered point lights, a custom height-fog HLMS piece, PBS materials, alpha-tested cutouts and blended glass. No Metal or customization blocker was found, so the OGRE 1.x comparison was not triggered.
- **Cost.** The opaque map takes about 2.2 ms of GPU time and under 1 ms of main-thread CPU time. With shadows, 32 lights, fog, cutouts and glass the GPU time rises to 9.4–14.7 ms. The current game takes about 20 ms per frame, mostly CPU raster, readback waiting and the CPU weapon raster, which OGRE would remove.
- **Not shown.** A full-game speedup and the 60 Hz goal (P2) are not demonstrated. Actors, weapons, effects, UI, post-processing and audio were not ported. Only one case was measured.
- **Web.** OGRE-Next does not build its GLES2 renderer for Emscripten, and browser execution is untested.
- **Effort.** About 150–175 remaining blocks, 90–210 hours of agent-assisted work, 4–10 weeks.

## Decisions requested

| Decision | Options | Recommendation |
|---|---|---|
| Engine | OGRE-Next v3.0.0 with Metal; OGRE 1.x; keep the legacy renderer | OGRE-Next v3.0.0 with Metal, Linux GL3Plus later |
| Go/no-go | Go; conditional go; no-go; defer | Conditional go: start the engine-neutral renderer seam (R01–R12) and A12 now. Before the production OGRE backend reaches the game (from P02), check that the combined fixture plus a stand-in actor and weapon load fits the agreed GPU budget, using W08/W09-style per-feature timing. |
| Web policy | Keep the raylib/WebGL2 classic raycaster for web; drop the web build; wait for OGRE web support | Keep the classic raycaster for web as a separate target |
| Budgets | Accept A10 as proposed; accept with changes; defer | Accept A10 provisionally, with three changes: rebase every number on the A12 fixed-step recapture; make P1 "+5 % or +1 ms, whichever is larger" because run-to-run noise is 1.8–4.9 %; set P6 to a first frame of 1 s or less with an empty cache, and keep M4 as report-only until W-phase. |

## Recorded decisions

Recorded November 18, 2026 from the owner's answers in the session that prepared this packet.

| Decision | Owner's choice |
|---|---|
| Engine | **OGRE-Next v3.0.0 with Metal** on macOS first; Linux GL3Plus later. |
| Go/no-go | **Conditional go.** The renderer seam (R01–R12) and the A12 recapture may start now. New checkpoint P00 must pass before P02 or any later block adds OGRE to the game build: the S25 combined fixture plus stand-in actor and held-weapon loads must fit the accepted GPU budget with recorded headroom, otherwise the owner revisits this decision. |
| Web policy | **Drop the web build, at cutover.** Until V-phase cutover, `make web` stays buildable and the Vercel deployment stays live; P02's requirement that the web target builds still applies. V09 now retires the web target, the committed browser build and the Vercel deployment in the same release as V15. This differs from the recommendation to keep the classic raycaster for web. |
| Budgets | **A10 accepted with changes.** Every number is rebased on the A12 fixed-step recapture before V07 applies it. P1 becomes "no worse than the baseline median + 5 % or + 1 ms, whichever is larger". P6 becomes a first frame of 1 s or less with an empty shader cache. M4 stays report-only until W-phase. P2 (≤ 16.7 ms), P3 (≤ 20.0 ms), P4, P5 and M1–M3 stand as drafted. Measurement rule 1 also requires Low Power Mode off and an idle interval between runs. |

The plan's next step after a go is to create follow-up phase issues with acceptance criteria, starting with the renderer seam (#208).
