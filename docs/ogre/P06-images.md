# Metal images and composed-frame capture

With the P02 environment set, run `make ogre ogre-images-test` and
`build/fpsgame-ogre --screenshot build/frame.png`. The executable renders one
frame and exits. PNG and JPEG decoding uses the stb headers in the pinned engine
checkout. Images are tightly packed top-down RGBA8. PNG export writes a sibling
temporary file and renames it after the stream closes successfully.

Capture enables downloads before rendering. OGRE calls the frame listener after
all compositor workspaces have drawn and before it swaps the window. The window
owns the drawable throughout the synchronous Image2 download. The adapter copies
rows using the downloaded pitch and converts BGRA to RGBA. After presentation
it removes the listener and restores the normal framebuffer-only mode.

The 2 × 2 codec check preserved every byte of four different RGBA corners,
including RGB under zero alpha. It also decoded a game PNG and JPEG, rejected
invalid image data and rejected an inconsistent pixel buffer.

The native entry point exported the 2400 × 1600 placeholder as RGBA
(89, 108, 121, 255). A separate live run linked the same adapters to the S25
combined scene. After an intentionally failed export it rendered an ordinary
frame, captured again and wrote a valid PNG. Visual inspection showed the car on
the left, the tall cabinet on the right and sky above both. Against the S25
window capture cropped to its content area, the mean absolute difference in each
RGB channel was below 0.021 on the 0–255 scale. Local artifacts are
`build/P06-frame.png` and `build/P06-composed.png`. P16 covers the HUD and
the full game screenshot flags.
