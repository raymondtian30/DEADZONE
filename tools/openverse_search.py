#!/usr/bin/env python3
"""Search api.openverse.org for the game's sounds and list ranked candidates to pick from.

usage: python3 -I tools/openverse_search.py [role ...]      (no role: every role)
       python3 -I tools/openverse_search.py --list           (role names)

Anonymous limits are 20 requests/min and 200/day, so every response is cached in tools/openverse/cache/
(gitignored) and a cached query costs nothing. Writes tools/openverse/candidates.md: per role the best
candidates by title/tag match, licence (cc0 > pdm > by), and a length that fits the role. A human (or Claude)
reads that report, writes the chosen ids into tools/openverse/picks.json, then
`tools/fetch_openverse_sounds.py` downloads and cuts them.

Licences searched: cc0, pdm, by. Never cc-by-sa or nc.
"""
import hashlib
import json
import os
import sys
import time
import urllib.parse
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "openverse")
CACHE = os.path.join(ROOT, "cache")
API = "https://api.openverse.org/v1/audio/"
LICENSES = "cc0,pdm,by"
LIC_RANK = {"cc0": 0, "pdm": 0, "by": 1}

# role -> (queries, words wanted in title/tags, words that disqualify, min s, max s)
# "want" words score; "ban" words drop the candidate (wrong sound, music, speech).
ROLES = {
    # ---- guns: long recordings with several shots are cut into single shots by make_punchy_guns.py
    "rifle":        (["rifle gunshot", "ar-15 shots", "assault rifle shooting"], ["rifle", "ar-15", "ar15", "m16", "m4", "5.56", "shot", "gunshot"], ["music", "toy", "airsoft", "bb", "game", "loop", "silenc", "suppress"], 1, 60),
    "lmg":          (["ak-47 gunshot", "ak47 shots", "machine gun burst"], ["ak-47", "ak47", "kalashnikov", "machine gun", "7.62", "shot", "gunshot"], ["music", "toy", "airsoft", "game", "silenc", "suppress"], 1, 60),
    "smg":          (["submachine gun shots", "smg gunshot", "mp5 shooting"], ["smg", "submachine", "mp5", "uzi", "9mm", "shot", "gunshot"], ["music", "toy", "airsoft", "game", "silenc", "suppress"], 1, 60),
    "pistol":       (["pistol gunshot", "9mm handgun shot", "handgun shots"], ["pistol", "handgun", "9mm", "glock", "1911", "shot", "gunshot"], ["music", "toy", "airsoft", "game", "silenc", "suppress", "revolver"], 1, 60),
    "revolver":     (["revolver gunshot", ".357 magnum shot", "revolver shots"], ["revolver", "magnum", ".357", ".38", "shot", "gunshot"], ["music", "toy", "game", "silenc", "suppress", "cap gun"], 1, 60),
    "shotgun":      (["shotgun blast", "shotgun gunshot", "12 gauge shot"], ["shotgun", "12 gauge", "blast", "shot", "gunshot"], ["music", "toy", "game", "silenc", "suppress", "clay"], 1, 60),
    "sniper":       (["sniper rifle shot", "bolt action rifle shot", "high power rifle shot"], ["sniper", "bolt action", "rifle", "mosin", "308", "shot", "gunshot"], ["music", "toy", "game", "silenc", "suppress"], 1, 60),
    "supp_pistol":  (["suppressed pistol shot", "silenced pistol gunshot", "pistol silencer"], ["suppress", "silenc", "pistol", "9mm", "shot"], ["music", "toy", "game", "airsoft"], 1, 60),
    "supp_rifle":   (["suppressed rifle shot", "silenced rifle gunshot", "rifle suppressor"], ["suppress", "silenc", "rifle", "shot"], ["music", "toy", "game", "airsoft"], 1, 60),
    # ---- gun handling
    "reload_rifle": (["rifle magazine reload", "assault rifle reload", "ak magazine change"], ["reload", "magazine", "mag", "rifle", "ar-15", "ak"], ["music", "game", "toy", "airsoft"], 0.5, 12),
    "reload_pistol": (["pistol magazine reload", "handgun reload slide", "pistol mag insert"], ["reload", "magazine", "mag", "pistol", "handgun", "slide"], ["music", "game", "toy", "airsoft"], 0.5, 12),
    "shotgun_pump": (["shotgun pump action", "shotgun rack", "pump shotgun cock"], ["shotgun", "pump", "rack", "cock"], ["music", "game", "toy"], 0.3, 10),
    "shotgun_shell": (["shotgun shell insert", "shotgun shells loading", "shotgun shell drop"], ["shotgun", "shell", "load", "insert"], ["music", "game", "toy"], 0.3, 10),
    "dry_fire":     (["gun dry fire click", "empty gun trigger click", "pistol trigger click empty"], ["dry", "empty", "click", "trigger", "hammer"], ["music", "game", "toy", "camera", "mouse"], 0.1, 5),
    "mag_click":    (["suppressor attach", "gun attachment click", "rifle accessory click"], ["click", "attach", "screw", "snap", "metal", "gun"], ["music", "game", "toy", "mouse", "camera"], 0.1, 6),
    "hit_marker":   (["bullet impact tick", "hit marker sound", "metal ping impact"], ["hit", "impact", "tick", "ping", "bullet", "ricochet"], ["music", "game over", "voice"], 0.05, 3),
    # ---- explosions and weather
    "explosion":    (["grenade explosion", "explosion blast", "frag grenade detonation"], ["explosion", "grenade", "blast", "detonation", "bomb"], ["music", "game", "toy", "firework", "loop"], 1, 15),
    "flashbang":    (["flashbang", "stun grenade bang", "flash bang grenade", "flash grenade", "stun grenade", "concussion grenade"], ["flashbang", "flash bang", "flash", "stun", "grenade", "bang", "concussion"], ["music", "game", "toy", "loop"], 0.5, 15),
    "tinnitus":     (["tinnitus ringing", "ear ringing high pitch", "ringing in ears"], ["tinnitus", "ringing", "ring", "ears", "high pitch", "whine"], ["music", "song", "loop", "alarm clock"], 1, 30),
    "throw_whoosh": (["whoosh throw", "short whoosh swish", "arm swing whoosh"], ["whoosh", "swish", "swoosh", "throw", "air"], ["music", "game", "voice", "long"], 0.1, 4),
    "thunder_far":  (["distant thunder", "thunder rumble far", "thunder storm distant"], ["thunder", "distant", "rumble", "storm"], ["music", "rain loop", "game"], 2, 40),
    "thunder_close": (["thunder crack", "close thunder clap", "loud thunder strike"], ["thunder", "crack", "clap", "close", "strike"], ["music", "game"], 1, 40),
    "rain":         (["rain loop", "steady rain ambience", "rain on ground"], ["rain", "loop", "ambience", "ambient", "steady"], ["music", "thunder", "storm", "game", "heavy metal"], 8, 120),
    # ---- doors, glass, locks
    "door_open":    (["door open creak", "wooden door open", "door opening"], ["door", "open", "creak", "wood"], ["music", "game", "voice", "car", "garage"], 0.5, 8),
    "door_kick":    (["door kick", "kick door open", "door kicked"], ["door", "kick", "slam", "bang", "wood", "break"], ["music", "game", "voice", "car"], 0.2, 6),
    "door_slam":    (["door slam", "heavy door slam", "door slams shut"], ["door", "slam", "shut", "close"], ["music", "game", "voice", "car"], 0.3, 6),
    "glass_break":  (["glass break", "window glass shatter", "breaking glass"], ["glass", "break", "shatter", "window", "smash"], ["music", "game", "bottle"], 0.5, 8),
    "lock_click":   (["lock pick click", "lockpicking tumbler", "padlock click"], ["lock", "pick", "click", "tumbler", "pin"], ["music", "game", "voice", "mouse"], 0.1, 6),
    "lock_open":    (["lock unlock click", "padlock open", "door lock unlock"], ["lock", "unlock", "open", "click", "latch"], ["music", "game", "voice", "mouse"], 0.1, 6),
    # ---- people
    "pain":         (["male pain grunt", "man hurt grunt", "male hit grunt"], ["pain", "grunt", "hurt", "ugh", "oof", "male", "man", "hit"], ["music", "female", "woman", "girl", "child", "game over", "song"], 0.2, 6),
    "death":        (["male death scream", "man dying cry", "male death groan"], ["death", "die", "dying", "scream", "groan", "male", "man"], ["music", "female", "woman", "girl", "child", "song"], 0.4, 8),
    "radio_static": (["radio static squelch", "walkie talkie static", "radio noise"], ["radio", "static", "squelch", "walkie", "noise", "crackle"], ["music", "song", "game", "voice", "speech"], 0.5, 20),
    # ---- footsteps, one single step or a short walk of several
    "step_concrete": (["footsteps concrete", "footstep pavement", "shoe step stone"], ["footstep", "step", "walk", "concrete", "pavement", "stone", "shoe"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_gravel":  (["footsteps gravel", "walking on gravel", "gravel step"], ["footstep", "step", "walk", "gravel", "crunch"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_grass":   (["footsteps grass", "walking on grass", "grass step"], ["footstep", "step", "walk", "grass", "lawn"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_wood":    (["footsteps wood floor", "walking wooden floor", "wood step creak"], ["footstep", "step", "walk", "wood", "floor", "boards"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_metal":   (["footsteps metal", "walking on metal grate", "metal stairs step"], ["footstep", "step", "walk", "metal", "grate", "steel"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_carpet":  (["footsteps carpet", "walking on carpet", "carpet step"], ["footstep", "step", "walk", "carpet", "rug"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_tile":    (["footsteps tile", "walking on tiles", "tile floor step"], ["footstep", "step", "walk", "tile", "marble", "ceramic", "hard floor"], ["music", "game", "snow", "horse"], 0.2, 20),
    "step_puddle":  (["footsteps puddle", "stepping in puddle", "walking through water splash"], ["footstep", "step", "puddle", "splash", "water", "wet"], ["music", "game", "swim", "horse"], 0.2, 20),
    # ---- tones the game still makes in code
    "ui_click":     (["ui button click", "menu click", "interface click"], ["click", "button", "ui", "menu", "interface", "tick"], ["music", "game over", "voice", "mouse", "keyboard"], 0.03, 2),
    "nvg_toggle":   (["night vision on", "device power on beep", "electronic power up"], ["night vision", "power", "on", "activate", "electronic", "beep", "whine"], ["music", "game over", "voice"], 0.2, 5),
    "medkit":       (["healing chime", "pickup chime", "bandage heal"], ["heal", "chime", "bandage", "pickup", "bell", "medical"], ["music", "game over", "voice"], 0.2, 6),
    "stage_clear":  (["success jingle", "level complete jingle", "short victory fanfare"], ["success", "complete", "win", "victory", "fanfare", "jingle", "clear"], ["music", "song", "voice"], 0.5, 8),
    "bang_pop":     (["firecracker", "firecrackers", "single firecracker", "banger explosion", "loud bang"], ["firecracker", "bang", "pop", "banger", "crack", "blast", "explosion"], ["music", "game", "loop", "bells", "drum"], 0.2, 12),
    "tick_hit":     (["hit marker", "metal tick", "small metal hit", "click tick", "metal plink"], ["tick", "click", "plink", "metal", "hit", "ping", "tap"], ["music", "game over", "loop", "clock"], 0.05, 1.5),
    "car_engine":   (["car engine idle", "car engine running", "car driving by", "car engine loop"], ["car", "engine", "idle", "motor", "running", "drive", "pass"], ["music", "game", "horn", "crash", "alarm", "race", "formula", "motorcycle", "truck", "toy", "start"], 1, 30),
    "bullet_whiz":  (["bullet whiz by", "bullet flyby whizz", "bullet passing close whistle", "bullet ricochet whiz"], ["bullet", "whiz", "whizz", "flyby", "fly-by", "pass", "whistle", "zip", "supersonic"], ["music", "game over", "voice", "loop", "gunshot only"], 0.1, 4),
    # ---- ambient masking events (#102): looped beds, so long steady recordings
    "ambient_gust": (["wind gust", "strong wind gusts", "wind howling outside"], ["wind", "gust", "gusts", "howl", "storm", "blow"], ["music", "game", "voice", "chime", "instrument", "turbine", "rain"], 8, 120),
    "ambient_aircraft": (["airplane flyover", "plane passing overhead", "jet flyby distant", "aircraft overhead"], ["airplane", "plane", "aircraft", "jet", "flyover", "fly-by", "flyby", "overhead", "passing"], ["music", "game", "voice", "cabin", "interior", "inside", "announcement", "helicopter", "toy", "paper"], 8, 120),
    "ambient_traffic": (["distant traffic", "city traffic ambience", "highway traffic far"], ["traffic", "distant", "highway", "road", "city", "cars", "ambience"], ["music", "game", "voice", "horn", "siren", "interior", "crash"], 8, 180),
    # ---- staged magazine reloads (#93): single handling events, or a full reload cut at its onsets
    "reload_magout": (["magazine release", "magazine eject", "rifle magazine out", "mag drop"], ["magazine", "mag", "release", "eject", "out", "drop", "rifle", "pistol"], ["music", "game over", "voice", "loop", "paper", "news"], 0.1, 15),
    "reload_magin": (["magazine insert", "rifle magazine in", "magazine load click", "pistol magazine insert"], ["magazine", "mag", "insert", "in", "load", "seat", "click"], ["music", "game over", "voice", "loop", "paper", "news"], 0.1, 15),
    "reload_bolt":  (["charging handle", "rifle bolt release", "pistol slide release", "bolt carrier release"], ["charging", "bolt", "slide", "release", "rack", "cock", "handle"], ["music", "game over", "voice", "loop", "door"], 0.1, 15),
    # ---- bullet impacts (#81): single hits are cut from the onsets of each recording
    "impact_concrete": (["bullet impact concrete", "bullet hitting wall", "bullet impact stone", "bulletimpact", "bullet impacts", "bullet hit brick"], ["bullet", "impact", "hit", "concrete", "wall", "stone", "brick"], ["music", "game over", "voice", "loop", "gunshot only"], 0.1, 30),
    "impact_metal": (["bullet impact metal", "bullet hitting metal", "metal bullet hit"], ["bullet", "impact", "hit", "metal", "steel", "ping", "clang"], ["music", "game over", "voice", "loop"], 0.1, 30),
    "impact_wood":  (["bullet impact wood", "bullet hitting wood", "wood impact hit"], ["bullet", "impact", "hit", "wood", "wooden", "plank"], ["music", "game over", "voice", "loop", "door"], 0.1, 30),
    "impact_dirt":  (["bullet impact dirt", "bullet hitting ground", "bullet impact sand"], ["bullet", "impact", "hit", "dirt", "ground", "sand", "soil", "earth"], ["music", "game over", "voice", "loop"], 0.1, 30),
    "ricochet":     (["bullet ricochet", "ricochet whine", "bullet ricochet metal"], ["ricochet", "bullet", "whine", "richochet", "ping"], ["music", "game over", "voice", "loop"], 0.1, 20),
    "alarm":        (["alarm siren", "security alarm beep", "building alarm"], ["alarm", "siren", "beep", "security", "alert"], ["music", "clock", "voice", "fire truck"], 1, 20),
}


def _get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "fps-game-sound-search/1.0"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def search(query, page_size=20):
    os.makedirs(CACHE, exist_ok=True)
    qs = urllib.parse.urlencode({"q": query, "license": LICENSES, "page_size": page_size})
    path = os.path.join(CACHE, hashlib.sha1(qs.encode()).hexdigest()[:16] + ".json")
    if os.path.exists(path):
        with open(path) as f:
            return json.load(f)
    for attempt in range(4):
        try:
            data = _get(API + "?" + qs)
            break
        except urllib.error.HTTPError as e:  # 429: wait a minute
            if e.code not in (429, 500, 502, 503) or attempt == 3:
                print("giving up on %r: HTTP %d" % (query, e.code), file=sys.stderr)
                return {"results": []}
            print("HTTP %d, waiting before retry" % e.code, file=sys.stderr)
            time.sleep(65 if e.code == 429 else 8)
    with open(path, "w") as f:
        json.dump({"query": query, **data}, f)
    time.sleep(3.3)  # 20 requests per minute
    return data


def score(r, want, ban, lo, hi):
    text = (r.get("title") or "").lower() + " " + " ".join(t["name"].lower() for t in r.get("tags") or [])
    if r.get("license") not in LIC_RANK or any(b in text for b in ban):
        return None
    dur = (r.get("duration") or 0) / 1000.0
    if dur < lo or dur > hi:
        return None
    s = sum(2 for w in want if w in (r.get("title") or "").lower()) + sum(1 for w in want if w in text)
    return s - 2 * LIC_RANK[r["license"]]


def freesound_id(r):
    u = r.get("foreign_landing_url") or ""
    return u.rstrip("/").rsplit("/", 1)[-1] if "freesound.org" in u else ""


def main():
    args = sys.argv[1:]
    if "--list" in args:
        print("\n".join(ROLES))
        return
    roles = args or list(ROLES)
    os.makedirs(ROOT, exist_ok=True)
    out = ["# Openverse candidates\n"]
    for role in roles:
        queries, want, ban, lo, hi = ROLES[role]
        seen, rows = set(), []
        for q in queries:
            for r in search(q).get("results", []):
                if r["id"] in seen:
                    continue
                seen.add(r["id"])
                sc = score(r, want, ban, lo, hi)
                if sc is not None and sc > 0:
                    rows.append((sc, r))
        rows.sort(key=lambda x: -x[0])
        out.append("\n## %s  (%d found)\n" % (role, len(rows)))
        for sc, r in rows[:10]:
            tags = ",".join(t["name"] for t in (r.get("tags") or [])[:8])
            out.append("- `%s` fs=%s | %s | %s %s | %.1fs | %s | tags: %s | %s" % (
                r["id"], freesound_id(r) or "-", r["title"][:70], r["license"], r.get("license_version", ""),
                (r.get("duration") or 0) / 1000.0, r.get("creator", "?"), tags, r.get("foreign_landing_url", "")))
        print("%-14s %d candidates" % (role, len(rows)))
    with open(os.path.join(ROOT, "candidates.md"), "w") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", os.path.join(ROOT, "candidates.md"))


if __name__ == "__main__":
    main()
