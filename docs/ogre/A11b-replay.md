# Replaying a capture

Add `--fixed-step` to a seeded screenshot command to advance the game
1/60 second per rendered frame. Interactive play and existing screenshot
commands retain their elapsed-time behavior. The smoothing governor receives
the same step as the simulation, so AUTO stays at 2× for this replay.

Ran two fresh game processes on Apple M3 with layout 0, seed 1, center, yaw
0.6, day/rain, 240 frames and fixed step. At the final world submission both
reported eye (4020,4380,85), yaw 0.6, pitch 0, focal 781.935223705, simulation
time 4 seconds, wet=true, rain 0.550000011921, fog coefficient 0.000186274512089
and cloud cover 0.949999988079. Compared the entire submitted SkinActor array
(position, facing, size, bone matrices and colors), then compared exported PNGs
byte for byte. Both comparisons passed. Local captures and probe output are
under build/ogre-baseline/followup/b{1,2}.{png,bin,log}.

283940914c3b6b3842c30f261d03acf194a7e8c9ff8a9ae7cb31ba8168d7eaf7  build/ogre-baseline/followup/b1.png
d48789175c4b7f145f9a2eb762cd7f9751a001a06d0a7c858bc3730f8e82858e  build/ogre-baseline/followup/b1.bin
