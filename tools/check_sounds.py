"""Numeric sanity report for the sound files (peak, RMS, duration, spectral centroid, decay).

usage: python3 tools/check_sounds.py assets/sounds/real [prefix ...]   (gunfire and footsteps)
       python3 tools/check_sounds.py assets/sounds [prefix ...]        (hit markers, dry fire, glass, locks)
Exits 1 if a file clips (peak >= 0.99), is silent, or has DC offset above 0.01.
"""
import glob
import os
import sys
import wave

import numpy as np

RATE = 44100


def load(path):
    with wave.open(path) as w:
        assert w.getframerate() == RATE and w.getnchannels() == 1 and w.getsampwidth() == 2
        return np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768.0


def centroid(x):
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return (sp * f).sum() / (sp.sum() + 1e-12)


def decay40(x):
    """Seconds from the peak until the 5 ms RMS envelope is 40 dB down."""
    h = int(0.005 * RATE)
    env = np.sqrt(np.convolve(x ** 2, np.ones(h) / h, mode="same"))
    pk = env.argmax()
    below = np.where(env[pk:] < env[pk] * 0.01)[0]
    return (below[0] if len(below) else len(x) - pk) / RATE


def main():
    root = sys.argv[1]
    prefixes = sys.argv[2:] or ["gun_", "step_", "hit_", "dry_", "glass_", "lock_"]
    bad = 0
    for pre in prefixes:
        for path in sorted(glob.glob(os.path.join(root, pre + "*.wav"))):
            x = load(path)
            pk, rms, dc = np.abs(x).max(), np.sqrt((x ** 2).mean()), abs(x.mean())
            c = centroid(x[: int(0.06 * RATE)])
            ok = pk < 0.99 and rms > 0.005 and dc < 0.01
            bad += not ok
            print("%-26s %5.2fs peak %.2f rms %.3f dc %.4f centroid(60ms) %5.0f Hz  -40dB at %.2fs %s"
                  % (os.path.basename(path)[:-4], len(x) / RATE, pk, rms, dc, c, decay40(x), "" if ok else "BAD"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
