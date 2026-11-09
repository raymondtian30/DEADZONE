"""Synthesise the player's own body sounds when hurt (no recordings, no third-party audio).

usage: python3 tools/make_injury_sounds.py assets/sounds

Pure Python (no numpy). Deterministic. Writes mono 16-bit 44.1 kHz:

  heartbeat.wav            one "lub-dub": two low thumps (a falling 70->38 Hz sine with a soft attack and a
                           fast decay, the second weaker) and a little low-passed noise for the chest thud
  breath_in_1/2.wav        a sharp inhale through the mouth: noise through two formant band-passes
                           (about 1.1 and 2.4 kHz), envelope rising fast and cut off at the top
  breath_out_1/2.wav       a heavy exhale: lower formants (about 0.6 and 1.4 kHz), a quick rise and a long
                           fall, with a faint voiced 105 Hz hum under it (the strain in the throat)

The game plays them slower and quieter when slightly hurt, faster and louder near death (GameSound.cpp).
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 44100


class Biquad:
    """RBJ cookbook band-pass (constant 0 dB peak) or low-pass."""

    def __init__(self, kind, f0, q):
        w = 2 * math.pi * f0 / RATE
        alpha = math.sin(w) / (2 * q)
        c = math.cos(w)
        if kind == "bp":
            b0, b1, b2 = alpha, 0.0, -alpha
        else:  # lp
            b0, b1, b2 = (1 - c) / 2, 1 - c, (1 - c) / 2
        a0, a1, a2 = 1 + alpha, -2 * c, 1 - alpha
        self.b = (b0 / a0, b1 / a0, b2 / a0)
        self.a = (a1 / a0, a2 / a0)
        self.x1 = self.x2 = self.y1 = self.y2 = 0.0

    def __call__(self, x):
        y = self.b[0] * x + self.b[1] * self.x1 + self.b[2] * self.x2 - self.a[0] * self.y1 - self.a[1] * self.y2
        self.x2, self.x1 = self.x1, x
        self.y2, self.y1 = self.y1, y
        return y


def normalise(s, peak):
    m = max(1e-9, max(abs(v) for v in s))
    return [v * peak / m for v in s]


def write(path, s):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767)) for v in s))


def thump(n, start, f_hi, f_lo, amp, decay):
    out = [0.0] * n
    phase = 0.0
    for i in range(start, n):
        t = (i - start) / RATE
        f = f_lo + (f_hi - f_lo) * math.exp(-t / 0.05)
        phase += 2 * math.pi * f / RATE
        env = (1 - math.exp(-t / 0.004)) * math.exp(-t / decay)
        out[i] = amp * env * math.sin(phase)
    return out


def heartbeat(rng):
    n = int(RATE * 0.55)
    a = thump(n, 0, 72, 40, 1.0, 0.060)
    b = thump(n, int(RATE * 0.17), 66, 38, 0.7, 0.055)
    lp = Biquad("lp", 180, 0.7)
    noise = []
    for i in range(n):
        t = i / RATE
        e = math.exp(-t / 0.03) + 0.7 * (math.exp(-(t - 0.17) / 0.03) if t >= 0.17 else 0.0)
        noise.append(lp(rng.uniform(-1, 1)) * e * 0.5)
    return normalise([a[i] + b[i] + noise[i] for i in range(n)], 0.9)


def breath(rng, dur, formants, rise, fall, hum, cut):
    n = int(RATE * dur)
    filters = [(Biquad("bp", f, q), g) for f, q, g in formants]
    lp = Biquad("lp", 5000, 0.7)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / RATE
        # Attack, hold-ish, release; `cut` makes the end abrupt (an inhale that stops at the top).
        env = (1 - math.exp(-t / rise)) * math.exp(-max(0.0, t - dur * 0.25) / fall)
        if cut and t > dur * 0.8:
            env *= max(0.0, 1 - (t - dur * 0.8) / (dur * 0.2)) ** 2
        # A slow wobble in the airflow so it does not sound like a hiss from a valve.
        flow = 1 + 0.25 * math.sin(2 * math.pi * 3.1 * t + 0.7) * math.sin(2 * math.pi * 0.9 * t)
        x = rng.uniform(-1, 1)
        v = sum(f(x) * g for f, g in filters)
        v = lp(v)
        if hum > 0:
            phase += 2 * math.pi * (105 + 6 * math.sin(2 * math.pi * 2 * t)) / RATE
            v += hum * (math.sin(phase) + 0.4 * math.sin(2 * phase) + 0.2 * math.sin(3 * phase)) * 0.15
        out.append(v * env * flow)
    return normalise(out, 0.8)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    write(os.path.join(out, "heartbeat.wav"), heartbeat(random.Random(11)))
    for k, (seed, shift) in enumerate([(21, 1.0), (22, 1.08)], start=1):
        rng = random.Random(seed)
        write(os.path.join(out, "breath_in_%d.wav" % k),
              breath(rng, 0.75, [(1100 * shift, 2.5, 1.0), (2400 * shift, 3.0, 0.6), (3600 * shift, 4.0, 0.25)],
                     0.12, 0.6, 0.0, True))
        rng = random.Random(seed + 10)
        write(os.path.join(out, "breath_out_%d.wav" % k),
              breath(rng, 1.05, [(620 * shift, 2.0, 1.0), (1400 * shift, 2.5, 0.55), (2600 * shift, 3.5, 0.2)],
                     0.05, 0.35, 0.6, False))
    print("wrote heartbeat, breath_in_1/2, breath_out_1/2 to", out)


if __name__ == "__main__":
    main()
