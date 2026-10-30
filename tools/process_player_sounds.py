"""Player rifle shot and reload from CC0 OpenGameArt downloads (replaces the old unattributed samples).

usage: python3 -I process_player_sounds.py <download dir> <work dir> <assets dir>
  <download dir> holds gunfire_sfx.wav (https://opengameart.org/content/random-gunfire-sfx, iamoneabe, CC0)
  and assaultriflereload1_0.wav (https://opengameart.org/content/gun-reload-sounds, SpringySpringo, CC0)
"""
import math
import os
import struct
import subprocess
import sys
import wave

DL, WORK, OUT = sys.argv[1:4]
RATE = 44100
os.makedirs(WORK, exist_ok=True)
os.makedirs(OUT, exist_ok=True)

def decode(src):
    dst = os.path.join(WORK, os.path.basename(src).replace(" ", "_") + ".wav")
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@44100", "-c", "1", src, dst], check=True)
    with open(dst, "rb") as f:
        blob = f.read()
    # afconvert writes WAVE_FORMAT_EXTENSIBLE, which the wave module rejects.
    pos = 12
    raw = b""
    while pos + 8 <= len(blob):
        cid, size = blob[pos:pos + 4], struct.unpack("<I", blob[pos + 4:pos + 8])[0]
        if cid == b"data":
            raw = blob[pos + 8:pos + 8 + size]
            break
        pos += 8 + size + (size & 1)
    raw = raw[: len(raw) // 2 * 2]
    return [s / 32768.0 for s in struct.unpack("<%dh" % (len(raw) // 2), raw)]


def save(name, x):
    peak = max(1e-9, max(abs(v) for v in x))
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack("<%dh" % len(x), *[int(max(-1, min(1, v)) * 32767) for v in x]))
    print("%-28s %5.2fs peak %.2f" % (name, len(x) / RATE, peak))


def trim(x, thresh=0.02, pad=0.01):
    idx = [i for i, v in enumerate(x) if abs(v) > thresh]
    if not idx:
        return x
    a = max(0, idx[0] - int(pad * RATE))
    b = min(len(x), idx[-1] + int(pad * 4 * RATE))
    return x[a:b]


def normalize(x, peak=0.9):
    m = max(1e-9, max(abs(v) for v in x))
    return [v * peak / m for v in x]


def fade(x, ms_in=3, ms_out=25):
    n_in = min(len(x), int(ms_in * RATE / 1000))
    n_out = min(len(x), int(ms_out * RATE / 1000))
    x = list(x)
    for i in range(n_in):
        x[i] *= i / n_in
    for i in range(n_out):
        x[-1 - i] *= i / n_out
    return x


def lowpass(x, hz):
    a = 1 - math.exp(-2 * math.pi * hz / RATE)
    y, s = [], 0.0
    for v in x:
        s += a * (v - s)
        y.append(s)
    return y


def highpass(x, hz):
    lp = lowpass(x, hz)
    return [v - l for v, l in zip(x, lp)]


def clean(x, peak=0.9, thresh=0.02, out_ms=25):
    return fade(normalize(trim(x, thresh), peak), ms_out=out_ms)



def resample(x, factor):
    """Pitch shift by reading faster (factor > 1) or slower (< 1)."""
    n = int(len(x) / factor)
    out = []
    for i in range(n):
        pos = i * factor
        j = int(pos)
        f = pos - j
        a = x[j] if j < len(x) else 0.0
        b = x[j + 1] if j + 1 < len(x) else 0.0
        out.append(a + (b - a) * f)
    return out

def echo(x, taps):
    """taps: (delay seconds, gain)."""
    n = len(x) + int(max(d for d, _ in taps) * RATE)
    out = [0.0] * n
    for i, v in enumerate(x):
        out[i] += v
    for d, gain in taps:
        o = int(d * RATE)
        for i, v in enumerate(x):
            out[i + o] += v * gain
    return out

def mix(a, b, gb=1.0):
    n = max(len(a), len(b))
    return [(a[i] if i < len(a) else 0.0) + gb * (b[i] if i < len(b) else 0.0) for i in range(n)]

shot = decode(os.path.join(DL, "gunfire_sfx.wav"))
shot = normalize(trim(shot[: int(0.5 * RATE)], 0.02), 0.95)
body = normalize(lowpass(resample(shot, 0.85), 2600), 0.95)
rifle = normalize(echo(mix(shot, body, 0.8), [(0.07, 0.3), (0.16, 0.14)]), 0.97)
save("gunshot", fade(rifle, 2, 300))
save("gun-reload", clean(decode(os.path.join(DL, "assaultriflereload1_0.wav")), 0.85, 0.03, 60))
