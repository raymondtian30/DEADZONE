# Metal Canvas verification

With the P02 environment set, run `make ogre-canvas-test` on the Mac with a display. Set `CANVAS_PYTHON` to a Python interpreter with Pillow. The target rebuilds the Metal executable, compares font metrics with raylib and writes the following captures under `build/`.

| Capture | Check |
| --- | --- |
| canvas-state.png | A translated, rotated and scaled half-opacity triangle ends at the logical scissor boundaries. The sampled overlap matches source-over blending on the sRGB drawable. |
| canvas-shapes.png | Shared Canvas tessellation for fills, outlines, round caps and gradients. A four-color image and its filtered region exercise orientation, transparency and clipping. |
| canvas-text.png | The menu's map heading, centered weather and hearing labels, and range and zoom readouts use the same Canvas calls in the Metal and raylib fixtures. |
| canvas-text-1x.png | One logical unit per drawable pixel exercises 1× font rasterization on the Retina display. |

The workspace listener submits Canvas after the world pass on OGRE's current command buffer. P06 readback captures the finished frame. Each font size and weight owns a padded atlas. Canvas rebuilds its font cache when the logical-to-drawable scale changes. Text batches preserve submission order and combine adjacent glyphs sharing the same texture and scissor.

On the 2400 × 1600 drawable the menu and HUD text matched the legacy ink bounds at both 1× and native 2×. The sum of absolute glyph coverage differences, divided by the reference coverage, was 0.175% and 0.110% respectively after decoding sRGB. The fixture draws representative labels. P11 connects the HUD and menu screens.
