import pathlib, re
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
lines = p.read_text(encoding="utf-8").splitlines()
n = len(lines)
depth = 0
i = 0
results = []
CTRL = ("if","for","while","switch","catch","synchronized","try","do","return","new","else")
while i < n:
    l = lines[i]
    if depth == 1 and l.startswith("    ") and not l.startswith("     "):
        s = l.strip()
        if (s and "(" in s and not s.startswith("//") and not s.startswith("/*")
                and not s.startswith("*") and not s.startswith("@")
                and not re.match(r"^(if|for|while|switch|catch|synchronized|try|do|return|new|else)\b", s)):
            # accumulate signature until we see '{' or ';' or end of plausibility
            j = i
            sig = []
            found = None
            while j < n and j < i + 8:
                sig.append(lines[j])
                if "{" in lines[j]:
                    found = "brace"
                    break
                if ";" in lines[j]:
                    found = "semi"
                    break
                j += 1
            if found == "brace":
                # brace-match from first brace: depth goes 1 -> 2 ... back to 1
                dd = 1
                started = False
                k = i
                end = None
                while k < n:
                    for ch in lines[k]:
                        if ch == "{":
                            dd += 1
                            started = True
                        elif ch == "}":
                            dd -= 1
                            if started and dd == 1:
                                end = k
                                break
                    if end is not None:
                        break
                    k += 1
                if end is None:
                    end = n - 1
                one = " ".join(x.strip() for x in sig)
                results.append((i + 1, end + 1, end - i + 1, one[:120]))
                for t in range(i, end + 1):
                    depth += lines[t].count("{") - lines[t].count("}")
                i = end + 1
                continue
    depth += l.count("{") - l.count("}")
    i += 1
print("total", n, "methods", len(results))
for r in results:
    print(f"{r[0]}-{r[1]} ({r[2]}): {r[3]}")
