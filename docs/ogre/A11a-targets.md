# Render targets on Apple M3

Repeated A06 on November 18 with the same arguments and a temporary probe in
Renderer::submit after ensureTargets. Checked allocated dimensions, the sample
count with each FBO bound, GetRenderWidth/Height, and the live CGL swap interval.

| Frames (1-based) | World color/depth | Scale | Resolved CPU readback | Retina drawable | Drawable MSAA | Swap interval |
|---|---|---|---|---|---|---|
| 1–42 | 2400 × 1600 | 2 | 1200 × 800 | 2400 × 1600 | 4× | 1 |
| 43–240 | 1200 × 800 | 1 | 1200 × 800 | 2400 × 1600 | 4× | 1 |

The world FBO reported GL_SAMPLES=0 (single-sample) at both scales. The shadow
texture is 2048 square. LensPass sizes its scene to the drawable and its bright
pass to half the logical dimensions (600 × 400). The switch frame depends on
load. Historical A06/A08 logs did not collect the governor trace.

The opaque Metal spike rendered directly into a fixed 2400 × 1600 single-sample
drawable in a 1200 × 800 point window. No intermediate resolve or adaptive
scaling. The live window reported vsync=0, interval=1 even with the creation
option vsync=true. The underlying CAMetalLayer reported displaySyncEnabled=1
and maximumDrawableCount=3 in s17/protocol.log. App submission intervals
cannot establish the displayed frame rate. S15 previously used a smaller 1800 × 1200 target.
The protocols therefore differ in both presentation and scene workload.

Local raw evidence is in build/ogre-baseline/followup/a.log and
~/Developer/deadzone-ogre-spike/s17/calibration.log. The Metal target query
reads Window::getTexture(), getSampleDescription(), getVSync() and getVSyncInterval().
