# V16 · macOS cutover matrix

Ran `bash build/v16/matrix.sh` on macOS with the pinned Metal and GL3Plus build trees. All 13 steps exited 0. The separate comparison also exited 0.

| Check | Result |
| --- | --- |
| Builds | Legacy game, OGRE Metal, OGRE GL3Plus and all three legacy viewers built. |
| Distribution | `make ogre-package` staged the macOS app. |
| Screenshot paths | Direct legacy, direct Metal, legacy with `--renderer ogre`, and OGRE with `--classic` each wrote a PNG. Direct and forwarded Metal PNGs were byte-identical. |
| GL3Plus fog on macOS | F01 fog check passed. |
| Gun viewers | Both renderers wrote hip, aimed and side views for weapon 0. |
| Fixed-step captures | Both backends captured Compound and Town in daylight and clear weather (4 frames saved). |

`/usr/bin/python3 tools/ogre_compare.py --run build/v16/cap --out build/v16/compare` compared two pairs with zero flags and no annotations.

| Layout | OGRE / legacy mean luma | Edges matched | Best shift (px) |
| --- | ---: | ---: | --- |
| Compound | 0.970 | 0.978 | (0, 0) |
| Town | 0.912 | 0.909 | (0, 0) |

The matrix used scripted, display-backed captures. Linux runtime and the owner play/listen session remain open.
