import pathlib, re
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
t = p.read_text(encoding="utf-8")
# 1) relax private -> package/protected for split access
t2 = t
t2 = re.sub(r"\bprivate final Random rand\b", "final Random rand", t2)
t2 = re.sub(r"\bprivate Player player\b", "Player player", t2)
t2 = re.sub(r"\bprivate final List<", "final List<", t2)
t2 = re.sub(r"\bprivate final double\[\] zbuffer\b", "final double[] zbuffer", t2)
t2 = re.sub(r"\bprivate final boolean\[\] keys\b", "final boolean[] keys", t2)
t2 = re.sub(r"\bprivate final Timer timer\b", "final Timer timer", t2)
t2 = re.sub(r"\bprivate final JFrame frame\b", "final JFrame frame", t2)
# generic private fields of game state -> package
pat = re.compile(r"^    private (?!final|static)(?P<rest>(double|int|boolean|long|Color|Point|Robot|BufferedImage|Graphics2D|String) .*)", re.M)
t2 = pat.sub(r"    \g<rest>", t2)
t2 = t2.replace("    private int cellX(", "    int cellX(")
t2 = t2.replace("    private int cellY(", "    int cellY(")
t2 = t2.replace("    private void applyVignette(", "    void applyVignette(")
t2 = t2.replace("    private void keepLocked(", "    void keepLocked(")
t2 = t2.replace("    private static int darken(", "    static int darken(")
if t2 != t:
    p.write_text(t2, encoding="utf-8")
    print("relaxed access")
else:
    print("no change")
