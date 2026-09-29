import pathlib
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = SRC.read_text(encoding="utf-8").splitlines(keepends=True)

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

# We will extract drawOneEnemy (942 lines) + drawEnemies wrapper into EnemyRenderer.
s1, e1 = block("    void drawEnemies(")
s2, e2 = block("    void drawOneEnemy(")
print("drawEnemies", s1 + 1, e1 + 1)
print("drawOneEnemy", s2 + 1, e2 + 1)
# sanity: drawEnemies immediately precedes drawOneEnemy (wrapper + impl)
assert s2 > e1 or (s2 == e1 + 2 or s2 > s1)
# check what's between
print("".join(lines[e1:e1 + 5])[:500])
