#!/usr/bin/env python3
"""Make the far versions of the suppressed gun sounds from the near (outdoor) recordings in assets/sounds/real
(the set the game plays; the synthesised clips in assets/sounds are only its fallback).

usage: uv run --no-project --with numpy python -I tools/make_supp_far.py assets/sounds/real

Writes gun_supp_<pistol|rifle>_far_<1|2>.wav from gun_supp_<class>_out_<1|2>.wav: low-passed (distance takes the
crack off), quieter, with a soft echo tail. Mono 16-bit 44.1 kHz like the rest.
"""
import os
import sys
import wave

import numpy as np

SR = 44100


def read(path):
    with wave.open(path, "rb") as w:
        assert w.getsampwidth() == 2 and w.getframerate() == SR and w.getnchannels() in (1, 2), path
        n = w.getnframes()
        data = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float64) / 32768.0
        if w.getnchannels() == 2:
            data = data.reshape(-1, 2).mean(axis=1)
    return data


def write(path, x):
    x = np.clip(x, -1.0, 1.0)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(np.round(x * 32767).astype(np.int16).tobytes())


def lowpass(x, cutoff):
    a = np.exp(-2.0 * np.pi * cutoff / SR)
    y = np.zeros_like(x)
    acc = 0.0
    for i, v in enumerate(x):
        acc = (1 - a) * v + a * acc
        y[i] = acc
    return y


def far(x):
    y = lowpass(lowpass(x, 1400), 1400)
    tail = np.zeros(len(y) + int(SR * 0.7))   # (the last echo ends 0.58 s past the shot: fade over the rest)
    tail[:len(y)] += y
    for delay, gain in ((0.12, 0.35), (0.31, 0.22), (0.58, 0.12)):
        d = int(SR * delay)
        tail[d:d + len(y)] += y * gain
    peak = np.max(np.abs(tail)) or 1.0
    tail = tail / peak * 0.35   # quiet: it is far off
    fade = int(SR * 0.2)
    tail[-fade:] *= np.linspace(1, 0, fade)
    return tail


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "assets", "sounds", "real")
    for cls in ("pistol", "rifle"):
        for n in (1, 2):
            src = os.path.join(out, "gun_supp_%s_out_%d.wav" % (cls, n))
            dst = os.path.join(out, "gun_supp_%s_far_%d.wav" % (cls, n))
            write(dst, far(read(src)))
            print("%s <- %s" % (os.path.basename(dst), os.path.basename(src)))


if __name__ == "__main__":
    main()
