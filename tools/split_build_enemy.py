import pathlib, re
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = SRC.read_text(encoding="utf-8").splitlines(keepends=True)
chunk = pathlib.Path("/tmp/chunk.txt").read_text(encoding="utf-8")

def block(s_marker):
    s = next(i for i, l in enumerate(lines) if s_marker in l)
    depth = 0
    started = False
    for i in range(s, len(lines)):
        depth += lines[i].count("{") - lines[i].count("}")
        if "{" in lines[i]:
            started = True
        if started and depth == 0:
            return s, i
    raise RuntimeError(s_marker)

sA, eA = block("    void drawEnemies(")
sB, eB = block("    void segLine(")
# Build renderer file: static methods taking FPSGame game
body = chunk
# signatures
body = body.replace("    void drawEnemies(\n            Graphics2D g\n    ) {",
                    "    public static void drawEnemies(FPSGame game,\n            Graphics2D g\n    ) {")
body = body.replace("    void drawOneEnemy(", "    public static void drawOneEnemy(FPSGame game,")
body = body.replace("    void segLine(", "    public static void segLine(FPSGame game,")
# rewrite bare member accesses to game. : fields & methods used inside chunk
names = ["enemies", "eyeX", "eyeY", "los", "viewFov", "leanEyeX", "leanEyeY",
         "leanShiftX", "projectHeight", "zbuffer", "player", "cameraHorizon",
         "occluded", "hitsWall", "recoil", "muzzle", "slideKick", "triggerPull",
         "ads01", "bobX", "bobY", "swayX", "swayY", "reloadDip", "bullets",
         "enemyBullets", "shadeRgb", "clamp", "mixRgb", "mixPacked", "worldToScreen"]
for n in names:
    body = re.sub(r"(?<![\w.])(?<!game\.)\b" + n + r"\b(?!\s*\()(?=\s*[;.\+\-\*\/\)\],])", "game." + n, body)
    body = re.sub(r"(?<![\w.])\b" + n + r"\s*\(", "game." + n + "(", body)
# segLine internal calls: game.segLine(game, ...) fix double game
body = body.replace("game.segLine(game,", "segLine(game,")
header = ("package com.fpsgame.render;\n\nimport com.fpsgame.FPSGame;\n"
          "import com.fpsgame.entities.Enemy;\nimport java.awt.BasicStroke;\n"
          "import java.awt.Color;\nimport java.awt.Graphics2D;\n"
          "import java.awt.geom.AffineTransform;\n"
          "import java.util.ArrayList;\nimport java.util.Comparator;\nimport java.util.List;\n\n"
          "/** Enemy rendering (moved out of FPSGame). */\n"
          "public final class EnemyRenderer {\n    private EnemyRenderer() {\n    }\n\n")
out = header + body + "}\n"
pathlib.Path("src/com/fpsgame/render/EnemyRenderer.java").parent.mkdir(parents=True, exist_ok=True)
pathlib.Path("src/com/fpsgame/render/EnemyRenderer.java").write_text(out, encoding="utf-8")
print("renderer lines", len(out.splitlines()))
