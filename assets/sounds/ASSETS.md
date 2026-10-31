# Sound asset manifest

All files in this folder are mono, 16-bit, 44.1 kHz WAV. They were made from
the downloads listed below by `tools/process_sounds.py`, which converts the
format and trims and normalises each sound. It also splits long recordings and
derives the radio and distant variants.
Every source is **CC0 (public domain)**. No attribution is required, but credit is given here anyway.
The game also builds a low-pass ("muffled") copy of every sample when it loads.
That copy plays when a sound reaches the player through walls or closed doors.

| File(s) | Used for | Source (author) | Licence |
|---|---|---|---|
| `step_1` … `step_6` | Player and enemy footsteps. Volume, range and pitch vary with gait. | [Footsteps](https://opengameart.org/content/footsteps-0) (GboxMikeFozzy) | CC0 |
| `pistol_shot` | Player pistol | `22 Pistol.wav` from [Gunshots](https://opengameart.org/content/gunshots) (kurt) | CC0 |
| `suppressed_shot` | Player rifle with suppressor | [Hollywood style pistol silencer](https://opengameart.org/content/hollywood-style-pistol-silencer-sound-effect) (bart) | CC0 |
| `gunshot_far` | Distant or occluded enemy gunfire | Derived: low-pass of the project's existing `assets/gunshot.wav` | project asset |
| `enemy_reload_1`, `enemy_reload_2` | Enemy reloads (positional) | `gunreload1.wav` and `assaultriflereload1.wav` from [Gun reload sounds](https://opengameart.org/content/gun-reload-sounds) (SpringySpringo) | CC0 |
| `mag_click` | Suppressor seated / removed | `gun_reload.1.ogg` from [2 gun reloads](https://opengameart.org/content/2-gun-reloads) (StarNinjas) | CC0 |
| `explosion` | Frag grenade | [Explosion](https://opengameart.org/content/explosion-0) (TinyWorlds) | CC0 |
| `door_open` | Doors opened by enemies or quietly by the player | `door_open_01.ogg` from [100 CC0 metal and wood SFX](https://opengameart.org/content/100-cc0-metal-and-wood-sfx) (rubberduck) | CC0 |
| `door_kick` | Kicking a door | `wood_slam_01.ogg` from the same pack (rubberduck) | CC0 |
| `door_slam` | A kicked door hitting its stop | `door.1.ogg` from [4 door closes](https://opengameart.org/content/4-door-closes) (StarNinjas) | CC0 |
| `pain_1` … `pain_4`, `death_1`, `death_2` | Enemy hit and death cries | Clips cut from [Grunts: male death and pain](https://opengameart.org/content/grunts-male-death-and-pain) (thebardofblasphemy) | CC0 |
| `radio_static_1` … `radio_static_3` | Radio squelch on enemy radios | Excerpts of [Radio noise 1](https://opengameart.org/content/radio-noise-1) (Kresiek The Furry) | CC0 |
| `vo_target_engaged`, `vo_call_for_backup`, `vo_cover_me`, `vo_go_go_go`, `vo_hold`, `vo_look_out`, `vo_reloading`, `vo_suppressing_fire`, `vo_watch_my_back`, `vo_get_down`, `vo_medic`, `vo_target_destroyed` | Enemy callouts shouted from their position | Male lines of [Voiceover pack (40+ lines)](https://opengameart.org/content/voiceover-pack-40-lines) (Kenney) | CC0 |
| `radio_*` (same twelve names) | The same callouts heard over a squad mate's radio | Derived from the `vo_*` lines: band-limited to 420–2600 Hz, overdriven and mixed with static | CC0 |

The player's rifle shot and reload live in `assets/` itself, made by `tools/process_player_sounds.py`:

| File | Used for | Source (author) | Licence |
|---|---|---|---|
| `gunshot.wav` | Player rifle shot (and the near enemy shot) | [Random gunfire SFX](https://opengameart.org/content/random-gunfire-sfx) (iamoneabe), layered with a slowed, low-passed copy and echoes | CC0 |
| `gun-reload.wav` | Player reload | `assaultriflereload1.wav` from [Gun reload sounds](https://opengameart.org/content/gun-reload-sounds) (SpringySpringo) | CC0 |

The older `gunshot_far` was derived from the previous, unattributed `gunshot.wav` and is the only sample here without a recorded web origin.
| `flashbang` | Flashbang detonation | [Flash bang sound](https://opengameart.org/content/flash-bang-sound) (teeeece), first 3.6 s | CC0 |
| `shotgun_shot`, `sniper_shot`, `revolver_shot` | Pump shotgun, sniper rifle and revolver reports | Derived from [Random gunfire SFX](https://opengameart.org/content/random-gunfire-sfx) (iamoneabe): pitched down, low-passed and given echoes | CC0 |
| `smg_shot` | MP5 and machine pistol | Derived from `22 Pistol.wav` ([Gunshots](https://opengameart.org/content/gunshots), kurt): pitched up and shortened | CC0 |
| `shotgun_pump`, `shotgun_reload` | Pump action and shotgun reload | [Toy double barrel shotgun sounds](https://opengameart.org/content/toy-double-barrel-shotgun-sounds) (JumboSizedFish) | CC0 |
| `thunder_far`, `thunder_close` | Thunder after lightning | Derived from the `explosion` recording ([Explosion](https://opengameart.org/content/explosion-0), TinyWorlds): slowed, low-passed and echoed | CC0 |
| `tinnitus`, `throw_whoosh` | Ringing after a flashbang; pin-pull and throw | Synthesised by `tools/process_sounds.py` (no third-party source) | project asset |

## Synthesised sounds (no third-party audio)

| File(s) | Used for | Made by |
|---|---|---|
| `gun_<class>_in_1..3`, `gun_<class>_out_1..3` | Player and enemy gunfire with room (in) or open-air (out) reverb. Classes: `rifle`, `lmg`, `smg`, `pistol`, `revolver`, `shotgun`, `sniper`, `supp_rifle`, `supp_pistol` | `tools/make_gun_sounds.py` |
| `gun_<class>_far_1..2` | Distant enemy gunfire (not for the suppressed classes) | same |
| `step_<surface>_1..5` | Footsteps on `concrete`, `gravel`, `grass`, `wood`, `metal`, `carpet`, `tile`, `puddle` | `tools/make_step_sounds.py` |
| `hit_marker_1..3`, `dry_fire_1..2`, `glass_1..3`, `lock_click_1..3`, `lock_open` | Bullet-hit feedback, selector click, window and lamp breakage, lockpicking | `tools/make_gun_sounds.py` |

`python3 tools/make_gun_sounds.py assets/sounds` and `python3 tools/make_step_sounds.py assets/sounds` regenerate them (seeded per file name, so the output is identical every run); `python3 tools/check_sounds.py assets/sounds` prints peak, RMS, spectral centroid and decay time for each. The older `gunshot.wav`, `pistol_shot`, `smg_shot`, `shotgun_shot`, `sniper_shot`, `revolver_shot`, `suppressed_shot`, `gunshot_far` and `step_1..6` stay as the fallback if a synthesised set fails to load.

## How each event uses them

- **Enemy footsteps:** a random `step_*` clip with a random pitch from 0.82 to 1.02. Range is 1300 units running, 760 walking and 300 sneaking. At most three steps play per 0.25 s window, so a squad running past stays readable.
- **Enemy gunfire:** `gunshot.wav` when near and in view, otherwise `gunshot_far`. It is positional, so it pans with the bearing and falls off with distance.
- **Voices:** each enemy speaks at a slightly different pitch (0.90 to 1.08). There is a 4 s cooldown per enemy and a 0.7 s gap between any two callouts.
- **Through walls:** the muffled copy plays, at about 0.7× volume behind one wall and 0.4× behind two. Each closed door multiplies the volume by a further 0.7.

## Not covered by a sample

The rain loop is generated in code (`Audio::setRain`). Menu clicks, the night-vision toggle, medkit chimes, stage jingles and alarm blips are short synthesised tones.
