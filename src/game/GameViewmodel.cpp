#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/Cosmetics.h"
#include "core/PerfStats.h"
#include "game/Game.h"
#include "gfx/GunModels.h"
#include "gfx/HeldGunMesh.h"
#include "gfx/MeleePose.h"
#include "core/Weapons.h"
#include "gfx/Model3D.h"
#include "gfx/Raster3D.h"

// How the gun in hand is built and posed this frame, without drawing it. Kept apart from GameGunRender.cpp
// (which draws) so that simulation code and the tests can later be built without the drawing code (OGRE plan R03a).

using namespace cfg;

// View-space camera for the viewmodel: a fixed 75 degree lens, independent of
// the world's (zooming) field of view.
m3::Camera viewmodelCamera() {
    m3::Camera cam;
    cam.f = WIDTH * 0.5 / std::tan(cfg::toRadians(75.0) * 0.5);
    cam.cx = WIDTH / 2.0;
    cam.cy = HEIGHT / 2.0;
    return cam;
}

// Everything about how the gun is held this frame: which model parts are
// where (slide, pump, suppressor) and where the gun sits in the view.
gunmodel::Params Game::viewmodelParams() const {
    gunmodel::Params p;
    p.weapon = player.slotWeapon[player.weapon];
    p.fit = slotFit[player.weapon];
    const loadout::WeaponDef& wd = wdef();
    p.suppressor = suppressedNow();
    p.aimed = ads01 > 0.7 && !thirdPerson;
    p.aimedScope = wdef().scoped && ads01 > 0.7 && !thirdPerson;   // looking through the ocular: no tube in the picture
    p.magnifierIn = magIn[player.weapon];
    p.magnifierView = p.magnifierIn && ads01 > 0.7 && !thirdPerson;   // looking through the magnifier: its tube is left out
    const bool pistolLike = wd.style == loadout::GunStyle::Pistol || wd.style == loadout::GunStyle::MachinePistol;
    p.slide = pistolLike ? slideKick * 3.2 : 0.0;
    p.hammer = wd.style == loadout::GunStyle::Revolver ? slideKick : 0.0;
    // Squeezed for the shot, let forward as the kick dies: in quarter steps, so automatic fire does not rebuild the
    // held gun every frame (the trigger is part of the model's cache key).
    p.triggerPull = std::round(std::clamp(slideKick * 1.6, 0.0, 1.0) * 4.0) / 4.0;
    if (wd.style == loadout::GunStyle::Revolver && !player.reloading) {   // (a reload steps the chambers itself)
        // A chamber (60 degrees) a shot, turning as the hammer comes back down after it.
        const int fired = std::max(0, wd.magSize - player.mag[player.weapon]);
        p.cylinderTurn = (fired - std::clamp(slideKick, 0.0, 1.0)) * (kPi / 3.0);
    }
    if (boltAction()) {
        p.boltLift = boltLift();
        p.boltBack = boltBack();
    }
    if (loadout::traits(p.weapon).action == loadout::Action::Pump && pumpT > 0) {
        double phase = 1.0 - pumpT / std::max(0.01, wd.fireDelay * 0.9);
        p.pump = (phase > 0.2 && phase < 0.85) ? std::sin((phase - 0.2) / 0.65 * kPi) * 11.0 : 0.0;
    }
    p.supportBehind = ads01 > 0.5 && !player.reloading;
    p.reload = player.reloading ? std::min(1.0, player.reloadT / std::max(0.01, player.reloadTotal)) : -1.0;
    if (!player.reloading && ammoCheckT >= 0 && boltAction()) {
        // A bolt gun's magazine is inside the stock (#23): the check lifts the bolt and draws it part way back, so
        // the top round (or the empty follower) shows in the open action. The magazine stays where it is.
        p.boltLift = std::max(p.boltLift, ammoCheckPull());
        p.boltBack = std::max(p.boltBack, ammoCheckPull() * bal::BOLT_TRAVEL * 0.5);
        p.checkRounds = ammoCheckRounds();
        p.checkCap = wdef().magSize;
    } else if (!player.reloading && ammoCheckT >= 0 && gunmodel::specMagKind(player.slotWeapon[player.weapon]) != 5) {
        // The ammo check borrows the start of a magazine reload: the hand goes to the magazine and slides it out
        // about 6 cm (a revolver's cylinder swings open), and back; the model shows what is left on the magazine
        // itself (GunModels magCheckMarks). A shotgun's tube cannot be pulled: it is only tipped toward you.
        p.reload = 0.30 * ammoCheckPull();
        p.checkRounds = ammoCheckRounds();
        p.checkCap = wdef().magSize;
    }
    if (p.reload >= 0 && player.shellReload) {
        // Shell by shell: the hand goes to the port, feeds each shell, returns to the forend and racks if
        // the gun was empty.
        const loadout::ShellPlan sp = shellPlan();
        const double tot = std::max(0.01, player.reloadTotal);
        p.shells = sp.shells;
        p.liveRounds = revolverLive;
        p.shellFrom = sp.start / tot;
        p.shellTo = sp.shellsDone() / tot;
        p.shellBack = (sp.racks ? sp.rack * 0.4 : sp.end * 0.6) / tot;
        if (sp.racks && loadout::traits(p.weapon).action == loadout::Action::Pump) {
            const double k = (player.reloadT - sp.shellsDone() - sp.rack * 0.4) / std::max(1e-6, sp.rack * 0.6);
            if (k > 0 && k < 1) {
                p.pump = std::max(p.pump, std::sin(k * kPi) * 11.0);
            }
        }
    } else if (p.reload >= 0) {
        const double rack = player.reloadEmpty ? gunmodel::reloadRack(p.reload) : 0.0;   // a tactical reload is not racked
        if (boltAction()) {
            p.boltLift = std::max(p.boltLift, std::min(1.0, rack * 4.0));   // the handle goes up before it comes back
        }
        if (pistolLike) {
            p.slide = std::max(p.slide, rack * 3.2);   // the slide is racked to chamber a round
        } else if (loadout::traits(p.weapon).action == loadout::Action::Pump) {
            p.pump = std::max(p.pump, rack * 11.0);
        }
    }
    p.firingHand = throwT <= 0;
    const cosmetics::UniformDef& u = cosmetics::uniform(profile_.uniform);
    p.sleeve = RGBA(std::min(255, u.uniformDark.r + 18), std::min(255, u.uniformDark.g + 18), std::min(255, u.uniformDark.b + 18));
    p.glove = cosmetics::gloveColor(profile_.gloves);
    return p;
}

// Turns a held-at-the-hip pose so the barrel points down the line the rounds fly: from the muzzle to
// the crosshair, where they converge. (The hand-tuned angles left the gun pointing off to one side and
// down, while the bullets left at a different angle.)
void Game::aimBarrelAtCrosshair(gunmodel::Pose& pose, const gunmodel::Result& gun) const {
    using namespace m3;
    const double converge = 700.0 / 43.0;   // metres: the convergence distance used when firing
    auto barrelDir = [&](double yaw, double pitch) {
        return (Mat3::rotY(yaw) * Mat3::rotX(pitch)).mul({0, 0, 1});
    };
    for (int it = 0; it < 4; it++) {
        const Mat3 r = Mat3::rotY(pose.yaw) * Mat3::rotX(pose.pitch);
        const V3 m = r.mul(gun.muzzle) + pose.pos;
        const V3 want = normalized(V3{-m.x, -m.y, converge - m.z});
        const V3 have = barrelDir(pose.yaw, pose.pitch);
        // Which way a change of yaw / pitch moves the barrel, so the correction has the right sign.
        const double sx = barrelDir(pose.yaw + 0.01, pose.pitch).x > have.x ? 1.0 : -1.0;
        const double sy = barrelDir(pose.yaw, pose.pitch + 0.01).y > have.y ? 1.0 : -1.0;
        pose.yaw += sx * (std::atan2(want.x, want.z) - std::atan2(have.x, have.z));
        pose.pitch += sy * (std::asin(want.y) - std::asin(have.y));
    }
}

// How far the gun sits below its usual place: lower in a crouch, and lagging while in the air. Only the height
// above what you stand on counts (on a crate jumpH is the crate's height, and the gun must not sink there), and
// down the sights the drop fades out so the sight stays on the crosshair through a jump.
double Game::viewmodelDrop() const {
    const double air = std::max(0.0, player.jumpH - supportAt(player.x, player.y, 22));
    return (player.crouchAmount * 0.05 + (air - eyeStepOffset_) * 0.12 + landDip_.d * bal::LAND_GUN_DROP) * (1.0 - ads01);
}

m3::Xform Game::viewmodelPose(const gunmodel::Result& gun) const {
    using namespace m3;
    gunmodel::Pose hip = gunmodel::hipPose(player.slotWeapon[player.weapon]);
    aimBarrelAtCrosshair(hip, gun);
    const gunmodel::Pose ads = gunmodel::adsPose(player.slotWeapon[player.weapon], gun);
    const double a = motion::ease(ads01);
    V3 pos = hip.pos + (ads.pos - hip.pos) * a;
    double yaw = hip.yaw + (ads.yaw - hip.yaw) * a;
    double pitch = hip.pitch + (ads.pitch - hip.pitch) * a;
    double roll = 0;

    // Walk bob, mouse sway (both calmer while aiming).
    const double amp = 1 - a * 0.85;
    pos.x += (bobX * settings_.viewBob + swayX) * amp * 0.00055;   // (the Head and gun bob comfort setting)
    pos.y -= (bobY * settings_.viewBob + swayY) * amp * 0.00055;
    // Weight in the hands (#164): a slow drift at rest, trailing a turn, tilting with a sidestep.
    {
        const double held = 1.0 - a * 0.85;
        pos.x += std::sin(timeNow * 1.1) * bal::GUN_IDLE_X * held * settings_.viewBob;
        pos.y += std::sin(timeNow * 0.83 + 1.3) * bal::GUN_IDLE_Y * held * settings_.viewBob;
        const double turn = 1.0 - a * 0.95;   // (down the sights the gun must stay on the crosshair)
        yaw += swayYaw * turn;
        pitch += swayPitch * turn;
        roll += (swayYaw * 0.5 + strafeRoll) * turn;
    }

    // Recoil: back along the bore and the muzzle climbs.
    // Keep immediate shot response, then let the stock settle into the shoulder.
    const double kick = .65 * recoil + .35 * gunKick.x;
    pos.z -= kick * 0.0036 + gunDrive.v * .0012 * (1 - a);
    pitch += kick * 0.0048;   // +pitch lifts the muzzle (y' = y cos + z sin), so the front of the gun climbs, not the stock
    pos.y += kick * 0.0008;

    // Equipping a utility: the gun drops away and tips. A reload brings it round toward the middle of the screen,
    // canted, so the magazine well or loading port faces you and the rounds can be seen going in.
    pos.y -= 0.20 * throwDip();
    pitch += 0.55 * throwDip();

    // A gun just switched to comes up from below (#130).
    pos.y -= 0.22 * swapDip();
    pitch += 0.6 * swapDip();

    // Climbing a ledge: the gun drops out of the way (#147).
    if (mantleT >= 0 && mantleDur > 0) {
        const double k = std::sin(std::min(1.0, mantleT / mantleDur) * kPi);
        pos.y -= 0.12 * k;
        pitch += 0.35 * k;
    }

    // Against a wall the gun is pulled back and lowered instead of passing through it (#221).
    pos.z -= bal::GUN_TUCK_BACK * gunTuck;
    pos.y -= bal::GUN_TUCK_DROP * gunTuck;
    roll += bal::GUN_TUCK_ROLL * gunTuck;

    // Sprinting: the gun is carried low and canted (#132).
    {
        const double s = motion::ease(sprint01) * (1.0 - a);
        pitch -= .105 * s;
        yaw += .08 * s;
        roll += bobX * .003 * s * settings_.viewBob;
        pos.x -= 0.02 * s;
        pos.y -= 0.05 * s;
        roll += bal::SPRINT_GUN_ROLL * s;
    }

    // The gun sits lower in a crouch, but down the sights it must stay lined up with the crosshair, so the
    // drop fades out as the sights come up (the lowered eye already comes from the camera).
    pos.y -= viewmodelDrop();

    gunmodel::ReloadTilt rt = gunmodel::reloadTilt(player.slotWeapon[player.weapon],
                                                   std::max(reloadDip() * (1.0 - a), 0.85 * ammoCheckPull()));
    pos.y -= 0.10 * ammoCheckGlance();   // looking down at the rig, the gun drops out of the way
    pos.y -= (0.20 * gpsRaise + 0.14 * compassRaise) * (1.0 - a);   // the GPS in front of it, the left wrist off the handguard
    if (inspectT >= 0) {
        const gunmodel::ReloadTilt it = gunmodel::inspectTilt(player.slotWeapon[player.weapon], inspectT / bal::INSPECT_TIME);
        rt.move = {rt.move.x + it.move.x, rt.move.y + it.move.y, rt.move.z + it.move.z};
        rt.pitch += it.pitch;
        rt.yaw += it.yaw;
        rt.roll += it.roll;
        if (it.pitch != 0 || it.yaw != 0) {
            rt.pivot = it.pivot;
        }
    }
    return gunmodel::tiltedPose(pitch, yaw, roll, pos, rt);
}

namespace {
// Every field of the parameters, packed (no padding), so two builds can be told apart byte for byte.
void gunKey(const gunmodel::Params& p, std::vector<uint8_t>& k) {
    k.clear();
    auto put = [&k](const auto& v) {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
        k.insert(k.end(), b, b + sizeof v);
    };
    put(p.weapon); put(p.suppressor); put(p.canOff); put(p.canSpin); put(p.slide); put(p.pump); put(p.supportBlend);
    put(p.supportBehind); put(p.reload); put(p.shells); put(p.shellFrom); put(p.shellTo); put(p.shellBack);
    put(p.firingHand); put(p.hammer); put(p.boltLift); put(p.boltBack); put(p.liveRounds);
    put(p.cylinderTurn); put(p.triggerPull); put(p.checkRounds); put(p.checkCap);   // (a shot turns the cylinder and pulls the trigger: rebuild for them)
    for (int s = 0; s < attach::SLOT_COUNT; s++) {
        put(p.fit.id[s]);
        put(p.fit.skin[s]);
    }
    put(p.fit.opticSlide); put(p.fit.laserSlide); put(p.fit.laserSide); put(p.fit.gripSlide); put(p.fit.lightSlide);
    put(p.fit.lightSide); put(p.fit.magnifierSlide);
    put(p.magnifierIn); put(p.magnifierView); put(p.aimed); put(p.aimedScope); put(p.fileAttachments); put(p.fileModels);
    put(p.glove.r); put(p.glove.g); put(p.glove.b); put(p.glove.a);
    put(p.sleeve.r); put(p.sleeve.g); put(p.sleeve.b); put(p.sleeve.a);
}
} // namespace

// The gun in hand is built again only when something about it changed (most frames nothing has: the pose and the
// camera move it, not its parts).
const gunmodel::Result& Game::heldGun() const {
    const gunmodel::Params p = viewmodelParams();
    gunKey(p, gunKeyScratch_);
    if (!heldGunValid_ || gunKeyScratch_ != heldGunKey_) {
        PERF_SCOPE("held gun build");
        heldGun_ = std::make_shared<const gunmodel::Result>(gunmodel::build(p));
        heldGunKey_.swap(gunKeyScratch_);
        heldGunValid_ = true;
        heldMeshValid_ = false;
    }
    return *heldGun_;
}

// The light the held gun, blade and hands are shaded with (#210). Everything is the world's own: the sun colour
// and the baked sun shadow, the coloured lamps in line of sight, the flashlight, and the sky or room ambient
// (dimmed by broken ceiling lights). Colours are normalised so a clear day in open sun comes out near white
// (the old fixed light); dusk is warm, night and a dead room are dark. Computed once per call.
double Game::flashlightAt(double x, double y, double height) const {
    const Vec2 e = eye();
    const double dx = x - e.x, dy = y - e.y, dz = (height - eyeFrac()) * WALL_WORLD_HEIGHT;
    const double d = std::max(0.001, std::hypot(dx, dy, dz));
    const double forward = dx * std::cos(player.angle) + dy * std::sin(player.angle);
    return flashlight::beam((forward * std::cos(player.pitch) + dz * std::sin(player.pitch)) / d, d);
}

double Game::thrownGrenadeLit(double x, double y, double height) const {
    double lit = 0.42 + 0.58 * std::min(1.0, ambientNow() * litFactor(x, y));
    if (flashlightOn()) lit += flashlightAt(x, y, height);
    return std::min(1.1, lit);   // rasterGrenade takes up to 1.1
}

double Game::heldItemLit() const {
    const heldgun::Light L = heldLight();
    double sum = 0;
    for (int i = 0; i < 3; i++) {   // as the spent cases are shaded (drawShell)
        sum += std::clamp(L.ambient * L.ambCol[i] + (1 - L.ambient) * L.key[i] * 1.1, 0.25, 1.15) * L.brightness;
    }
    return std::clamp(sum / 3.0, 0.25, 1.1);
}

heldgun::Light Game::heldLight(m3::V3 sample) const {
    const double d = std::max(0.001, m3::length(sample));
    const double beam = flashlightOn() ? flashlight::beam(sample.z / d, d * WALL_WORLD_HEIGHT * 0.52 / 1.66) : 0;
    return sceneLight(player.x, player.y, beam, true);
}

// The light on a small object at (x, y) on this floor, in the viewer's view space (heldLightM3 turns it into a model
// light): the held gun uses the player's own spot; a thrown or dropped grenade its own (#534). flash: how much of
// the flashlight reaches it (0..1); muzzle: this frame's muzzle flash counts (only for what is in hand).
heldgun::Light Game::sceneLight(double x, double y, double flash, bool muzzleOn) const {
    heldgun::Light L;
    const env::Look& E = envLook;
    const double amb = ambientNow();
    const double tr = E.tintR, tg = E.tintG, tb = E.tintB;
    const bool out = outdoor(zoneAt(x, y));
    double key[3] = {0, 0, 0};
    double amC[3];
    m3::V3 wdir{0, 0, 0};   // towards the strongest key, world (x, y) plus up
    double best = 0;

    if (out) {
        const double sky = amb * (0.5 + 0.28 * (1.0 - E.sunStrength));
        amC[0] = sky * tr * 0.95 / 0.5;
        amC[1] = sky * tg / 0.5;
        amC[2] = sky * tb * 1.08 / 0.5;
        if (E.sunStrength > 0.05) {
            // Open ground bakes ~1; a building's shadow takes 0.5 * strength off, corners a little.
            const double lo = 1.0 - 0.5 * E.sunStrength;
            const double hi = std::min(lo + 0.25, 0.97);
            const double t = std::clamp((shadeAt(x, y) - lo) / std::max(0.01, hi - lo), 0.0, 1.0);
            const double vis = t * t * (3 - 2 * t);
            const double sun = amb * E.sunStrength;   // fillWorldView's sunCol / 0.95
            const double sc[3] = {sun * tr * 1.05, sun * tg * 0.98, sun * tb * 0.88};
            for (int i = 0; i < 3; i++) {
                key[i] += sc[i] * vis;
            }
            best = std::max({sc[0], sc[1], sc[2]}) * vis;
            const double ce = std::cos(E.sunElev);
            wdir = {std::cos(E.sunAz) * ce, std::sin(E.sunAz) * ce, std::sin(E.sunElev)};
        }
    } else {
        const double in = lightAt(zoneAt(x, y));   // ambIn / 0.62 (basements and warehouses dimmer)
        // Broken ceiling lights: the room goes dark (not lightAt's 0.55 floor). By day some light leaks in.
        double lit = 1.0;
        const int cx = cellX(x), cy = cellY(y);
        if (!darkGrid.empty() && !lightNominal.empty() && cx >= 0 && cy >= 0 && cx < gridW && cy < gridH) {
            const size_t k = static_cast<size_t>(cy) * gridW + cx;
            const double nom = lightNominal[k] / 255.0;
            if (nom > 0.01) {
                lit = std::clamp(1.0 - (darkGrid[k] / 255.0) / nom, 0.0, 1.0);
            }
        }
        const double floorLevel = E.lampsOn ? 0.06 : 0.4;
        const double s = floorLevel + (1.0 - floorLevel) * lit;
        amC[0] = amC[1] = in * s;
        amC[2] = in * s * 1.02;
    }
    // (Lightning is already in ambientNow, which both the sky and the room ambient use.)

    // Lamps in line of sight.
    const double roomLight = lightAt(zoneAt(x, y));
    for (const LightFixture& l : lights) {
        if (l.broken || (l.street && !E.lampsOn)) {
            continue;
        }
        const double d = std::hypot(l.x - x, l.y - y);
        if (d >= l.radius) {
            continue;
        }
        if (d > cfg::GRID_CELL && !los(l.x, l.y, x, y, 0.7)) {
            continue;
        }
        const double w = std::min(1.0, 1.4 * (1.0 - d / l.radius));
        double c[3];
        double up;
        if (l.street) {
            const double m = l.flood ? 1.0 : 0.8;
            c[0] = (l.flood ? 1.25 : 1.0) * m; c[1] = (l.flood ? 1.2 : 0.8) * m; c[2] = (l.flood ? 1.08 : 0.52) * m;
            up = 0.5;
        } else {
            const double k = roomLight * 0.5;   // a ceiling light is a gentle fill
            c[0] = 0.95 * k; c[1] = 0.97 * k; c[2] = 1.0 * k;
            up = 0.8;
        }
        for (int i = 0; i < 3; i++) {
            key[i] += c[i] * w;
        }
        const double strength = std::max({c[0], c[1], c[2]}) * w;
        if (strength > best) {
            best = strength;
            const double hx = l.x - x, hy = l.y - y;
            const double h = std::max(1.0, std::hypot(hx, hy));
            wdir = {hx / h * 0.6, hy / h * 0.6, up};
        }
    }

    // Viewmodel positions are in metres. Sample the beam at the posed item before surface shading.
    bool flashKey = false;
    if (flash > 0) {
        const double beam = flash;
        key[0] += beam;
        key[1] += beam * 0.97;
        key[2] += beam * 0.90;
        if (beam > best) {
            best = beam;
            flashKey = true;
        }
    }

    // The muzzle flash lights the hands and gun for its frame (#162), warm and from in front.
    if (muzzleOn && muzzle > 0) {
        const double f = muzzleflash::lightBoost(flashShape()) * std::min(1.0, muzzle / 0.045);
        const double warm[3] = {1.0, 0.75, 0.45};
        for (int i = 0; i < 3; i++) {
            key[i] += f * warm[i];
        }
        if (f > best) {
            best = f;
            flashKey = true;
        }
    }

    for (int i = 0; i < 3; i++) {
        L.key[i] = std::clamp(key[i], 0.0, 1.3);
        L.ambCol[i] = std::clamp(amC[i], 0.0, 1.3);
    }
    L.ambient = 0.62;
    L.brightness = 1.0;
    if (flashKey) {
        L.dir = {0.15, -0.05, -0.99};   // from the camera: lights what faces the viewer
    } else if (best > 0.05) {
        // World direction to the camera's view space, as drawSoldier3D does the sun (x right, y up, z forward),
        // then tipped by the pitch.
        const double ca = std::cos(player.angle), sa = std::sin(player.angle);
        const m3::V3 v{wdir.x * -sa + wdir.y * ca, wdir.z, wdir.x * ca + wdir.y * sa};
        m3::V3 d = m3::Mat3::rotX(-player.pitch).mul(v);
        const double n = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (n > 1e-6) {
            L.dir = {d.x / n, d.y / n, d.z / n};
        }
    }
    return L;
}

// The muzzle device on the gun in hand decides the flash's shape (#162).
muzzleflash::Shape Game::flashShape() const {
    return muzzleflash::shapeFor(player.slotWeapon[player.weapon], slotFit[player.weapon][attach::MUZZLE], suppressedNow());
}

// This frame's muzzle flash at the gun's muzzle, in view space: sized in metres, so it is right at the hip and down
// the sights; turned and sized as the shot picked; bigger for shotguns and big rifles.
void Game::muzzleFlashTris(const gunmodel::Result& gun, const m3::Xform& xf, std::vector<muzzleflash::Vert>& out) const {
    out.clear();
    if (muzzle <= 0 && sinceShot >= muzzleflash::smokeLife) {
        return;
    }
    const loadout::WeaponDef& wd = wdef();
    const double big = wd.style == loadout::GunStyle::Shotgun ? 1.5 : wd.style == loadout::GunStyle::Sniper ? 1.35 : 1.0;
    const m3::V3 fwd = m3::normalized(xf.r.mul({0, 0, 1}));
    const m3::V3 up = m3::normalized(xf.r.mul({0, 1, 0}));
    muzzleflash::build(flashShape(), xf.apply(gun.muzzle), fwd, up, flashRot_, flashScale_, big, out, sinceShot, muzzle > 0);
    // Both flash passes bypass shading. After ignition only cold smoke remains.
    if (muzzle <= 0 && !out.empty()) {
        const auto light = heldLight(xf.apply(gun.muzzle));
        auto shade = [&](int channel, int i) {
            const double fill = light.ambient * light.ambCol[i] + (1 - light.ambient) * light.key[i];
            return int(channel * std::clamp(fill * light.brightness, 0.12, 1.0));
        };
        const RGBA tint(shade(200, 0), shade(196, 1), shade(188, 2));
        for (auto& v : out) v.c = tint.withAlpha(v.c.a);
    }
}

Game::ViewmodelSetup Game::viewmodelSetup() const {
    ViewmodelSetup vs;
    heldGun();   // (rebuilt here if anything about the gun changed)
    vs.gun = heldGun_;
    vs.xf = viewmodelPose(*vs.gun);
    vs.cam = viewmodelCamera();
    vs.light = heldLightM3(heldLight(vs.xf.apply(vs.gun->muzzle)));
    return vs;
}

// C06a: the gun or melee weapon for the GPU's first-person pass (drawHeldItems shows the same on the legacy path).
bool Game::heldItem(HeldItem& out) const {
    out.extraGlass.clear();
    if (thirdPerson || (player.holstered && player.meleeT <= 0)) {
        return false;
    }
    if (player.meleeT > 0 || meleeEquipped) {
        double t = meleeProgress();
        if (t < 0) {
            if (!meleeEquipped) return false;
            t = 0;
        }
        const cosmetics::UniformDef& u = cosmetics::uniform(profile_.uniform);
        const RGBA sleeve(std::min(255, u.uniformDark.r + 18), std::min(255, u.uniformDark.g + 18),
                          std::min(255, u.uniformDark.b + 18));
        const RGBA glove = cosmetics::gloveColor(profile_.gloves);
        const uint8_t key[] = {uint8_t(player.melee), sleeve.r, sleeve.g, sleeve.b, glove.r, glove.g, glove.b};
        if (meleeMeshKey_.size() != sizeof key || std::memcmp(meleeMeshKey_.data(), key, sizeof key) != 0) {
            meleeModel_ = gunmodel::buildMelee(player.melee, glove, sleeve);
            meleeMesh_ = heldgun::build(meleeModel_, false);
            meleeMeshKey_.assign(key, key + sizeof key);
        }
        out.mesh = &meleeMesh_;
        out.xf = gunmodel::meleePose(t);
        out.lens = viewmodelCamera();
        out.light = heldLight(out.xf.t);
        return true;
    }
    const ViewmodelSetup vs = viewmodelSetup();
    if (!heldMeshValid_) {
        heldMesh_ = heldgun::build(heldGun_->model, false);
        heldMeshValid_ = true;
    }
    out.mesh = &heldMesh_;
    out.xf = vs.xf;
    out.lens = vs.cam;
    // The light viewmodelSetup already worked out (heldLight walks the lamps: once per frame is enough).
    out.light.dir = vs.light.dir;
    out.light.ambient = vs.light.ambient;
    out.light.brightness = vs.light.brightness;
    std::copy_n(vs.light.key, 3, out.light.key);
    std::copy_n(vs.light.ambCol, 3, out.light.ambCol);
    // Aimed, legacy paints the muzzle flash first and the gun over it (drawViewmodel): a disc at the muzzle, behind it.
    if ((muzzle > 0 || sinceShot < muzzleflash::smokeLife) && ads01 > 0.25) {
        const m3::V3 tip = vs.xf.apply(vs.gun->muzzle);
        if (tip.z > vs.cam.nearZ) {
            auto toModelRay = [&](m3::V3 v, RGBA col) {   // view space to the gun's model space (mirrored z)
                const m3::V3 d = v - vs.xf.t;
                const double* m = vs.xf.r.m;
                const m3::V3 q{m[0] * d.x + m[3] * d.y + m[6] * d.z, m[1] * d.x + m[4] * d.y + m[7] * d.z,
                               m[2] * d.x + m[5] * d.y + m[8] * d.z};
                return heldgun::Vert{float(q.x), float(q.y), float(-q.z), 0, 0, 0, col.r, col.g, col.b, col.a, 0,
                                     uint8_t(heldgun::kEmissive | heldgun::kTwoSided)};
            };
            // The flash drawFlash draws (muzzleFlashTris), both windings.
            static thread_local std::vector<muzzleflash::Vert> tris;
            muzzleFlashTris(*vs.gun, vs.xf, tris);
            for (size_t t = 0; t + 2 < tris.size(); t += 3) {
                const heldgun::Vert a = toModelRay(tris[t].p, tris[t].c), b = toModelRay(tris[t + 1].p, tris[t + 1].c),
                                    c = toModelRay(tris[t + 2].p, tris[t + 2].c);
                out.extraGlass.insert(out.extraGlass.end(), {a, b, c, a, c, b});
            }
        }
    }
    return true;
}

// How thick the smoke veil over the view is (drawSmokeVeil's alpha, 0 none): on the OGRE path the first-person pass
// draws it under the held item, as legacy paints it before the gun.
int Game::smokeVeilAlpha() const {
    const Vec2 e = eye();
    double veil = 0;
    for (const SmokeCloud& c : smokes) {
        if (c.level != curLevel || c.blast) continue;   // explosion smoke is thin and see-through: no veil
        const double inside = 1 - std::hypot(e.x - c.x, e.y - c.y) / c.radius();
        veil = std::max(veil, c.density() * std::sqrt(std::max(0.0, inside)));
    }
    return veil > 0.01 ? static_cast<int>(std::min(235.0, 250 * veil)) : 0;
}

bool Game::heldItemCovers(double x, double y) const {
    if (heldCoverStamp_ != timeNow) {
        heldCoverStamp_ = timeNow;
        heldCoverAny_ = false;
        HeldItem held;
        if (heldItem(held)) {
            const bool blade = player.meleeT > 0 || meleeEquipped;
            m3::Light light;   // coverage only: plain shading, no supersampling
            heldCoverAny_ = m3::rasterize(blade ? meleeModel_ : heldGun().model, held.xf, held.lens, light, WIDTH, HEIGHT,
                                          nullptr, 1.0, heldCover_, m3::RasterClip());
        }
    }
    if (!heldCoverAny_) return false;
    const int px = static_cast<int>(x) - heldCover_.x0, py = static_cast<int>(y) - heldCover_.y0;
    if (px < 0 || py < 0 || px >= heldCover_.w || py >= heldCover_.h) return false;
    return (heldCover_.rgba[static_cast<size_t>(py) * heldCover_.w + px] >> 24) >= 128;
}

// Whether the laser's beam is drawn this frame: a visible laser, switched on, from the hip (the infrared one only
// through night vision).
bool Game::laserBeamShown() const {
    const int laser = wdef().laser;
    return laser > 0 && laser < 4 && player.laserOn && ads01 < 0.5 && (laser != 3 || (nvgOn && profile_.nvg > 0));
}
