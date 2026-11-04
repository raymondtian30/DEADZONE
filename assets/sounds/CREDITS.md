# Recorded sound credits (assets/sounds/real/)

Every file in `assets/sounds/real/` is derived from a CC0 (public domain) download whose OpenGameArt or
freesound.org page states "CC0" / "Creative Commons 0" in its licence box (checked on 2026-10-31). No attribution
is required; credit is given anyway. All output is mono 16-bit 44.1 kHz WAV.

- `tools/process_real_sounds.py` (footsteps) and `tools/process_handling_sounds.py` (reloads and pump) trim the lead-in,
  fade the tail and peak normalise. Nothing else is changed.
- `tools/make_punchy_guns.py` builds every `gun_*` file (including the suppressed ones) with a layered mix:
  one single shot is cut from the recording; a 2.2 kHz high-passed copy of its first ~20 ms is layered back as the
  crack; the body is band-limited (150 Hz - 7..10 kHz, -2.5 dB at 400 Hz, presence at 2.8 kHz); the thump is the
  recording's own < 220 Hz band peaked at a class frequency and gated, plus a synthetic falling-sine sub kick, scaled
  so 30-150 Hz is a fixed share of the first 150 ms per class; parallel tanh saturation and a 3 ms-attack compressor
  glue body and thump; a recorded bolt clack (below) is mixed in quietly 6-25 ms after the shot (loud for suppressed
  guns); then the tail: a synthetic room (early slap, 0.3-0.6 s) for `in`, sparse far-wall echoes and a diffuse tail
  added to the mid-distance take for `out`, a 24 dB/oct low-pass at 1.3 kHz with a long low rolling tail for `far`.
  Each file is gain-matched to the loudness (roughly K-weighted RMS of the first 0.4 s) of the file it replaced and
  limited at -1 dBFS; suppressed files are held 4 dB under the unsuppressed class. Files are shorter than before
  (in 0.32-0.9 s, out 0.45-1.4 s, far 1.3-1.9 s) so automatic fire does not pile up.
- The freesound files were downloaded as the site's HQ previews (Ogg Vorbis, about 192 kbit/s; the originals need a
  login), then decoded with ffmpeg.

| Files | Source URL | Author | Licence |
|---|---|---|---|
| `gun_<class>_in_N`, `_out_N`, `_far_N` for rifle, lmg, smg, pistol, revolver, shotgun, sniper (near-mic takes for `in`, mid-distance takes for `out` and `far`) | https://opengameart.org/content/the-free-firearm-sound-library (download "Prepared SFX Library.7z"; home page http://freefirearmsfx.com) | The Free Firearm Sound Library team (uploaded to OpenGameArt by bart) | CC0 |
| `gun_supp_pistol_in_1`, `_in_3`, `_out_1` (SIG P226, suppressed, 9 mm, shots 1-3) | https://freesound.org/people/areniporgen/sounds/828790/ | areniporgen | CC0 |
| `gun_supp_pistol_in_2` (Springfield 1911 Operator, suppressed) | https://freesound.org/people/areniporgen/sounds/827945/ | areniporgen | CC0 |
| `gun_supp_pistol_out_2` (FN FNX-45 with SilencerCo Osprey) | https://freesound.org/people/areniporgen/sounds/693855/ | areniporgen | CC0 |
| `gun_supp_pistol_out_3` ("S20-30 Pistol shots with silencer", vintage 35 mm optical library) | https://freesound.org/people/craigsmith/sounds/675677/ | craigsmith | CC0 |
| `gun_supp_rifle_in_1`, `_out_1` (H&K MP7, suppressed, semi and auto) | https://freesound.org/people/areniporgen/sounds/732250/ | areniporgen | CC0 |
| `gun_supp_rifle_in_2`, `_out_2` (XM2010 suppressed sniper rifle; audio from a US Government video, public domain) | https://freesound.org/people/qubodup/sounds/182815/ | qubodup | CC0 |
| `gun_supp_rifle_in_3`, `_out_3` (army sniper training, shots with suppressor; US Government video, public domain) | https://freesound.org/people/qubodup/sounds/184360/ | qubodup | CC0 |
| `gun_rifle_far_2`, `gun_lmg_far_2` (AR-15 recorded from about 50 yards, natural echo) | https://freesound.org/people/michorvath/sounds/427597/ | michorvath | CC0 |
| bolt / action clack layer mixed into every non-far gun file (four clacks of a Mosin Nagant bolt cycle) | https://freesound.org/people/Zott820/sounds/370345/ | Zott820 | CC0 |
| bolt / action clack layer (two clacks, "S25-15 Cocking bolt-action rifle; indoors") | https://freesound.org/people/craigsmith/sounds/675628/ | craigsmith | CC0 |
| `step_concrete_1..5` (Stone) and `step_grass_1..5` (Sand, which the page says "sounds like grass too") | https://opengameart.org/content/fantozzis-footsteps-grasssand-stone | Fantozzi (freesound.org pack 10338; uploaded by qubodup) | CC0 |
| `step_metal_1..5` | https://opengameart.org/content/metal-footsteps-on-concrete | thimras | CC0 |
| `step_wood_1..5` (cut from one walking recording) | https://opengameart.org/content/steps-in-wood-floor | mikeask | CC0 |
| `step_puddle_1..2` (water splashes, used as puddle steps) | https://opengameart.org/content/water-splash-and-sand-footsteps | peludo | CC0 |
| `reload_pistol` (pistol, machine pistol and SMG reloads: magazine out, magazine in, slide racked) | https://opengameart.org/content/handgun-reload-sound-effect (`reload.wav`) | zer0_sol | CC0 |
| `shotgun_pump` (Rack) and `shotgun_reload` (Shell in Chamber), replacing the toy-shotgun clips; `shotgun_shell` is the first 0.38 s of `shotgun_reload` (one shell going in) | https://opengameart.org/content/shotgun-reload-sound-effects (`shotgunsounds.zip`) | zer0_sol | CC0 |

Gun source clips per class (library file names): rifle AR-15 `D_32P`/`D_24P` and SKS `U_14P`/`U_19P`; lmg AK-47 `C_28P`/`C_31P`;
smg Carl Gustav M45 `G_31P`/`G_20P` and PPSh `P_30P`/`P_16P`; pistol Walther PPQ `X_39P`/`X_31P` and 1911 `A_42P`/`A_34P`;
revolver S&W 642 `V_27P`/`V_22P` and Ruger Single Six `S_14P`/`S_11P`; shotgun Benelli Nova `O_21P`/`O_17P` and Winchester Model 12
`K_22P`/`K_17P`; sniper Tikka T3 `W_29P`/`W_24P` and Mosin Nagant `M_21P`/`M_26P`. Third variants (added with
`make_punchy_guns.py`): rifle AR-15 shot 2, lmg AK-47 shots 2-3 (`C_28P`) and the first shots of the `C_34P` bursts,
smg Carl Gustav shot 2, pistol Bersa .380 `F_47P`/`F_41P`, revolver S&W 642 shot 2, shotgun Charles Daly `H_21P`/`H_16P`,
sniper Springfield 1917 `B_24P`/`B_16P`.

Not covered by a recording (the synthesised sounds in `assets/sounds/` stay in use): footsteps on
gravel, carpet and tile, and all non-gun effects. The sub "kick" and the room / echo tails in the gun files are synthesised.

Checked and rejected (2026-11-01, freesound CC0 filter): "Silenced Pistol Layered" (Paul368), "Pistol - perfect shot with
silencer" (TILIADESIGN), "Silenced Gunshot" 1-4 and "Distant Gunshot" 1-4 (morganpurkis), "Assault rifle suppressor
gunshot" (SubwaySandwitch420) and "Silenced SMG Three-Shot Burst" (qubodup): all CC0 but designed from claps, mic thwacks,
blank guns or layered libraries, not real suppressed or distant shots. "MacMillan Tac-50 Suppressed" (areniporgen, CC0,
real) was skipped as a .50 BMG is far heavier than any suppressed gun in the game. Sonniss GDC bundles were not used
(royalty-free but not CC0, no redistribution in a repo). The older samples listed in `ASSETS.md` keep their own credits.

Checked and rejected (2026-10-31): "Silencers - By EmoPreben" (CC0, but the page says the ten sounds are recorded with the author's
voice, so they are not realistic suppressed shots) and "Handling Guns", "2 metal weapon clicks" and "Shotgun Shoot + Reload"
(CC-BY-SA or CC-BY, not CC0). No CC0 recording of a suppressed rifle or pistol, a dry-fire click, an ejected shell casing, a
bullet whizz or a bullet impact turned up on OpenGameArt, so those stay synthesised (or silent).
