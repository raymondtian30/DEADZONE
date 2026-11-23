# A09 · Behavior fixtures for renderer parity

These are specifications for later comparison on the current and candidate builds.
Record the game revision, layout, seed, settings and inputs on each run. Use the
same save/loadout on both builds for interactive checks. Record each fixture as
observed, different, or unexercised, with its screenshot pair, video or listening
notes. A08's fixed-camera images cover the world matrix. The scenarios below
also exercise motion, interaction or sound.

For paired stills, run from the repo root and give each variant its own PNG.
For example, compare the two fixed reload phases in W1 with:

```sh
mkdir -p build/ogre-fixtures
for phase in 0.25 0.75; do
  build/fpsgame --screenshot "build/ogre-fixtures/W1-$phase.png" \
    --layout 3 --seed 7 --time 0 --weather 0 --primary 0 --reload "$phase" --frames 2
done
```

Use the same common arguments for the other stills, replacing the weapon and
reload options with the flags in the row. For manual movement, menu input and
listening, start an interactive session with the same map and environment.
Save the starting position and yaw for each pair. Confirm landmarks (staircase,
window, actor) are visible before comparing images. If a seed misses a required
feature, record a suitable one on the baseline and reuse it on the candidate.
[CLI and screenshot options](A03-cli-checklist.md)

| ID | Setup and action | Observable expected result |
| --- | --- | --- |
| F1 · Stair transition | Compare `--stairs` and `--floor` stills. In play, walk halfway up a flight, reverse, then climb to its landing. Record the approach through the return trip. | Treads rise into an open stairwell. Eye height changes progressively, reverses on descent and meets the destination landing without a sideways jump or an immediate transfer back. |
| F2 · Floor occlusion | From a landing, follow a soldier on the floor below through the open well. Move sideways until solid floor covers the sightline. | The soldier is visible through the opening. The slab covers the parts of the body behind it. An actor on the viewer's floor remains visible above that floor. |
| T1 · Window pane | Frame a two-storey building with `--outside`. Compare the same view with `--shatter`. In play, break an intact pane at window height. | The intact glass shows the room or street beyond it with a tint/reflection. Shattering opens the affected pane, while the frame, sill and untouched panes remain in place. |
| T2 · Smoke and cover | Use `--smoke 250` from an open position with a wall edge in frame. In play, move so the wall passes between the camera and cloud. | The cloud obscures background detail. The foreground wall remains visible where it covers the smoke. |
| C1 · Live soldier | Use `--frame-enemy` to establish a reference. In play, observe a moving soldier near low cover and from the side. | Limbs change pose through the gait, feet meet the ground, the weapon follows the hands, and foreground cover hides the overlapping body region. |
| C2 · Ragdoll | Compare `--frame-enemy --frames 30` with `--frame-enemy --kill --frames 30`. In play, watch a downed soldier settle. | The standing body is replaced by a falling articulated body. It comes to rest against ground or cover and ceases its walking cycle. |
| W1 · Reload | Capture the two reload phases in the command above. In play, fire and reload the same magazine-fed rifle. | The supporting hand and magazine occupy different positions at the two phases. The magazine seats before the final rack when applicable, and the weapon returns to its ready pose. |
| W2 · Sight picture | With the same rifle and camera, compare hip and `--aim` stills at 120 frames. Then fire while aimed (`--aim --fire`). | Aiming brings the sights toward screen center and changes framing. During fire the weapon cycles and recoil/flash occurs, then the view settles. Use the baseline sight alignment for comparison. |
| U1 · Menu tabs and pointer | Capture `--menu --tab 0` through tab 3. In the interactive menu click the four corresponding tab labels in turn. | The highlighted tab and visible Map, Loadout, Character or Gunsmith panel agree. A pointer on a label selects that tab at the tested display scale. |
| U2 · Backpack round trip | Use `--pack` for a still. In play, bring a spare utility and an empty belt slot, open the backpack, move that utility to the belt, close and reopen. | The selected slot shows the item, the spare count decreases by one and the same item is still equipped after reopening. |
| S1 · Positional sound | Using headphones and a stationary sound source such as another soldier firing, turn so the source alternates between the left and right sides. Compare near/far positions and an intervening solid wall. | The perceived direction follows the source relative to the listener. A more distant shot is quieter and an obstructed shot sounds muffled. Record the listening device, relative positions and what was heard. |
| S2 · Rain and volume controls | Start a rainy mission. Listen outdoors, walk under a roof, then vary Weather Volume and Master Volume separately while rain and a non-weather sound are audible. | The outdoor rain bed continues between frames and softens indoors. Lowering Weather Volume attenuates the rain independently. Lowering Master Volume reduces both rain and the other sound. |

The expectations follow current [scene composition](../../src/game/GameScene.cpp),
[stair positioning](../../src/game/GameLevels.cpp), [screen/input handling](../../src/main.cpp),
[inventory interactions](../../src/ui/InventoryScreen.cpp) and
[audio playback](../../src/audio/Audio.cpp). Existing [headless tests](../../tests/test_main.cpp)
include `stairs_change_floors_in_place_without_a_jump`,
`a_floor_hides_a_soldier_on_another_floor_but_not_one_on_it`,
`gpu_world_mesh_opens_broken_window_panes`, `a_killed_soldier_crumples_and_his_body_rests`,
`reload_animation_moves_the_hand_and_the_magazine`,
`backpack_belt_slots_take_equip_unequip_swap_and_drop` and
`positional_audio_pans_and_attenuates`. For each later run, use one record per fixture and retain the observed
result alongside the expected result.

| Fixture ID | Revision, layout/seed and setup | Observed result | Screenshot, video or listening notes | Disposition |
| --- | --- | --- | --- | --- |
| | | | | Unexercised |
