#!/usr/bin/env python3
"""Download the chosen Openverse sounds, cut them and write them into assets/sounds.

usage: uv run --no-project --with numpy python -I tools/fetch_openverse_sounds.py [--dl-only] [--report] [name-prefix ...]

Needs ffmpeg on PATH and the cache written by tools/openverse_search.py (it holds each sound's preview URL).
Every pick below names a freesound id that Openverse indexes (CC0, PDM or CC-BY, chosen by title and tags; see
tools/openverse/candidates.md). Downloads go to tools/openverse/dl/<id>.mp3 (gitignored).

Each output is mono 16-bit 44.1 kHz WAV: cut to [t0, t0+length] or to the n-th onset, lead-in trimmed, fade-out,
peak normalised. --report prints peak, length and onset times of each source so a pick can be re-timed.
The gun classes are not cut here: tools/make_punchy_guns.py reads the downloads (`--dl-only` fetches them).
The credits list assets/sounds/OPENVERSE_CREDITS.md is rewritten on every full run.
"""
import glob
import json
import os
import subprocess
import sys
import urllib.request
import wave

import numpy as np

SR = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OV = os.path.join(HERE, "openverse")
DL = os.path.join(OV, "dl")
OUT = os.path.join(ROOT, "assets", "sounds")

# ---------------------------------------------------------------- the picks
# name -> list of (output file stem under assets/sounds, freesound id, options)
# options: t0 (start s), len (max s), on (use n-th onset as the start), gap (onset spacing s), pre (s kept before the
# onset), fade (s), peak (dBFS), pitch (speed factor), lp / hp (Hz), loop (cross-fade seconds, makes a loop), gain (dB)
PICKS = []


def pick(out, fsid, **o):
    PICKS.append((out, str(fsid), o))


pick("bullet_whiz", 90783, len=0.3, fade=0.08, peak=-4)                 # "Bullet_Flyby_3.wav" (kMoon, CC-BY)
pick("car_engine", 349170, t0=1.5, len=1.6, loop=0.2, peak=-8)           # "Car engine idle" (Iridiuss, CC0): replayed per car
# --- player rifle shot and reload (assets/ itself, not sounds/)
pick("../gun-reload", 256912, len=3.5, fade=0.05)                     # "Assault Rifle Reload" (Kodack, AK)
# --- enemy reloads (the first is ../gun-reload above)
pick("enemy_reload_2", 363168, len=2.8, fade=0.05)                    # "Machine gun reload"
pick("real/reload_pistol", 488329, len=3.0, fade=0.05)                # "Pistol reload.wav"
pick("real/shotgun_pump", 99217, len=1.2, fade=0.04)                  # "shotgun_racking.wav"
pick("real/shotgun_shell", 523059, len=0.9, fade=0.05)                # "Shell Bounce 1"
pick("mag_click", 441807, t0=0.65, len=0.5, fade=0.05)                 # rifle suppressor being screwed on (cc-by)
pick("dry_fire_1", 674568, len=0.3, fade=0.03)                        # "9mm Handgun Being Dry Fired"
pick("dry_fire_2", 725402, len=0.5, fade=0.03)                        # "A rifle being dry fired once"
for i, fs in enumerate((185611, 185610, 185609), 1):                  # "Metal tick 1/2/3" (kubawolanin, CC0): three takes
    pick("hit_marker_%d" % i, fs, len=0.2, fade=0.02)
# --- explosions and weather
pick("explosion", 67474, len=1.6, fade=0.2)                           # "m67 fragmentation grenade explosion 4"
pick("flashbang", 609588, len=2.3, fade=0.4)                          # "Firecracker Explosion" (unfa, CC0): a sharp bang with echo
pick("tinnitus", 541328, len=6.0, fade=1.5)                           # "After Explosion Ears Ringing"
pick("throw_whoosh", 427823, len=0.8, fade=0.1)                       # "Whoosh #1"
pick("thunder_far", 581124, len=8.0, fade=1.0)                        # "Distant Thunder 3"
pick("thunder_close", 534023, len=9.0, fade=1.2)                      # "Thunderclap"
pick("rain_loop", 584945, t0=2.0, len=24.0, loop=2.0, peak=-9)        # "Rain Loop 1"
# --- doors, glass, locks
pick("door_open", 710510, len=3.0, fade=0.15)                         # "Door Opening Creaking"
pick("door_kick", 452596, len=1.9, fade=0.15)                         # "door wood impact hit kick open sudden explode"
pick("door_slam", 389810, len=2.0, fade=0.2)                          # "Wooden Door Slamming Close"
pick("glass_1", 389793, len=2.3, fade=0.3)                            # "Breaking Glass Window"
pick("glass_2", 371094, len=1.8, fade=0.3)                            # "Glass Break 1"
pick("glass_3", 613879, len=2.3, fade=0.3)                            # "window breaking"
pick("lock_click_1", 391704, len=0.5, fade=0.04)                      # tiny padlock clicking
pick("lock_click_2", 391702, len=0.5, fade=0.04)
pick("lock_click_3", 632483, len=0.2, fade=0.02)                      # key into steel padlock
pick("lock_open", 536414, len=0.3, fade=0.03)                         # "Small Padlock Opening"
# --- people
for i, s in enumerate((547202, 547192, 547195, 547204), 1):           # MrFossy adult male pain grunts
    pick("pain_%d" % i, s, len=0.6, fade=0.05)
pick("death_1", 345452, len=1.8, fade=0.2)                            # "Male_Death_01"
pick("death_2", 547182, len=1.4, fade=0.2)                            # "Voice_AdultMale_DeathScream_03"
pick("radio_static_1", 219820, t0=2.0, len=0.8, fade=0.1, peak=-6)    # "Bad Radio Noise"
pick("radio_static_2", 338149, t0=3.0, len=0.8, fade=0.1, peak=-6)    # "Radio Noise 12"
pick("radio_static_3", 360309, t0=4.0, len=0.8, fade=0.1, peak=-6)    # VHF radio noise
# --- tones that used to be synthesised in code
pick("ui_click", 253168, len=0.2, fade=0.02)                          # "SFX UI Button Click"
pick("nvg_toggle", 636090, len=1.7, fade=0.2)                         # "Night Vision" (cc-by)
pick("medkit", 483608, len=0.6, fade=0.1)                             # "Improvement/Healing Chime"
pick("stage_clear", 677858, len=3.4, fade=0.4)                        # "Game Success Fanfare Short"

# --- ambient masking events (#102): seamless loops, faded in and out by the game with the event
pick("ambient_gust", 29532, t0=1.5, len=20.0, loop=2.0, peak=-6)       # "wind3.wav" (eliasheuninck, CC0): gusts and whistling
pick("ambient_aircraft", 235957, t0=2.5, len=8.0, loop=1.5, peak=-6)   # "Airplane Overhead.wav" (mffm, CC0): its loudest stretch
pick("ambient_traffic", 646670, t0=1.0, len=30.0, loop=2.0, peak=-6)   # "Cars Driving On The Road Ambience [Far Distance]" (SoundDesignForYou, CC0)
# --- staged magazine reloads (#93): mag out, mag in and (from empty) the bolt or slide release, per family
pick("real/reload_rifle_magout_1", 678870, len=0.5, fade=0.08, peak=-3)    # "AR15 Ejecting a Loaded Magazine 1" (DrinkingWindGames, CC-BY)
pick("real/reload_rifle_magout_2", 678871, len=0.4, fade=0.08, peak=-3)    # "AR15 Ejecting a Loaded Magazine 2" (DrinkingWindGames, CC-BY)
pick("real/reload_rifle_magout_3", 655763, len=0.7, fade=0.1, peak=-3)     # "Sniper Mag Released" (VIPERSTRONG, CC0)
pick("real/reload_rifle_magin_1", 678875, on=0, gap=0.3, pre=0.12, len=0.8, fade=0.1, peak=-3)      # "AR15 Inserting a Loaded Magazine 2" (DrinkingWindGames, CC-BY)
pick("real/reload_rifle_magin_2", 678873, on=0, gap=0.3, pre=0.12, len=0.7, fade=0.1, peak=-3)      # "AR15 Inserting an Empty Magazine 2" (DrinkingWindGames, CC-BY)
pick("real/reload_rifle_magin_3", 678872, on=0, gap=0.3, pre=0.12, len=0.7, fade=0.1, peak=-3)      # "AR15 Inserting an Empty Magazine 1" (DrinkingWindGames, CC-BY)
pick("real/reload_rifle_boltrelease_1", 698334, len=0.6, fade=0.1, peak=-3)   # "PSA 10.5in AR Bolt Release Press" (smill.and.welson, CC-BY)
pick("real/reload_rifle_boltrelease_2", 256912, t0=2.9, len=0.5, fade=0.1, peak=-3)   # "Assault Rifle Reload" (Kodack, CC0): its charging handle
pick("real/reload_rifle_boltrelease_3", 363168, t0=1.5, len=0.6, fade=0.1, peak=-3)   # "Machine gun reload" (SamsterBirdies, CC0): its bolt
pick("real/reload_pistol_magout_1", 589845, on=0, gap=0.5, len=0.4, fade=0.08, peak=-3)   # "Taurus G2c Magazine Release" (NoonerBear, CC0)
pick("real/reload_pistol_magout_2", 589845, on=2, gap=0.5, len=0.4, fade=0.08, peak=-3)
pick("real/reload_pistol_magout_3", 399122, len=0.6, fade=0.08, peak=-3)   # "MagazineRelease_01" (fastson, CC-BY)
pick("real/reload_pistol_magin_1", 171209, on=0, gap=0.3, pre=0.12, len=0.6, fade=0.1, peak=-3)     # "Magazine Insert" (brianhanson2nd, CC0)
pick("real/reload_pistol_magin_2", 555754, on=0, gap=0.3, pre=0.12, len=0.6, fade=0.1, peak=-3)     # "Gun-Mag Insert" (MGA95, CC-BY)
pick("real/reload_pistol_magin_3", 508242, on=0, gap=0.5, pre=0.12, len=0.6, fade=0.1, peak=-3)   # "1911 .45 Inserting Magazine Chambering Round" (shelbyshark, CC0)
pick("real/reload_pistol_boltrelease_1", 151067, len=0.3, fade=0.06, peak=-3)   # "Beretta M9 slide release" (vabadus, CC0)
pick("real/reload_pistol_boltrelease_2", 151074, len=0.25, fade=0.06, peak=-3)  # "FN Five-seveN slide release" (vabadus, CC0)
pick("real/reload_pistol_boltrelease_3", 711555, len=0.3, fade=0.06, peak=-3)   # "SIG Sauer P226 slide release" (areniporgen, CC0)
# --- bullet impacts (#81): three takes per material, and ricochet whines for hard surfaces
pick("real/impact_concrete_1", 423106, len=0.6, fade=0.15, peak=-3)    # "Guns & Explosions Album - Bullet Impact 21" (OGsoundFX, CC-BY)
pick("real/impact_concrete_2", 423107, len=0.6, fade=0.15, peak=-3)    # "Guns & Explosions Album - Bullet Impact 14" (OGsoundFX, CC-BY)
pick("real/impact_concrete_3", 150837, len=0.6, fade=0.15, peak=-3)    # "Bullet_Impact_1" (toxicwafflezz, CC-BY)
pick("real/impact_metal_1", 267893, len=0.7, fade=0.2, peak=-3)        # "Bullet Hit Metal" (coolguy244e, CC0)
pick("real/impact_metal_2", 351371, len=0.4, fade=0.1, peak=-3)        # "HeavyBulletPing" (wilhellboy, CC0)
pick("real/impact_metal_3", 351369, len=0.3, fade=0.08, peak=-3)       # "LightBulletPing" (wilhellboy, CC0)
pick("real/impact_wood_1", 369711, len=0.4, fade=0.1, peak=-3)         # "Hit Impact" (Mrguff, CC0): a wooden knock
pick("real/impact_wood_2", 319226, len=0.4, fade=0.1, peak=-3)         # "Single rock hitting wood" (worthahep88, CC0)
pick("real/impact_wood_3", 319228, len=0.3, fade=0.08, peak=-3)        # "Single Rock hitting wood 2" (worthahep88, CC0)
pick("real/impact_dirt_1", 319222, len=0.5, fade=0.15, peak=-3)        # "Single Rock hit Dirt" (worthahep88, CC0)
pick("real/impact_dirt_2", 319229, len=0.5, fade=0.15, peak=-3)        # "Single Rock hit dirt 2" (worthahep88, CC0)
pick("real/impact_dirt_3", 319216, on=1, gap=0.4, len=0.5, fade=0.15, peak=-3)   # "Stick into soft dirt" (worthahep88, CC0)
pick("real/ricochet_1", 345413, len=0.7, fade=0.2, peak=-4)            # "Bullet_Ricochet_01" (Artmasterrich, CC0)
pick("real/ricochet_2", 345412, len=0.7, fade=0.2, peak=-4)            # "Bullet_Ricochet_02" (Artmasterrich, CC0)
pick("real/ricochet_3", 394182, len=0.5, fade=0.15, peak=-4)           # "Ricochet 1" (saturdaysoundguy, CC0)

# footsteps: surface -> source recordings; the five loudest well-separated steps are cut
STEPS = {
    "concrete": [682773],         # walking footsteps on pavement
    "gravel": [530589],           # boots on gravel
    "grass": [389625, 505833],    # footsteps on grass
    "wood": [426620],             # footsteps on wood floor
    "metal": [394036, 39473],     # footsteps on metal
    "carpet": [142008, 371018],   # footsteps on a carpet
    "tile": [170500],             # tile, male tennis shoes
    "puddle": [531571, 106395],   # footsteps in puddles
}
STEP_LEN = 0.38

# gun-class recordings used by tools/make_punchy_guns.py (downloaded only)
GUN_SOURCES = [
    710084, 709873, 259758, 360607,                  # rifle
    136399,                                          # AK-47, range
    698869, 698868, 698867, 698863, 698857,          # MP5 singles (cc-by)
    244138, 371440, 687398, 391328, 385811, 391846,  # 9 mm pistol
    232750, 541818, 675641,                          # revolver
    523091, 687399, 486055, 486059, 486060, 675673,  # shotgun
    351777, 514228, 369782, 558194, 632821, 370304,  # sniper / bolt rifle
    489069, 532286, 675677, 675678, 248204, 166493,  # suppressed pistol
    182815,                                          # suppressed rifle
    508747,                                          # bolt action rifle reload (action clacks)
]


# ---------------------------------------------------------------- plumbing
def index():
    idx = {}
    for f in glob.glob(os.path.join(OV, "cache", "*.json")):
        for r in json.load(open(f)).get("results", []):
            u = r.get("foreign_landing_url") or ""
            if "freesound.org" in u:
                idx[u.rstrip("/").rsplit("/", 1)[-1]] = r
    return idx


def download(fsid, idx):
    os.makedirs(DL, exist_ok=True)
    path = os.path.join(DL, fsid + ".mp3")
    if not os.path.exists(path):
        r = idx.get(fsid)
        if not r:
            raise SystemExit("freesound id %s is not in the search cache" % fsid)
        req = urllib.request.Request(r["url"], headers={"User-Agent": "fps-game-sound-fetch/1.0"})
        with urllib.request.urlopen(req, timeout=60) as resp, open(path + ".part", "wb") as f:
            f.write(resp.read())
        os.replace(path + ".part", path)   # a broken download never leaves a short mp3 behind
    return path


def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.int16).astype(np.float64) / 32768.0


def write_wav(path, x):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(np.round(np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


def envelope(x, win=0.004):
    n = max(1, int(win * SR))
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, "same"))


def onsets(x, gap=0.25, rel=0.2):
    """Times (s) where the envelope first rises above rel * peak after at least `gap` s of being under it."""
    e = envelope(x)
    thr = rel * e.max()
    out, last_above = [], -1e9
    above = e > thr
    prev = False
    for i, a in enumerate(above):   # last_above = the last sample over the threshold so far
        if a:
            if not prev and (i - last_above) / SR >= gap:
                out.append(i / SR)
            last_above = i
        prev = a
    return out


def biquad_lp_hp(x, kind, f):
    # one-pole pair is enough for the light filtering used here
    a = np.exp(-2 * np.pi * f / SR)
    y = np.empty_like(x)
    s = 0.0
    for i, v in enumerate(x):
        s = (1 - a) * v + a * s
        y[i] = s
    return y if kind == "lp" else x - y


def trim_lead(x, db=-40):
    thr = 10 ** (db / 20) * max(np.abs(x).max(), 1e-9)
    nz = np.flatnonzero(np.abs(x) > thr)
    return x[max(0, nz[0] - int(0.004 * SR)):] if len(nz) else x


def process(x, o):
    if "pitch" in o:  # speed change by resampling
        n = int(len(x) / o["pitch"])
        x = np.interp(np.linspace(0, len(x) - 1, n), np.arange(len(x)), x)
    if "on" in o:
        ons = onsets(x, o.get("gap", 0.25))
        if o["on"] >= len(ons):
            raise SystemExit("only %d onsets, wanted #%d" % (len(ons), o["on"]))
        x = x[max(0, int((ons[o["on"]] - o.get("pre", 0.01)) * SR)):]
    elif "t0" in o:
        x = x[int(o["t0"] * SR):]
    else:
        x = trim_lead(x)
    if "len" in o:
        x = x[: int(o["len"] * SR)]
    if "hp" in o:
        x = biquad_lp_hp(x, "hp", o["hp"])
    if "lp" in o:
        x = biquad_lp_hp(x, "lp", o["lp"])
    if o.get("loop"):  # make the end flow into the start
        c = int(o["loop"] * SR)
        ramp = np.linspace(0, 1, c)
        if len(x) <= 3 * c:
            raise SystemExit("loop: clip too short for a %.1f s cross-fade" % o["loop"])
        x = np.concatenate([x[c:-c], x[-c:] * (1 - ramp) + x[:c] * ramp])
    else:
        f = min(len(x), int(o.get("fade", 0.03) * SR))
        x = x.copy()
        x[len(x) - f:] *= np.linspace(1, 0, f)
        g = min(len(x), int(0.002 * SR))
        x[:g] *= np.linspace(0, 1, g)
    pk = np.abs(x).max()
    if pk > 0:
        x = x * (10 ** (o.get("peak", -1.0) / 20) / pk)
    return x * (10 ** (o.get("gain", 0.0) / 20))


def cut_steps(srcs, idx):
    """Single footsteps: onsets of each recording, loudest first, then spread by time order."""
    cand = []
    for fsid in srcs:
        x = decode(download(str(fsid), idx))
        for t in onsets(x, gap=0.3, rel=0.25):
            seg = x[max(0, int((t - 0.012) * SR)): int((t - 0.012) * SR) + int(STEP_LEN * SR)]
            if len(seg) >= int(0.25 * SR):
                cand.append((float(np.sqrt((seg ** 2).mean())), seg))
    cand.sort(key=lambda c: -c[0])
    return [c[1] for c in cand[:5]], len(cand)


def credits(idx, used):
    lines = ["# Openverse sound credits",
             "",
             "Sounds fetched through api.openverse.org by `tools/openverse_search.py` and `tools/fetch_openverse_sounds.py`",
             "(all freesound.org recordings; licences cc0, pdm or CC-BY). CC-BY entries need the credit below.",
             "Files are mono 16-bit 44.1 kHz WAV, cut, faded and peak normalised; nothing else changed unless the",
             "Used for column says so.",
             "",
             "| Used for | Title | Author | Licence | Source |", "|---|---|---|---|---|"]
    for fsid in sorted(used, key=lambda k: used[k][0]):
        r = idx.get(fsid, {})
        lines.append("| %s | %s | %s | %s %s | %s |" % (
            ", ".join(sorted(set(used[fsid]))), (r.get("title") or "?").replace("|", "/"), r.get("creator", "?"),
            r.get("license", "?"), r.get("license_version", ""), r.get("foreign_landing_url", "")))
    with open(os.path.join(OUT, "OPENVERSE_CREDITS.md"), "w") as f:
        f.write("\n".join(lines) + "\n")


def main():
    args = sys.argv[1:]
    dl_only, report = "--dl-only" in args, "--report" in args
    prefixes = [a for a in args if not a.startswith("--")]
    idx = index()
    if dl_only:
        for s in GUN_SOURCES:
            download(str(s), idx)
        print("downloaded", len(GUN_SOURCES), "gun sources")
        return
    used = {}
    for out, fsid, o in PICKS:
        if prefixes and not any(out.startswith(p) for p in prefixes):
            continue
        x = decode(download(fsid, idx))
        if report:
            print("%-16s %s  %.1fs peak %.2f onsets %s" % (out, fsid, len(x) / SR, np.abs(x).max(),
                                                           ["%.2f" % t for t in onsets(x)[:12]]))
            continue
        y = process(x, o)
        write_wav(os.path.join(OUT, out + ".wav"), y)
        used.setdefault(fsid, []).append(out)
        print("%-18s <- %s  %.2fs" % (out, fsid, len(y) / SR))
    for surf, srcs in STEPS.items():
        if prefixes and not any(("real/step_" + surf).startswith(p) or ("step_" + surf).startswith(p) for p in prefixes):
            continue
        if report:
            continue
        segs, n = cut_steps(srcs, idx)
        if len(segs) < 5:
            print("WARNING step_%s: only %d steps found (%d candidates)" % (surf, len(segs), n))
        for k, seg in enumerate(segs, 1):
            y = process(seg, dict(fade=0.06, peak=-3.0))
            write_wav(os.path.join(OUT, "real", "step_%s_%d.wav" % (surf, k)), y)
        for s in srcs:
            used.setdefault(str(s), []).append("step_" + surf)
        print("step_%-10s %d steps from %s" % (surf, len(segs), srcs))
    if not prefixes and not report:
        for s in GUN_SOURCES:
            used.setdefault(str(s), []).append("gun sources")
        credits(idx, used)
        print("wrote credits")


if __name__ == "__main__":
    main()
