"""Synthesise footstep sounds for eight surfaces (no recordings, no third-party audio).

usage: python3 tools/make_step_sounds.py assets/sounds

Needs numpy and scipy. Deterministic. Writes step_<surface>_<1..5>.wav, mono 16-bit 44.1 kHz.
A step is a heel strike followed ~60-90 ms later by the forefoot; each surface has its own texture:

  concrete  hard click through a ~3 kHz band plus a short low thump (also asphalt and paving)
  gravel    a burst of many tiny stone clicks, band-passed, with a slow crunch envelope
  grass     soft low-passed rustle and a muffled thud
  wood      hollow resonances (modal board: 140 / 250 / 410 Hz) over a knock
  metal     ringing plate modes (around 640 / 1130 / 1870 / 2900 Hz) over a sharp click
  carpet    almost only a dull thud, very little top end
  tile      bright tick, a short 1.4 kHz ring and a small room slap
  puddle    a wet slap plus a few rising bubble chirps
The game plays them with different volume and pitch for walking, crouching and sprinting.
"""
import os
import sys
import wave
import zlib

import numpy as np
from scipy import signal

RATE = 44100


def rng_for(name):
    return np.random.default_rng(zlib.crc32(name.encode()))


def t_axis(n):
    return np.arange(n) / RATE


def lp(x, fc, order=2):
    sos = signal.butter(order, min(fc, RATE * 0.45) / (RATE / 2), "low", output="sos")
    return signal.sosfilt(sos, x)


def hp(x, fc, order=2):
    sos = signal.butter(order, fc / (RATE / 2), "high", output="sos")
    return signal.sosfilt(sos, x)


def bp(x, lo, hi, order=2):
    sos = signal.butter(order, [lo / (RATE / 2), min(hi, RATE * 0.45) / (RATE / 2)], "band", output="sos")
    return signal.sosfilt(sos, x)


def ring(n, freqs, decays, amps, rng, jitter=0.02):
    t = t_axis(n)
    y = np.zeros(n)
    for f, d, a in zip(freqs, decays, amps):
        f *= 1 + rng.normal(0, jitter)
        y += a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t / d)
    return y


def thump(n, f, tau, rng):
    t = t_axis(n)
    return np.sin(2 * np.pi * f * (1 - 0.35 * np.minimum(1, t / 0.05)) * t) * np.exp(-t / tau) * (1 - np.exp(-t / 0.0008))


def add(dst, src, at, gain=1.0):
    i = int(at * RATE)
    if i >= len(dst):
        return
    n = min(len(src), len(dst) - i)
    dst[i:i + n] += src[:n] * gain


def one_strike(kind, n, rng):
    """One contact of the foot (heel or toe) on a surface."""
    t = t_axis(n)
    w = rng.normal(size=n)
    if kind == "concrete":
        return 0.9 * bp(w, 1200, 4800) * np.exp(-t / 0.004) + 0.6 * thump(n, rng.uniform(95, 130), 0.03, rng) \
            + 0.25 * hp(w, 5000) * np.exp(-t / 0.0015)
    if kind == "gravel":
        y = np.zeros(n)
        for _ in range(int(rng.integers(40, 80))):
            at = abs(rng.normal(0, 0.035))
            m = int(rng.uniform(0.0006, 0.0018) * RATE)
            stone = bp(rng.normal(size=m + 8), rng.uniform(1500, 3500), rng.uniform(5000, 9000))[:m] * np.hanning(m)
            add(y, stone, at, rng.uniform(0.15, 1.0))
        return y + 0.35 * thump(n, rng.uniform(90, 120), 0.02, rng) + 0.2 * bp(w, 600, 2500) * np.exp(-t / 0.03)
    if kind == "grass":
        return 0.5 * lp(w, 1500) * np.exp(-t / 0.035) * (1 - np.exp(-t / 0.006)) + 0.55 * thump(n, rng.uniform(70, 95), 0.03, rng) \
            + 0.12 * bp(w, 2500, 6500) * np.exp(-t / 0.02) * (1 - np.exp(-t / 0.01))
    if kind == "wood":
        board = ring(n, [rng.uniform(130, 150), rng.uniform(235, 265), rng.uniform(390, 430), 760],
                     [0.05, 0.035, 0.022, 0.010], [1.0, 0.7, 0.45, 0.2], rng)
        return 0.9 * board + 0.5 * bp(w, 700, 3500) * np.exp(-t / 0.004) + 0.3 * thump(n, 110, 0.02, rng)
    if kind == "metal":
        plate = ring(n, [rng.uniform(620, 660), rng.uniform(1100, 1160), rng.uniform(1840, 1900), rng.uniform(2850, 2950), 4300],
                     [0.12, 0.09, 0.06, 0.04, 0.025], [0.9, 0.7, 0.55, 0.4, 0.25], rng, 0.01)
        return plate + 0.7 * bp(w, 1500, 8000) * np.exp(-t / 0.0025) + 0.25 * thump(n, 120, 0.02, rng)
    if kind == "carpet":
        return 0.9 * thump(n, rng.uniform(65, 85), 0.028, rng) + 0.2 * lp(w, 700) * np.exp(-t / 0.018) \
            + 0.04 * bp(w, 2000, 5000) * np.exp(-t / 0.01)
    if kind == "tile":
        return 0.8 * bp(w, 2000, 7500) * np.exp(-t / 0.0022) + 0.5 * ring(n, [rng.uniform(1350, 1450), 2900], [0.03, 0.012], [1.0, 0.4], rng) \
            + 0.35 * thump(n, rng.uniform(100, 130), 0.022, rng)
    raise ValueError(kind)


def puddle(rng):
    n = int(0.42 * RATE)
    t = t_axis(n)
    y = 0.7 * bp(rng.normal(size=n), 500, 4500) * np.exp(-t / 0.018) * (1 - np.exp(-t / 0.002))
    y += 0.4 * thump(n, 85, 0.03, rng)
    # trapped air bubbles: sine chirps rising in pitch while they decay
    for _ in range(int(rng.integers(3, 7))):
        at = rng.uniform(0.01, 0.12)
        m = int(0.08 * RATE)
        tt = t_axis(m)
        f0 = rng.uniform(350, 900)
        ph = 2 * np.pi * np.cumsum(f0 * (1 + 2.5 * tt / 0.08)) / RATE
        add(y, np.sin(ph) * np.exp(-tt / 0.02), at, rng.uniform(0.12, 0.35))
    # spray: little droplet ticks falling back
    for _ in range(int(rng.integers(6, 14))):
        at = rng.uniform(0.04, 0.3)
        m = int(0.004 * RATE)
        add(y, bp(rng.normal(size=m + 8), 2500, 9000)[:m] * np.hanning(m), at, rng.uniform(0.05, 0.2))
    return y


def make_step(kind, v):
    name = "step_%s_%d" % (kind, v)
    rng = rng_for(name)
    if kind == "puddle":
        y = puddle(rng)
    else:
        n = int(0.34 * RATE)
        y = np.zeros(n)
        heel_len = int(0.22 * RATE)
        add(y, one_strike(kind, heel_len, rng), 0.0, 1.0)
        # forefoot slaps down a little later and softer
        add(y, one_strike(kind, heel_len, rng), rng.uniform(0.055, 0.095), rng.uniform(0.45, 0.65))
        if kind == "tile":
            # small-room slap
            add(y, lp(rng.normal(size=int(0.12 * RATE)), 2500) * np.exp(-t_axis(int(0.12 * RATE)) / 0.04), 0.012, 0.05)
    y = y - y.mean()
    y = hp(y, 40, 1)
    fade = int(0.03 * RATE)
    y[-fade:] *= np.linspace(1, 0, fade)
    y *= 0.8 / (np.abs(y).max() + 1e-9)
    path = os.path.join(sys.argv[1], name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(y, -1, 1) * 32767).astype("<i2").tobytes())
    print("%-20s %5.2fs peak %.2f rms %.3f" % (name, len(y) / RATE, np.abs(y).max(), np.sqrt((y ** 2).mean())))


def main():
    os.makedirs(sys.argv[1], exist_ok=True)
    for kind in ("concrete", "gravel", "grass", "wood", "metal", "carpet", "tile", "puddle"):
        for v in range(1, 6):
            make_step(kind, v)


if __name__ == "__main__":
    main()
