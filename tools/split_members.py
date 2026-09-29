import pathlib, re
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
src = SRC.read_text(encoding="utf-8")
# collect member names: fields (depth-1 declarations) + methods
members = set()
for m in re.finditer(r"^    (?:public |protected |private |static |final )*(?:void|int|double|boolean|long|float|char|byte|Color|Point|Robot|BufferedImage|Graphics2D|String|Rectangle|List|Random|Timer|JFrame|Door|Enemy|Bullet|Player|void)\s+(\w+)\s*(?:\(|=|;)", src, re.M):
    members.add(m.group(1))
for m in re.finditer(r"^    (?:public |protected |private |static |final )*\w[\w<>\[\]]*\s+(\w+)\s*\(", src, re.M):
    members.add(m.group(1))
methods = set()
for m in re.finditer(r"^\s{4}(?:public |protected |private |static |final )*\S+\s+(\w+)\s*\(", src, re.M):
    methods.add(m.group(1))
print("members", len(members), "methods", len(methods))
open("/tmp/members.txt", "w").write("\n".join(sorted(members | methods)))
for n in sorted(members | methods)[:100]:
    print(n)
