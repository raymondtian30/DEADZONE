#!/usr/bin/env python3
"""Build the recorded weapon-handling clips in assets/sounds/real/ from CC0 downloads (see assets/sounds/CREDITS.md).

usage: process_handling_sounds.py <download-dir> <out-dir>
<download-dir> holds handgun/reload.wav and shotgun/ShotgunSounds/*.mp3 (both by zer0_sol on OpenGameArt).
Writes reload_pistol.wav, shotgun_pump.wav, shotgun_reload.wav (mono 16-bit 44.1 kHz, trimmed, faded, peak-normalised).
Needs numpy and macOS afconvert.
"""
import os, subprocess, sys, tempfile, wave
import numpy as np

SR = 44100
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()


def load(path, n):
    t = os.path.join(tmp, "%d.wav" % n)
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@%d" % SR, "-c", "1", path, t], check=True)
    with wave.open(t) as w:
        return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768.0


def finish(x, name, maxlen, peak=0.85, fade=0.15):
    thr = 0.04 * np.max(np.abs(x))
    on = int(np.argmax(np.abs(x) > thr))
    x = x[max(0, on - int(0.01 * SR)):][: int(maxlen * SR)].copy()
    n = min(len(x), int(fade * SR))
    x[len(x) - n:] *= np.linspace(1, 0, n) ** 2
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    with wave.open(os.path.join(out, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


finish(load(os.path.join(src, "handgun", "reload.wav"), 1), "reload_pistol", 1.4)
finish(load(os.path.join(src, "shotgun", "ShotgunSounds", "Rack.mp3"), 2), "shotgun_pump", 0.7)
finish(load(os.path.join(src, "shotgun", "ShotgunSounds", "Shell in Chamber.mp3"), 3), "shotgun_reload", 1.4)
