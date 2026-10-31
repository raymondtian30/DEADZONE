#!/usr/bin/env python3
"""Build assets/sounds/real/* from CC0 downloads (see assets/sounds/CREDITS.md for the sources).

usage: process_real_sounds.py <download-dir> <out-dir>
<download-dir> holds the extracted archives: fx/ (Free Firearm Sound Library), fa/ (Fantozzi
footsteps), me/ (metal steps), wood.wav, splash1.wav, splash2.wav.  Needs numpy and macOS afconvert.
Output: mono 16-bit 44.1 kHz WAV, trimmed, faded, peak-normalised.
"""
import os, subprocess, sys, tempfile, wave
import numpy as np

SR = 44100
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()
LIB = os.path.join(src, "fx", "Prepared SFX Library")
_n = [0]


def load(path):
    _n[0] += 1
    t = os.path.join(tmp, "%d.wav" % _n[0])
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@%d" % SR, "-c", "1", path, t], check=True)
    with wave.open(t) as w:
        return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768.0


def lowpass(x, fc):
    a = 1 - np.exp(-2 * np.pi * fc / SR)
    y = np.zeros_like(x)
    s = 0.0
    for i, v in enumerate(x):
        s += a * (v - s)
        y[i] = s
    return y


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


# class -> (near clips, mid-distance clips); single shots only.
GUNS = {
    "rifle": (["AR-15/D_32P", "SKS/U_14P"], ["AR-15/D_24P", "SKS/U_19P"]),
    "lmg": (["AK-47/C_28P"], ["AK-47/C_31P"]),
    "smg": (["Carl Gustav M45/G_31P", "PPSh/P_30P"], ["Carl Gustav M45/G_20P", "PPSh/P_16P"]),
    "pistol": (["Walther PPQ/X_39P", "1911/A_42P"], ["Walther PPQ/X_31P", "1911/A_34P"]),
    "revolver": (["Smith & Wesson 642/V_27P", "Ruger Single Six/S_14P"],
                 ["Smith & Wesson 642/V_22P", "Ruger Single Six/S_11P"]),
    "shotgun": (["Nova/O_21P", "Model 12/K_22P"], ["Nova/O_17P", "Model 12/K_17P"]),
    "sniper": (["Tikka/W_29P", "Mosin Nagant/M_21P"], ["Tikka/W_24P", "Mosin Nagant/M_26P"]),
}
for cls, (near, mid) in GUNS.items():
    for i in range(len(near)):
        gain = 1.0
        x = load(os.path.join(LIB, near[i] + ".wav"))
        finish(x * gain, "gun_%s_in_%d" % (cls, i + 1), 1.1)
        x = load(os.path.join(LIB, mid[i] + ".wav"))
        finish(x * gain, "gun_%s_out_%d" % (cls, i + 1), 1.3)
    for i in range(min(2, len(mid))):
        x = lowpass(load(os.path.join(LIB, mid[i] + ".wav")), 1800)
        finish(x, "gun_%s_far_%d" % (cls, i + 1), 1.5, peak=0.6, fade=0.5)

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
