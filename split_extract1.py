import pathlib
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
text = SRC.read_text(encoding="utf-8")
lines = text.splitlines(keepends=True)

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

# Extract ranges: [drawEnemies start .. segLine end] covers drawEnemies,
# drawOneEnemy, projectHeight? no - projectHeight earlier. plus segLine.
sA, eA = block("    void drawEnemies(")
sB, eB = block("    void segLine(")
print(sA + 1, eB + 1)
# segLine sits between drawOneEnemy and drawTracers
chunk = "".join(lines[sA:eB + 1])
print("chunk lines", len(chunk.splitlines()))
# write new file header
header = """package com.fpsgame.render;

import com.fpsgame.FPSGame;
import com.fpsgame.entities.Enemy;
import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Graphics2D;

/** Enemy + projectile-tracer rendering (moved out of FPSGame). */
public final class EnemyRenderer {
    private EnemyRenderer() {
    }

"""
# method bodies reference bare fields; rewrite to game.field / game.method()
# We do textual rewrite: methods become static with (FPSGame game, ...) first arg.
# drawEnemies(Graphics2D g) -> drawEnemies(FPSGame game, Graphics2D g)
# drawOneEnemy(g, distance, ...) -> (FPSGame game, Graphics2D g, ...)
# segLine(...) stays but static already? make static with game unused - keep static util.
open("/tmp/chunk.txt", "w", encoding="utf-8").write(chunk)
print("wrote /tmp/chunk.txt")
