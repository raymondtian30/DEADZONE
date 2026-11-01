#!/usr/bin/env python3
"""Build the recorded gunshots in assets/sounds/real/ with a layered "modern shooter" mix.

usage: python3 -I tools/make_punchy_guns.py <ffsl-dir> <freesound-dir> <out-dir> [<before-dir> <synth-dir>]

<ffsl-dir>       the extracted "Prepared SFX Library" folder of The Free Firearm Sound Library (CC0, OpenGameArt)
<freesound-dir>  any folder tree holding the CC0 freesound downloads named <sound id>.<ext> (see CREDITS.md)
<out-dir>        where gun_<class>_<in|out|far>_<n>.wav are written (normally assets/sounds/real)
<before-dir>     optional: the previous real/ files; each new file is gain-matched to the loudness of the
                 file it replaces (new names match the class average), so the game is not louder than before
<synth-dir>      optional: the synthesised set (assets/sounds); the suppressed classes match its loudness
Needs numpy and ffmpeg (for decoding). Deterministic: every random choice is seeded from the file name.

Chain for every shot (all numpy; IIR filters are applied as their truncated impulse response, so they stay causal):
  slice    one single shot is cut out of the recording at its onset (multi-shot takes give extra variants)
  crack    2.2 kHz high-passed copy of the first ~20 ms with a fast decay, layered back on top (transient)
  body     the recording band-limited to about 150 Hz - 8 kHz, a small cut at 400 Hz (mud), presence at 2.8 kHz
  thump    two low layers: the recording's own < 220 Hz band, peaked at the class frequency and gated with a
           short decay, plus a synthetic sub "kick" (a sine falling from 2x to 1x the class frequency)
  glue     parallel tanh saturation on body + thump, then a fast compressor (3 ms attack) that lets the crack through
  mech     a short bolt / action clack (CC0 recordings) delayed 6-25 ms, high-passed, quiet (dominant when suppressed)
  tail     in : the recording's own tail is shortened and a synthetic room is added (early slap 4-25 ms, 0.3-0.6 s RT)
           out: the mid-distance take keeps its natural tail, plus sparse far-wall echoes and a 1 s diffuse tail
           far: the out mix low-passed at 24 dB/oct (~1.3 kHz), crack removed, plus a long low rolling tail
  level    loudness (first 0.4 s, roughly K-weighted RMS) is matched to the file it replaces, then a look-ahead
           limiter keeps the peak at or below -1 dBFS, and the end is faded so auto fire does not smear
Output: mono 16-bit 44.1 kHz WAV.
"""
import glob
import os
import subprocess
import sys
import wave
import zlib

import numpy as np

SR = 44100
CEIL = 0.89  # -1 dBFS
SUPP_DB = 4.0  # a suppressed shot is at least this much quieter than the unsuppressed class


# ---------------------------------------------------------------- IO
def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.int16).astype(np.float64) / 32768.0


def read_wav(path):
    with wave.open(path) as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2 and w.getframerate() == SR, path
        return np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64) / 32768.0


def write_wav(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(np.round(x * 32767).astype("<i2").tobytes())


# ---------------------------------------------------------------- filters
_ir_cache = {}


def _biquad(kind, f, q=0.707, gain_db=0.0):
    a_ = 10 ** (gain_db / 40)
    w0 = 2 * np.pi * f / SR
    c, s = np.cos(w0), np.sin(w0)
    al = s / (2 * q)
    if kind == "lp":
        b = [(1 - c) / 2, 1 - c, (1 - c) / 2]
        a = [1 + al, -2 * c, 1 - al]
    elif kind == "hp":
        b = [(1 + c) / 2, -(1 + c), (1 + c) / 2]
        a = [1 + al, -2 * c, 1 - al]
    elif kind == "peak":
        b = [1 + al * a_, -2 * c, 1 - al * a_]
        a = [1 + al / a_, -2 * c, 1 - al / a_]
    elif kind == "hshelf":
        sq = 2 * np.sqrt(a_) * al
        b = [a_ * ((a_ + 1) + (a_ - 1) * c + sq), -2 * a_ * ((a_ - 1) + (a_ + 1) * c), a_ * ((a_ + 1) + (a_ - 1) * c - sq)]
        a = [(a_ + 1) - (a_ - 1) * c + sq, 2 * ((a_ - 1) - (a_ + 1) * c), (a_ + 1) - (a_ - 1) * c - sq]
    else:
        raise ValueError(kind)
    return [v / a[0] for v in b], [v / a[0] for v in a]


def _ir(kind, f, q, g, n=8192):
    key = (kind, round(f, 3), round(q, 4), round(g, 3))
    if key not in _ir_cache:
        b, a = _biquad(kind, f, q, g)
        h = np.zeros(n)
        x1 = x2 = y1 = y2 = 0.0
        for i in range(n):
            x0 = 1.0 if i == 0 else 0.0
            y0 = b[0] * x0 + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2
            h[i] = y0
            x2, x1, y2, y1 = x1, x0, y1, y0
        _ir_cache[key] = h
    return _ir_cache[key]


def conv(x, h):
    n = len(x) + len(h) - 1
    m = 1 << (n - 1).bit_length()
    return np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(h, m), m)[:n]


def filt(x, kind, f, q=0.707, g=0.0):
    return conv(x, _ir(kind, f, q, g))[: len(x)]


def lp(x, f, order=2):
    for _ in range(order // 2):
        x = filt(x, "lp", f)
    return x


def hp(x, f, order=2):
    for _ in range(order // 2):
        x = filt(x, "hp", f)
    return x


# ---------------------------------------------------------------- dynamics
def envelope(x, attack, release, block=32):
    """Peak envelope follower on 32-sample blocks (0.7 ms), linearly interpolated back."""
    nb = (len(x) + block - 1) // block
    pk = np.abs(np.pad(x, (0, nb * block - len(x)))).reshape(nb, block).max(axis=1)
    ka = np.exp(-block / (attack * SR))
    kr = np.exp(-block / (release * SR))
    e = np.zeros(nb)
    s = 0.0
    for i, v in enumerate(pk):
        s = ka * s + (1 - ka) * v if v > s else kr * s + (1 - kr) * v
        e[i] = s
    return np.interp(np.arange(len(x)), np.arange(nb) * block + block / 2, e)


def compress(x, thresh, ratio, attack=0.003, release=0.06):
    e = envelope(x, attack, release) + 1e-9
    over = np.maximum(e / thresh, 1.0)
    return x * over ** (1 / ratio - 1)


def limit(x, ceil=CEIL, look=0.0015, release=0.05):
    """Look-ahead brickwall: gain follows the peak a little early, so nothing crosses the ceiling."""
    d = int(look * SR)
    need = np.minimum(1.0, ceil / (np.abs(x) + 1e-12))
    # running minimum over the look-ahead window, then a smoothed release
    padded = np.concatenate([need, np.ones(d)])
    g = np.min(np.stack([padded[i:i + len(x)] for i in range(d + 1)]), axis=0)
    kr = np.exp(-1 / (release * SR))
    out = np.empty_like(g)
    s = 1.0
    # coarse loop on 16-sample blocks keeps it fast
    blk = 16
    for i in range(0, len(g), blk):
        m = g[i:i + blk].min()
        s = m if m < s else min(m, 1 - (1 - s) * kr ** blk)
        out[i:i + blk] = s
    y = x * np.minimum(out, g)
    return np.clip(y, -ceil, ceil)


def saturate(x, drive):
    return np.tanh(drive * x) / np.tanh(drive)


# ---------------------------------------------------------------- analysis
def kweight(x):
    """Rough K-weighting: 60 Hz high-pass plus a +4 dB shelf above 1.5 kHz."""
    return filt(hp(x, 60), "hshelf", 1500, 0.707, 4.0)


def loudness(x):
    on = onset(x)
    seg = kweight(x)[on: on + int(0.4 * SR)]
    return 20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12)


def onset(x, frac=0.05):
    a = np.abs(x)
    return int(np.argmax(a > frac * a.max()))


def shot_onsets(x, gap=1.0):
    h = int(0.005 * SR)
    env = np.sqrt(np.convolve(x ** 2, np.ones(h) / h, mode="same"))
    above = env > 0.3 * env.max()
    edges = np.where(above[1:] & ~above[:-1])[0]
    ons = []
    for e in edges:
        if not ons or e - ons[-1] > gap * SR:
            ons.append(e)
    return ons


def take(x, index, maxlen, gap=1.0):
    """Shot number <index> of a take, from 4 ms before its onset up to the next shot or maxlen."""
    ons = shot_onsets(x, gap)
    o = ons[min(index, len(ons) - 1)]
    a = np.abs(x[max(0, o - int(0.02 * SR)): o + int(0.02 * SR)])
    o = max(0, o - int(0.02 * SR)) + int(np.argmax(a > 0.1 * a.max()))
    end = o + int(maxlen * SR)
    nxt = [n for n in ons if n > o + int(0.05 * SR)]
    if nxt:
        end = min(end, nxt[0] - int(0.01 * SR))
    seg = x[max(0, o - int(0.004 * SR)): end].copy()
    seg -= np.mean(seg[: int(0.003 * SR)])
    return fade_out(seg, min(0.05, len(seg) / SR / 4))


def fade_out(x, sec):
    n = min(len(x), int(sec * SR))
    if n > 0:
        x[len(x) - n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    return x


def fit(x, n):
    return np.pad(x, (0, max(0, n - len(x))))[:n]


# ---------------------------------------------------------------- layers
def decay(n, tau, attack=0.0005):
    t = np.arange(n) / SR
    return np.minimum(1, t / attack) * np.exp(-t / tau)


def sub_kick(n, f0, tau, rng):
    t = np.arange(n) / SR
    f = f0 * (1 + 1.0 * np.exp(-t / 0.012)) * (1 + 0.02 * rng.standard_normal())
    ph = 2 * np.pi * np.cumsum(f) / SR
    k = np.sin(ph) * decay(n, tau, 0.0015)
    return np.tanh(2.2 * k) / np.tanh(2.2)  # a little 2nd/3rd harmonic so small speakers show it


def room_ir(n, rt60, rng, slap_ms, damp=3500):
    """Indoor room: a few early reflections then a dense tail whose highs die faster."""
    h = np.zeros(n)
    for ms, g in zip(sorted(rng.uniform(4, 25, 5)) + [slap_ms], [0.5, 0.4, 0.33, 0.27, 0.22, 0.45]):
        i = int(ms * SR / 1000)
        if i < n:
            h[i] += g * rng.choice([-1, 1])
    t = np.arange(n) / SR
    start = int(0.02 * SR)
    nz = rng.standard_normal(n)
    tail = lp(nz, damp) * np.exp(-6.9 * t / rt60) + 0.4 * hp(nz, damp) * np.exp(-6.9 * t / (rt60 * 0.4))
    tail[:start] *= np.linspace(0, 1, start)
    h += 0.09 * tail
    return lp(h, 6000)


def outdoor_ir(n, rng, length=1.0):
    """Outdoors: ground slap, a handful of far-wall echoes (later ones duller), thin diffuse tail."""
    h = np.zeros(n)
    t = np.arange(n) / SR
    for k, ms in enumerate(sorted(rng.uniform(110, 650, 6))):
        i = int(ms * SR / 1000)
        if i + 400 < n:
            blip = np.zeros(n)
            blip[i] = 0.32 * np.exp(-ms / 500) * rng.uniform(0.6, 1.0)
            h += lp(blip, 2600 - 280 * k)
    nz = lp(rng.standard_normal(n), 1400)
    h += 0.035 * nz * np.exp(-6.9 * t / length) * np.minimum(1, t / 0.05)
    return h


def rolling_ir(n, rng, length=1.6):
    """Distant: a long, low, lumpy roll (echoes off far terrain blurred together)."""
    t = np.arange(n) / SR
    lumps = np.ones(n) * 0.3
    for c in rng.uniform(0.08, length * 0.8, 5):
        lumps += rng.uniform(0.4, 1.0) * np.exp(-((t - c) / 0.09) ** 2)
    nz = lp(rng.standard_normal(n), 700, 4)
    h = 0.06 * nz * lumps * np.exp(-6.9 * t / length) * np.minimum(1, t / 0.04)
    h[0] += 1.0
    return h


# ---------------------------------------------------------------- per class
# Share of 30-150 Hz in the first 150 ms of the dry shot, dB of the total (the thump is scaled to hit it).
# The old plain recordings sat at about -15 to -25 dB; heavier guns get more, pistols and SMGs stay tight.
LOWDB = {"pistol": -9.0, "smg": -9.5, "rifle": -6.5, "lmg": -6.0, "revolver": -6.5, "shotgun": -4.5, "sniper": -4.0,
         "supp_pistol": -11.0, "supp_rifle": -10.0}
# thump freq Hz, kick tau s, kick / low-band balance inside the thump, crack level, crack tau s, sat drive, mech level,
# mech delay ms, room RT60 s, in / out / far lengths s, body high cut Hz
CLASS = {
    "pistol":   dict(f=150, tau=0.035, kick=0.30, low=1.4, crack=1.0, ctau=0.006, drive=2.0, mech=0.10, md=9,
                     rt=0.38, lens=(0.45, 0.75, 1.4), hcut=9000),
    "smg":      dict(f=125, tau=0.028, kick=0.26, low=1.3, crack=0.9, ctau=0.005, drive=2.0, mech=0.11, md=7,
                     rt=0.30, lens=(0.36, 0.58, 1.3), hcut=8500),
    "rifle":    dict(f=105, tau=0.050, kick=0.38, low=1.6, crack=1.0, ctau=0.008, drive=2.4, mech=0.10, md=12,
                     rt=0.42, lens=(0.55, 0.85, 1.5), hcut=9000),
    "lmg":      dict(f=95, tau=0.055, kick=0.42, low=1.7, crack=0.9, ctau=0.008, drive=2.6, mech=0.12, md=13,
                     rt=0.42, lens=(0.5, 0.8, 1.5), hcut=8000),
    "revolver": dict(f=115, tau=0.060, kick=0.40, low=1.6, crack=1.1, ctau=0.009, drive=2.3, mech=0.06, md=6,
                     rt=0.45, lens=(0.6, 0.95, 1.5), hcut=9500),
    "shotgun":  dict(f=72, tau=0.090, kick=0.55, low=2.0, crack=0.7, ctau=0.010, drive=2.8, mech=0.05, md=20,
                     rt=0.50, lens=(0.75, 1.1, 1.7), hcut=7000),
    "sniper":   dict(f=62, tau=0.110, kick=0.60, low=2.1, crack=1.3, ctau=0.012, drive=2.8, mech=0.05, md=25,
                     rt=0.60, lens=(0.9, 1.4, 1.9), hcut=10000),
    # suppressed: no supersonic-style crack boost, small thump, heavy high cut, the action clack is the star
    "supp_pistol": dict(f=170, tau=0.025, kick=0.14, low=1.0, crack=0.35, ctau=0.004, drive=1.6, mech=0.45, md=5,
                        rt=0.30, lens=(0.32, 0.45, 0), hcut=4200),
    "supp_rifle":  dict(f=130, tau=0.030, kick=0.18, low=1.1, crack=0.4, ctau=0.004, drive=1.7, mech=0.40, md=7,
                        rt=0.32, lens=(0.4, 0.6, 0), hcut=4800),
}

L = "lib"  # source key for the Free Firearm Sound Library
# class -> in takes, out takes, far takes; each (source, file or id, shot index)
TAKES = {
    "rifle": ([(L, "AR-15/D_32P", 0), (L, "SKS/U_14P", 0), (L, "AR-15/D_32P", 1)],
              [(L, "AR-15/D_24P", 0), (L, "SKS/U_19P", 0), (L, "AR-15/D_24P", 1)],
              [(L, "AR-15/D_24P", 0), ("fs", "427597", 0)]),
    "lmg": ([(L, "AK-47/C_28P", 0), (L, "AK-47/C_28P", 1), (L, "AK-47/C_28P", 2)],
            [(L, "AK-47/C_31P", 0), (L, "AK-47/C_34P", 0), (L, "AK-47/C_34P", 1)],
            [(L, "AK-47/C_31P", 0), ("fs", "427597", 0)]),
    "smg": ([(L, "Carl Gustav M45/G_31P", 0), (L, "PPSh/P_30P", 0), (L, "Carl Gustav M45/G_31P", 1)],
            [(L, "Carl Gustav M45/G_20P", 0), (L, "PPSh/P_16P", 0), (L, "Carl Gustav M45/G_20P", 1)],
            [(L, "Carl Gustav M45/G_20P", 0), (L, "PPSh/P_16P", 0)]),
    "pistol": ([(L, "Walther PPQ/X_39P", 0), (L, "1911/A_42P", 0), (L, "Bersa/F_47P", 0)],
               [(L, "Walther PPQ/X_31P", 0), (L, "1911/A_34P", 0), (L, "Bersa/F_41P", 0)],
               [(L, "Walther PPQ/X_31P", 0), (L, "1911/A_34P", 0)]),
    "revolver": ([(L, "Smith & Wesson 642/V_27P", 0), (L, "Ruger Single Six/S_14P", 0), (L, "Smith & Wesson 642/V_27P", 1)],
                 [(L, "Smith & Wesson 642/V_22P", 0), (L, "Ruger Single Six/S_11P", 0), (L, "Smith & Wesson 642/V_22P", 1)],
                 [(L, "Smith & Wesson 642/V_22P", 0), (L, "Ruger Single Six/S_11P", 0)]),
    "shotgun": ([(L, "Nova/O_21P", 0), (L, "Model 12/K_22P", 0), (L, "CD/H_21P", 0)],
                [(L, "Nova/O_17P", 0), (L, "Model 12/K_17P", 0), (L, "CD/H_16P", 0)],
                [(L, "Nova/O_17P", 0), (L, "Model 12/K_17P", 0)]),
    "sniper": ([(L, "Tikka/W_29P", 0), (L, "Mosin Nagant/M_21P", 0), (L, "1917/B_24P", 0)],
               [(L, "Tikka/W_24P", 0), (L, "Mosin Nagant/M_26P", 0), (L, "1917/B_16P", 0)],
               [(L, "Tikka/W_24P", 0), (L, "Mosin Nagant/M_26P", 0)]),
    # real suppressed recordings (freesound, CC0); shot index counts shots >= gap apart
    "supp_pistol": ([("fs", "828790", 0), ("fs", "827945", 0), ("fs", "828790", 1)],
                    [("fs", "828790", 2), ("fs", "693855", 0), ("fs", "675677", 0)], []),
    "supp_rifle": ([("fs", "732250", 0), ("fs", "182815", 0), ("fs", "184360", 4)],
                   [("fs", "732250", 1), ("fs", "182815", 1), ("fs", "184360", 7)], []),
}
GAP = {"828790": 0.5, "675677": 0.5, "732250": 0.5, "182815": 1.5, "184360": 0.8}
# bolt / action clacks: (freesound id, onset seconds)
CLACKS = [("370345", 0.85), ("370345", 2.25), ("370345", 4.30), ("370345", 6.47), ("675628", 0.19), ("675628", 0.74)]


class Sources:
    def __init__(self, lib, fsdir):
        self.lib, self.fsdir, self.cache = lib, fsdir, {}

    def get(self, src, name):
        key = (src, name)
        if key not in self.cache:
            if src == L:
                path = os.path.join(self.lib, name + ".wav")
            else:
                hits = sorted(glob.glob(os.path.join(self.fsdir, "**", name + ".*"), recursive=True))
                if not hits:
                    raise SystemExit("missing freesound %s in %s" % (name, self.fsdir))
                path = hits[0]
            self.cache[key] = decode(path)
        return self.cache[key]

    def clacks(self):
        out = []
        for sid, t in CLACKS:
            x = self.get("fs", sid)
            i = int(t * SR)
            w = x[max(0, i - int(0.02 * SR)): i + int(0.03 * SR)]
            i = max(0, i - int(0.02 * SR)) + int(np.argmax(np.abs(w) > 0.3 * np.abs(w).max())) - int(0.001 * SR)
            c = hp(x[i: i + int(0.07 * SR)].copy(), 700, 4)
            c = lp(c, 9000) * decay(len(c), 0.018, 0.0003)
            out.append(c / (np.abs(c).max() + 1e-9))
        return out


def low_share(x):
    """dB share of 30-150 Hz in the first 150 ms."""
    seg = x[: int(0.15 * SR)]
    sp = np.abs(np.fft.rfft(seg, 1 << 14)) ** 2
    f = np.fft.rfftfreq(1 << 14, 1 / SR)
    return 10 * np.log10(sp[(f > 30) & (f < 150)].sum() / (sp.sum() + 1e-12) + 1e-12)


def thump_gain(body, thump, target_db):
    lo, hi = 0.0, 8.0
    for _ in range(24):
        g = (lo + hi) / 2
        if low_share(body + g * thump) > target_db:
            hi = g
        else:
            lo = g
    return (lo + hi) / 2


def build(x, cls, kind, rng, clacks):
    p = CLASS[cls]
    supp = cls.startswith("supp")
    maxlen = p["lens"][{"in": 0, "out": 1, "far": 2}[kind]]
    n = int(maxlen * SR)
    x = x / (np.abs(x).max() + 1e-9)
    if kind == "in":
        # the near take is recorded outside; keep its first ~150 ms and let the synthetic room supply the rest
        x = fit(x, n)
        keep = int((0.10 if cls == "smg" else 0.16 if not supp else 0.09) * SR)
        x[keep:] *= np.exp(-np.arange(n - keep) / (0.035 * SR))
    else:
        x = fit(x, n)

    body = filt(lp(hp(x, 150, 4 if supp else 2), p["hcut"]), "peak", 400, 1.0, -2.5)
    body = filt(body, "peak", 2800, 0.9, 2.0 if not supp else -1.0)
    crack = hp(x, 2200, 4) * decay(n, p["ctau"], 0.0002)
    lowband = filt(hp(lp(x, 220, 4), 35), "peak", p["f"], 1.2, 4.0) * decay(n, p["tau"] * 2.2, 0.001)
    kick = sub_kick(n, p["f"] * 0.75, p["tau"], rng)
    lowband /= np.abs(lowband).max() + 1e-9
    thump = p["low"] * 0.35 * lowband + p["kick"] * kick
    # scale the thump so the 30-150 Hz share of the first 150 ms hits the class target (layered, not just boosted)
    bus = body + thump_gain(body, thump, LOWDB[cls]) * thump
    pk = np.abs(bus).max() + 1e-9
    sat = saturate(bus / pk, p["drive"]) * pk
    bus = 0.55 * bus + 0.45 * sat
    bus = compress(bus, 0.35 * np.abs(bus).max(), 3.0, attack=0.003, release=0.045 if cls == "smg" else 0.07)
    dry = bus + p["crack"] * 0.6 * np.abs(bus).max() * crack / (np.abs(crack).max() + 1e-9)

    # mechanical layer
    if p["mech"] > 0 and clacks:
        c = clacks[int(rng.integers(len(clacks)))]
        d = int((p["md"] + rng.uniform(-2, 3)) * SR / 1000)
        m = np.zeros(n)
        seg = c[: max(0, n - d)]
        m[d: d + len(seg)] = seg
        if kind == "far":
            m *= 0.0
        dry += p["mech"] * np.abs(dry).max() * m

    if kind == "in":
        ir = room_ir(int(p["rt"] * 1.3 * SR), p["rt"], rng, rng.uniform(14, 24), damp=3000 if supp else 3800)
        wet = conv(dry, ir)[:n]
        out = dry + (0.55 if not supp else 0.45) * wet
    elif kind == "out":
        ir = outdoor_ir(int(maxlen * SR), rng, length=0.7 if cls in ("smg", "supp_pistol", "supp_rifle") else 1.0)
        out = dry + (0.7 if not supp else 0.4) * conv(dry, ir)[:n]
    else:  # far: distance eats the highs and the crack
        d = lp(hp(bus, 60), 1300, 4)
        ir = rolling_ir(n, rng, length=maxlen * 0.85)
        out = conv(d, ir)[:n]
    out = hp(out, 30)
    # end fade: shorter tails for the fast guns so auto fire stays clean
    out = fade_out(out, maxlen * (0.45 if kind != "far" else 0.5))
    return out


def stats(x):
    on = onset(x)
    pk = np.abs(x).max()
    rms = np.sqrt(np.mean(x[on: on + int(0.4 * SR)] ** 2))
    h = int(0.005 * SR)
    env = np.sqrt(np.convolve(x ** 2, np.ones(h) / h, mode="same"))
    i = env.argmax()
    below = np.where(env[i:] < env[i] * 0.01)[0]
    d40 = (below[0] if len(below) else len(x) - i) / SR
    seg = x[on: on + int(0.15 * SR)]
    sp = np.abs(np.fft.rfft(seg, 1 << 14)) ** 2
    f = np.fft.rfftfreq(1 << 14, 1 / SR)
    low = 10 * np.log10(sp[(f > 30) & (f < 150)].sum() / (sp.sum() + 1e-12) + 1e-12)
    return dict(dur=len(x) / SR, peak=20 * np.log10(pk + 1e-12), lufs=loudness(x),
                crest=20 * np.log10(pk / (rms + 1e-12)), d40=d40, low=low)


def main():
    lib, fsdir, out = sys.argv[1], sys.argv[2], sys.argv[3]
    before = sys.argv[4] if len(sys.argv) > 4 else None
    synth = sys.argv[5] if len(sys.argv) > 5 else None
    os.makedirs(out, exist_ok=True)
    src = Sources(lib, fsdir)
    clacks = src.clacks()
    rows = []
    for cls, sets in TAKES.items():
        made = {}
        for kind, takes in zip(("in", "out", "far"), sets):
            for i, (s, name, idx) in enumerate(takes):
                fname = "gun_%s_%s_%d" % (cls, kind, i + 1)
                rng = np.random.default_rng(zlib.crc32(fname.encode()))
                raw = take(src.get(s, name), idx, CLASS[cls]["lens"][{"in": 0, "out": 1, "far": 2}[kind]] + 0.3,
                           GAP.get(name, 1.0))
                made[fname] = (kind, build(raw, cls, kind, rng, clacks))
        # loudness target: the file being replaced, else the average of its kind in this class (old real set,
        # or the synthesised set for the suppressed classes, which had no recording before)
        ref = {}
        for fname in made:
            for d in ((synth,) if cls.startswith("supp") else (before,)):
                if d and os.path.exists(os.path.join(d, fname + ".wav")):
                    ref[fname] = (d, stats(read_wav(os.path.join(d, fname + ".wav"))))
                    break
        for fname, (kind, y) in made.items():
            if fname in ref:
                target = ref[fname][1]["lufs"]
                if cls.startswith("supp") and before:
                    # the synthesised suppressed set was louder than the real unsuppressed shots; never exceed
                    # the unsuppressed class (old real set, same room type) minus SUPP_DB
                    loud = [stats(read_wav(f))["lufs"] for f in
                            glob.glob(os.path.join(before, "gun_%s_%s_*.wav" % (cls[5:], kind)))]
                    if loud:
                        target = min(target, float(np.mean(loud)) - SUPP_DB)
            else:
                same = [r[1]["lufs"] for f, r in ref.items() if made[f][0] == kind]
                target = np.mean(same) if same else loudness(y)
            y = y * 10 ** ((target - loudness(y)) / 20)
            y = limit(y)
            y = y * 10 ** ((target - loudness(y)) / 20)  # limiter took a little; re-match, then make sure of the ceiling
            y = limit(y)
            write_wav(os.path.join(out, fname + ".wav"), y)
            a = stats(read_wav(os.path.join(out, fname + ".wav")))
            b = ref.get(fname, (None, None))[1]
            rows.append((fname, b, a, ref.get(fname, ("", None))[0]))
    hdr = "%-24s | %-38s | %-38s" % ("file", "before: dur  peak  loud  crest  -40dB  low%", "after: dur  peak  loud  crest  -40dB  low%")
    print(hdr)

    def fmt(s):
        return "-" if s is None else "%5.2fs %5.1f %5.1f %5.1f %5.2fs %5.1f" % (
            s["dur"], s["peak"], s["lufs"], s["crest"], s["d40"], s["low"])
    for fname, b, a, d in rows:
        tag = "" if not d or d == before else " (vs synth)"
        print("%-24s | %-38s | %-38s%s" % (fname, fmt(b), fmt(a), tag))


if __name__ == "__main__":
    main()
