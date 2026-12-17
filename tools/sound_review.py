"""Make a time-coded listening reel without changing the shipped sounds.

Run python3 tools/sound_review.py review.wav > cues.txt
Use --all-takes to include every variant. Keep playback volume low at first.
The first pass preserves file levels. The second compares open-air distance
falloff at unity mixer gain, without pitch jitter, walls, pan or other voices.
"""
import argparse
from array import array
from pathlib import Path
import sys
import wave

ROOT = Path(__file__).resolve().parents[1] / "assets" / "sounds"
RATE = 44100


def samples(path):
    with wave.open(str(path), "rb") as src:
        if (src.getnchannels(), src.getsampwidth(), src.getframerate()) != (1, 2, RATE):
            raise ValueError(f"Expected mono 16-bit 44100 Hz audio in {path}")
        return src.readframes(src.getnframes())


def scaled(data, gain):
    values = array("h", data)
    if sys.byteorder != "little":
        values.byteswap()
    for i, value in enumerate(values):
        values[i] = round(value * gain)
    if sys.byteorder != "little":
        values.byteswap()
    return values.tobytes()


def review(out, all_takes):
    out.setparams((1, 2, RATE, 0, "NONE", "not compressed"))

    def cue(name, data, gain=1.0):
        minutes, seconds = divmod(out.tell() / RATE, 60)
        print(f"{int(minutes):02d}:{seconds:05.2f}  {name}  x{gain:.3f}")
        out.writeframesraw(data if gain == 1 else scaled(data, gain))
        out.writeframesraw(bytes(RATE))  # half a second between clips

    real = ROOT / "real"
    classes = sorted(p.name.removesuffix("_out_1.wav") for p in real.glob("gun_*_out_1.wav"))
    for group in classes:
        for setting in ("in", "out", "far"):
            takes = sorted(real.glob(f"{group}_{setting}_*.wav"))
            if not takes:
                raise FileNotFoundError(f"No {setting} clips for {group}")
            for path in takes if all_takes else takes[:1]:
                cue(path.stem, samples(path))

    for name in ("thunder_close", "thunder_far", "flashbang", "hit_marker_1", "hit_marker_2", "hit_marker_3"):
        cue(name, samples(ROOT / (name + ".wav")))
    rain = samples(ROOT / "rain_loop.wav")
    cue("rain loop seam", rain[-6 * RATE:] + rain[:6 * RATE])

    # GameFx.cpp, enemyShotSound and spatialize. Compare both sides of
    # FAR_GUNFIRE_AT (1300), then a point well into the distant range.
    for group in ("gun_pistol", "gun_supp_pistol", "gun_rifle", "gun_supp_rifle"):
        for distance in (1299, 1301, 2800):
            far = distance > 1300
            gain = 0.5 * (0.95 if far else 0.8) * (1 - distance / 4200) ** 1.6
            name = group + ("_far_1" if far else "_out_1")
            cue(f"{name} at {distance}", samples(real / (name + ".wav")), gain)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--all-takes", action="store_true")
    args = parser.parse_args()
    with args.output.open("xb") as stream, wave.open(stream, "wb") as target:
        review(target, args.all_takes)
