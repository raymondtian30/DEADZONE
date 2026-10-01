import pathlib, re
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
src = p.read_text(encoding="utf-8")
# 1. Extract all field names declared at class depth (indent 4, ends with ; and no paren-body)
fields = []
for m in re.finditer(r"^    (?:(?:public|protected|private|static|final|transient|volatile)\s+)*([\w<>\[\]., ]+?)\s+(\w+)\s*(=[^;]*)?;\s*$", src, re.M):
    decl_type, name = m.group(1).strip(), m.group(2).strip()
    line = m.group(0)
    if "(" in line or ")" in line:
        continue
    # skip inner-class-like? keep all
    fields.append(name)
# keywords to exclude
kw = {"return","new","if","for","while","switch","case","else","do","try","catch","finally","throw","throws","import","package","class","interface","enum","extends","implements","instanceof","this","super","null","true","false","var"}
fields = sorted(set(f for f in fields if f not in kw and not f[0].isupper()))
print(len(fields))
print(fields)
open("/tmp/fields.txt","w").write("\n".join(fields))
