import pathlib
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = p.read_text(encoding="utf-8").splitlines()
print("total", len(lines))
# find field-like lines at depth 1 (approx: start with 4 spaces, not containing '(' )
depth = 0
fields = []
for i, l in enumerate(lines):
    s = l.strip()
    if i < 30:
        pass
    # update depth after? approximate: count braces
    # detect depth before line
    if depth == 1:
        if l.startswith("    ") and not l.startswith("     ") and "(" not in l and (";" in l or "=" in l or "static" in l or "private" in l or "public" in l or "protected" in l or "final" in l):
            fields.append((i + 1, l[:100]))
    depth += l.count("{") - l.count("}")
print("field candidates", len(fields))
for f in fields[:60]:
    print(f)
