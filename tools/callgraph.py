import pathlib, re
p = pathlib.Path("src/com/fpsgame/FPSGame.java")
text = p.read_text(encoding="utf-8")
lines = text.splitlines()
# reuse methods from list_methods logic, but quick: hardcode list from previous output
methods = [
(206,"playTone"),(344,"gunSound"),(375,"secondarySound"),(388,"hitSound"),(397,"enemyShotSound"),(406,"clickSound"),(415,"kickSound"),(435,"reloadSound"),
(580,"FPSGame"),(712,"nowSec"),(726,"free"),(767,"regenerateMap"),(809,"freeSpot"),(840,"spawnEnemies"),
(893,"shadeRgb"),(900,"mixRgb"),(907,"mixPacked"),(914,"materialNoise"),(922,"loadVisualAssets"),(943,"texturedWallRgb"),(955,"renderGroundAndCeiling"),(1029,"blendLine"),
(1075,"cellX"),(1080,"cellY"),(1085,"buildWallGrid"),(1140,"wallAt"),(1155,"wallsIntersect"),
(1254,"raycast"),(1319,"lineHits"),(1393,"bulletHitsEnemyY"),(1451,"hitsWall"),(1468,"lineHitsPlayer"),
(1489,"shootMsg"),(1494,"cycleFireMode"),(1503,"kickDoor"),(1596,"shoot"),(1603,"shootOne"),(1777,"startReload"),(1807,"updateReload"),(1847,"reloadDip"),
(1868,"cameraHorizon"),(1877,"backdropHorizon"),(1885,"leanEyeX"),(1892,"leanEyeY"),(1899,"eyeX"),(1916,"eyeY"),(1932,"viewFov"),(1939,"leanShiftX"),
(1943,"emitNoise"),(1950,"noiseRadius"),(1958,"barrelWorldX"),(1965,"barrelWorldY"),(1975,"crosshairWorldHit"),(1989,"projectHeight"),(2002,"barrelToScreen"),(2043,"weaponMuzzleScreenX"),(2048,"weaponMuzzleScreenY"),
(2070,"chooseReachableWaypoint"),(2145,"updateEnemies"),(2451,"killEnemy"),(2470,"updateGame"),
(3057,"createHitParticles"),(3110,"createWallDebris"),(3129,"createMuzzleSmoke"),(3151,"shade"),(3181,"clamp"),(3192,"normAng"),(3207,"worldToScreen"),(3272,"occluded"),(3302,"renderScene"),
(3564,"drawParticles"),(3595,"drawThirdPersonPlayer"),(3645,"drawDoors"),(3769,"drawEnemies"),
(4906,"drawTracers"),(5099,"drawGun"),(5357,"drawShell"),(5370,"drawGunVignette"),(5376,"drawSecondaryGun"),(5448,"drawHUD"),(5781,"drawMinimap"),(5953,"drawBigMap"),
(6027,"actionPerformed"),(6055,"paintComponent"),(6108,"applyVignette"),(6159,"darken"),(6168,"applyCinematicGrade"),
(6206,"keyPressed"),(6269,"keyReleased"),(6284,"keyTyped"),(6294,"mousePressed"),(6326,"mouseReleased"),(6344,"mouseClicked"),(6350,"mouseEntered"),(6356,"mouseExited"),(6362,"mouseMoved"),(6444,"mouseDragged"),(6451,"keepLocked"),(6508,"main"),
]
# need method body ranges - reuse brace matching quickly
def find_end(startline):
    dd=1; started=False
    for j in range(startline-1, len(lines)):
        for ch in lines[j]:
            if ch=="{":
                dd+=1; started=True
            elif ch=="}":
                dd-=1
                if started and dd==1:
                    return j+1
    return len(lines)
ranges={}
for s,name in methods:
    e=find_end(s)
    ranges[name]=(s,e)
names=[n for _,n in methods]
# for each method body, find calls to other methods via regex \bname\s*\(
import collections
calls=collections.defaultdict(set)
for _,name in methods:
    s,e=ranges[name]
    body="\n".join(lines[s:e])
    for cand in names:
        if cand==name: continue
        if cand=="FPSGame": continue
        if re.search(r"\b"+re.escape(cand)+r"\s*\(", body):
            calls[name].add(cand)
# print callers per method
for _,name in methods:
    if calls[name]:
        print(name, "->", sorted(calls[name]))
print("---- reverse: who calls X ----")
rev=collections.defaultdict(set)
for a,bs in calls.items():
    for b in bs:
        rev[b].add(a)
for _,name in methods:
    if rev[name]:
        print(name, "<-", sorted(rev[name]))
