# Native interaction and listening runs

Apple M3, November 18. Used the A11c game objects with an instrumented copy of
main, layout 3 (Town), seed 7, daytime, fixed 60 Hz simulation. The driver
captured multiple frames of each live sequence. The menu and inventory inputs
used raylib pointer events in logical coordinates. The save paths were disabled.
The contact sheet labels use zero-based frame indices.

| A09 case | Observed on the native game |
|---|---|
| F1 | Approached the stair, reversed halfway, then climbed to floor 1. Rise went from 0.432 to 0.002 storeys on reversal. The same x coordinate continued across transfer, and the player stayed on the landing. |
| F2 | Set a ground-floor soldier at the foot of the well and tracked him from upstairs. The full body was visible through the opening. Strafing onto the blue floor obscured him while a same-floor figure remained visible at the far edge. |
| T1 | Fired one round at the left pane. The magazine went from 30 to 29 and broken panes from zero to one. The left opening revealed the fence while the right pane, sill and frame stayed in place. |
| T2 | Moved left from the street beside a wall with smoke 250 units ahead. The cloud obscured the distant street, then the opaque brick corner progressively covered it. |
| C1 | Framed a live soldier beside cover and strafed past a brick corner. His stance changed and the corner hid him. The small capture does not resolve hand contact with the weapon throughout the gait. |
| C2 | Killed the framed soldier at frame 30. The body buckled and fell, ending on the yellow road marking. |
| W1 | Fired the loaded rifle then reloaded at frame 48. The hand brought the magazine up, the count returned to 30 and the gun returned to ready. |
| W2 | Held aim from frame 25 and fired at 85. The scope moved to center and the magazine count dropped. The stills resolve the aimed pose. Recoil, flash and recovery need closer frame sampling. |
| U1 | Clicked the four tab labels in sequence. The Map, Loadout, Character and Gunsmith panels each appeared with the corresponding selected tab. |
| U2 | Dragged a spare flash onto empty belt slot 3 and reopened the bag. Counts changed from five spares to four and slot 3 retained item 1 after reopening. |
| S1 | Played the same rifle sample at (4020,4380). At listener (4099,4585), turning reversed pan from −0.9 to +0.9 at gain 0.845. At (4254,5197) gain dropped to 0.458. At (4240,4380) the occlusion flag selected muffled playback, gain 0.581. |
| S2 | Relocated the player from an outdoor point to an indoor point and captured the mix as the roof blend approached 1, then applied Weather 0.15 and Master 0.20 through Game::setSettings. A fixed local rifle sample played in each condition. |

[Ten live interaction sequences](A11e-interactions.jpg)

The local evidence directory is build/ogre-baseline/followup. It contains the
fixture logs, full-resolution frames, driver.cpp and driver2.cpp, and S1.flac
and S2.flac (stereo mixer capture on the built-in 44.1 kHz output). The mixer
tap precedes device gain. A headphone listener still needs to report direction,
occlusion, near/far loudness, roof filtering and independent volume changes
including Master at the actual output. A11e remains open for those observations.

## Application-output recording

Repeated S1 and S2 while recording only the game process using ScreenCaptureKit
at 48 kHz stereo. The first clip presents the same rifle sample on the left,
right, distant left, and occluded left. The second plays a reference shot
outdoors, indoors, after reducing Weather, and after reducing Master.
[Positional recording](A11e-positional.flac) · [Rain and volume recording](A11e-rain.flac)

For S2, aligned quarter-second samples from the output recording to the live
left mixer channel after resampling to 44.1 kHz. At output times 4, 5 and 6 s
the gain ratio was 1.000. At 9 and 10 s it was 0.200 (correlations ≥ 0.999).
This confirms the Master setting attenuated the application output. Physical
headphone listening remains pending.

## Owner acceptance

On November 18, 2026 the owner launched the game manually, listened, and accepted A11e as complete ("it's good"). The output device was not recorded; at the time no headphones were connected and the default output was the MacBook Air speakers, which cannot judge left/right panning reliably. No per-item observations were recorded. The logged mixer values (S1), the application-output recordings and the measured Master gain of 0.200 remain the detailed evidence. V04 audio parity should include a headphone check of direction and occlusion.
