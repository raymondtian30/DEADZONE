"""Synthesise the gunfire and small gameplay effects (no recordings, no third-party audio).

usage: python3 tools/make_gun_sounds.py assets/sounds

Needs numpy and scipy. Deterministic (seeded per file), so re-running reproduces the same WAVs.

Every report is built from the physical parts of a real shot, then run through a room:
  crack   supersonic N-wave: a very short broadband click, positive then negative (absent when suppressed)
  blast   the muzzle blast: noise in four bands, the high ones dying faster than the low ones
  boom    low modal thump: a falling sine (about 95 -> 45 Hz) plus a second partial
  action  bolt / slide / hammer: damped metallic resonances; brass casings tinkling on the floor for pistols
  room    the dry shot is convolved with a synthetic impulse response
          indoors  : early reflections 3-30 ms, then a dense decaying tail (RT60 0.45-0.9 s), highs dying first
          outdoors : a ground slap, a few discrete echoes off far walls, a thin rolling tail
  far     the same shot after distance: highs removed, crack gone, boom and echoes only
Each weapon class gets 3 variants per room type (random timing, pitch, band balance), 2 far variants.

Output: gun_<class>_<in|out>_<n>.wav, gun_<class>_far_<n>.wav, plus hit_marker, dry_fire, glass_*, lock_click, lock_open.
Mono, 16-bit, 44.1 kHz. Peak is normalised to a per-file ceiling (loud for a rifle, softer for clicks).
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


def place(dst, src, at_s, gain=1.0):
    i = int(at_s * RATE)
    if i >= len(dst):
        return
    n = min(len(src), len(dst) - i)
    dst[i:i + n] += src[:n] * gain


def ring(n, freqs, decays, amps, rng, jitter=0.01):
    """Damped sinusoids (metal / wood resonances)."""
    t = t_axis(n)
    y = np.zeros(n)
    for f, d, a in zip(freqs, decays, amps):
        f *= 1 + rng.normal(0, jitter)
        y += a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t / d)
    return y


def click(n, rng, fc_lo=1500, fc_hi=9000, tau=0.002):
    t = t_axis(n)
    return bp(rng.normal(size=n), fc_lo, fc_hi) * np.exp(-t / tau)


# ---------------------------------------------------------------- the dry shot

# class parameters: crack level/length, blast band balance + decays, boom pitch/decay/level, action kind
CLASSES = {
    #            crack  cr_tau  blast  b_scale boom_f boom_tau boom  action        dur   tail_gain
    "rifle":    dict(crack=1.00, crack_tau=0.0011, blast=1.00, bscale=1.00, boom_f=92, boom_tau=0.060, boom=0.75, action="rifle", dur=0.30),
    "lmg":      dict(crack=0.95, crack_tau=0.0013, blast=1.10, bscale=1.15, boom_f=78, boom_tau=0.080, boom=0.95, action="lmg", dur=0.34),
    "smg":      dict(crack=0.70, crack_tau=0.0009, blast=0.85, bscale=0.75, boom_f=125, boom_tau=0.040, boom=0.45, action="smg", dur=0.22),
    "pistol":   dict(crack=0.80, crack_tau=0.0008, blast=0.90, bscale=0.70, boom_f=140, boom_tau=0.035, boom=0.40, action="pistol", dur=0.22),
    "revolver": dict(crack=1.00, crack_tau=0.0012, blast=1.20, bscale=1.15, boom_f=88, boom_tau=0.080, boom=0.95, action="revolver", dur=0.34),
    "shotgun":  dict(crack=0.55, crack_tau=0.0018, blast=1.45, bscale=1.45, boom_f=64, boom_tau=0.120, boom=1.25, action="none", dur=0.40),
    "sniper":   dict(crack=1.25, crack_tau=0.0014, blast=1.25, bscale=1.35, boom_f=68, boom_tau=0.130, boom=1.10, action="none", dur=0.40),
    "supp_rifle":  dict(crack=0.0, crack_tau=0.001, blast=0.34, bscale=0.55, boom_f=110, boom_tau=0.030, boom=0.25, action="rifle", dur=0.20, supp=True),
    "supp_pistol": dict(crack=0.0, crack_tau=0.001, blast=0.22, bscale=0.40, boom_f=150, boom_tau=0.020, boom=0.15, action="pistol", dur=0.16, supp=True),
}


def dry_shot(cls, rng):
    p = CLASSES[cls]
    n = int(p["dur"] * RATE)
    t = t_axis(n)
    supp = p.get("supp", False)
    vary = lambda s: 1 + rng.normal(0, s)
    y = np.zeros(n)

    # supersonic crack: a sharp N-wave (positive spike then negative) over a short bright burst
    if p["crack"] > 0:
        tau = p["crack_tau"] * vary(0.12)
        burst = hp(rng.normal(size=n), 1800) * np.exp(-t / tau)
        nwave = np.zeros(n)
        k = int(0.00035 * RATE * vary(0.15))
        nwave[2:2 + k] = 1.0
        nwave[2 + k:2 + 3 * k] = -0.55
        nwave = lp(nwave, 9000)
        y += p["crack"] * (0.8 * burst + 1.4 * nwave)

    # muzzle blast: four bands, upper bands decay faster. Suppressed shots keep only the lower, softer part.
    noise = rng.normal(size=n)
    bands = [
        (hp(noise, 4500) if not supp else bp(noise, 1500, 4000), 0.0035),
        (bp(noise, 1500, 4500), 0.009),
        (bp(noise, 400, 1600), 0.022),
        (lp(noise, 450), 0.050),
    ]
    levels = [0.55, 0.9, 1.0, 0.8]
    for (b, tau), lev in zip(bands, levels):
        y += p["blast"] * lev * b * np.exp(-t / (tau * p["bscale"] * vary(0.10)))
    if supp:
        # a flat "pfft": noise through a baffle stack, slightly longer, then the gas bleeding out
        y += 0.5 * lp(noise, 2500) * np.exp(-t / (0.030 * vary(0.1)))

    # low modal thump: the pitch falls as the pressure drops
    f0 = p["boom_f"] * vary(0.05)
    phase = 2 * np.pi * np.cumsum(f0 * (0.55 + 0.45 * np.exp(-t / 0.035))) / RATE
    boom = np.sin(phase) + 0.45 * np.sin(1.62 * phase + 0.7)
    y += p["boom"] * boom * np.exp(-t / (p["boom_tau"] * vary(0.08))) * (1 - np.exp(-t / 0.0008))
    return y


def action_sounds(cls, rng, total):
    """Mechanical noises after the shot: placed at offsets in seconds. Returns a buffer of `total` samples."""
    kind = CLASSES[cls]["action"]
    out = np.zeros(total)
    if kind == "none":
        return out

    def clack(freqs, decays, amps, tau_click=0.0015, lvl=1.0):
        n = int(0.12 * RATE)
        body = ring(n, freqs, decays, amps, rng)
        return lvl * (body + 0.6 * click(n, rng, 2000, 8000, tau_click))

    if kind in ("rifle", "lmg"):
        # bolt carrier slapping home, rattling in the receiver; the LMG adds belt links
        place(out, clack([2300, 3700, 5400], [0.010, 0.007, 0.005], [0.5, 0.35, 0.2]), 0.035 + rng.uniform(0, 0.01), 0.22)
        place(out, clack([900, 1700, 3100], [0.018, 0.012, 0.006], [0.6, 0.4, 0.2]), 0.075 + rng.uniform(0, 0.015), 0.16)
        if kind == "lmg":
            for k in range(3):
                place(out, clack([3200, 4800], [0.012, 0.008], [0.4, 0.25]), 0.11 + 0.035 * k + rng.uniform(0, 0.01), 0.10)
        # a casing hits the ground a moment later
        casing(out, rng, 0.20 + rng.uniform(0, 0.12), 0.16)
    elif kind in ("pistol", "smg"):
        place(out, clack([2000, 3400, 5000], [0.012, 0.008, 0.005], [0.5, 0.4, 0.25]), 0.030 + rng.uniform(0, 0.006), 0.26)
        place(out, clack([1100, 2600], [0.014, 0.008], [0.5, 0.3]), 0.065 + rng.uniform(0, 0.01), 0.18)
        casing(out, rng, 0.17 + rng.uniform(0, 0.10), 0.22 if kind == "pistol" else 0.14)
    elif kind == "revolver":
        # cylinder turning and the hammer
        place(out, clack([1500, 2800, 4200], [0.015, 0.010, 0.006], [0.55, 0.4, 0.3]), 0.09 + rng.uniform(0, 0.02), 0.20)
        place(out, clack([1200, 2200], [0.02, 0.012], [0.5, 0.3]), 0.17 + rng.uniform(0, 0.02), 0.16)
    return out


def casing(out, rng, at, gain):
    """A brass case bouncing: a few pings with falling amplitude and shrinking gaps."""
    f = rng.uniform(4200, 6800)
    t0 = at
    amp = 1.0
    gap = rng.uniform(0.045, 0.07)
    for _ in range(int(rng.integers(3, 6))):
        n = int(0.06 * RATE)
        ping = ring(n, [f, f * 1.51, f * 2.3], [0.012, 0.008, 0.004], [1.0, 0.45, 0.2], rng, 0.004)
        place(out, ping, t0, gain * amp)
        t0 += gap
        gap *= rng.uniform(0.55, 0.75)
        amp *= rng.uniform(0.45, 0.7)
        f *= rng.uniform(0.98, 1.02)


# ---------------------------------------------------------------- rooms

def indoor_ir(rng, rt60, size=1.0):
    """Early reflections then a dense tail whose highs decay faster than its lows."""
    n = int((rt60 * 1.15) * RATE)
    t = t_axis(n)
    ir = np.zeros(n)
    # early reflections: 6-9 taps in 3-30 ms (scaled by room size), alternating polarity, lowpassed
    for _ in range(int(rng.integers(6, 10))):
        d = rng.uniform(0.003, 0.030) * size
        ir[int(d * RATE)] += rng.choice([-1, 1]) * rng.uniform(0.25, 0.7)
    tail = rng.normal(size=n)
    decay_hi = np.exp(-t / (rt60 / 6.9 * 0.35))
    decay_mid = np.exp(-t / (rt60 / 6.9))
    tail_hi = hp(tail, 3000) * decay_hi * 0.10
    tail_mid = bp(tail, 300, 3000) * decay_mid * 0.7
    tail_lo = lp(tail, 300) * np.exp(-t / (rt60 / 6.9 * 1.25)) * 0.5
    onset = 1 - np.exp(-t / 0.008)
    diffuse = (tail_hi + tail_mid + tail_lo) * onset
    ir += diffuse * np.sqrt(1.0 / (diffuse ** 2).sum())   # reverberant energy about equal to the direct sound
    ir[0] += 1.0
    return ir


def outdoor_ir(rng, size=1.0):
    """Ground slap plus a few distant echoes (buildings, tree lines) and a thin rolling tail."""
    n = int(1.5 * RATE)
    t = t_axis(n)
    ir = np.zeros(n)
    ir[0] = 1.0
    ir[int(rng.uniform(0.0025, 0.005) * RATE)] += 0.3  # ground reflection
    for k in range(int(rng.integers(2, 5))):
        d = rng.uniform(0.09, 0.55) * size
        a = rng.uniform(0.25, 0.5) / (1 + 1.5 * d)  # energy of the echo relative to the direct sound
        e = lp(rng.normal(size=int(0.05 * RATE)), rng.uniform(900, 2200)) * np.exp(-t_axis(int(0.05 * RATE)) / 0.012)
        i = int(d * RATE)
        if i + len(e) < n:
            ir[i:i + len(e)] += a * e / np.sqrt((e ** 2).sum() + 1e-12)
    roll = lp(rng.normal(size=n), 700) * np.exp(-t / 0.28) * (1 - np.exp(-t / 0.03))
    ir += 0.45 * roll / np.sqrt((roll ** 2).sum())
    return ir


def room(dry, kind, rng):
    if kind == "in":
        ir = indoor_ir(rng, rng.uniform(0.45, 0.9), rng.uniform(0.7, 1.4))
    else:
        ir = outdoor_ir(rng, rng.uniform(0.8, 1.4))
    wet = signal.fftconvolve(dry, ir)
    # keep the direct sound at its own level; the convolution adds the room around it
    return wet


def distant(dry, rng):
    """Far away: highs gone, crack gone, a delayed and smeared boom with echoes."""
    ir = outdoor_ir(rng, rng.uniform(1.0, 1.6))
    x = signal.fftconvolve(lp(dry, rng.uniform(1100, 1800), 3), ir)
    tail = lp(rng.normal(size=len(x)), 450) * np.exp(-t_axis(len(x)) / 0.45) * (1 - np.exp(-t_axis(len(x)) / 0.06))
    env = np.abs(signal.fftconvolve(x, np.ones(2000) / 2000, mode="same"))
    x = x + 0.5 * tail * np.clip(env / (env.max() + 1e-9) * 6, 0, 1)
    shift = int(rng.uniform(0.02, 0.05) * RATE)  # sound travelled a while: soft onset
    soft = lp(x, 900)
    return np.concatenate([np.zeros(shift), 0.35 * x + 0.8 * soft])


def fade_out(x, secs=0.08):
    n = min(len(x), int(secs * RATE))
    x[-n:] *= np.linspace(1, 0, n) ** 2
    return x


def finish(x, ceiling, dur):
    n = int(dur * RATE)
    x = x[:n] if len(x) >= n else np.concatenate([x, np.zeros(n - len(x))])
    x = fade_out(x.copy())
    x = x - x.mean()
    x = hp(x, 22, 1)  # remove DC / rumble below hearing
    x *= ceiling / (np.abs(x).max() + 1e-9)
    return x


def save(outdir, name, x):
    path = os.path.join(outdir, name + ".wav")
    pcm = np.clip(x, -1, 1)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((pcm * 32767).astype("<i2").tobytes())
    print("%-26s %5.2fs peak %.2f rms %.3f" % (name, len(x) / RATE, np.abs(pcm).max(), np.sqrt((pcm ** 2).mean())))


# per-class: duration of the indoor / outdoor tails (seconds) and the peak ceiling
DURATIONS = {"in": 1.1, "out": 1.5, "far": 2.2}


def make_guns(outdir):
    for cls in CLASSES:
        supp = CLASSES[cls].get("supp", False)
        for kind in ("in", "out"):
            for v in range(1, 4):
                name = "gun_%s_%s_%d" % (cls, kind, v)
                rng = rng_for(name)
                shot = dry_shot(cls, rng)
                total = int(0.5 * RATE)
                body = np.zeros(total)
                body[:len(shot)] += shot
                body += action_sounds(cls, rng, total) * (2.2 if supp else 1.0)
                wet = room(body, kind, rng)
                dur = DURATIONS[kind] * (0.7 if supp else 1.0) * (1.25 if cls in ("sniper", "shotgun", "lmg") else 1.0)
                ceiling = 0.55 if supp else 0.95
                if cls in ("pistol", "smg"):
                    ceiling = 0.90
                save(outdir, name, finish(wet, ceiling, dur))
        if supp:
            continue
        for v in range(1, 3):
            name = "gun_%s_far_%d" % (cls, v)
            rng = rng_for(name)
            shot = dry_shot(cls, rng)
            body = np.zeros(int(0.5 * RATE))
            body[:len(shot)] += shot
            far = distant(body, rng)
            save(outdir, name, finish(far, 0.8, DURATIONS["far"]))


# ---------------------------------------------------------------- small gameplay effects

def make_effects(outdir):
    # hit marker: a bullet striking flesh / vest - a dull thud with a short tick
    for v in range(1, 4):
        name = "hit_marker_%d" % v
        rng = rng_for(name)
        n = int(0.16 * RATE)
        t = t_axis(n)
        thud = np.sin(2 * np.pi * rng.uniform(120, 170) * t * (1 - 0.3 * t / 0.16)) * np.exp(-t / 0.035)
        slap = lp(rng.normal(size=n), rng.uniform(1200, 2200)) * np.exp(-t / 0.012)
        tick = click(n, rng, 2500, 7000, 0.0012) * 0.4
        save(outdir, name, finish(thud * 0.9 + slap * 0.8 + tick, 0.5, 0.16))

    # dry fire: hammer / striker falling on an empty chamber
    for v in range(1, 3):
        name = "dry_fire_%d" % v
        rng = rng_for(name)
        n = int(0.14 * RATE)
        y = np.zeros(n)
        place(y, ring(n, [1700, 3100, 4600], [0.010, 0.006, 0.004], [0.8, 0.5, 0.3], rng) + 0.7 * click(n, rng, 1800, 8000, 0.0015), 0.0)
        place(y, ring(n, [800, 1500], [0.012, 0.008], [0.6, 0.3], rng) + 0.3 * click(n, rng, 1000, 5000, 0.002), 0.045, 0.5)
        save(outdir, name, finish(y, 0.5, 0.14))

    # glass: a shattering pane or a light bulb popping (bright cascade of ringing shards)
    for v in range(1, 4):
        name = "glass_%d" % v
        rng = rng_for(name)
        n = int(0.9 * RATE)
        y = np.zeros(n)
        place(y, click(n, rng, 2500, 12000, 0.004), 0.0, 1.0)
        for _ in range(int(rng.integers(18, 34))):
            at = rng.exponential(0.14)
            f = rng.uniform(2800, 9000)
            m = int(0.09 * RATE)
            shard = ring(m, [f, f * 1.43], [rng.uniform(0.006, 0.02), 0.006], [1.0, 0.4], rng, 0.003)
            place(y, shard, at, rng.uniform(0.08, 0.35) * np.exp(-at / 0.3))
        save(outdir, name, finish(y, 0.6, 0.9))

    # lockpick: a pin setting (tick) and the cylinder turning (clunk)
    for v in range(1, 4):
        name = "lock_click_%d" % v
        rng = rng_for(name)
        n = int(0.09 * RATE)
        y = ring(n, [rng.uniform(2200, 3200), rng.uniform(4200, 5600)], [0.006, 0.004], [0.7, 0.4], rng) + 0.5 * click(n, rng, 2500, 9000, 0.0008)
        save(outdir, name, finish(y, 0.35, 0.09))
    rng = rng_for("lock_open")
    n = int(0.3 * RATE)
    y = np.zeros(n)
    place(y, ring(n, [1100, 2400, 3900], [0.02, 0.012, 0.007], [0.8, 0.5, 0.3], rng) + click(n, rng, 1500, 7000, 0.002), 0.0)
    place(y, ring(n, [700, 1500], [0.03, 0.015], [0.8, 0.4], rng) + 0.6 * click(n, rng, 800, 4000, 0.003), 0.11, 0.8)
    save(outdir, "lock_open", finish(y, 0.5, 0.3))


def main():
    outdir = sys.argv[1]
    os.makedirs(outdir, exist_ok=True)
    make_guns(outdir)
    make_effects(outdir)


if __name__ == "__main__":
    main()
