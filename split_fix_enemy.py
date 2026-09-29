import pathlib, re
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
src = SRC.read_text(encoding="utf-8")
members = set(open("/tmp/members.txt", encoding="utf-8").read().split())
# keep only real instance/const names + methods we want qualified
skip = {"FPSGame", "Open", "Vertical", "String", "Color", "Rectangle", "List",
        "Random", "Timer", "JFrame", "Door", "Enemy", "Bullet", "Player",
        "Graphics2D", "BufferedImage", "Point", "Robot", "Math", "System",
        "Thread", "ThreadLocal", "Object", "ArrayList", "Comparator"}
members -= skip
RP = pathlib.Path("src/com/fpsgame/render/EnemyRenderer.java")
t = RP.read_text(encoding="utf-8")
orig = t
# 1) method calls: name( -> game.name(  (only if not already game. / enemy. / etc.)
for n in sorted(members, key=len, reverse=True):
    if len(n) < 2:
        continue
    t = re.sub(r"(?<![\w.])(?<!game\.)(?<!enemy\.)(?<!player\.)\b" + re.escape(n) + r"\s*\(", "game." + n + "(", t)
# 2) static consts FPSGame.X: WIDTH HEIGHT NUM_RAYS etc -> FPSGame.X
for n in ["WIDTH", "HEIGHT", "NUM_RAYS", "MAP_W", "MAP_H", "FOV", "WALL_SCALE",
          "FPS", "PING_LIFE", "PLAYER_BULLET_SPEED", "PLAYER_BULLET_LIFE",
          "BULLET_SPREAD", "BULLET_VERTICAL_SPREAD", "SECONDARY_SPREAD",
          "PITCH_MAX", "MOUSE_SENS", "MOUSE_Y_SENS", "ADS_FOV", "ADS_SENS_SCALE",
          "LEAN_EYE_SHIFT", "KICK_RANGE", "KICK_DAMAGE", "KICK_STUN",
          "FIRE_MODE_NAMES", "MOVE_SPREAD_PENALTY", "FLOOR_LUT", "CEIL_LUT",
          "WALL", "WALL_DARK", "WALL_LIGHT", "RED", "DARK_RED", "GREEN",
          "YELLOW", "BLUE", "CYAN", "SKIN", "SKIN_SHADOW", "SHIRT", "SHIRT_DARK",
          "PANTS", "BOOTS", "VEST", "HELMET", "HELMET_DARK", "GUNMETAL",
          "GUNMETAL_LIGHT", "WOOD", "WOOD_DARK", "TRACER_CORE", "TRACER_GLOW",
          "DOOR", "DOOR_DARK", "DOOR_LIGHT", "SCOPE_BLACK"]:
    t = re.sub(r"(?<![\w.])(?<!FPSGame\.)\b" + n + r"\b", "FPSGame." + n, t)
# undo over-qualified locals: enemy./player./game. prefixes already handled by lookbehind mostly
# fix double FPSGame.FPSGame.
t = t.replace("FPSGame.FPSGame.", "FPSGame.")
# fix game.game.
t = t.replace("game.game.", "game.")
# fix FPSGame.game. -> game.
t = t.replace("FPSGame.game.", "game.")
# segLine internal recursion: segLine(game, -> keep; game.segLine(game, -> segLine(game,
t = t.replace("game.segLine(game,", "segLine(game,")
if t != orig:
    RP.write_text(t, encoding="utf-8")
    print("rewrote")
else:
    print("no change")
