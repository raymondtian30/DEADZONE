# V11 · Linux runtime evidence (deferred)

**Deferred: no Linux machine (owner, 2026-11-23). Tracked with F06c and V10 in
[#238](https://github.com/raymondtian30/DEADZONE/issues/238).** Rendering, input, screenshots and audio need the V10
build running on a Linux desktop; nothing here can be exercised on this Mac (cross-compilation does not count).

When a host is available, after V10:

- **Rendering:** the A07 world cases through `tools/ogre_capture.py --backend ogre` on the Linux build, compared
  with the Metal frames (`tools/ogre_compare.py --baseline <metal run> --candidate <linux run>`), plus the fixtures
  `--fog-check --sky-check --rain-check --wet-check --glow-check --glass-check --ramp-check --lens-check` and the
  Canvas shapes/text against Metal (F06b's comparisons); check the Canvas's translucent fills blend in display
  values on Linux GL (V04a could not do this on Apple's GL).
- **Input:** SDL relative mouse, resize, menu clicks at the tested scale, keyboard and gamepad bindings (A09 U1, U2).
- **Screenshots:** a physical-size PNG at the window's drawable size (`--screenshot`), and the capture runner's
  exit codes.
- **Audio:** A09 S1 and S2 listening checks through the Linux audio device (miniaudio's PulseAudio/ALSA backend).
