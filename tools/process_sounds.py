"""Turn downloaded CC0 sources into the game's mono 44.1 kHz 16-bit WAVs.

usage: python3 -I process.py <download dir> <work dir> <assets/sounds dir> <existing gunshot.wav>
"""
import math
import os
import random
import struct
import subprocess
import sys
import wave

DL, WORK, OUT, GUNSHOT = sys.argv[1:5]
RATE = 44100
random.seed(7)
os.makedirs(OUT, exist_ok=True)
os.makedirs(WORK, exist_ok=True)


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


def segments(x, thresh=0.06, gap=0.18, min_len=0.25, max_len=1.6):
    """Split a long take into separate utterances on silence."""
    win = int(0.01 * RATE)
    env = [max(abs(v) for v in x[i:i + win]) for i in range(0, len(x), win)]
    segs, start, quiet = [], None, 0
    for k, e in enumerate(env):
        if e > thresh:
            if start is None:
                start = k
            quiet = 0
        elif start is not None:
            quiet += 1
            if quiet * 0.01 >= gap:
                end = k - quiet + 1
                if min_len <= (end - start) * 0.01 <= max_len:
                    segs.append(x[max(0, start * win - 400):end * win + 2000])
                start, quiet = None, 0
    return segs


def radio(x, static):
    """Walkie-talkie treatment: band-limit, overdrive, squelch bursts."""
    band = lowpass(highpass(x, 420), 2600)
    band = normalize(band, 1.0)
    driven = [math.tanh(v * 2.6) * 0.75 for v in band]
    noise = static[:len(driven)]
    body = [d + 0.07 * n for d, n in zip(driven, noise)]
    click = [random.uniform(-1, 1) * 0.5 * math.exp(-i / 300) for i in range(int(0.05 * RATE))]
    tail = [static[i] * 0.35 * (1 - i / int(0.14 * RATE)) for i in range(int(0.14 * RATE))]
    return normalize(click + body + tail, 0.85)


def p(*parts):
    return os.path.join(DL, *parts)


# ---- footsteps (GboxMikeFozzy, subway recording) ----
for i in range(1, 7):
    src = p("01-footstep_0.ogg") if i == 1 else p("%02d-footstep.ogg" % i)
    save("step_%d" % i, clean(decode(src), 0.85, 0.03, 40))

# ---- weapons ----
save("pistol_shot", clean(decode(p("22 Pistol.wav")), 0.95, 0.02, 250)[: int(1.2 * RATE)])
save("suppressed_shot", clean(decode(p("silencer.wav")), 0.9, 0.03, 120)[: int(0.9 * RATE)])
save("enemy_reload_1", clean(decode(p("gunreload1.wav")), 0.8, 0.03))
save("enemy_reload_2", clean(decode(p("assaultriflereload1_0.wav")), 0.8, 0.03))
save("mag_click", clean(decode(p("x_gun_reload_-_starninjas", "gun_reload.1.ogg")), 0.8, 0.03))

gun = decode(GUNSHOT)
far = normalize(lowpass(lowpass(gun, 700), 900), 0.9)
# Distant report: duller and with a longer, softer tail.
save("gunshot_far", fade(far, ms_out=200))

# ---- explosions ----
save("explosion", clean(decode(p("explosion.wav")), 0.98, 0.02, 200))

# ---- doors / world ----
save("door_open", clean(decode(p("x_100-CC0-wood-metal-SFX", "door_open_01.ogg")), 0.85, 0.02, 60))
save("door_kick", clean(decode(p("x_100-CC0-wood-metal-SFX", "wood_slam_01.ogg")), 0.95, 0.02, 80))
save("door_slam", clean(decode(p("x_door_close_-_starninjas", "door.1.ogg")), 0.85, 0.02, 60))

# ---- pain / death (thebardofblasphemy, one long take) ----
grunts = segments(decode(p("death pain grunts.wav")))
grunts.sort(key=len)
print("grunt segments:", len(grunts), [round(len(s) / RATE, 2) for s in grunts])
short = [g for g in grunts if len(g) < 0.75 * RATE]
long_ = [g for g in grunts if len(g) >= 0.75 * RATE]
for i, g in enumerate(short[:4]):
    save("pain_%d" % (i + 1), fade(normalize(g, 0.85), ms_out=40))
for i, g in enumerate(long_[-2:]):
    save("death_%d" % (i + 1), fade(normalize(g, 0.85), ms_out=80))

# ---- radio static (Kresiek The Furry) ----
static = normalize(highpass(decode(p("radio_noise_loop.wav")), 300), 1.0)
for i, start in enumerate((2.0, 17.5, 33.0)):
    a = int(start * RATE)
    save("radio_static_%d" % (i + 1), fade(normalize(static[a:a + int(0.32 * RATE)], 0.55), 8, 60))

# ---- voice callouts (Kenney Voiceover Pack, male) ----
lines = {
    "target_engaged": "war_target_engaged.ogg",
    "call_for_backup": "war_call_for_backup.ogg",
    "cover_me": "war_cover_me.ogg",
    "go_go_go": "war_go_go_go.ogg",
    "hold": "hold.ogg",
    "look_out": "war_look_out.ogg",
    "reloading": "war_reloading.ogg",
    "suppressing_fire": "war_suppressing_fire.ogg",
    "watch_my_back": "war_watch_my_back.ogg",
    "get_down": "war_get_down.ogg",
    "medic": "war_medic.ogg",
    "target_destroyed": "war_target_destroyed.ogg",
}
for key, src in lines.items():
    v = clean(decode(p("x_voice", "Male", src)), 0.9, 0.02, 40)
    save("vo_" + key, v)
    save("radio_" + key, radio(v, static[int(40 * RATE):]))


# ============================================================
# Stage 2 (loadout update): usage: ... <dl2 dir>   (optional 5th argument)
# ============================================================
if len(sys.argv) > 5:
    DL2 = sys.argv[5]

    def p2(name):
        return os.path.join(DL2, name)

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

    # Flashbang (teeeece): hard bang, then a long ringing tail.
    fb = decode(p2("flash_bang.wav"))
    save("flashbang", fade(normalize(fb[: int(3.6 * RATE)], 0.97), 2, 900))

    # One clean gunshot (iamoneabe) reshaped into the other report types.
    shot = decode(p2("gunfire_sfx.wav"))
    shot = normalize(trim(shot[: int(0.5 * RATE)], 0.02), 0.95)
    boom = normalize(lowpass(resample(shot, 0.62), 1400), 0.95)
    save("shotgun_shot", fade(normalize(mix(echo(boom, [(0.05, 0.4), (0.11, 0.2)]), shot, 0.35), 0.97), 2, 220))
    crack = normalize(highpass(shot, 700), 0.9)
    save("sniper_shot", fade(normalize(echo(mix(boom, crack, 0.5), [(0.18, 0.4), (0.42, 0.25), (0.8, 0.12)]), 0.97), 2, 500))
    save("revolver_shot", fade(normalize(echo(mix(lowpass(resample(shot, 0.8), 3000), crack, 0.3), [(0.09, 0.3)]), 0.96), 2, 260))
    save("smg_shot", fade(normalize(resample(clean(decode(p("22 Pistol.wav")), 0.9, 0.02, 60)[: int(0.4 * RATE)], 1.28), 0.9), 2, 90))

    # Shotgun pump action (JumboSizedFish, toy double-barrel pack).
    save("shotgun_pump", clean(decode(p2("toy-double-barrel-shotgun-cocked.wav")), 0.85, 0.02, 40))
    save("shotgun_reload", clean(decode(p2("toy-double-barrel-shotgun-reloading.wav")), 0.8, 0.02, 60))

    # Ringing in the ears after a flashbang: two high partials, slow fade.
    ring = []
    n = int(4.0 * RATE)
    for i in range(n):
        t = i / RATE
        env = min(1.0, t * 40) * math.exp(-t * 0.9)
        ring.append(env * (0.6 * math.sin(2 * math.pi * 3150 * t) + 0.4 * math.sin(2 * math.pi * 4410 * t + 1.0)))
    save("tinnitus", fade(normalize(ring, 0.6), 2, 600))

    # Pin pull / throw whoosh.
    whoosh = []
    n = int(0.45 * RATE)
    state = 0.0
    for i in range(n):
        t = i / n
        env = math.sin(math.pi * t) ** 2
        state += (random.uniform(-1, 1) - state) * (0.04 + 0.5 * t)
        whoosh.append(env * state)
    save("throw_whoosh", fade(normalize(whoosh, 0.5), 5, 80))


    # Thunder from the explosion recording: slowed, filtered, with long echoes.
    boom0 = decode(p("explosion.wav"))
    far = lowpass(resample(boom0, 0.42), 650)
    save("thunder_far", fade(normalize(echo(far, [(0.45, 0.55), (1.05, 0.38), (1.8, 0.25), (2.7, 0.14)]), 0.9), 40, 1400))
    near = mix(lowpass(resample(boom0, 0.7), 2600), boom0, 0.35)
    save("thunder_close", fade(normalize(echo(near, [(0.3, 0.45), (0.8, 0.3), (1.5, 0.18)]), 0.95), 2, 900))
