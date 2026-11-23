# V06 · Headless results and the split target's dependencies

V05's full run of `build/tests` passed (483 tests, 4610545 checks, 0 failures; [record](V05-headless-tests.md)). This
block checks that the suite gets there without OGRE, a GPU, a window or an audio device.

## What the binary links

`otool -L build/tests`:

```
/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio
/System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox
/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
/usr/lib/libc++.1.dylib
/usr/lib/libSystem.B.dylib
```

No OGRE library, no Metal, OpenGL, Cocoa, IOKit, QuartzCore or raylib. Of the 230 undefined symbols (`nm -u`), none
is an OGRE, Metal (`MTL`), OpenGL (`gl*`, `CGL*`, `NSOpenGL*`), raylib (`InitWindow`, `rl*`) or SDL symbol; all are
C/C++ runtime and libSystem. The three audio frameworks come with the miniaudio objects (`build/audio/Audio.o`,
`MiniDevice.o`), which the simulation's sound bookkeeping is linked against.

## Nothing initialises audio or graphics at run time

miniaudio is statically linked, so linking alone does not prove it stays idle. The whole suite was run again under
lldb with breakpoints on every entry that would open a device or a GPU context
([lldb output](V06-lldb.txt)):

| Breakpoint | Resolved in | Hits |
| --- | --- | ---: |
| `ma_context_init` | `tests` | 0 |
| `ma_device_init` | `tests` | 0 |
| `ma_engine_init` | `tests` | 0 |
| `AudioComponentInstanceNew` | AudioToolboxCore | 0 |
| `AudioObjectGetPropertyData` | CoreAudio | 0 |
| `MTLCreateSystemDefaultDevice` | Metal (never loaded) | 0 |
| `CGLChoosePixelFormat` | OpenGL (never loaded) | 0 |

The process ran to the end without stopping: `Process exited with status = 0`, and the suite printed
`483 tests, 4610545 checks, 0 failures` (1359 s wall under the debugger, run alongside a capture batch).

## Result

The split target's tests pass without OGRE or GPU initialisation and without opening an audio device. No failures, so
no repair blocks. Outside the split target, `build/uitests` and `build/soundtests` still link raylib; they are not part
of this block (V15 decides what remains of legacy).
