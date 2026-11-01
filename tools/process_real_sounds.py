#!/usr/bin/env python3
"""Build the recorded footsteps in assets/sounds/real/ from CC0 downloads (see assets/sounds/CREDITS.md).
The gunshots are built by tools/make_punchy_guns.py.

usage: process_real_sounds.py <download-dir> <out-dir>
<download-dir> holds the extracted archives: fa/ (Fantozzi
footsteps), me/ (metal steps), wood.wav, splash1.wav, splash2.wav.  Needs numpy and macOS afconvert.
Output: mono 16-bit 44.1 kHz WAV, trimmed, faded, peak-normalised.
"""
import os, subprocess, sys, tempfile, wave
import numpy as np

SR = 44100
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()
_n = [0]


def load(path):
    _n[0] += 1
    t = os.path.join(tmp, "%d.wav" % _n[0])
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@%d" % SR, "-c", "1", path, t], check=True)
    with wave.open(t) as w:
        return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768.0


def finish(x, name, maxlen, peak=0.9, fade=0.25):
    thr = 0.02 * np.max(np.abs(x))
    on = int(np.argmax(np.abs(x) > thr))
    x = x[max(0, on - int(0.003 * SR)):][: int(maxlen * SR)].copy()
    n = min(len(x), int(fade * SR))
    x[len(x) - n:] *= np.linspace(1, 0, n) ** 2
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    with wave.open(os.path.join(out, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


# Gunshots (gun_<class>_<in|out|far>_N) are built by tools/make_punchy_guns.py (layered mix, more sources).

# footsteps
fa = os.path.join(src, "fa", "Fantozzi-footsteps", "flac")
for surf, kind in (("concrete", "Stone"), ("grass", "Sand")):
    files = ["%s%s%d" % (kind, s, n) for n in (1, 2, 3) for s in "LR"]
    for i, f in enumerate(files[:5]):
        finish(load(os.path.join(fa, "Fantozzi-" + f + ".flac")), "step_%s_%d" % (surf, i + 1), 0.5, fade=0.12)
for i in range(5):
    finish(load(os.path.join(src, "me", "metal_steps_%02d.wav" % (i + 1))), "step_metal_%d" % (i + 1), 0.5, fade=0.12)
# wood: cut the walking recording at its onsets
w = load(os.path.join(src, "wood.wav"))
env = np.convolve(np.abs(w), np.ones(256) / 256, mode="same")
thr = 0.3 * env.max()
ons, last = [], -SR
for i in range(len(env)):
    if env[i] > thr and i - last > 0.25 * SR:
        ons.append(i)
        last = i
for i, o in enumerate(ons[:5]):
    finish(w[max(0, o - 600): o + int(0.5 * SR)], "step_wood_%d" % (i + 1), 0.45, fade=0.12)
print("wood onsets found:", len(ons))
# puddle: splashes
for i in (1, 2):
    finish(load(os.path.join(src, "splash%d.wav" % i)), "step_puddle_%d" % i, 0.6, peak=0.8, fade=0.2)
