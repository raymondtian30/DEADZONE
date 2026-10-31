# Recorded sound credits (assets/sounds/real/)

Every file in `assets/sounds/real/` is derived from a CC0 (public domain) download whose OpenGameArt
page states "CC0" in its licence box (checked on 2026-10-31). No attribution is required; credit is given anyway.
`tools/process_real_sounds.py` (guns and footsteps) and `tools/process_handling_sounds.py` (reloads and pump) convert them to mono 16-bit 44.1 kHz WAV, trims the lead-in, fades the tail, peak
normalises, and (for `_far_`) low-passes at 1.8 kHz and lowers the level. Nothing else is changed.

| Files | Source URL | Author | Licence |
|---|---|---|---|
| `gun_<class>_in_N`, `_out_N`, `_far_N` for rifle, lmg, smg, pistol, revolver, shotgun, sniper (near-mic takes for `in`, mid-distance takes for `out` and `far`) | https://opengameart.org/content/the-free-firearm-sound-library (download "Prepared SFX Library.7z"; home page http://freefirearmsfx.com) | The Free Firearm Sound Library team (uploaded to OpenGameArt by bart) | CC0 |
| `step_concrete_1..5` (Stone) and `step_grass_1..5` (Sand, which the page says "sounds like grass too") | https://opengameart.org/content/fantozzis-footsteps-grasssand-stone | Fantozzi (freesound.org pack 10338; uploaded by qubodup) | CC0 |
| `step_metal_1..5` | https://opengameart.org/content/metal-footsteps-on-concrete | thimras | CC0 |
| `step_wood_1..5` (cut from one walking recording) | https://opengameart.org/content/steps-in-wood-floor | mikeask | CC0 |
| `step_puddle_1..2` (water splashes, used as puddle steps) | https://opengameart.org/content/water-splash-and-sand-footsteps | peludo | CC0 |
| `reload_pistol` (pistol, machine pistol and SMG reloads: magazine out, magazine in, slide racked) | https://opengameart.org/content/handgun-reload-sound-effect (`reload.wav`) | zer0_sol | CC0 |
| `shotgun_pump` (Rack) and `shotgun_reload` (Shell in Chamber), replacing the toy-shotgun clips | https://opengameart.org/content/shotgun-reload-sound-effects (`shotgunsounds.zip`) | zer0_sol | CC0 |

Gun source clips per class (library file names): rifle AR-15 `D_32P`/`D_24P` and SKS `U_14P`/`U_19P`; lmg AK-47 `C_28P`/`C_31P`;
smg Carl Gustav M45 `G_31P`/`G_20P` and PPSh `P_30P`/`P_16P`; pistol Walther PPQ `X_39P`/`X_31P` and 1911 `A_42P`/`A_34P`;
revolver S&W 642 `V_27P`/`V_22P` and Ruger Single Six `S_14P`/`S_11P`; shotgun Benelli Nova `O_21P`/`O_17P` and Winchester Model 12
`K_22P`/`K_17P`; sniper Tikka T3 `W_29P`/`W_24P` and Mosin Nagant `M_21P`/`M_26P`.

Not covered by a recording (the synthesised sounds in `assets/sounds/` stay in use): suppressed rifle and pistol, footsteps on
gravel, carpet and tile, and all non-gun effects. The older samples listed in `ASSETS.md` keep their own credits.

Checked and rejected (2026-10-31): "Silencers - By EmoPreben" (CC0, but the page says the ten sounds are recorded with the author's
voice, so they are not realistic suppressed shots) and "Handling Guns", "2 metal weapon clicks" and "Shotgun Shoot + Reload"
(CC-BY-SA or CC-BY, not CC0). No CC0 recording of a suppressed rifle or pistol, a dry-fire click, an ejected shell casing, a
bullet whizz or a bullet impact turned up on OpenGameArt, so those stay synthesised (or silent).
