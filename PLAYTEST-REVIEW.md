# DEADZONE v12.101.0: Playtest review

**Verdict: 5.5 / 10. Not shippable as an award contender.**

The bones are good: sound-driven stealth, procedural maps, weather and time of day, floors, a helicopter that ropes in reinforcements. But I'd stop playing within an hour. The enemies look like naked mannequins. The reload animation is broken. Every hit stun-locks the enemy. A silent knife kill alerts the next room through a wall. Half the maps have nothing to do except kill everyone. Below is everything that has to change, worst first.

How this was tested:
- I built the game and rendered it headless under Xvfb with software GL, about 0.6 s a frame, so this is not real-time play.
- I captured 25 screenshots across all 9 maps, day, dusk and night, rain and fog, a kill, a blast, being hurt, a reload, stairs, the helicopter and the menus. They are in the session scratchpad, `shots/`.
- 5 code reviewers covered gunplay, AI, levels, UI and audio/stability. I checked the critical claims in the code myself.
- I did not hear any audio, because there is no sound device in the container.
- Anything already in an open GitHub issue is left out. That includes the 100+ `[Blind review]` issues and #721-#737.

---

## P0: Fix before anyone else plays it

| # | Problem | Where | Fix |
|---|---|---|---|
| 1 | **Enemies look like naked, barefoot, featureless mannequins** in daylight on 5 of 9 maps: tan or grey skin-tone bodies with no uniform, boots or face. Only the Office and Border soldiers read as soldiers. This goes beyond the boots in #731 and the silhouette in #732: at a glance the whole body looks unclothed. | screenshots `l0`, `l1`, `l4`, `l5`; soldier skin and uniform pipeline (`SoldierLooks.cpp`, `gfx/SoldierSkin.h`) | Make sure the uniform albedo and camo are always applied to the skinned mesh, ship boots and gloves, and add a test that every soldier type and look renders with a non-skin torso colour. |
| 2 | **The reload animation is broken.** The support hand floats about 20 cm away from the magazine well, a second set of fingers drifts in the lower-left corner, and the magwell is empty. | `reload.png`; `GameViewmodel.cpp` reload pose | Re-key the reload: the hand follows the magazine into the well, and no stray hand is drawn. Add a `--reload` screenshot at 0.25, 0.5 and 0.75 to review. |
| 3 | **Every hit stun-locks the target for 0.12 s and he can't shoot.** Any automatic weapon (fire delay ≤ 0.12 s) chains it, so a machine gunner eats 0.66 s of M4 fire and never shoots back. | `GameActors.cpp:1556`, gate at `:1437` | Stun only on hits of 30+ damage (0.05-0.25 s scaled), with a 0.5 s stun cooldown per enemy. Keep the visual flinch. |
| 4 | **A silent kill alerts everyone within 420 units through walls.** A knife or suppressed takedown puts the guard in the next room straight to Alert. That breaks the game's central stealth promise. | `GameActors.cpp:1656-1671` | Require line of sight, or let the sound model decide (the existing `enemyHears` path). Without line of sight, raise him to Suspicious at most. |
| 5 | **Difficulty doesn't change detection speed.** Recruit and Realism spot you just as fast. | `GameActors.cpp:443`; `Difficulty.h` | Add `detect` and `sightRange` scales to `difficulty::Scales` and apply them at `:443` and `:357`. |
| 6 | **Checkpoint retry can soft-lock a run.** It restores your exact state (12 HP, 0 medkits, no ammo) against a full garrison, and the map has no resupply. | `GameStages.cpp:366-433` | On retry, top up to a floor (health ≥ 60, 1 medkit, 2 magazines), or put a supply crate in each section's start room. |
| 7 | **The KIA screen's default button "CONTINUE" quits to the main menu.** Enter and pad B do the same. | `Menus.cpp:3377-3436` | Rename it MAIN MENU. Focus RETRY by default after a death, and make Esc/B do nothing on the death report. |
| 8 | **4 failing unit tests on `main`.** `make test` gives 760 tests, 4 failures. | `tests/test_main.cpp` | Fix them first, so every other change has a green baseline. |

## P1: Gunplay and feel (makes or breaks an FPS)

| # | Problem | Where | Fix |
|---|---|---|---|
| 9 | **Marksman rifles and big pistols make the assault rifles pointless.** M110, MK14, SVD and Deagle kill a 60 HP rifleman with one body hit. The MK14 can drop 5 men a second. | `Weapons.h:235-290`, `Balance.h:597` | Rifleman HP 75, or marksman rifle damage about 55 plus aim-down-sights bloom. Show **hits-to-kill** in the gunsmith. |
| 10 | **Knives kill anything from the front.** That includes an alert 160 HP machine gunner. | `GameCombat.cpp:582` | Insta-kill only from behind or on an Unaware/Suspicious target. A frontal stab on an alert soldier does 45-70. |
| 11 | **The shotgun pattern collapses into a horizontal line when aiming.** The vertical spread gets the aim tightening twice, and the pattern is square instead of round. | `GameCombat.cpp:386, 394-395, 461-464` | Compute the vertical spread from the base value, and use a polar distribution (`sqrt(u)`). |
| 12 | **The semi-auto shotguns strictly beat the pump.** | `Weapons.h:143, 265, 271` | Pump 20 per pellet. Semi-autos 9 per pellet and a 4.5° cone. |
| 13 | **The suppressor flips kill thresholds** (×0.85): a suppressed M9 does 59.5 against 60 HP. | `Balance.h:340` | Use ×0.95, or reduce range only. Round the damage. |
| 14 | **Headshots are inconsistent.** An M4 head hit (100) doesn't kill a 60 HP rifleman, but an AK-74 does. | `Balance.h:456` | Rifles 2.5× head damage, or base HP chosen so every rifle one-taps to the head. |
| 15 | **Hit feedback is weak.** There is no kill confirm in the default (realistic) HUD, and a shotgun stacks 9 ticks per shot. | `GameCombat.cpp:3415`, `GameFx.cpp:358` | One tick per shot, a distinct 2-note kill chirp, and a short flash of the target. |
| 16 | **The grenade blast is barely visible.** At 20 frames it is a faint orange haze, with no readable fireball, dust or debris. | `blast.png`; `effects/Blast.h` | A bigger, brighter flash, a dust ring, debris, a camera shake scaled by distance. |
| 17 | **The "hurt" lens effect looks like red lollipops** stuck to the screen. There is no damage-direction indicator. | `hurt.png`; `GameInjury.cpp` | Use soft edge vignettes and smears, plus a directional red arc toward the shooter. |
| 18 | **Pistols are laser-accurate.** An M9 is 6× tighter than an M4 from the hip. | `Weapons.h:165-171` | Pistol spread 0.25-0.5°, with more bloom per shot. |
| 19 | **Viewmodel recoil caps at 22 px**, so every automatic feels the same. | `GameCombat.cpp:488, 4111` | A spring model, with decay scaled by the gun's recoil. |
| 20 | **There is no armoured enemy, and HP never scales with stage.** | `GameWorld.cpp:183` | Add a HEAVY type (120 HP, vest, 1.5× head damage), more common in later stages. |

## P1: AI and stealth

| # | Problem | Where | Fix |
|---|---|---|---|
| 21 | **Radio calls overwrite a receiver's fresh knowledge** with a position up to 380 units off, even mid-fight. | `GameActors.cpp:1207-1213` | Skip receivers in Combat. Overwrite their last-known position only if it is older than the call. |
| 22 | **Flank and ambush routes plan against (0,0)** when the soldier only *heard* you. | `GameNav.cpp:106` | Use `threat = hasLkp ? lkp : heardPos`. |
| 23 | **Soldiers who have fought wander forever** and never go back to patrol. | `Awareness.cpp:99`, `GameActors.cpp:619` | After 60-120 s with nothing new, send them back to their post, still wary. |
| 24 | **One spotting by 5 guards costs 5 "detections"** on the stealth grade. | `GameActors.cpp:475` | Count once per engagement. |
| 25 | **No warning when you're being noticed off-screen.** | `GameActorRender.cpp:628` | An edge arrow and tint for any off-screen soldier whose sight meter is above 0.3. |
| 26 | **Ambushes use a last-known position of any age.** | `GameActors.cpp:746` | Add `&& e.lkpAge < 45`. |
| 27 | **Surrendered soldiers stand back up silently**, knowing exactly where you are. | `GameMorale.cpp:181-200` | Play a voice cue, and use the position where he last saw you. |
| 28 | **The camera alarm counts as player noise.** | `GameCameras.cpp:185` | Give the camera its own sound source id. |

## P1: Missions and levels

| # | Problem | Where | Fix |
|---|---|---|---|
| 29 | **5 of 9 maps (Compound, Warehouse, Office, Town, Complex) have no objectives.** You kill everyone and walk back. | `GameObjectives.cpp:20`, `GameStages.cpp:82` | Run `objective::pick` on single-section maps too (officer, intel, cache and laptop all work without gates). |
| 30 | **"HOLD THE LZ" is dead air**, up to 75 s of nothing. | `GameHeli.cpp:179`, `:444` | A final wave inbound to the landing zone. |
| 31 | **The extraction and landing zone aren't checked for reachability.** The landing zone can fall back to an indoor spot. | `GameStages.cpp:101-133` | Require the largest nav component, add an outdoor fallback, and a multi-seed test. |
| 32 | **Helicopter reinforcements ignore difficulty** (10, 17, 24 soldiers against a garrison of 4-7). "14 LEFT" counts soldiers still in a helicopter you can't see. | `Balance.h:652`, `GameStages.cpp:47, 484` | Scale the cargo by difficulty, and show "REINFORCEMENTS INBOUND". |
| 33 | **The goal doesn't change pay.** Optional intel ($300) pays more than a whole stage ($150). | `GameStages.cpp:262` | Pay per goal type. |
| 34 | **Stages can complete out of order.** An HVT section with no officer counts as done. | `GameStages.cpp:195, 305` | Complete only the current stage, and require that the officer existed. |
| 35 | **Objectives can spawn on top of each other**, or on the landing zone. | `GameObjectives.cpp:36-58` | At least 250 units between objectives. Keep the extraction distance check in the fallback. |
| 36 | **Little variety or reason to replay.** 4 goal kinds, the first is always Clear, and there are no modifiers or contracts. | `Objectives.h:48` | Add hostage rescue and hold-a-point goals, plus mission modifiers (no alarms, time limit). |

## P1: UI, controller, accessibility

| # | Problem | Where | Fix |
|---|---|---|---|
| 37 | **Small text drops its spaces.** It renders as "NOTYETCLEARED", "FREEROAM", "1SECTION", "Lethalblast.", "Softandlight. Looksthepart.", "ARMOR6%". Fonts at 9-12 px are too small at 1200 wide. | menu and banner screenshots; `Menus.cpp` `setFont(9..12)` | 13 px minimum for body text, and check the space advance of the Barlow atlas at small sizes. |
| 38 | **A controller can't finish the loadout, gunsmith or character tabs.** They are mouse-only. | `Menus.cpp:360-621` | A stick-driven cursor, or focus-grid navigation. |
| 39 | **Pad players see keyboard prompts** ("C CROUCHES"). | `Gamepad.h:91` (unused) | Add `promptName(action)`, using the pad button when the last input came from the pad. |
| 40 | **14 actions have no pad binding**, including fire mode, kick and holster, and the pad can't be rebound. | `Gamepad.h:117-136` | An LB-held modifier layer, plus pad rows on the KEYBINDS page. |
| 41 | **Tips are marked seen the instant they appear**, 3 are queued in the first 24 s, and they can't be replayed. | `GameStages.cpp:631-671` | Mark a tip seen after 3 s or once the action is done, add a REPLAY TIPS setting, and add tips for movement, lean, the backpack and kick. |
| 42 | **The default HUD shows no ammo, health or crosshair, and no lasting objective.** A new player is lost. | screenshots; `GameStagesRender.cpp:130` | Make the CLASSIC HUD the default for new profiles, or show the objective and magazine state on a key or on change. |
| 43 | **No captions, text-size or UI-scale settings.** | `Settings.h:75-105` | A caption mode (dialogue plus directional sound cues) and a HUD scale. |
| 44 | **The pause menu has no controls reference.** | `Menus.cpp:2589` | Add a CONTROLS item. |
| 45 | **Pad dead zones and curve are hard-coded.** | `Balance.h:873` | Add settings for both. |

## P2: Audio, stability, saves

| # | Problem | Where | Fix |
|---|---|---|---|
| 46 | **Profile save failures are silent**, and the dirty flag is cleared anyway, so XP and money are lost. | `Game.h:465-470` | Keep the flag set on failure, retry, and show "PROGRESS NOT SAVED". |
| 47 | **The save path falls back to the current directory without `HOME`**, which is normally unset on Windows. | `Profile.cpp:490`, `Settings.cpp:345` | Try `APPDATA`, `USERPROFILE` and `XDG_CONFIG_HOME`. |
| 48 | **Pausing doesn't pause audio.** | `Audio.h`, `main.cpp:469` | Add `Audio::setPaused`. |
| 49 | **The first "spotted" or death stinger can freeze the frame** with up to 4.5 s of inline synthesis when music is muted. | `Audio.cpp:1035, 984` | Start the jobs at init, and poll with `wait_for(0)`. |
| 50 | **Voice stealing hard-cuts the player's own gunshot** in a fight. | `Audio.cpp:463-474` | Steal the oldest or quietest voice, never the player's weapon, with a 5 ms fade. |
| 51 | **Quitting hangs on the music synthesis threads.** | `Audio.cpp:81, 989` | A cancel flag. |
| 52 | **Distance falloff steps at 80 units.** | `GameFx.cpp:228` | `pow(1 - max(0,d-80)/(range-80), 1.6)`. |
| 53 | **Every kill synthesises a tone on the main thread**, and that can crowd out the death stinger. | `GameFx.cpp:361` | Cache it, and reserve slots for stingers. |
| 54 | **Concurrent runs share one fixed `.tmp` save name**, and there is no `.bak`. | `SaveFile.h:14` | Add the pid to the temp name, and keep a `.bak` to fall back on. |
| 55 | **Rain allocates its vectors and calls `atan2` per drop, every frame.** | `GameScene.cpp:1411-1444` | Reuse the buffers, use a dot-product test, batch the draws. |

## P2: Visual polish seen in the screenshots

- **Two suns** in the daytime sky (`blast.png`, `l5_enemy.png`): the sun disc and a second bright disc beside it.
- The concrete T-wall slabs and containers are plain boxes. The cactus is a lumpy blob. The paving texture on Estate is visibly pixel-blocky up close.
- The viewmodel arm is a plain green cylinder with no sleeve detail, and the glove is blocky.
- The loadout weapon thumbnails are tiny and clipped (S&W 686, Desert Eagle). The weapon preview is untextured grey.
- The loadout reads "NO CAN FITTED". Say "NO SUPPRESSOR".
- `--frame-enemy` on Town faced a bare wall: the nearest enemy is chosen through walls. This only affects the screenshot tool.

---

## Suggested order of work
1. Fix the 4 failing tests (#8).
2. Fix the P0 items, #1-#7. They are the first-impression killers.
3. Gunplay balance pass, #9-#20, as one coherent change with a TTK table test.
4. AI fixes #21-#28. They are small and can each be a test-backed PR.
5. Objectives on single-section maps (#29), then the extraction wave (#30).
6. Text size (#37), the default HUD (#42), then controller parity (#38-#40).
7. Saves and audio (#46-#53).
