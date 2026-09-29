import pathlib
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = p.read_text(encoding="utf-8").splitlines()
# find drawEnemies block incl drawOneEnemy + segLine: use markers
def find_block(start_marker, end_marker=None):
    s = next(i for i, l in enumerate(lines) if start_marker in l)
    # brace depth from s
    depth = 0
    started = False
    for i in range(s, len(lines)):
        depth += lines[i].count("{") - lines[i].count("}")
        if "{" in lines[i]:
            started = True
        if started and depth == 0:
            return s, i
    return s, len(lines) - 1
for m in ["    void drawEnemies(", "    void drawOneEnemy(", "    void drawTracers(", "    void segLine("]:
    try:
        s, e = find_block(m)
        print(m.strip(), s + 1, e + 1, "len", e - s + 1)
    except StopIteration:
        print("MISS", m)
for m in ["    void drawHUD(", "    void drawStatusCard(", "    void drawMinimap(", "    void drawBigMap("]:
    try:
        s, e = find_block(m)
        print(m.strip(), s + 1, e + 1, "len", e - s + 1)
    except StopIteration:
        print("MISS", m)
