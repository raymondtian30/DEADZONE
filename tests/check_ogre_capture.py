"""Run one display-backed A03 game batch, or all batches, from the repository root."""
import argparse
from pathlib import Path
import re
import subprocess

from PIL import Image, ImageChops

ROOT = Path("build/p16")
BIN = "build/fpsgame-ogre"
BATCHES = {
    "screens": {
        "map": "--menu --tab 0", "loadout": "--menu --tab 1",
        "character": "--menu --tab 2 --uniform 1 --helmet 1 --gloves 1 --nvg 1 --money 1234",
        "rail": "--menu --tab 3 --rail-menu 0 --attach 0 1 2 3 4 5 6 --skin 1 --mount 2 3 1",
        "settings": "--settings", "pack": "--pack --settings",
    },
    "camera": {
        "stairs": "--stairs", "floor": "--floor", "outside": "--outside", "traffic": "--car",
        "truck": "--truck --layout 0", "center": "--center --pos 4020 4380 --yaw 0.7 --pitch 0.15",
        "orbit": "--third-person --orbit 1.1 --crouch --air 0.4",
    },
    "simulation": {
        "lights": "--time 2 --weather 1 --darken --shatter --nvg 2 --nvg-on --lens 1",
        "shot": "--primary 1 --secondary 6 --weapon 1 --frame-enemy --aim --fire",
        "utility": "--utils 0 3 --throw --grenade --smoke 180",
        "suppressor": "--fit-suppressor --holster", "reload": "--reload 0.5",
        "inspection": "--inspect 0.5", "swing": "--melee 1", "ready": "--melee-ready",
        "effects": "--kill --blast --heli", "classic": "--classic",
    },
}


def run(name, args, expected=0):
    result = subprocess.run([BIN, *map(str, args)], capture_output=True, text=True, timeout=90)
    output = result.stdout + result.stderr
    (ROOT / (name + ".log")).write_text(output)
    assert result.returncode == expected, (name, result.returncode, output[-1500:])
    return output


def check_png(path):
    with Image.open(path) as image:
        image.load()
        assert image.format == "PNG" and image.mode == "RGBA"
        width, height = image.size
        assert width in (1200, 2400) and height * 3 == width * 2
        return image.copy()


def capture(name, args, frames=2, perf=False):
    path = ROOT / (name + ".png")
    flags = ["--screenshot", path, "--seed", "7", "--layout", "3", "--fixed-step",
             "--frames", str(frames), *args.split()]
    output = run(name, [*flags, "--perf"] if perf else flags)
    assert f"saved {path} | {frames} frames | avg CPU update+render" in output
    if perf:
        ids = list(range(31 if frames > 60 else 1, frames + 1))
        for field in ("wall", "scale"):
            assert list(map(int, re.findall(rf"^{field}_sample (\d+) ", output, re.M))) == ids
        assert "updateGame" in output and "render (Metal+swap)" in output
    return check_png(path)


def check_readback():
    capture("perf-short", "", frames=2, perf=True)
    capture("perf-warm", "--weather 2", frames=62, perf=True)
    minimum = run("minimum", ["--screenshot", ROOT / "minimum.png", "--frames", "0"])
    assert "| 1 frames |" in minimum
    default = run("default", ["--screenshot", ROOT / "default.png", "--menu", "--seed", "7"])
    assert "| 120 frames |" in default
    for mode in ("hud", "hud-recovery"):
        path = ROOT / (mode + ".png")
        output = run(mode, ["--" + mode, path])
        assert "| 120 frames |" in output
        # P17: pooled Canvas textures and vertex buffers, and no OGRE view left behind after shutdown.
        assert " 0 in the second half" in output and "OGRE views left in the SDL window: 0" in output
    warm = (ROOT / "perf-warm.log").read_text()
    assert " 0 in the second half" in warm, warm[-600:]
    # P17: changing sprite bounds share bucketed pooled textures instead of allocating every frame.
    churn = run("canvas-churn", ["--canvas-churn", ROOT / "canvas-churn.png"])
    assert "| 120 frames |" in churn and " 0 in the second half" in churn, churn[-600:]
    # P17: an exception inside the Canvas listener reaches main and exits instead of hanging in ~Root.
    failed = run("canvas-fail", ["--canvas-fail", ROOT / "canvas-fail.png"], 1)
    assert "Forced Canvas failure inside the OGRE listener" in failed
    hud = check_png(ROOT / "hud.png")
    recovered = check_png(ROOT / "hud-recovery.png")
    assert hud.size == recovered.size and hud.tobytes() == recovered.tobytes()
    dpi = hud.width // 1200
    def pixel(x, y):
        return hud.getpixel((x * dpi, y * dpi))
    # Clear in the upper left, minimap in the upper right, amber ammo in the lower left.
    assert pixel(100, 100) == (89, 108, 121, 255)
    assert pixel(1100, 72) != pixel(100, 100) and pixel(1120, 700) == pixel(100, 100)
    ammo = hud.crop(tuple(x * dpi for x in (0, 630, 280, 755)))
    assert (255, 225, 70, 255) in set(ammo.getdata())
    run("failed-export", ["--screenshot", "/dev/null/frame.png", "--frames", "1"], 1)
    run("short-attach", ["--attach", "0", "1", "2", "3", "4", "5"], 2)
    run("missing-utils", ["--utils", "0", "--screenshot", "bad.png"], 2)
    run("invalid-utils", ["--utils", "4", "1"], 2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch", nargs="?", default="all", choices=["all", *BATCHES, "readback"])
    batch = parser.parse_args().batch
    ROOT.mkdir(parents=True, exist_ok=True)
    for name, cases in BATCHES.items():
        if batch in ("all", name):
            screens = []
            for case, flags in cases.items():
                image = capture(case, flags)
                if name == "screens":
                    thumbnail = image.convert("RGB").resize((300, 200))
                    assert all(ImageChops.difference(thumbnail, other).getbbox() for other in screens)
                    screens.append(thumbnail)
            print(f"{name}: {len(cases)} captures passed", flush=True)
    if batch in ("all", "readback"):
        check_readback()
        print("Readback, failure recovery, CLI errors and performance frame ranges passed")
