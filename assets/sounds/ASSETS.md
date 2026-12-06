# Sound asset manifest

The three player_impact WAVs are original synthesized thumps made from a short descending sine and filtered noise (mono 16-bit, 22.05 kHz). Other files in this folder are mono, 16-bit, 44.1 kHz WAV. Since v11.16.0 every recorded sound except the enemy callouts comes
from api.openverse.org (freesound recordings). The per-file sources, authors and licences are in
[OPENVERSE_CREDITS.md](OPENVERSE_CREDITS.md); the licences are CC0 and CC-BY, and CC-BY needs that credit.
The game also builds a low-pass ("muffled") copy of every sample when it loads. That copy plays when a sound reaches the player through walls or doors.

## How the files are made

- `python3 -I tools/openverse_search.py` searches Openverse per sound role (`--list` shows the roles) and writes `tools/openverse/candidates.md`.
  The anonymous limit is 20 requests per minute and 200 per day; answers are cached in `tools/openverse/cache/` (gitignored).
- The chosen freesound ids are in `tools/fetch_openverse_sounds.py` (`PICKS`, `STEPS`, `GUN_SOURCES`).
  `uv run --no-project --with numpy python -I tools/fetch_openverse_sounds.py` downloads them (ffmpeg needed), cuts, fades and
  normalises every sound, cuts the footsteps at their onsets and writes the credits.
  `--report` prints the length and onset times of each source; a name prefix re-makes only those files.
- `tools/make_punchy_guns.py - tools/openverse/dl assets/sounds/real <before-dir>` builds the `gun_<class>_<in|out|far>_N` files
  from the downloads (`<before-dir>` is a copy of the previous `real/` folder, used only to match loudness).

## Where each sound is used

| File(s) | Used for |
|---|---|
| `real/gun_<class>_in_1..3`, `_out_1..3`, `_far_1..2` | Gunfire by class (`rifle`, `lmg`, `smg`, `pistol`, `revolver`, `shotgun`, `sniper`, `supp_rifle`, `supp_pistol`) with room (in), open-air (out) or distant (far) tails; the suppressed classes' far set is made from their `out_1..2` by `tools/make_supp_far.py`. Each class's `out_1` (and `rifle_far_1`) is also the single report its guns use where no class set applies |
| `../gun-reload` (also the first enemy reload), `enemy_reload_2`, `real/reload_pistol`, `real/shotgun_reload`, `real/shotgun_pump`, `real/shotgun_shell`, `mag_click`, `dry_fire_1..2`, `hit_marker_1..3` | Gun handling and hit feedback (`hit_marker_1..3` are three metal-tick recordings) |
| `real/reload_<family>_<event>_1..3` (events `magout`, `magin`, `boltrelease`) | Staged magazine reloads (#93) for `rifle` and `pistol`; `lmg`, `sniper` and `smg` may have their own sets, otherwise they borrow the rifle or pistol set at a lower pitch. The bolt release plays only on a reload from empty |
| `explosion`, `flashbang`, `tinnitus`, `throw_whoosh`, `thunder_far`, `thunder_close`, `rain_loop` | Grenades, flashbang (a firecracker bang with echo: no real flashbang recording found), the ringing after it, throws, weather. `rain_loop` is a seamless loop that replaces the synthesised rain bed |
| `door_open`, `door_kick`, `door_slam`, `glass_1..3`, `lock_click_1..3`, `lock_open` | Doors, breaking glass and lamps, lockpicking |
| `ambient_gust`, `ambient_aircraft`, `ambient_traffic` | Seamless loops for the passing masking events (#102), faded in and out by the game with the event |
| `pain_1..4`, `death_1..2`, `radio_static_1..3` | Enemy cries and radio squelch |
| `real/step_<surface>_1..5` | Footsteps on `concrete`, `gravel`, `grass`, `wood`, `metal`, `carpet`, `tile`, `puddle`; on an unknown surface `concrete_1..5` and `gravel_1` |
| `real/impact_<material>_1..3`, `real/ricochet_1..3` | Bullet impacts on `concrete`, `metal`, `wood`, `dirt` (#81), and the ricochet whine some hits on concrete or metal add |
| `ui_click`, `nvg_toggle`, `medkit`, `stage_clear` | Fire-selector/menu click, night-vision toggle (slowed for off), medkit finished, stage cleared and mission complete jingle |
| `vo_*` (12 lines) and `radio_*` (same 12) | Enemy callouts: male lines of [Voiceover pack (40+ lines)](https://opengameart.org/content/voiceover-pack-40-lines) (Kenney, CC0); the `radio_*` copies are band-limited, overdriven and mixed with static |

## How each event uses them

- **Enemy footsteps:** a random step clip with a random pitch from 0.82 to 1.02. Range is 1300 units running, 760 walking and 300 sneaking. At most three steps play per 0.25 s window.
- **Enemy gunfire:** the class set when near and in view, otherwise the far set. It is positional, so it pans with the bearing and falls off with distance.
- **Voices:** each enemy speaks at a slightly different pitch (0.90 to 1.08). There is a 4 s cooldown per enemy and a 0.7 s gap between any two callouts.
- **Through walls:** the muffled copy plays, at about 0.7x volume behind one wall and 0.4x behind two. Each closed door multiplies the volume by a further 0.7.
