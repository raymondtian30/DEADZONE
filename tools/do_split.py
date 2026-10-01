import pathlib, re
SRC = pathlib.Path("src/com/fpsgame/FPSGame.java")
OUT = pathlib.Path("src/com/fpsgame")
text = SRC.read_text(encoding="utf-8")
lines = text.splitlines()
METHODS = [
(206,"playTone"),(344,"gunSound"),(375,"secondarySound"),
(388,"hitSound"),(397,"enemyShotSound"),(406,"clickSound"),
(415,"kickSound"),(435,"reloadSound"),(580,"FPSGame"),
(712,"nowSec"),(726,"free"),(767,"regenerateMap"),
(809,"freeSpot"),(840,"spawnEnemies"),(893,"shadeRgb"),
(900,"mixRgb"),(907,"mixPacked"),(914,"materialNoise"),
(922,"loadVisualAssets"),(943,"texturedWallRgb"),
(955,"renderGroundAndCeiling"),(1029,"blendLine"),
(1075,"cellX"),(1080,"cellY"),(1085,"buildWallGrid"),
(1140,"wallAt"),(1155,"wallsIntersect"),(1188,"raycastA"),
(1254,"raycastB"),(1268,"los"),(1319,"lineHits"),
(1393,"bulletHitsEnemyY"),(1451,"hitsWall"),
(1468,"lineHitsPlayer"),(1489,"shootMsg"),
(1494,"cycleFireMode"),(1503,"kickDoor"),(1596,"shoot"),
(1603,"shootOne"),(1777,"startReload"),(1807,"updateReload"),
(1847,"reloadDip"),(1868,"cameraHorizon"),
(1877,"backdropHorizon"),(1885,"leanEyeX"),(1892,"leanEyeY"),
(1899,"eyeX"),(1916,"eyeY"),(1932,"viewFov"),
(1939,"leanShiftX"),(1943,"emitNoise"),(1950,"noiseRadius"),
(1958,"barrelWorldX"),(1965,"barrelWorldY"),
(1975,"crosshairWorldHit"),(1989,"projectHeight"),
(2002,"barrelToScreen"),(2043,"weaponMuzzleScreenX"),
(2048,"weaponMuzzleScreenY"),(2070,"chooseReachableWaypoint"),
(2145,"updateEnemies"),(2451,"killEnemy"),(2470,"updateGame"),
(3057,"createHitParticles"),(3110,"createWallDebris"),
(3129,"createMuzzleSmoke"),(3151,"shade"),(3181,"clamp"),
(3192,"normAng"),(3207,"worldToScreen"),(3272,"occluded"),
(3302,"renderScene"),(3564,"drawParticles"),
(3595,"drawThirdPersonPlayer"),(3645,"drawDoors"),
(3769,"drawEnemies"),(3870,"drawOneEnemy"),(4839,"segLine"),
(4906,"drawTracers"),(5099,"drawGun"),(5357,"drawShell"),
(5370,"drawGunVignette"),(5376,"drawSecondaryGun"),
(5448,"drawHUD"),(5686,"drawStatusCard"),(5781,"drawMinimap"),
(5953,"drawBigMap"),(6027,"actionPerformed"),
(6055,"paintComponent"),(6108,"applyVignette"),
(6159,"darken"),(6168,"applyCinematicGrade"),
(6206,"keyPressed"),(6269,"keyReleased"),(6284,"keyTyped"),
(6294,"mousePressed"),(6326,"mouseReleased"),
(6344,"mouseClicked"),(6350,"mouseEntered"),
(6356,"mouseExited"),(6362,"mouseMoved"),
(6444,"mouseDragged"),(6451,"keepLocked"),(6508,"main"),
]
def find_end(s):
    dd = 1; st = False
    for j in range(s - 1, len(lines)):
        for ch in lines[j]:
            if ch == "{":
                dd += 1; st = True
            elif ch == "}":
                dd -= 1
                if st and dd == 1:
                    return j + 1
    return len(lines)
R = {}
for s, nm in METHODS:
    R[nm] = find_end(s)
def blk(a, b):
    return "\n".join(lines[a - 1:b])
def wcom(s):
    j = s - 2
    while j >= 1:
        t = lines[j].strip()
        if t == "" or t.startswith("//"):
            # never walk past the previous method's closing brace
            if t == "" :
                # look back: if previous non-blank is '}', stop
                k = j - 1
                while k >= 1 and lines[k].strip() == "":
                    k -= 1
                if k >= 1 and lines[k].strip() == "}":
                    break
            j -= 1
        else:
            break
    return j + 2
def relax(c):
    c = re.sub(r"\bprivate\s+static\b", "protected static", c)
    c = re.sub(r"\bprivate\b", "protected", c)
    return c
HDR = "\n".join(lines[29:205])
FLD = "\n".join([blk(457,579),blk(875,892),blk(1052,1074),blk(6100,6107)])
IMPS = """import com.fpsgame.effects.AudioManager;
import com.fpsgame.effects.Impact;
import com.fpsgame.effects.Particle;
import com.fpsgame.effects.Ping;
import com.fpsgame.effects.Tracer;
import com.fpsgame.entities.Bullet;
import com.fpsgame.entities.Enemy;
import com.fpsgame.entities.Player;
import com.fpsgame.world.Door;
import com.fpsgame.world.MapGenerator;
import com.fpsgame.world.RayHit;
import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Dimension;
import java.awt.Font;
import java.awt.GradientPaint;
import java.awt.Graphics;
import java.awt.Graphics2D;
import java.awt.MouseInfo;
import java.awt.Point;
import java.awt.Rectangle;
import java.awt.RenderingHints;
import java.awt.Robot;
import java.awt.Toolkit;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.awt.event.KeyEvent;
import java.awt.event.KeyListener;
import java.awt.event.MouseEvent;
import java.awt.event.MouseListener;
import java.awt.event.MouseMotionListener;
import java.awt.geom.AffineTransform;
import java.awt.image.BufferedImage;
import java.io.File;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.Random;
import javax.imageio.ImageIO;
import javax.sound.sampled.AudioFormat;
import javax.sound.sampled.AudioSystem;
import javax.sound.sampled.Clip;
import javax.sound.sampled.DataLine;
import javax.sound.sampled.SourceDataLine;
import javax.swing.JFrame;
import javax.swing.JPanel;
import javax.swing.SwingUtilities;
import javax.swing.Timer;"""
def emit(cls, ext, parts, abstract=False):
    o = ["package com.fpsgame;", "", IMPS, "",
         "public %sclass %s extends %s {" % (
             "abstract " if abstract else "", cls, ext), ""]
    o.extend(parts)
    o.append("}")
    return "\n".join(o)
def sig_of(nm):
    s = [s for s, n in METHODS if n == nm][0]
    raw = blk(s, s)
    # multi-line sigs: extend until line with '{' or ')'+'{'
    j = s
    while "{" not in raw and j < s + 6:
        j += 1
        raw += " " + lines[j - 1].strip()
    # keep up to first '{'
    raw = raw.split("{")[0].strip()
    # drop trailing comments already excluded; normalize spaces
    raw = re.sub(r"\s+", " ", raw)
    return raw
def abstract_of(nm):
    sig = sig_of(nm)
    # static methods can't be abstract: keep base defs only for statics.
    if "static" in sig.split("(")[0].split():
        return None
    # strip private/protected/public -> public abstract (listener methods
    # like mouseMoved must stay public).
    sig = re.sub(r"^\s*(protected|private|public)\s+", "", sig)
    sig = re.sub(r"^\s*static\s+", "", sig)
    return "    public abstract " + sig + ";"
def patch(s):
    s = s.replace("static final double LEAN_EYE_SHIFT = 42;",
        "static final double LEAN_EYE_SHIFT = 150;\n\n    // Screen-space lean slide (pixels at full lean). Pure horizontal\n    // translation like a real head move - no camera roll.\n    static final int LEAN_SCREEN_SHIFT = 130;")
    s = s.replace(") * player.lean * LEAN_EYE_SHIFT;",
        ") * -player.lean * LEAN_EYE_SHIFT;")
    s = s.replace("return (int)(player.lean * 70);",
        "return (int)(player.lean * LEAN_SCREEN_SHIFT);")
    s = s.replace(
        "        g.translate(leanShiftX(), 0);\n        g.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);",
        "        // Lean is a pure sideways head move: translate only, no roll.\n        g.translate(leanShiftX(), 0);")
    s = s.replace(
        "            screen.translate(leanShiftX(), 0);\n            screen.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);",
        "            screen.translate(leanShiftX(), 0);")
    s = s.replace(
        "            g.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);\n            drawGun(g);",
        "            g.translate(leanShiftX() * 0.35, 0);\n            drawGun(g);")
    s = s.replace(
        "        // A slight shoulder offset keeps the avatar out of the exact centre.\n        double shoulder = thirdPerson ? -46 : 0;",
        "        // Shoulder side: default right, lean swaps it (Q = left\n        // shoulder, E = right shoulder) to see around either side.\n        double shoulder = 0;\n        if (thirdPerson) {\n            shoulder = player.lean < -0.25 ? 46 : -46;\n        }")
    return s
# Chain (base -> leaf). Two call directions exist:
#  (a) DOWN calls (initGame -> world/audio/spawn; loop/input/render ->
#      everything): satisfied by abstract decls in the base + dynamic
#      dispatch to the leaf implementation.
#  (b) UP calls (everything -> low-level math in ancestors): satisfied by
#      real definitions in ancestors.
# So the generator adds `abstract ...;` declarations for every moved
# instance method into GameBase, and marks GameBase abstract.
BASE_M = ["nowSec", "shadeRgb", "mixRgb", "mixPacked",
 "materialNoise", "clamp", "shade", "normAng", "darken"]
FX_M = ["playTone", "gunSound", "secondarySound", "hitSound",
 "enemyShotSound", "clickSound", "kickSound", "reloadSound",
 "applyVignette", "applyCinematicGrade",
 "loadVisualAssets", "texturedWallRgb", "renderGroundAndCeiling",
 "blendLine"]
WORLD_M = ["free", "regenerateMap", "freeSpot", "spawnEnemies",
 "cellX", "cellY", "buildWallGrid", "wallAt",
 "wallsIntersect", "raycastA", "raycastB", "los", "lineHits",
 "bulletHitsEnemyY", "hitsWall", "lineHitsPlayer", "cameraHorizon",
 "backdropHorizon", "leanEyeX", "leanEyeY", "eyeX", "eyeY",
 "viewFov", "leanShiftX", "projectHeight", "worldToScreen",
 "occluded"]
ACTORS_M = ["emitNoise", "noiseRadius",
 "chooseReachableWaypoint", "updateEnemies", "killEnemy"]
COMBAT_M = ["shootMsg", "cycleFireMode", "kickDoor", "shoot",
 "shootOne", "startReload", "updateReload", "reloadDip",
 "barrelWorldX", "barrelWorldY", "crosshairWorldHit",
 "barrelToScreen", "weaponMuzzleScreenX", "weaponMuzzleScreenY",
 "updateGame", "createHitParticles", "createWallDebris",
 "createMuzzleSmoke"]
RENDER_M = ["renderScene","drawParticles","drawThirdPersonPlayer",
 "drawDoors","drawEnemies","drawOneEnemy","segLine","drawTracers",
 "drawGun","drawShell","drawGunVignette","drawSecondaryGun",
 "drawHUD","drawStatusCard","drawMinimap","drawBigMap"]
ENEMY_RENDER_M = ["drawEnemies", "drawOneEnemy", "segLine"]
GUN_RENDER_M = ["drawTracers", "drawGun", "drawShell",
 "drawGunVignette", "drawSecondaryGun"]
HUD_M = ["drawHUD", "drawStatusCard", "drawMinimap", "drawBigMap"]
SCENE_M = ["renderScene", "drawParticles",
 "drawThirdPersonPlayer", "drawDoors"]
SHELL_M = ["actionPerformed","paintComponent","keyPressed",
 "keyReleased","keyTyped","mousePressed","mouseReleased",
 "mouseClicked","mouseEntered","mouseExited","mouseMoved",
 "mouseDragged","keepLocked","main"]
def m2(nm):
    s = [s for s, n in METHODS if n == nm][0]
    e = R[nm]
    c = relax(blk(wcom(s), e))
    # Widen package-private instance methods to public so they can
    # implement the public abstract declarations in GameBase.
    c = re.sub(r"(?m)^    (?!protected|private|public|static)(?=\w[\w<>\[\]]*\s+\w+\s*\()",
               "    public ", c)
    return c
HDR2 = relax(HDR)
# FLD already contains declarations; ctor assigns timer/frame/player etc.
# Drop 'final' from instance fields moved to GameCore so subclass ctors
# are legal (leaf ctor only calls super).
FLD2 = relax(FLD)
FLD2 = FLD2.replace("    final Random rand", "    Random rand")
FLD2 = FLD2.replace("    final List<", "    List<")
FLD2 = FLD2.replace("    final double[] zbuffer", "    double[] zbuffer")
FLD2 = FLD2.replace("    final boolean[] keys", "    boolean[] keys")
FLD2 = FLD2.replace("    final Timer timer;", "    Timer timer;")
FLD2 = FLD2.replace("    final JFrame frame;", "    JFrame frame;")
FLD2 = FLD2.replace("    final double[] viewDirX", "    double[] viewDirX")
FLD2 = FLD2.replace("    final double[] viewDirY", "    double[] viewDirY")
ctor_full = relax(blk(wcom(580), R["FPSGame"]))
# Split ctor into: protected initGame(JFrame) helper + thin ctors.
# Replace "public FPSGame(JFrame frame) {" header with helper header.
init_body = ctor_full.replace("public FPSGame(JFrame frame) {",
                              "protected void initGame(JFrame frame) {", 1)
files = {}
base_parts = [HDR2, FLD2,
    "    public GameBase(JFrame frame) {\n        initGame(frame);\n    }",
    init_body.replace("protected void initGame(",
                      "protected void initGame(", 1),
    "    protected GameBase() {\n    }"]
for m in BASE_M:
    base_parts.append(m2(m))
# Abstract forward declarations so mid-chain callers (initGame, action,
# paint, input) compile against leaf implementations.
DOWN = (["loadVisualAssets", "buildWallGrid", "free", "los",
 "spawnEnemies", "updateGame", "renderScene", "drawHUD",
 "applyVignette", "applyCinematicGrade", "shootMsg",
 "regenerateMap", "shootOne", "startReload", "kickDoor",
 "cycleFireMode", "keepLocked", "drawEnemies", "drawTracers",
 "viewFov", "eyeX", "eyeY", "shoot", "mouseMoved"])
seen = set()
absdecls = []
for nm in DOWN:
    # map raycast aliases: none here
    a = abstract_of(nm)
    if a is not None and a not in seen:
        seen.add(a)
        absdecls.append(a)
base_parts.append("\n".join(absdecls))
files["GameBase.java"] = emit("GameBase",
 "JPanel implements ActionListener, KeyListener, MouseListener, MouseMotionListener",
 base_parts, abstract=True)
# fix initGame name scoping: it was emitted as member of GameBase - good.
files["GameFx.java"] = emit("GameFx", "GameBase",
 [m2(m) for m in FX_M] + ["    protected GameFx() {\n    }"], abstract=True)
files["GameWorld.java"] = emit("GameWorld", "GameFx",
 [m2(m) for m in WORLD_M] + ["    protected GameWorld() {\n    }"], abstract=True)
files["GameActors.java"] = emit("GameActors", "GameWorld",
 [m2(m) for m in ACTORS_M] + ["    protected GameActors() {\n    }"], abstract=True)
files["GameCombat.java"] = emit("GameCombat", "GameActors",
 [m2(m) for m in COMBAT_M] + ["    protected GameCombat() {\n    }"], abstract=True)
files["GameScene.java"] = emit("GameScene", "GameCombat",
 [m2(m) for m in SCENE_M] + ["    protected GameScene() {\n    }"], abstract=True)
files["GameActorRender.java"] = emit("GameActorRender",
 "GameScene", [m2(m) for m in ENEMY_RENDER_M]
 + ["    protected GameActorRender() {\n    }"], abstract=True)
files["GameGunRender.java"] = emit("GameGunRender",
 "GameActorRender", [m2(m) for m in GUN_RENDER_M]
 + ["    protected GameGunRender() {\n    }"], abstract=True)
files["GameHud.java"] = emit("GameHud", "GameGunRender",
 [m2(m) for m in HUD_M]
 + ["    protected GameHud() {\n    }"], abstract=True)
shell_parts = []
for m in SHELL_M:
    if m == "main":
        shell_parts.append(blk(wcom(6508), R["main"]))
    else:
        shell_parts.append(m2(m))
shell_parts.append(
 "    public GameShell(JFrame frame) {\n        initGame(frame);\n    }")
shell_parts.append("    protected GameShell() {\n    }")
files["GameShell.java"] = emit("GameShell", "GameHud", shell_parts)
for k in ("GameBase.java", "GameWorld.java", "GameScene.java",
          "GameActorRender.java", "GameGunRender.java",
          "GameHud.java"):
    files[k] = patch(files[k])
# Raycast overload names were raycastA/B internally; restore real name.
for k in files:
    files[k] = files[k].replace("RayHit raycastA(", "RayHit raycast(")
    files[k] = files[k].replace("RayHit raycastB(", "RayHit raycast(")
leaf = ["package com.fpsgame;", "", "import javax.swing.JFrame;", "",
 "public class FPSGame extends GameShell {", "",
 "    public FPSGame(JFrame frame) {", "        super(frame);",
 "    }", "", "    protected FPSGame() {", "    }", "", "}"]
files["FPSGame.java"] = "\n".join(leaf) + "\n"
for fn, content in files.items():
    (OUT / fn).write_text(content, encoding="utf-8")
    print(fn, len(content.splitlines()))




