import pathlib, re
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = p.read_text(encoding="utf-8").splitlines()
depth = 0
methods = []
i = 0
n = len(lines)
while i < n:
    l = lines[i]
    stripped = l.strip()
    is_member_indent = l.startswith("    ") and not l.startswith("     ")
    if depth == 1 and is_member_indent and "(" in l and not stripped.endswith(";") \
       and not stripped.startswith("//") and not stripped.startswith("/*") and not stripped.startswith("*") and not stripped.startswith("@") \
       and not re.match(r"^(if|for|while|switch|catch|synchronized|try|do|return|new)\b", stripped):
        window = "\n".join(lines[i:i+5])
        if "{" in window:
            # find opening brace
            j = i
            d = 0
            seen = False
            end = None
            while j < n:
                for ch in lines[j]:
                    if ch == "{":
                        d += 1
                        seen = True
                    elif ch == "}":
                        d -= 1
                        if seen and d == 1 and j > i:
                            # outer depth back to class level -> method end at this line if brace balances to depth 1
                            pass
                        if seen and d == 0:
                            end = j
                            break
                if end is not None:
                    break
                j += 1
            # need depth-aware: we are at class depth 1, method opens to 2, ends when back to 1
            # recompute with class depth tracking
            j = i
            dd = 1  # class depth at method start line (before its brace)
            started = False
            end = None
            while j < n:
                for ch in lines[j]:
                    if ch == "{":
                        dd += 1
                        started = True
                    elif ch == "}":
                        dd -= 1
                        if started and dd == 1:
                            end = j
                            break
                if end is not None:
                    break
                j += 1
            if end is None:
                end = n - 1
            methods.append((i + 1, end + 1, stripped[:120], end - i + 1))
            # advance depth past method
            for k in range(i, end + 1):
                depth += lines[k].count("{") - lines[k].count("}")
            i = end + 1
            continue
    depth += l.count("{") - l.count("}")
    i += 1
print("total lines", n)
print("methods", len(methods))
tot = 0
for s, e, name, size in methods:
    print(f"{s}-{e} ({size}): {name}")
