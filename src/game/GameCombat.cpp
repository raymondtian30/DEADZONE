#include <algorithm>
#include <cmath>

#include "game/Game.h"
#include "game/WorldSprites.h"
#include "game/RayMath.h"
#include "core/Pack.h"
#include "core/Mirror.h"
#include "effects/Blast.h"
#include "world/Materials.h"

namespace {
// Cancel opposing keys before rotating the input. Normalizing a tiny trigonometric
// residual would otherwise turn it into a full-speed step.
Vec2 movementDirection(const InputState& input, double yaw) {
    const int forward = input.forward - input.back;
    const int right = input.right - input.left;
    const double c = std::cos(yaw), s = std::sin(yaw);
    return {forward * c - right * s, forward * s + right * c};
}

// The round as if it flew only one leg of its path this frame (a ricochet makes more than one).
Bullet alongLeg(const Bullet& bullet, const BulletLeg& leg) {
    Bullet probe = bullet;
    probe.px = leg.x0;
    probe.py = leg.y0;
    probe.x = leg.x1;
    probe.y = leg.y1;
    return probe;
}
} // namespace

using namespace cfg;
using raymath::rayBoxExit;

// ============================================================
// SHOOTING / RELOADING
// ============================================================

void Game::shootMsg(const std::string& text) {
    hudMsg = text;
    hudMsgT = 1.2;
}

// V: next fire mode this weapon allows (a single-mode gun just clicks).
void Game::cycleFireMode() {
    const int modes = wdef().modes;
    int cur = player.fireMode[player.weapon];
    for (int k = 1; k <= 3; k++) {
        int next = (cur + k) % 3;
        if (modes & (1 << next)) {
            cur = next;
            break;
        }
    }
    player.fireMode[player.weapon] = cur;
    player.burstLeft = 0;
    shootMsg(std::string("FIRE: ") + FIRE_MODE_NAMES[cur]);
    selectorClick();
}

// F key: kick the door in front of you. Knocks closed doors open,
// staggers + damages enemies standing right behind them.
// The closed door the player is facing within reach, or -1.
int Game::doorInFront() const {
    double fx = std::cos(player.angle);
    double fy = std::sin(player.angle);
    int best = -1;
    double bestD = KICK_RANGE;
    for (size_t i = 0; i < doors.size(); i++) {
        const Door& door = doors[i];
        if (!door.closed() || door.opening) {
            continue;
        }
        double dx = door.centerX() - player.x;
        double dy = door.centerY() - player.y;
        double d = std::hypot(dx, dy);
        if (d > KICK_RANGE) {
            continue;
        }
        // Must be roughly in front of the player.
        if (d > 1 && (dx * fx + dy * fy) / d < 0.6) {
            continue;
        }
        // Reach check: whatever the ray hits first must be this door (not a
        // wall / another door). los() can't be used - it treats the door
        // itself as blocking.
        RayHit reach = raycast(player.x, player.y, std::atan2(dy, dx), d + 40, 0.5);
        if (reach.door != static_cast<int>(i)) {
            continue;
        }
        if (best < 0 || d < bestD) {
            best = static_cast<int>(i);
            bestD = d;
        }
    }
    return best;
}

// Z held, crouched, facing a closed door: slide a mirror under it. Silent, and the soldiers beyond never notice it.
// After MIRROR_DEPLOY_TIME it looks into a cone past the door (from floor height, so low cover blocks it) and marks
// each soldier it sees for MIRROR_TAG_TIME seconds. Letting go, standing up or turning from the door pulls it back.
void Game::updateMirror(double dt) {
    for (MirrorTag& tag : mirrorTags) {
        tag.t -= dt;
    }
    mirrorTags.erase(std::remove_if(mirrorTags.begin(), mirrorTags.end(), [](const MirrorTag& t) { return t.t <= 0; }),
                     mirrorTags.end());
    const int door = (input.mirror && player.crouched && player.health > 0) ? doorInFront() : -1;
    if (door < 0 || doors[static_cast<size_t>(door)].sealed || (mirrorDoor >= 0 && door != mirrorDoor)) {
        mirrorDoor = -1;
        mirrorProgress = 0;
        mirrorLook = 0;
        return;
    }
    mirrorDoor = door;
    if (mirrorProgress < 1.0) {
        mirrorProgress = std::min(1.0, mirrorProgress + dt / bal::MIRROR_DEPLOY_TIME);
        mirrorLook = 0;
        if (mirrorProgress < 1.0) {
            return;
        }
    }
    mirrorLook -= dt;
    if (mirrorLook > 0) {
        return;
    }
    mirrorLook = bal::MIRROR_REFRESH;
    const Door& d = doors[static_cast<size_t>(door)];
    // Straight through the door: its thin axis, on the side away from the player.
    double fx = 0, fy = 0;
    if (d.w < d.h) {
        fx = d.centerX() > player.x ? 1 : -1;
    } else {
        fy = d.centerY() > player.y ? 1 : -1;
    }
    const double sx = d.centerX() + fx * (std::min(d.w, d.h) / 2 + 6), sy = d.centerY() + fy * (std::min(d.w, d.h) / 2 + 6);
    size_t oldTags = mirrorTags.size();   // only marks from earlier looks are replaced, so a pair of soldiers keeps two
    for (const Enemy& e : enemies) {
        if (e.dead || !mirror::inCone(sx, sy, fx, fy, e.x, e.y, bal::MIRROR_RANGE, bal::MIRROR_COS_HALF) || !los(sx, sy, e.x, e.y)) {
            continue;
        }
        for (size_t i = 0; i < oldTags;) {
            if (std::hypot(mirrorTags[i].x - e.x, mirrorTags[i].y - e.y) < 60) {
                mirrorTags.erase(mirrorTags.begin() + static_cast<long>(i));
                oldTags--;
                continue;
            }
            i++;
        }
        mirrorTags.push_back({e.x, e.y, bal::MIRROR_TAG_TIME});
    }
}

// X: ease an unlocked door open (quiet), or hold to pick a lock (slow,
// near-silent). F (kickDoor) is the loud, fast alternative.
void Game::updateDoorInteraction(double dt) {
    if (!input.interact || player.health <= 0) {
        interactLatch = false;
        pickDoor = -1;
        pickProgress = 0;
        return;
    }
    int door = doorInFront();
    if (door < 0 || (pickDoor >= 0 && door != pickDoor)) {
        pickDoor = -1;
        pickProgress = 0;
        return;
    }
    Door& d = doors[door];
    if (d.sealed) {
        // The section's own gate, from inside: its lock can be overridden while the alarm is down (#99). Slow, quiet.
        const int stage = curLevel == 0 ? gateStage(door) : -1;
        if (stage < 0 || raid_) {
            if (!interactLatch) {
                interactLatch = true;
                shootMsg(stage >= 0 ? "LOCKED DOWN BY THE ALARM  -  CLEAR THIS AREA" : "SEALED  -  CLEAR THIS AREA FIRST");
            }
            pickDoor = -1;
            pickProgress = 0;
            return;
        }
        pickDoor = door;
        const double before = pickProgress;
        pickProgress = std::min(1.0, pickProgress + dt / bal::GATE_OVERRIDE_TIME);
        if (static_cast<int>(before * 12) != static_cast<int>(pickProgress * 12)) {
            lockSound(false);
            playerNoise(bal::NOISE_LOCKPICK, sound::Category::Door, "GATE OVERRIDE");
        }
        if (pickProgress >= 1.0) {
            interactLatch = true;
            pickDoor = -1;
            pickProgress = 0;
            lockSound(true);
            completeStage(stage, true);   // unsealed and unlocked; its soldiers stay where they are
        }
        return;
    }
    if (!d.locked && !d.barricaded) {
        if (!interactLatch) {
            interactLatch = true;
            d.opening = true;
            playAt(sfx.doorOpen, d.centerX(), d.centerY(), 0.35, 900, 1.08);
            playerNoise(bal::NOISE_DOOR_OPEN_QUIET, sound::Category::Door, "OPENING DOOR");
        }
        return;
    }
    if (d.barricaded) {
        if (!interactLatch) {
            interactLatch = true;
            shootMsg("BARRICADED  -  KICK IT DOWN OR BLOW IT");
        }
        return;
    }
    pickDoor = door;
    double before = pickProgress;
    pickProgress = std::min(1.0, pickProgress + dt / bal::LOCKPICK_TIME);
    // Tension wrench clicks: barely audible, even up close.
    if (static_cast<int>(before * 9) != static_cast<int>(pickProgress * 9)) {
        lockSound(false);
        playerNoise(bal::NOISE_LOCKPICK, sound::Category::Door, "LOCKPICKING");
    }
    if (pickProgress >= 1.0) {
        d.locked = false;
        d.opening = true;
        interactLatch = true;
        pickDoor = -1;
        pickProgress = 0;
        lockSound(true);
        playAt(sfx.doorOpen, d.centerX(), d.centerY(), 0.35, 900, 1.08);
        playerNoise(bal::NOISE_DOOR_OPEN_QUIET, sound::Category::Door, "OPENING DOOR");
        shootMsg("LOCK PICKED");
    }
}

void Game::kickDoor() {
    if (player.health <= 0) {
        return;
    }
    int best = doorInFront();
    if (best < 0) {
        return;
    }

    Door& door = doors[best];
    if (door.sealed) {
        shootMsg("SEALED  -  CLEAR THIS AREA FIRST");
        return;
    }
    if (door.barricaded) {
        // Planks: the door stays put until enough kicks have wrecked them. Every kick is loud.
        damageDoor(best, bal::BARRICADE_KICK_DAMAGE, door.centerX(), door.centerY());
        playerNoise(bal::NOISE_DOOR_KICK, sound::Category::Door, "DOOR KICK");
        muzzle = 0.05;
        recoil = std::min(14.0, recoil + 2);
        kickSound(door.centerX(), door.centerY());
        if (!door.broken) {
            shootMsg("THE BARRICADE HOLDS");
            return;
        }
        addPoints(bal::XP_DOOR_KICK);
        requestProfileSave();
        shootMsg("BARRICADE SPLINTERS!");
        return;
    }
    door.opening = true;
    door.locked = false;
    door.kicked = true;
    playerNoise(bal::NOISE_DOOR_KICK, sound::Category::Door, "DOOR KICK");
    muzzle = 0.05;
    recoil = std::min(14.0, recoil + 2);
    addPoints(bal::XP_DOOR_KICK);
    requestProfileSave();

    // Blast cone behind the door: stagger + damage campers. #751: straight through the door along its thin axis, on
    // the side away from the player (as the mirror looks, updateMirror). Along the player's facing, a kick from up to
    // ~53 degrees off-axis put this point beside the doorway or in the jamb, and the sight check from it missed the
    // men right behind the door.
    double ax = 0, ay = 0;
    if (door.w < door.h) {
        ax = door.centerX() > player.x ? 1 : -1;
    } else {
        ay = door.centerY() > player.y ? 1 : -1;
    }
    double bx = door.centerX() + ax * 60;
    double by = door.centerY() + ay * 60;

    for (Enemy& enemy : enemies) {
        if (enemy.dead) {
            continue;
        }
        if (std::hypot(enemy.x - bx, enemy.y - by) > 190) {
            continue;
        }
        if (!los(bx, by, enemy.x, enemy.y)) {
            continue;
        }
        impacts.emplace_back(enemy.x, enemy.y);
        damageEnemy(enemy, KICK_DAMAGE, player.x, player.y);
        enemy.stun = std::max(enemy.stun, KICK_STUN);
    }

    shootMsg("DOOR KICKED!");
    kickSound(door.centerX(), door.centerY());
}

// One trigger pull. Strict modes: AUTO fires 1 round per call (update loop
// calls it while held), BURST fires exactly 3 then stops until the next
// trigger edge, SEMI fires 1 per edge only. Shotguns fire a spread of
// pellets per pull.
void Game::shootOne() {
    if (player.meleeT > 0 || player.holstered || player.healT > 0) {
        return;   // mid-swing
    }
    if (player.health <= 0) {
        return;
    }
    const loadout::WeaponDef& wd = wdef();
    const int mode = fm();

    if (timeNow < nextShotDue()) {
        return;
    }
    if ((sprintRecoverT > 0 || swapT > 0) && !utilEquipped && !medEquipped && !meleeEquipped) {
        if (triggerEdge) {
            sprintShotQueued = true;   // the gun is still coming up (out of a sprint, or just drawn): it fires when it is
            queuedSpace = input.spaceHeld && !input.fireHeld;
            queuedWeapon = player.weapon;
        }
        player.burstLeft = 0;   // (a queued pull starts its own burst when it goes)
        return;
    }
    if (boltCycling()) {
        return;   // the bolt is still being worked: nothing in the chamber yet
    }
    if (player.reloading && triggerEdge && !utilEquipped && !medEquipped && !meleeEquipped) {
        if (!stopShellReload()) {
            triggerEdge = false;   // the press went into stopping the reload
            return;
        }
    }
    if (player.reloading || utilEquipped || medEquipped || meleeEquipped) {
        return;
    }

    if (mode == loadout::SEMI) {
        if (!triggerEdge) {
            return;
        }
    } else if (mode == loadout::BURST) {
        if (player.burstLeft <= 0) {
            return;
        }
    }

    triggerEdge = false;

    int& mag = player.mag[player.weapon];
    if (mag <= 0) {
        // An empty gun: one click per trigger pull (held auto fire clicks once, not every frame). The pull starts the
        // reload when there is spare ammo; with none, it says so.
        if (dryClicked) {
            return;
        }
        dryClicked = true;
        player.burstLeft = 0;
        selectorClick();
        if (player.reserve[player.weapon] > 0) {
            startReload();
        } else {
            shootMsg("NO AMMO");
        }
        return;
    }
    mag--;
    dryClicked = false;   // a round went: the next time this magazine runs dry, the gun clicks again

    lastShotAt = std::max(nextShotDue(), inStepFire_ ? timeNow - stepDt_ : timeNow);
    shotsFired++;
    if (mode == loadout::BURST) {
        player.burstLeft--;
    }

    gunSound();

    if (suppressedNow()) {
        playerNoise(wd.suppressedDb, sound::Category::SuppressedFire, "SUPPRESSED SHOT");
        alertNoise(player.x, player.y, bal::ALERT_SHOT_SUPPRESSED, bal::ALERT_SHOT_SUPPRESSED_RADIUS);
    } else {
        playerNoise(wd.noiseDb, sound::Category::Gunfire, "GUNFIRE");
        alertNoise(player.x, player.y, bal::ALERT_SHOT_LOUD, bal::ALERT_SHOT_LOUD_RADIUS);
    }
    firedT = lastShotAt;

    // Base spread, extra while moving / sprinting so standing still feels
    // accurate but run-and-gun sprays. Long guns are poor from the hip.
    double movePenalty = (std::min(1.0, std::hypot(velX, velY) / 300.0) * MOVE_SPREAD_PENALTY
                          + (player.sprinting ? MOVE_SPREAD_PENALTY * 0.5 : 0)) * wd.moveSpread;
    double hipPenalty = wd.style == loadout::GunStyle::Sniper ? (1.0 - ads01) * 0.02 : 0.0;
    double adsTighten = 1.0 - ads01 * 0.65;
    const double hipK = 1.0 + (player.laserOn ? wd.hipSpread - 1.0 : 0.0) * (1.0 - ads01);   // a laser helps most from the hip
    double shotSpread = (wd.spread * (1.0 + (wd.pellets > 1 ? 0.0 : bloom)) + movePenalty + hipPenalty) * adsTighten * hipK
            * (suppressedNow() ? bal::SUPPRESSOR_SPREAD : 1.0) * suppression::spreadScale(suppressionLevel);
    // Rapid aimed follow-ups with a marksman rifle retain more of the accumulated spread.
    const int gun = player.slotWeapon[player.weapon];
    const double marksmanK = gun == loadout::M110 || gun == loadout::SVD || gun == loadout::MK14 ? 1.0 + ads01 * bloom : 1.0;
    shotSpread *= marksmanK;
    // #754: a single round's vertical spread takes the same bloom, sniper hip penalty, laser, suppressor, suppression
    // and marksman terms as its horizontal spread (it used to take only the movement penalty, so bloom and
    // suppression widened shots sideways only). Its base stays the flatter BULLET_VERTICAL_SPREAD. (Taken before this
    // shot adds its bloom, as shotSpread is.)
    const double vertSingle = (std::min(BULLET_VERTICAL_SPREAD, wd.spread) * (1.0 + bloom) + movePenalty * 0.8 + hipPenalty)
            * hipK * (suppressedNow() ? bal::SUPPRESSOR_SPREAD : 1.0) * suppression::spreadScale(suppressionLevel) * marksmanK;
    // This round widens the next one's cone (a pellet gun's pattern is its own) (#124).
    if (wd.pellets <= 1) {
        bloom = std::min(bal::BLOOM_MAX, bloom + loadout::bloomPerShot(gun));   // (a share of the gun's spread: a switch keeps it in scale)
    }
    // Single rounds cluster toward the middle of the cone (the sum of two draws), with the odd flier at its edge.
    // Pellets fill a round pattern evenly (#847): one draw for how far out, one for which way round.
    auto jitter = [&]() { return rand.nextDouble() + rand.nextDouble() - 1.0; };

    // Converging fire: spawn at the barrel tip but aim at whatever is under
    // the crosshair, so rounds leave the (offset) muzzle and fly toward the
    // crosshair instead of parallel to the camera axis.
    const Vec2 muzzlePos = barrelWorld();
    double bx0 = muzzlePos.x;
    double by0 = muzzlePos.y;
    Vec2 aimHit = crosshairWorldHit();
    double baseAim = std::atan2(aimHit.y - by0, aimHit.x - bx0);
    // The gun sits off to the side of the eye. By a corner or a door frame the line from the muzzle to the
    // crosshair spot can meet a wall the crosshair line does not: then the round leaves from the eye, along the
    // crosshair line, so it lands where you aimed (glass on the muzzle line does not count: the round breaks it).
    {
        const Vec2 ep = eye();
        const double toAim = std::hypot(aimHit.x - bx0, aimHit.y - by0);
        const RayHit mh = raycast(bx0, by0, baseAim, toAim, 0.5);
        const bool blocked = (mh.idx >= 0 || mh.door >= 0) && mh.dist < toAim - 8
                && !(mh.idx >= 0 && paneKey(mh.idx, mh.hx, mh.hy) >= 0);
        if (blocked && std::hypot(aimHit.x - ep.x, aimHit.y - ep.y) > 1.0) {
            bx0 = ep.x;
            by0 = ep.y;
            baseAim = std::atan2(aimHit.y - by0, aimHit.x - bx0);
        }
    }
    const double eyeLift = eyeFrac() - standEyeFrac();
    double muzzleH = (player.crouched ? 0.41 : 0.47) + eyeLift;   // jumps and stairs lift the gun with the eye
    // Looking steeply up or down the round meets floor or ceiling long before it could climb to the crosshair line:
    // start it on that line (at the eye's height) instead, so it lands where the crosshair is.
    // (The muzzle is a little ahead of the eye: there the crosshair line is already lifted, or dropped, by the slope
    // times that distance.)
    const Vec2 eyeAt = eye();
    const double muzzleAhead = (bx0 - eyeAt.x) * std::cos(baseAim) + (by0 - eyeAt.y) * std::sin(baseAim);
    const double steep = steepAim();
    muzzleH += (eyeFrac() + aimSlope() * muzzleAhead - muzzleH) * steep;
    // The round finishes its climb to the crosshair line where the crosshair is: at a wall or tall prop up close that is
    // a few units away, so a fixed 700 would leave the round far under the crosshair when it hits.
    const double convergeDist = std::max(20.0, std::min(700.0, std::hypot(aimHit.x - bx0, aimHit.y - by0)));

    auto feedback = wd.pellets > 1 ? std::make_shared<Bullet::Feedback>() : nullptr;
    for (int pellet = 0; pellet < wd.pellets; pellet++) {
        // Pellets scatter in a cone; single rounds jitter inside the spread.
        const double out = wd.pellets > 1 ? std::sqrt(rand.nextDouble()) * shotSpread : 0.0;
        const double angle = wd.pellets > 1 ? baseAim : baseAim + jitter() * shotSpread;
        // From the muzzle itself: barrelWorld() keeps it clear of what the gun is pressed against, and the first step is
        // swept from here, so glass a hand's width in front is met at its face (8 units on it started inside the wall,
        // and up against a window at an angle the glass was looked for on the frame).
        Bullet bullet(bx0, by0, angle);
        bullet.feedback = feedback;
        bullet.damage = suppressedNow() ? std::round(wd.damage * bal::SUPPRESSOR_DAMAGE) : wd.damage;   // whole hit points (#849)
        bullet.power = loadout::penetration(wd.style) * (suppressedNow() ? 0.9 : 1.0);
        bullet.life = wd.bulletLife;
        if (pellet == 0) {
            createMuzzleSmoke(muzzlePos.x, muzzlePos.y);   // (at the gun even when the round leaves from the eye)
        }

        // Vertical aim: the round starts slightly below eye level (muzzle
        // height) and climbs toward the crosshair line over its flight.
        // Looking up or down tilts the crosshair line by the same slope the camera tilts the
        // horizon, so a round goes where the crosshair is: down at a crate, up at a ceiling light.
        bullet.height01 = muzzleH;
        bullet.vVel = aimSlope() * bullet.speed + cfg::BULLET_DROP * 0.5 * (cfg::BULLET_ZERO_RANGE / bullet.speed);
        // It closes on the crosshair line where it is when it leaves the gun: the muzzle is a little ahead of the eye,
        // where looking up or down has already lifted (or dropped) that line by the slope times that distance.
        // (Steep, it started mostly on the line already: what is left is small, and it is all closed.)
        // The line is the eye's (the crosshair is on the horizon, drawn at the eye's height: see projectHeight), 0.02
        // over it as it always was standing. Crouched it is the crouched eye: closing on the standing 0.52 put a
        // crouched round 0.17 of a storey over the crosshair (#21).
        bullet.vConv = (eyeFrac() + 0.02 + aimSlope() * muzzleAhead - muzzleH) / convergeDist * bullet.speed;
        bullet.convDist = convergeDist;
        // Vertical spread is a real tilt of the round's flight, so the tracer, the flash, a hit and the hole all
        // agree. It is sized so a soldier is hit as often as before, when it was a 300 px nudge on screen.
        // A pellet's second draw is read here, after the smoke's: the stream order is as before. shotSpread already
        // carries the aiming-down-sights tightening, and the pattern is as tall as it is wide.
        if (wd.pellets > 1) {
            const double round = rand.nextDouble() * 2.0 * kPi;
            bullet.angle = baseAim + out * std::cos(round);
            bullet.verticalSpread = out * std::sin(round);
        } else {
            bullet.verticalSpread = jitter() * vertSingle * adsTighten * (300.0 / focal());
        }
        bullet.vVel += bullet.verticalSpread / cfg::WALL_WORLD_HEIGHT * bullet.speed;
        // The one trail a shot leaves is the streak behind this round (drawTracers), from the muzzle on.
        bullet.oh = bullet.height01;
        bullet.trail = wd.pellets > 1 ? 0.5f : 1.0f;
        bullets.push_back(bullet);
    }

    crossFlashT = 0.06;
    muzzle = suppressedNow() ? 0.02 : 0.045;
    flashRot_ = fxRand.nextDouble() * 2 * kPi;   // each flash turned and sized its own way (#162)
    flashScale_ = 0.8 + 0.4 * fxRand.nextDouble();
    // The can's weight up front and the gas it pushes back make the
    // suppressed gun kick harder.
    const double kick = suppressedNow() ? bal::SUPPRESSOR_RECOIL : 1.0;
    // Recoil builds over a sustained burst, is gentler braced (crouched, or down the sights), and kicks
    // sideways as well as up with a slow drift, so a long burst walks off target.
    if (sinceShot > 0.45) {
        burstShots = 0;
    }
    burstShots++;
    sinceShot = 0;
    const double stance = (player.crouched ? 0.8 : 1.0) * (1.0 - ads01 * 0.25);
    const double ramp = 1.0 + std::min(0.7, (burstShots - 1) * 0.06);
    recoil = std::min(40.0, recoil + wd.recoil * kick * stance * ramp);   // the class spring brings it back
    // The gun's own pattern, round by round through the burst (#118), with a little noise on top.
    {
        const loadout::RecoilPattern& pat = loadout::recoilPattern(player.slotWeapon[player.weapon]);
        const int shot = burstShots - 1;
        const double noise = (rand.nextDouble() - 0.5) * 2.0 * bal::RECOIL_NOISE;
        recoilPitch = std::min(0.08, recoilPitch + wd.recoilPitch * loadout::recoilPitchStep(pat, shot) * (1.0 + noise * 0.5)
                                                       * kick * stance * ramp);
        recoilYawV += (loadout::recoilYawStep(pat, shot) + noise) * wd.recoilPitch * bal::RECOIL_YAW_SCALE * stance * ramp;
    }
    slideKick = 1.0;
    if (boltAction()) {
        // The case stays in the chamber until the bolt is drawn back (updateBolt throws it out then).
        boltOwed[player.weapon] = true;
        boltT = 0;
        boltStage = 0;
    } else if (loadout::traits(player.slotWeapon[player.weapon]).action != loadout::Action::Pump) {
        const double r1 = rand.nextDouble(), r2 = rand.nextDouble();
        ejectCase(r1, r2);
    } else {
        pumpT = wd.fireDelay * 0.9;  // shell ejects with the pump
        pumpSoundDone = false;
    }
}

// ============================================================
// MELEE
// ============================================================

void Game::meleeKey() {
    if (player.health <= 0 || player.meleeT > 0 || throwT > 0) {
        return;
    }
    player.healT = 0;   // a swing breaks off treatment too
    // A swing cancels a reload: you can always hit what is in your face.
    cancelReload();
    player.burstLeft = 0;
    const bool inHand = meleeEquipped;   // a swing with the blade out leaves it out
    unequipUtility();
    meleeEquipped = inHand;
    const loadout::MeleeDef& md = loadout::melee(player.melee);
    player.meleeT = md.time;
    player.meleeStruck = false;
    if (audio.valid(sfx.whoosh)) {
        playLocal(sfx.whoosh, 0.22, 1.3 + fxRand.nextDouble() * 0.25);   // the swish
    } else {
        audio.playTone(900 + fxRand.nextDouble() * 200, 70, 0.06);
    }
}

double Game::meleeProgress() const {
    if (player.meleeT <= 0) {
        return -1;
    }
    return 1.0 - player.meleeT / loadout::melee(player.melee).time;
}

void Game::updateMelee(double dt) {
    if (player.meleeT <= 0) {
        return;
    }
    player.meleeT = std::max(0.0, player.meleeT - dt);
    const double t = meleeProgress();
    if (!player.meleeStruck && (t >= 0.5 || player.meleeT <= 0)) {
        player.meleeStruck = true;
        strikeMelee();
    }
}

// The blow lands: the nearest soldier in front within reach (killed outright), props, a door, windows.
void Game::strikeMelee() {
    const loadout::MeleeDef& md = loadout::melee(player.melee);
    constexpr double kMeleeCone = 0.95;   // radians either side of where you face: soldiers and props alike (#745)
    Enemy* best = nullptr;
    double bestD = 1e9;
    for (Enemy& e : enemies) {
        if (e.dead) {
            continue;
        }
        const double d = std::hypot(e.x - player.x, e.y - player.y);
        if (d > md.reach + e.radius) {
            continue;
        }
        if (std::fabs(normAng(std::atan2(e.y - player.y, e.x - player.x) - player.angle)) > kMeleeCone && d > e.radius + 20) {
            continue;
        }
        if (d < bestD && los(player.x, player.y, e.x, e.y, 0.3)) {
            best = &e;
            bestD = d;
        }
    }
    bool hit = false;
    if (best != nullptr) {
        Enemy& e = *best;
        const double ex = e.x, ey = e.y;
        // #846: an unwary soldier, one taken from behind or one who has given up dies to any hit; one who is alert and
        // facing you takes the weapon's damage. (`e` is not read after a kill, #524.)
        const bool unwary = e.surrendered || e.aw.state == AwareState::Unaware || e.aw.state == AwareState::Suspicious;
        const bool behind = std::fabs(normAng(std::atan2(player.y - e.y, player.x - e.x) - e.facing)) > bal::MELEE_BEHIND_ANGLE;
        const bool killed = damageEnemy(e, unwary || behind ? std::max(md.damage, e.health + 1.0) : md.damage, player.x, player.y, false);
        if (!killed) {
            e.stun = std::max(e.stun, bal::MELEE_STAGGER);
        }
        hitMarkerT = 0.22;
        hitMarkerKill = killed;
        camFeel_.confirmHit(false, killed);
        hitSound(false, hitMarkerKill);
        createHitParticles(ex, ey);
        hit = true;
    }
    // Props in front break too (crates, boxes, coolers, drums...).
    for (size_t i = 0; i < walls.size(); i++) {
        if (wallHp[i] <= 0) {
            continue;
        }
        const IRect& r = walls[i];
        const double nx = std::max<double>(r.x, std::min<double>(player.x, r.x + r.width));
        const double ny = std::max<double>(r.y, std::min<double>(player.y, r.y + r.height));
        const double d = std::hypot(nx - player.x, ny - player.y);
        // #745: the soldiers' cone, and only a prop the blade can reach: nothing else (a wall, a closed door) in the
        // way to its nearest point. A swing at a wall used to smash crates on its far side. Touching it (inside its
        // footprint, d about 0) there is no direction to check: it is hit.
        if (d > md.reach) {
            continue;
        }
        if (d > 1.0) {
            const double a = std::atan2(ny - player.y, nx - player.x);
            if (std::fabs(normAng(a - player.angle)) > kMeleeCone) {
                continue;
            }
            const RayHit h = raycast(player.x, player.y, a, d + 2, 0.05);
            if ((h.idx >= 0 && h.idx != static_cast<int>(i) && h.dist < d - 1) || (h.door >= 0 && h.dist < d - 1)) {
                continue;
            }
        }
        damageWall(static_cast<int>(i), md.damage * (player.melee == loadout::TOMAHAWK ? 2.0 : 1.2), nx, ny);
        hit = true;
    }
    // A closed door in reach takes the blow (the same damage the weapon does to props).
    {
        const RayHit dh = raycast(player.x, player.y, player.angle, md.reach, 0.5);
        if (dh.door >= 0) {   // raycast reports a door only when it is nearer than any wall, within reach
            const Door& door = doors[static_cast<size_t>(dh.door)];
            if (!door.broken && !door.sealed && door.closed()) {
                damageDoor(dh.door, md.damage * (player.melee == loadout::TOMAHAWK ? 2.0 : 1.2), dh.hx, dh.hy);
                hit = true;
            }
        }
    }
    // Windows in reach shatter (three rays across the swing).
    for (const double off : {-0.25, 0.0, 0.25}) {
        const RayHit wh = raycast(player.x, player.y, player.angle + off, md.reach, 0.5);
        if (wh.idx >= 0) {
            const int key = paneKey(wh.idx, wh.hx, wh.hy);
            if (key >= 0 && !paneBroken(key)) {
                breakPane(key, wh.hx, wh.hy);
                hit = true;
            }
        }
    }
    playerNoise(md.noiseDb + (hit ? 8 : 0), sound::Category::Impact, "MELEE");
}

bool Game::medkitWanted() {
    if (player.medkits <= 0) {
        shootMsg("NO MEDKITS LEFT");
        return false;
    }
    if (player.health >= 100) {
        shootMsg("ALREADY AT FULL HEALTH");
        return false;
    }
    return true;
}

void Game::useMedkit() {
    if (player.health <= 0 || player.healT > 0) {
        return;
    }
    if (!medkitWanted()) {
        return;
    }
    unequipUtility();
    cancelReload();
    player.loadT = 0;
    player.burstLeft = 0;
    player.healT = bal::MEDKIT_TIME;
    shootMsg("HEALING...");
    playerNoise(36, sound::Category::Reload, "MEDKIT");
    // Pouch opened: the clasp click, low and slow (no sample, no sound: never a beep).
    playLocal(sfx.magClick, 0.4, 0.8);
}

// Treatment takes a few seconds, slowly, with the gun down. Taking hits does not stop it: the full amount is
// added on top of whatever health is left when it ends. Swinging a blade breaks it off; death clears it (updateGame,
// which stops running this once he is dead).
void Game::updateHeal(double dt) {
    if (player.healT <= 0) {
        return;
    }
    if (player.meleeT > 0) {   // (death clears healT in updateGame, which stops calling this, #753)
        player.healT = 0;
        shootMsg("TREATMENT INTERRUPTED");
        return;
    }
    player.healT = std::max(0.0, player.healT - dt);
    if (player.healT <= 0) {
        const double before = player.health;
        player.health = std::min(100.0, before + bal::MEDKIT_HEAL);
        const long restored = std::lround(player.health - before);
        player.medkits--;
        shootMsg("+" + std::to_string(restored) + " HP   MEDKITS LEFT: " + std::to_string(player.medkits));
        if (audio.valid(sfx.medkit)) {
            playLocal(sfx.medkit, 0.6);
        } else {
            audio.playTone(660, 90, 0.14);
            audio.playTone(990, 140, 0.14, 100);
        }
    }
}

double Game::carryKg() const {
    int rounds[2];
    for (int i = 0; i < 2; i++) {
        rounds[i] = player.reserve[i] + player.loose[i];
    }
    return pack::weightKg(player.backpack, player.medkits, player.magsHeld, rounds, player.boxes);
}

inv::Bag Game::backpackBag() const {
    inv::Bag b;
    for (int i = 0; i < 2; i++) {
        b.s[i] = inv::makeStock(player.slotWeapon[i], slotDef[i].magSize, player.reserve[i], player.magsHeld[i],
                                player.loose[i], player.boxes[i]);
    }
    b.medkits = player.medkits;
    b.backpack = player.backpack;
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        b.util[t] = player.util[t];
    }
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        b.equipped[i] = player.utilSlot[i];
        if (player.utilSlot[i] >= 0) {
            b.util[player.utilSlot[i]]--;   // the bag holds only what is not on the belt
        }
    }
    return b;
}

// Where a dropped item lands: a step ahead of the player when that spot is free, else at their feet; a little
// scatter so a few drops do not sit on one point.
void Game::spillDroppedItems(const std::vector<inv::Drop>& items) {
    for (const inv::Drop& d : items) {
        double x = player.x + std::cos(player.angle) * 60 + (rand.nextDouble() - 0.5) * 26;
        double y = player.y + std::sin(player.angle) * 60 + (rand.nextDouble() - 0.5) * 26;
        if (!isFree(x, y, 6) || !los(player.x, player.y, x, y)) {
            x = player.x + (rand.nextDouble() - 0.5) * 16;
            y = player.y + (rand.nextDouble() - 0.5) * 16;
        }
        itemDrops.push_back({x, y, d.kind, d.gun, d.rounds, d.util});
    }
}

std::string Game::itemDropName(const ItemDrop& it) {
    switch (static_cast<inv::Kind>(it.kind)) {
        case inv::Kind::Mag: return std::string(loadout::def(it.gun).name) + " MAGAZINE " + std::to_string(it.rounds);
        case inv::Kind::Box: return "AMMO BOX " + std::to_string(it.rounds) + " ROUNDS";
        case inv::Kind::Medkit: return "MEDKIT";
        default: return loadout::utilDef(it.util).name;
    }
}

int Game::nearestItemDrop() const {
    int best = -1;
    double bd = bal::ITEM_PICKUP_RANGE;
    for (size_t i = 0; i < itemDrops.size(); i++) {
        const double d = std::hypot(itemDrops[i].x - player.x, itemDrops[i].y - player.y);
        if (d <= bd && los(player.x, player.y, itemDrops[i].x, itemDrops[i].y)) {
            bd = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// F near something dropped: it goes back in the backpack (if the bag has room for it).
void Game::pickUpItem() {
    const int i = nearestItemDrop();
    if (i < 0) {
        return;
    }
    const ItemDrop it = itemDrops[static_cast<size_t>(i)];
    inv::Bag b = backpackBag();
    inv::Drop d;
    d.kind = it.kind;
    d.gun = it.gun;
    d.rounds = it.rounds;
    d.util = it.util;
    if (!inv::pickUp(b, d)) {
        const bool ammo = it.kind == static_cast<int>(inv::Kind::Mag) || it.kind == static_cast<int>(inv::Kind::Box);
        shootMsg(ammo && inv::ammoSlotFor(b, it.gun) < 0 ? "NO GUN HERE TAKES THAT AMMO" : "NO ROOM FOR THAT");
        return;
    }
    setBackpackBag(b);
    itemDrops.erase(itemDrops.begin() + i);
    shootMsg("PICKED UP " + itemDropName(it));
}

void Game::setBackpackBag(inv::Bag& b) {
    if (!b.dropped.empty()) {
        spillDroppedItems(b.dropped);
        b.dropped.clear();
    }
    for (int i = 0; i < 2; i++) {
        player.reserve[i] = b.s[i].reserve();
        player.magsHeld[i] = static_cast<int>(b.s[i].mags.size());
        player.loose[i] = b.s[i].loose;
        player.boxes[i] = b.s[i].boxes;
    }
    player.medkits = b.medkits;
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        player.util[t] = b.util[t];
    }
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        player.utilSlot[i] = b.equipped[i];
        if (b.equipped[i] >= 0) {
            player.util[b.equipped[i]]++;
        }
    }
    if (utilEquipped && (player.utilHeld < 0 || player.utilSlot[player.utilHeld] != player.utilSel)) {
        unequipUtility();   // the one in hand was moved or dropped
    }
    if (player.medkits <= 0) {
        player.healT = 0;
        if (medEquipped) unequipUtility();
    }
    player.loadT = 0;       // a manual load in progress is abandoned
}

// Thumb loose rounds (from ammo boxes) into an empty magazine, or into the gun's own magazine when
// there is no empty one. Takes a few seconds; sprinting, firing, a reload or a hit stops it.
void Game::loadMagazines() {
    if (player.health <= 0 || player.loadT > 0) {
        return;
    }
    if (player.reloading || player.healT > 0 || player.meleeT > 0) {
        return;
    }
    const int slot = player.weapon;
    const int ms = slotDef[slot].magSize;
    if (player.loose[slot] <= 0) {
        shootMsg(player.boxes[slot] > 0 ? "AMMO BOX EMPTY" : "NO AMMO BOX FOR THIS GUN");
        return;
    }
    const int readyMags = (player.reserve[slot] + ms - 1) / ms;
    const int emptyMags = player.magsHeld[slot] - readyMags;
    const int spareRoom = player.magsHeld[slot] * ms - player.reserve[slot];
    int n = 0;
    bool toGun = false;
    if (emptyMags > 0 && spareRoom > 0) {
        n = std::min({player.loose[slot], ms, spareRoom});
    } else if (player.mag[slot] < ms) {
        n = std::min(player.loose[slot], ms - player.mag[slot]);
        toGun = true;
    }
    if (n <= 0) {
        shootMsg("NO EMPTY MAGAZINE TO LOAD");
        return;
    }
    unequipUtility();
    player.burstLeft = 0;
    player.loadSlot = slot;
    player.loadRounds = n;
    player.loadToGun = toGun;
    player.loadTotal = player.loadT = pack::loadTime(n);
    player.loadLastMag = player.mag[slot];
    player.loadLastHp = player.health;
    shootMsg(std::string("LOADING MAGAZINE... ") + std::to_string(n) + " ROUNDS");
    playerNoise(bal::LOAD_NOISE_DB, sound::Category::Reload, "LOADING");
    clickSound();
}

void Game::updateLoad(double dt) {
    if (player.loadT <= 0) {
        return;
    }
    const int slot = player.loadSlot;
    const bool interrupted = player.health <= 0 || player.sprinting || player.reloading || player.healT > 0
            || player.meleeT > 0 || player.weapon != slot || player.mag[slot] < player.loadLastMag
            || player.health < player.loadLastHp - 0.01;
    if (interrupted) {
        player.loadT = 0;
        shootMsg("LOADING INTERRUPTED");
        return;
    }
    player.loadLastHp = player.health;
    player.loadT = std::max(0.0, player.loadT - dt);
    if (player.loadT > 0) {
        return;
    }
    const int n = std::min(player.loadRounds, player.loose[slot]);
    player.loose[slot] -= n;
    (player.loadToGun ? player.mag[slot] : player.reserve[slot]) += n;
    const int per = pack::boxRounds(slotDef[slot].magSize);
    player.boxes[slot] = std::min(player.boxes[slot], (player.loose[slot] + per - 1) / per);
    shootMsg("+" + std::to_string(n) + " ROUNDS LOADED   LOOSE: " + std::to_string(player.loose[slot]));
    clickSound();
}

// A ledge or prop just ahead, higher than a step and no higher than bal::PERCH_MAX over your feet, with room to stand
// on top and nothing taller in the way: start climbing onto it (#147).
bool Game::tryMantle() {
    if (mantleT >= 0 || player.crouched) {
        return false;
    }
    const double fx = std::cos(player.angle), fy = std::sin(player.angle);
    mantleWindow = false;
    if (levelKind == 1 && curLevel > 0) {
        const RayHit h = raycast(player.x, player.y, player.angle, 70, 0.05);
        if (h.idx >= 0 && isWindowWall(h.idx)) {
            const int pane = paneKey(h.idx, h.hx, h.hy);
            const double exit = rayBoxExit(player.x, player.y, fx, fy, walls[h.idx]) + 26;
            const Vec2 landing{player.x + fx * exit, player.y + fy * exit};
            if (pane >= 0 && paneBroken(pane) && !levelFootprint.contains(landing.x, landing.y)
                    && floorFree(0, landing.x, landing.y, 22)) {
                mantleFrom = {player.x, player.y, player.jumpH};
                mantleTo = {landing.x, landing.y, windows::kLow};
                mantleWindow = true;
                mantleDur = bal::MANTLE_TIME + bal::MANTLE_TIME_PER_WALL * windows::kLow;
                mantleT = 0;
                velX = velY = 0;
                playerNoise(46, sound::Category::Footstep, "CLIMB");
                return true;
            }
        }
    }
    for (double d : {30.0, 42.0, 56.0, 70.0}) {
        const double px = player.x + fx * d, py = player.y + fy * d;
        const double top = supportAt(px, py, 1);
        const double rise = top - player.jumpH;
        if (rise < bal::MANTLE_MIN_RISE || top > bal::PERCH_MAX + 1e-6) {   // (lower things are simply jumped)
            continue;
        }
        const float over = static_cast<float>(top + 0.01);
        if (!isFree(px, py, 22, over) || !isFree((player.x + px) / 2, (player.y + py) / 2, 18, over)) {
            continue;   // no room on top, or something taller between
        }
        mantleFrom = {player.x, player.y, player.jumpH};
        mantleTo = {px, py, top};
        mantleDur = bal::MANTLE_TIME + bal::MANTLE_TIME_PER_WALL * rise;
        mantleT = 0;
        velX = velY = 0;
        playerNoise(46, sound::Category::Footstep, "CLIMB");
        return true;
    }
    return false;
}

void Game::jump() {
    if (crouchLatch_) {
        crouchLatch_ = false;   // TOGGLE crouch: the jump key stands you up (#74)
        input.crouch = false;
        return;
    }
    if (player.health <= 0 || player.jumpH > supportAt(player.x, player.y, 22) + 1e-6 || player.jumpV > 0
            || player.crouched || jumpCooldownT_ > 0) {
        return;
    }
    if (tryMantle()) {
        return;   // a ledge or prop within reach: climb onto it instead of jumping (#147)
    }
    player.jumpV = bal::JUMP_SPEED;
    player.jumpH += 0.001;   // from the ground or from the top of a prop
    // The legs push off toward the held keys, so W + Space from a standstill still clears a low crate; the air
    // barely steers after this (#144).
    const Vec2 wish = movementDirection(input, player.angle);
    const double wx = wish.x, wy = wish.y;
    const double wl = std::hypot(wx, wy);
    if (wl > 0) {
        const double along = (velX * wx + velY * wy) / wl;
        const double push = std::min(bal::JUMP_TAKEOFF_PUSH, player.speed);
        const double add = std::clamp(push - along, 0.0, push);   // fills up to walking pace, never a sudden reversal
        velX += wx / wl * add;
        velY += wy / wl * add;
    }
    playerNoise(52, sound::Category::Footstep, "JUMP");
}

void Game::toggleLaser() {
    if (wdef().laser == 0) {
        shootMsg("NO LASER FITTED");
        return;
    }
    player.laserOn = !player.laserOn;
    shootMsg(std::string("LASER") + (player.laserOn ? " ON" : " OFF"));
    selectorClick();
}

void Game::toggleFlashlight() {
    if (!wdef().light) {
        shootMsg("NO FLASHLIGHT FITTED");
        return;
    }
    player.flashOn = !player.flashOn;
    shootMsg(std::string("FLASHLIGHT") + (player.flashOn ? " ON" : " OFF"));
    selectorClick();
}

void Game::startReload() {
    // #752: the early-outs come first. R with a full magazine (or nothing to load) used to put away the grenade or
    // medkit in hand and break off an inspection or ammo check before finding there was nothing to do.
    if (player.holstered || player.healT > 0 || player.loadT > 0 || player.reloading) {
        return;
    }
    if (player.mag[player.weapon] >= magCapacityNow() || player.reserve[player.weapon] <= 0) {
        return;
    }
    inspectT = -1;
    ammoCheckT = -1;
    unequipUtility();
    const loadout::WeaponDef& wd = wdef();
    playerNoise(bal::NOISE_RELOAD, sound::Category::Reload, "RELOADING");
    const loadout::ShellPlan sp = shellPlan();   // (from the gun's state, before the reload is marked as running)
    player.reloading = true;
    player.reloadT = 0;
    player.reloadCommitted = false;
    // A pump gun takes shells through the port and a revolver rounds into its cylinder, one at a time.
    player.shellReload = loadout::traits(player.slotWeapon[player.weapon]).shellFed;
    if (player.shellReload) {
        revolverLive = player.mag[player.weapon];   // the live rounds stay in; the spent cases come out
        revolverStage = 0;
        player.reloadShells = sp.shells;
        player.reloadLoaded = 0;
        player.reloadRacks = sp.racks;
        player.reloadTotal = sp.total();
        player.reloadRackDone = false;
        player.reloadEmpty = false;
    } else {
        // A tactical reload (a round still in the chamber) is quicker and needs no rack; from empty it takes longer (#138).
        // (A bolt gun not yet cycled after its shot counts as empty: the bolt has to be worked.)
        player.reloadEmpty = closedBolt() ? !roundChambered() : player.mag[player.weapon] == 0;
        player.reloadTotal = wd.reloadTime * (player.reloadEmpty ? bal::RELOAD_EMPTY_MUL : 1.0);
        reloadStage = 0;
        reloadEvents = 0;
        reloadSound();   // (nothing here when the staged set is there: updateReloadSounds plays it)
    }
}

// The shell plan of the reload in progress (or, before one starts, of a reload from the gun's state now).
loadout::ShellPlan Game::shellPlan() const {
    const loadout::WeaponDef& wd = wdef();
    auto plan = wd.style == loadout::GunStyle::Revolver ? loadout::revolverPlan : loadout::shellPlan;
    if (player.reloading && player.shellReload) {
        loadout::ShellPlan sp = plan(wd.reloadTime, 1, wd.magSize, 0);
        sp.shells = player.reloadShells;
        sp.racks = player.reloadRacks;
        return sp;
    }
    return plan(wd.reloadTime, player.mag[player.weapon], wd.magSize, player.reserve[player.weapon]);
}

// The gun's action holds a round of its own between shots: not belt-fed open-bolt guns, nor tube or cylinder guns.
bool Game::closedBolt() const {
    const loadout::WeaponDef& wd = wdef();
    return wd.style != loadout::GunStyle::Lmg && !loadout::traits(player.slotWeapon[player.weapon]).shellFed;
}

// How many rounds the gun in hand can hold now: the magazine, plus one in the chamber if one is there already.
int Game::magCapacityNow() const {
    return wdef().magSize + (roundChambered() ? 1 : 0);
}

// A live round sits in the chamber: rounds are left, and a bolt gun has had its bolt worked since the last shot
// (until then the chamber holds the spent case).
bool Game::roundChambered() const {
    return closedBolt() && player.mag[player.weapon] > 0 && !(boltAction() && boltOwed[player.weapon]);
}

// Firing during a shotgun reload stops loading after the shells already in. An empty gun is racked first.
// Returns true when the shot may go off now.
bool Game::stopShellReload() {
    if (!player.reloading || !player.shellReload) {
        return false;
    }
    if (player.reloadLoaded <= 0) {
        return false;   // nothing in the tube yet: keep loading
    }
    loadout::ShellPlan sp = shellPlan();
    // A revolver's cylinder has to be swung shut before it can fire, and a pump has to be racked: cut the plan to the
    // rounds already in and go straight to closing the cylinder or the rack.
    if (wdef().style == loadout::GunStyle::Revolver || player.reloadRacks) {
        if (player.reloadT < sp.shellsDone()) {
            player.reloadShells = player.reloadLoaded;
            sp.shells = player.reloadLoaded;
            player.reloadTotal = sp.total();
            player.reloadT = sp.shellsDone();
        }
        return false;
    }
    player.reloading = false;
    player.reloadT = 0;
    return true;
}

void Game::updateReload(double dt) {
    if (!player.reloading) {
        return;
    }
    const loadout::WeaponDef& wd = wdef();
    player.reloadT += dt;
    int& mag = player.mag[player.weapon];
    int& reserve = player.reserve[player.weapon];
    if (player.shellReload) {
        // One shell goes in at the end of each slot; the rack (if the gun was empty) follows the last one.
        const loadout::ShellPlan sp = shellPlan();
        const int due = std::min(sp.shells, static_cast<int>(std::floor((player.reloadT - sp.start) / std::max(1e-6, sp.each) + 1e-9)));
        const bool revolver = wd.style == loadout::GunStyle::Revolver;
        if (revolver) {
            // The cylinder swings out with a click and the ejector punches the empties out; it clicks shut at the end.
            const double openAt = sp.start * loadout::kRevolverOpenShare;
            if (revolverStage == 0 && player.reloadT >= openAt * 0.6) {
                revolverStage = 1;
                playLocal(sfx.magClick, 0.5, 1.2);
            }
            if (revolverStage == 1 && player.reloadT >= openAt + (sp.start - openAt) * 0.5) {
                revolverStage = 2;
                playLocal(sfx.magClick, 0.35, 1.7);   // the cases tinkle out
            }
            if (revolverStage == 2 && player.reloadT >= sp.shellsDone() + sp.end * 0.35) {
                revolverStage = 3;
                playLocal(sfx.magClick, 0.6, 0.9);
            }
        }
        while (player.reloadLoaded < due && reserve > 0 && mag < wd.magSize) {
            mag++;
            reserve--;
            player.reloadLoaded++;
            if (revolver) {
                playLocal(sfx.shotgunShell, 0.45, 1.45);   // a round pushed into its chamber
            } else {
                shellInSound();
            }
            playerNoise(bal::NOISE_RELOAD - 8, sound::Category::Reload, "RELOADING");
        }
        if (reserve <= 0 && player.reloadLoaded < player.reloadShells) {
            // Out of shells (dropped from the pack mid-reload): stop after the ones already in.
            if (player.reloadLoaded == 0) {
                player.reloading = false;
                player.reloadT = 0;
                return;
            }
            player.reloadShells = player.reloadLoaded;
            loadout::ShellPlan cut = sp;
            cut.shells = player.reloadLoaded;
            player.reloadTotal = cut.total();
        }
        if (sp.racks && !player.reloadRackDone && player.reloadT >= sp.shellsDone() + sp.rack * 0.4) {
            player.reloadRackDone = true;
            if (loadout::traits(player.slotWeapon[player.weapon]).action == loadout::Action::Pump) {
                playLocal(sfx.shotgunPump, 0.7);   // (a semi-auto chambers with its bolt release instead)
            }
        }
        if (player.reloadT >= player.reloadTotal) {
            player.reloading = false;
            player.reloadT = 0;
        }
        return;
    }
    updateReloadSounds();
    if (!player.reloadCommitted && player.reloadT >= bal::RELOAD_COMMIT * player.reloadTotal) {
        // The new magazine is home: swap it in now (the rounds left in the old one go back into the spares).
        // From here a cancel keeps the full magazine; only the rack is skipped.
        // A closed-bolt gun reloaded with a round still chambered keeps it: one over the magazine (30+1) (#138).
        const int chambered = !player.reloadEmpty && closedBolt() ? 1 : 0;   // (reloadEmpty covers an uncycled bolt)
        const int pool = mag + reserve;
        mag = std::min(wd.magSize + chambered, pool);
        reserve = pool - mag;
        player.reloadCommitted = true;
        playerNoise(bal::NOISE_RELOAD - 4, sound::Category::Reload, "RELOADING");
    }
    if (player.reloadT < player.reloadTotal) {
        return;
    }
    player.reloading = false;
    player.reloadT = 0;
    player.reloadCommitted = false;
    reloadVoice_ = {};   // finished: the clip's tail plays out
    boltOwed[player.weapon] = false;   // a bolt gun's reload ends with the bolt worked (the rack chambers a round)
}

// Every interrupt of a reload ends it here. A magazine already seated (past bal::RELOAD_COMMIT) stays in the gun.
void Game::cancelReload() {
    if (player.reloading) {
        audio.stop(reloadVoice_);   // the clip stops with the reload: no magazine seats or bolt slams after it (#96)
    }
    reloadVoice_ = {};
    player.reloading = false;
    player.reloadT = 0;
    player.reloadCommitted = false;
}

// 0 -> 1 -> 0 envelope that lowers the gun during a reload.
// Gun drops while the throwing hand is busy.
double Game::throwDip() const {
    if (player.healT > 0) {
        return 1.0;   // the gun is down while you work on yourself
    }
    if (throwT <= 0) {
        return equipAnim * 0.9;
    }
    double t = 1.0 - throwT / 0.5;
    return std::max(t < 0.2 ? t / 0.2 : t > 0.8 ? (1 - t) / 0.2 : 1.0, equipAnim * 0.9);
}

double Game::reloadDip() const {
    if (!player.reloading) {
        return 0;
    }
    if (player.shellReload) {
        // Down while the lift happens, held down for every shell and the rack, up in the last phase.
        const loadout::ShellPlan sp = shellPlan();
        return std::max(0.0, std::min({1.0, player.reloadT / std::max(1e-6, sp.start),
                                          (player.reloadTotal - player.reloadT) / std::max(1e-6, sp.end)}));
    }
    return gunmodel::magReloadDip(player.reloadT / std::max(1e-6, player.reloadTotal));
}

// World position of the barrel tip the bullet leaves from. The gun moves
// with the head, so leaning round a corner shifts the muzzle too; and it is
// pulled back from whatever the gun is pressed against so a round never
// starts on the far side of a wall.
Vec2 Game::barrelWorld() const {
    double reach = 0;
    return barrelProbe(reach);
}

// How far the gun has free room ahead (0..52 units, at muzzle height from beside the eye): the same probe places the
// round's origin and pulls the drawn gun back against a wall (#221), so the two never disagree.
double Game::gunReach() const {
    double reach = 0;
    barrelProbe(reach);
    return reach;
}

Vec2 Game::barrelProbe(double& reachOut) const {
    double ox = player.x + leanEyeX();
    double oy = player.y + leanEyeY();
    if (!isFree(ox, oy, 22, footClear())) {
        ox = player.x;
        oy = player.y;
    }
    // Looking steeply up or down the round leaves from the line of the eye, so it lands under the crosshair
    // (from the hip the gun is off to the side and would put it beside the spot at short range).
    const double gunSide = (player.weapon == 0 ? 14 : 10) * (1 - ads01 * 0.8) * (1.0 - steepAim());
    const double sideX = std::cos(player.angle + kPi / 2) * gunSide;
    const double sideY = std::sin(player.angle + kPi / 2) * gunSide;
    const double sx = ox + sideX;
    const double sy = oy + sideY;
    // Free run ahead of the gun at muzzle height.
    const double reach = raycast(sx, sy, player.angle, 52, 0.47).dist;
    reachOut = std::max(0.0, std::min(52.0, reach));
    const double fwd = std::max(0.0, std::min(52.0, reach - 6)) * std::cos(player.pitch);   // pointing down, the muzzle is not out ahead
    return {sx + std::cos(player.angle) * fwd, sy + std::sin(player.angle) * fwd};
}

// A round flying `legs` this frame, at height hEnd (storeys over this floor) where the last leg ends, against the
// soldiers on a flight of stairs (Transits, drawn on the treads). The height is taken where it passes each one: a
// steep round climbs a lot in one frame. True when one is hit (he is hurt, or falls on this floor). The one the round
// meets first is hit, and only if that is less than `within` units along the legs.
bool Game::shootTransits(const Bullet& bullet, const std::vector<BulletLeg>& legs, double hEnd, bool clamped,
                         double within) {
    const double slope = (bullet.vVel + (bullet.age * bullet.speed < bullet.convDist ? bullet.vConv : 0.0))
            / std::max(1.0, bullet.speed);
    size_t best = transits.size();
    double bestAt = within, bestH = 0, bestRel = 0, bestX = 0, bestY = 0;   // (where he is, on the treads)
    for (size_t ti = 0; ti < transits.size(); ti++) {
        Enemy walker = transits[ti].enemy;   // (placed on the treads by transitOnFlight)
        double rise = 0;
        if (!transitOnFlight(transits[ti], walker, rise)) {
            continue;
        }
        double before = 0;   // (how far along the legs this leg starts)
        for (const BulletLeg& leg : legs) {
            const Bullet probe = alongLeg(bullet, leg);
            const double lx = leg.x1 - leg.x0, ly = leg.y1 - leg.y0, legLen = std::hypot(lx, ly);
            const double at = before + (legLen > 1e-6 ? std::clamp(((walker.x - leg.x0) * lx + (walker.y - leg.y0) * ly)
                                                                   / legLen, 0.0, legLen) : 0.0);
            before += legLen;
            // Ground from where it passes him to the end of the last leg, along the flight (so the stretches the
            // sweep skips, through glass, a low prop or a wall it punched, count too).
            double hAt = hEnd;
            if (!legs.empty() && !clamped) {
                const BulletLeg& last = legs.back();
                const double toEnd = (last.x1 - walker.x) * std::cos(bullet.angle) + (last.y1 - walker.y) * std::sin(bullet.angle);
                hAt = hEnd - slope * std::max(0.0, toEnd);
            }
            const double rel = hAt - rise;   // the round's height over the tread he is on
            if (at >= bestAt || std::fabs(rel - 0.52) >= 0.32 || !lineHits(probe, walker)) {
                continue;
            }
            best = ti;
            bestAt = at;
            bestH = hAt;
            bestRel = rel;
            bestX = walker.x;
            bestY = walker.y;
            break;
        }
    }
    if (best == transits.size()) {
        return false;
    }
    const bool head = bestRel > 0.74;
    createHitParticles(bestX, bestY, bestH);   // (a body: no wall flash, #123)
    Transit& tr = transits[best];
    tr.enemy.health -= bullet.damage * (head ? bal::HEADSHOT_MULT : 1.0);
    flinchEnemy(tr.enemy, bullet.damage, bullet.px - bestX, bullet.py - bestY);
    tr.enemy.flash = 0.12;
    const bool killed = tr.enemy.health <= 0;
    if (killed) {
        // Down on the flight: he falls where he was, on this floor.
        Enemy body = tr.enemy;
        body.x = bestX;
        body.y = bestY;
        body.health = 1;
        transits.erase(transits.begin() + static_cast<std::ptrdiff_t>(best));
        enemies.push_back(body);
        killEnemy(enemies.back(), head);
    }
    confirmHit(bullet, head, killed);
    return true;
}

// World position the crosshair is aimed at: the wall/door point under the
// centre ray, or a far point if the ray hits nothing.
Vec2 Game::crosshairWorldHit() const {
    Vec2 e = eye();
    RayHit hit = raycast(e.x, e.y, player.angle, 3000, 0.5);
    // Glass is not what you are aiming at: look on through a window (broken, or one the round will break).
    for (int pass = 0; pass < 3 && hit.idx >= 0 && paneKey(hit.idx, hit.hx, hit.hy) >= 0; pass++) {
        hit = raycastBeyond(hit, player.angle, 3000, nullptr, 0.5);
    }
    if (hit.idx >= 0 || hit.door >= 0) {
        return {hit.hx, hit.hy};
    }
    return {e.x + std::cos(player.angle) * hit.dist, e.y + std::sin(player.angle) * hit.dist};
}

// How much of a round's streak there is: it reaches back from the round at most kStreakLen, and never past the
// muzzle it left. `fromGun` when the tail is the muzzle itself.
double Game::streakLength(const Bullet& b, double headX, double headY, bool& fromGun) {
    constexpr double kStreakLen = 320.0;
    const double flown = std::hypot(headX - b.ox, headY - b.oy);
    fromGun = flown <= kStreakLen;
    return std::min(flown, kStreakLen);
}

void Game::leaveStreak(const Bullet& b) {
    // The round's last position is on (or just past) what it struck: stop a little short, so the streak's head
    // is in front of the surface and not hidden by it.
    const double flown = std::hypot(b.x - b.ox, b.y - b.oy);
    const double back = std::min(12.0, flown * 0.5);
    SpentStreak s;
    s.x = b.x - std::cos(b.angle) * back;
    s.y = b.y - std::sin(b.angle) * back;
    s.h = b.height01;
    s.angle = b.angle;
    s.len = streakLength(b, s.x, s.y, s.fromGun);
    if (s.fromGun) {
        s.tailH = b.oh;
    } else {
        const double t = s.len / std::max(1.0, b.speed);
        const double avg_vVel = b.vVel + 0.5 * cfg::BULLET_DROP * t;
        s.tailH = b.height01 - avg_vVel * t;
        const double tailFlown = flown - back - s.len;
        if (tailFlown < b.convDist) {
            const double vConv_t = std::min(t, (b.convDist - tailFlown) / std::max(1.0, b.speed));
            s.tailH -= b.vConv * vConv_t;
        }
    }
    s.alpha = b.trail;
    if (s.len > 4) {
        spentStreaks.push_back(s);
    }
}

// ============================================================
// UPDATE
// ============================================================

void Game::advance(double frameTime) {
    double t = std::clamp(frameTime, 0.0, bal::MAX_FRAME_TIME);
    if (freshLevel_) {
        // The first frame includes time spent building the level.
        t = std::min(t, 1.0 / 60);
        freshLevel_ = false;
    }
    const int steps = std::max(1, std::min(bal::MAX_SUB_STEPS, static_cast<int>(std::ceil(t / bal::MAX_SIM_STEP - 1e-9))));
    frameTime_ = t;
    for (int i = 0; i < steps; i++) {
        subStep_ = i;
        lastSubStep_ = i == steps - 1;
        updateGame(t / steps);
    }
    subStep_ = 0;
    lastSubStep_ = true;
    frameTime_ = -1;
}

void Game::updateGame(double dt) {
    if (!levelPlayed_) playLocal(pick(sfx.radioStatic), 0.4);
    levelPlayed_ = true;
    const double frameDt = frameTime_ >= 0 ? frameTime_ : dt;   // the rendered frame's time (advance sub-steps it)
    lastDt_ = frameDt;
    if (subStep_ == 0) {
        flushProfile();   // what the last frame earned, written once
    }
    playerLevel_ = curLevel;
    if (subStep_ == 0) {
        smoothGov_.step(frameDt, settings_.smoothing);   // it judges frame times, not sub-steps
    }
    refreshWindowRows();
    timeNow += dt;
    stepDt_ = dt;
    fadeIn = std::max(0.0, fadeIn - dt * 1.6);
    hitMarkerT = std::max(0.0, hitMarkerT - dt);
    updateMusic(dt);
    updateInjury(dt);
    updateNavigation(dt);
    for (FeedItem& f : killFeed) {
        f.t -= dt;
    }
    killFeed.erase(std::remove_if(killFeed.begin(), killFeed.end(), [](const FeedItem& x) { return x.t <= 0; }),
                   killFeed.end());

    if (missionDone || player.health <= 0) {
        endT_ += dt;   // the debrief opens a moment later (debriefReady)
        if (player.health <= 0) {
            settleMission(false);   // killed in action: a share of the pot is paid (#103)
        }
    }
    if (player.health <= 0) {
        if (player.reloading) {
            cancelReload();   // a dead man's reload stops, and its clip with it (#96)
        }
        // #753: treatment stops on death (updateHeal no longer runs once he is dead, so its check never saw it).
        player.healT = 0;
        // Drop look input gathered while dead so the camera doesn't whip
        // around after a respawn (N).
        pendingLook = 0;
        pendingPitch = 0;
        return;
    }

    aliveTime += dt;

    // ---- mouse look ----
    const double rawLook = pendingLook, rawPitch = pendingPitch;
    pendingLook = pendingPitch = 0;

    double look = rawLook, pitchMove = rawPitch;
    if (settings_.mouseSmoothing) {
        const double blend = 1.0 - std::exp(-dt * 38.0);
        filteredLook += (rawLook - filteredLook) * blend;
        filteredPitch += (rawPitch - filteredPitch) * blend;
        look = filteredLook;
        pitchMove = filteredPitch;
    } else {
        filteredLook = filteredPitch = 0;
    }

    // Aiming turns as much slower as the picture is zoomed: the ratio of the tangents of the half views, from the view
    // actually shown (it blends hip to ADS and follows a scope's power step and the LPVO's setting) (#172).
    // The hip turn speed is the same at any FIELD OF VIEW, and so is the aimed one (it follows the view relative to the
    // 75 degree reference, as before #90): the reference blends from the chosen hip view to cfg::FOV as the sights come up.
    const double hipRatio = std::tan(baseFov() / 2) / std::tan(FOV / 2);
    double sensScale = std::tan(viewFov() / 2) / std::tan(FOV / 2) / (1.0 + (hipRatio - 1.0) * (1.0 - ads01));
    sensScale *= settings_.mouseSens * (1.0 + ads01 * (settings_.aimSens - 1.0));
    const double lookTurn = look * MOUSE_SENS * sensScale;
    const double lookPitch = (settings_.invertY ? pitchMove : -pitchMove) * MOUSE_SENS * settings_.verticalSens * sensScale;
    player.angle += lookTurn;
    player.pitch += lookPitch;
    // What you did with the mouse is yours: pulling down against the climb (or choosing a new aim) uses up the
    // recovery still owed, so a well-controlled burst is not dragged below the target afterwards (#122).
    climbed = std::max(0.0, climbed - std::fabs(lookPitch));
    climbedYaw = climbedYaw > 0 ? std::max(0.0, climbedYaw - std::fabs(lookTurn)) : std::min(0.0, climbedYaw + std::fabs(lookTurn));
    player.pitch = std::max(-pitchMax(), std::min(pitchMax(), player.pitch));

    // The held gun answers the turn (#164).
    // The gun trails the turn (heavier guns more), then springs back (#164).
    {
        const double heavy = std::clamp(2.0 - wdef().moveSpeed, 0.8, 1.4);
        swayYaw = std::clamp(swayYaw - lookTurn * bal::GUN_SWAY_LAG * heavy, -bal::GUN_SWAY_MAX, bal::GUN_SWAY_MAX);
        swayPitch = std::clamp(swayPitch - lookPitch * bal::GUN_SWAY_LAG * heavy, -bal::GUN_SWAY_MAX, bal::GUN_SWAY_MAX);
    }

    // ---- stance ----
    player.crouched = input.crouch;
    const bool scopedSniper = wdef().scoped && wdef().scopeStyle == 0 && ads01 > 0.5;   // long scopes drift; hold Shift to steady
    // Aiming a sniper rifle: Shift holds your breath instead of sprinting.
    // Aim wins: holding aim (or the B toggle) is walking-while-aiming; letting go with Shift still held sprints again.
    player.sprinting = input.sprint && !player.crouched && !scopedSniper && player.healT <= 0
            && !input.aimHeld   // holding aim wins over Shift (the B toggle is dropped by sprinting instead, below)
            && input.forward && !input.back   // forward only (W+A / W+D diagonals too), never backwards or sideways
            && !input.fireHeld;   // pulling the trigger ends the sprint (the gun then comes up: sprintRecoverT)
    // (the sprint key as held, even with sprint on TOGGLE: holding the breath is always hold-to-use, #74)
    // #741: out of breath, the hold stays off until the key is let go (or the scope comes down). Each step regains a
    // little breath, so the plain "breathLeft > 0" test turned the hold back on the next step and the sway flickered
    // between held and free every sub-step while the key stayed down.
    if (!scopedSniper || !rawInput_.sprint) {
        breathSpent = false;
    }
    breathHeld = scopedSniper && rawInput_.sprint && breathLeft > 0 && !breathSpent;
    breathLeft = std::max(0.0, std::min(3.0, breathLeft + (breathHeld ? -dt : dt * 0.6)));
    if (breathLeft <= 0) {
        breathHeld = false;
        breathSpent = true;
    }
    // The scope drifts with your pulse and breathing; holding your breath nearly stills it.
    {
        double amp = scopedSniper ? (breathHeld ? 0.12 : 1.0) * (player.crouched ? 0.6 : 1.0)
                        * (1.0 + std::min(1.0, std::hypot(velX, velY) / 200.0)) : 0.0;
        double sx = (std::sin(timeNow * 1.1) * 0.7 + std::sin(timeNow * 2.9 + 1.0) * 0.3) * 0.0020 * amp;
        double sy = (std::sin(timeNow * 0.9 + 2.0) * 0.7 + std::sin(timeNow * 2.3) * 0.3) * 0.0016 * amp;
        player.angle += sx - scopeSwayX;
        player.pitch += sy - scopeSwayY;
        scopeSwayX = sx;
        scopeSwayY = sy;
    }

    // player.lean: -1 = full lean LEFT (Q), +1 = full lean RIGHT (E).
    double leanTarget = (input.leanRight ? 1 : 0) - (input.leanLeft ? 1 : 0);
    if (player.sprinting) {
        leanTarget = 0;   // a sprint straightens you up
    }
    player.lean += (leanTarget - player.lean) * ease60(dt, 12);

    double crouchTarget = player.crouched ? 1 : 0;
    player.crouchAmount += (crouchTarget - player.crouchAmount) * ease60(dt, 12);

    // ---- movement ----
    const Vec2 wish = movementDirection(input, player.angle);
    double moveX = wish.x, moveY = wish.y;
    double len = std::hypot(moveX, moveY);
    if (len > 0) {
        moveX /= len;
        moveY /= len;
    }

    double targetSpeed = player.crouched ? bal::CROUCH_SPEED : player.sprinting ? bal::SPRINT_SPEED : player.speed;
    if (player.healT > 0) {
        targetSpeed *= bal::MEDKIT_MOVE;
    }
    if (player.loadT > 0) {
        targetSpeed *= bal::MEDKIT_MOVE;
    }
    targetSpeed *= pack::speedFactor(carryKg(), player.sprinting);   // heavy load slows you
    if (len > 0) {   // strafing and backpedalling are slower than going forward
        const double fx = std::cos(player.angle), fy = std::sin(player.angle);
        targetSpeed *= bal::moveDirectionMul(moveX * fx + moveY * fy, std::fabs(moveX * fy - moveY * fx));
    }
    if (stairT > 0 && !stairLatch) {
        // Taking the steps: slower up than down. Every flight climbs toward its far (higher-coordinate) end.
        double mul = bal::STAIR_UP_SPEED;
        for (const Stair& st : stairs) {
            if (st.rect.contains(player.x, player.y)) {
                const double along = st.rect.width > st.rect.height ? moveX : moveY;
                mul = along < -0.2 ? bal::STAIR_DOWN_SPEED : bal::STAIR_UP_SPEED;
                break;
            }
        }
        targetSpeed *= mul;
    }
    targetSpeed *= 1.0 - LEAN_MOVE_PENALTY * std::min(1.0, std::fabs(player.lean));   // leaned out, you edge along
    landSlowT_ = std::max(0.0, landSlowT_ - dt);
    jumpCooldownT_ = std::max(0.0, jumpCooldownT_ - dt);
    if (landSlowT_ > 0 && landSlowLen_ > 0) {   // just landed: slow, easing back to full pace
        targetSpeed *= 1.0 - (1.0 - bal::LAND_SLOW_MUL) * (landSlowT_ / landSlowLen_);
    }
    // Aiming slows movement a touch.
    targetSpeed *= (1.0 - ads01 * 0.35) * wdef().moveSpeed;

    // Both axes use targetSpeed. (The Java build used the walk speed for Y,
    // so sprint / crouch / ADS speed only applied along the X axis.)
    // In the air the take-off velocity carries: the keys steer it at a small fixed rate (#144).
    const bool airborne = player.jumpV != 0 || player.jumpH > supportAt(player.x, player.y, 22) + 1e-6;
    if (airborne) {
        const double dx = moveX * targetSpeed - velX, dy = moveY * targetSpeed - velY, gap = std::hypot(dx, dy);
        const double step = std::min(gap, bal::AIR_ACCEL * dt);
        if (gap > 0) {
            velX += dx / gap * step;
            velY += dy / gap * step;
        }
    } else {
        double accel = ease60(dt, 14);
        velX += (moveX * targetSpeed - velX) * accel;
        velY += (moveY * targetSpeed - velY) * accel;
    }

    const double oldX = player.x;
    const double oldY = player.y;
    if (mantleT >= 0) {
        velX = velY = 0;   // (climbing: the mantle moves you, not the keys)
    }
    double nextX = player.x + velX * dt;
    double nextY = player.y + velY * dt;
    // In the air you clear anything waist-high or lower: low walls, crates, sandbags.
    // Props no taller than the feet are walked over (and stood on).
    // A step no higher than STEP_UP above your feet is walked up onto (a slope of low rings).
    // In pieces of at most 8 units: at a low frame rate a sprint step would cross two of a small hill's 11-unit
    // rings at once (a rise of two steps, more than STEP_UP) and stop dead, a stutter going up hills.
    const int pieces = std::max(1, static_cast<int>(std::ceil(std::hypot(nextX - player.x, nextY - player.y) / 8.0)));
    const double stepX = (nextX - player.x) / pieces, stepY = (nextY - player.y) / pieces;
    for (int piece = 0; piece < pieces; piece++) {
        const float over = footClear();
        const double tx = player.x + (velX != 0 ? stepX : 0), ty = player.y + (velY != 0 ? stepY : 0);
        // Walking nearly straight at a door jamb (or a wall's end) with the way clear a hand's width to one side:
        // slip sideways round it instead of stopping dead, so a narrow doorway does not snag you (#184).
        auto slipPastJamb = [&]() {
            const double ax = std::fabs(stepX), ay = std::fabs(stepY);
            if (airborne || std::max(ax, ay) < 1e-9 || std::min(ax, ay) > 0.35 * std::max(ax, ay)) return false;
            const bool alongX = ax > ay;   // the way you are going
            const double len = std::max(ax, ay);
            for (int o = 2; o <= bal::DOOR_JAMB_SLIP; o += 2) {
                for (int side : {-1, 1}) {
                    const double ox = alongX ? 0 : side * o, oy = alongX ? side * o : 0;
                    if (!isFree(tx + ox, ty + oy, 22, over)) continue;
                    const double sx = alongX ? 0 : side * std::min<double>(o, len), sy = alongX ? side * std::min<double>(o, len) : 0;
                    if (!isFree(player.x + sx, player.y + sy, 22, over)) continue;
                    player.x += sx;
                    player.y += sy;
                    return true;
                }
            }
            return false;
        };
        if (isFree(tx, ty, 22, over)) {
            player.x = tx;
            player.y = ty;
        } else if (!slipPastJamb()) {
            // (In the air a bump keeps the take-off speed: rising past a sill or a crate's edge carries on over it.)
            if (isFree(tx, player.y, 22, over)) {
                player.x = tx;
            } else if (!airborne) {
                velX = 0;
            }
            if (isFree(player.x, ty, 22, over)) {
                player.y = ty;
            } else if (!airborne) {
                velY = 0;
            }
        }
    }
    // Out of an upper floor's broken window: jumping into the opening (feet up at the sill) carries you out, and
    // you drop a storey to the street (the ground floor takes over; the fall hurts on landing).
    if (mantleT < 0 && levelKind == 1 && curLevel > 0 && player.jumpH >= windows::kLow - 0.08) {
        const double mx = nextX - oldX, my = nextY - oldY, ml = std::hypot(mx, my);
        if (ml > 0.5 && std::hypot(player.x - oldX, player.y - oldY) < ml * 0.5) {
            const double ca = mx / ml, sa = my / ml;
            const RayHit h = raycast(player.x, player.y, std::atan2(sa, ca), 45, player.jumpH + 0.05);
            if (h.idx >= 0 && isWindowWall(h.idx)) {
                const int key = paneKey(h.idx, h.hx, h.hy);
                const double exitT = rayBoxExit(player.x, player.y, ca, sa, walls[static_cast<size_t>(h.idx)]);
                const double ox = player.x + ca * (exitT + 26), oy = player.y + sa * (exitT + 26);
                if (key >= 0 && paneBroken(key) && !levelFootprint.contains(static_cast<int>(ox), static_cast<int>(oy))
                    && floorFree(0, ox, oy, 22)) {   // (somewhere to land: not on top of a wall or a car down there)
                    const double feet = player.jumpH;
                    switchLevel(0, {ox, oy}, true);
                    player.jumpH = 1.0 + feet;   // a storey over the street, falling
                    player.jumpV = 0;
                    player.fallHurts = true;
                    shootMsg("OUT OF THE WINDOW");   // (the jump below takes it from here: you fall)
                }
            }
        }
    }
    // The jump itself: a fall ends on the ground or on top of the prop underfoot, and walking off an edge drops you.
    // (Not while mantling: the climb carries you, below.)
    if (mantleT < 0) {
        const double support = supportAt(player.x, player.y, 22);
        eyeStepOffset_ *= std::exp(-14.0 * dt);
        if (player.jumpV == 0 && player.jumpH > support && player.jumpH <= support + bal::STEP_UP + 1e-6) {
            eyeStepOffset_ = std::min(bal::STEP_UP, eyeStepOffset_ + player.jumpH - support);
            player.jumpH = support;   // walking down a low step: no fall, no landing
        } else if (player.jumpV > 0 || player.jumpH > support + 1e-6) {
            // Exact under constant gravity, so the arc (and the height you reach) is the same at any frame rate.
            const double vBefore = player.jumpV, hBefore = player.jumpH;
            player.jumpH += player.jumpV * dt - 0.5 * bal::JUMP_GRAVITY * dt * dt;
            player.jumpV -= bal::JUMP_GRAVITY * dt;
            if (player.jumpV <= 0 && player.jumpH <= support) {
                // The speed at the moment the feet met the support, not at the end of the step that went past it.
                const double impact = std::sqrt(std::max(0.0, vBefore * vBefore
                                                                  + 2 * bal::JUMP_GRAVITY * std::max(0.0, hBefore - support)));
                player.jumpH = support;
                player.jumpV = 0;
                // A storey's drop out of a window hurts (about a third of your health); jumping off a ledge, a hill or
                // a crate does not.
                const bool wasHurt = player.fallHurts;
                if (player.fallHurts) {
                    player.fallHurts = false;
                    const bool wasAlive = player.health > 0;
                    const double fallDmg = bal::FALL_DAMAGE + std::max(0.0, impact - bal::FALL_HURT_SPEED) * 10;
                    player.health = std::max(0.0, player.health - fallDmg);
                    playerHurt(fallDmg, 0, false);
                    addTrauma(0.6);
                    if (wasAlive && player.health <= 0) {
                        deathCause = "FELL";
                    }
                }
                playerNoise(48 + std::min(22.0, impact * 10), sound::Category::Footstep, "LANDING");
                recoil = std::min(14.0, recoil + 3);
                // The body takes it: the eye dips, the view nods down (the hit-flinch comfort setting scales that),
                // and your own feet land, heavier and lower for a harder landing.
                landDip_.kick(landdip::Dip::depth(impact, bal::LAND_DIP_PER_SPEED, bal::LAND_DIP_MAX));
                addTrauma(camfeel::landingTrauma(impact));
                camFeel_.land(impact, player.alternateStep);
                const double nod = flinch::Punch::magnitude(impact, settings_.hitFlinch, bal::LAND_PITCH_PER_SPEED, bal::LAND_PITCH_MAX);
                if (nod > 0) {
                    player.pitch += flinch_.hit(-nod, 0, 0, bal::FLINCH_MAX_OFFSET).pitch;
                }
                landSlowLen_ = std::min(bal::LAND_SLOW_MAX, bal::LAND_SLOW_TIME + bal::LAND_SLOW_PER_SPEED * impact);
                landSlowT_ = landSlowLen_;
                jumpCooldownT_ = bal::JUMP_COOLDOWN;
                landStepVol_ = std::min(3.0, (bal::LAND_STEP_VOL + bal::LAND_STEP_VOL_PER_SPEED * impact) * (wasHurt ? 1.5 : 1.0));
                playerStepSound(landStepVol_, bal::LAND_STEP_PITCH);
                if (!isFree(player.x, player.y, 22, footClear())) {
                    // Came down inside something too tall to stand on: step back out of it.
                    player.x = oldX;
                    player.y = oldY;
                }
            }
        } else if (player.jumpH < support && support > 0) {
            if (support - player.jumpH <= bal::STEP_UP + 1e-6) {
                eyeStepOffset_ = std::max(-bal::STEP_UP, eyeStepOffset_ + player.jumpH - support);
            }
            player.jumpH = support;   // a prop moved under standing feet
        }
    } else {
        // Mantling (#147): up first, then over and onto the top, in the climb's time.
        mantleT += dt;
        const double f = std::min(1.0, mantleT / mantleDur);
        const double up = std::min(1.0, f * 1.6), over = std::max(0.0, (f - 0.3) / 0.7);
        const double su = up * up * (3 - 2 * up), so = over * over * (3 - 2 * over);
        player.jumpH = mantleFrom.z + (mantleTo.z - mantleFrom.z) * su;
        player.x = mantleFrom.x + (mantleTo.x - mantleFrom.x) * so;
        player.y = mantleFrom.y + (mantleTo.y - mantleFrom.y) * so;
        player.jumpV = 0;
        velX = velY = 0;
        if (f >= 1.0) {
            mantleT = -1;
            player.jumpH = mantleTo.z;
            if (mantleWindow) {
                switchLevel(0, {player.x, player.y}, true);
                player.jumpH = 1.0 + windows::kLow;
                player.fallHurts = true;
                mantleWindow = false;
            } else {
                landDip_.kick(bal::LAND_DIP_MAX * 0.4);
                playerStepSound(0.7, bal::LAND_STEP_PITCH);
            }
        }
    }

    updatePlayerMovement(std::hypot(player.x - oldX, player.y - oldY), dt);
    updateStairs(dt);
    updateReload(dt);
    updateMelee(dt);
    updateHeal(dt);
    updateLoad(dt);
    updateFlashEffects(dt);
    updateEnvironment(dt);
    updateDoorInteraction(dt);
    updateMirror(dt);
    updateArrest(dt);
    updateGrenades(dt);
    updateSmoke(dt);
    updateTransits(dt);
    updateWindowCallers(dt);
    updateWellFire(dt);
    simulateOtherFloors(dt);
    updateEnemies(dt);
    updateAlert(dt);
    updateExtraction(dt);
    updateCameras(dt);
    updateHeli(dt);
    updateCars(dt);
    updateStages(dt);
    updateObjectives(dt);
    updateHints(dt);
    updateProjectiles(dt);
    if (navDirty) {
        navDirty = false;
        buildNav();   // a destroyed prop opened (or cleared) a route
    }
    updateEffects(dt);
    updateViewmodel(dt);
    // The orbit camera: held where you leave it with empty hands, drifting back behind you when armed.
    if (!thirdPerson) {
        orbitYaw = orbitPitch = 0;
    } else if (!orbitHeld && !player.holstered) {
        const double k = std::min(1.0, dt * 0.9);
        orbitYaw -= orbitYaw * k;
        orbitPitch -= orbitPitch * k;
        if (std::fabs(orbitYaw) < 0.002) orbitYaw = 0;
        if (std::fabs(orbitPitch) < 0.002) orbitPitch = 0;
    }
    if (lastSubStep_) {
        orbitHeld = false;   // held for the whole frame the drag happened in
    }

    // ---- trigger ----
    if (input.fireHeld || input.spaceHeld) {
        // Every round that falls due inside this step fires in it (a few at most), so the cadence is the gun's table
        // rate at any frame rate.
        // (No gun's delay is shorter than a step, so this is one round at most in practice; the cap is a safeguard.)
        auto fireDue = [&] {
            inStepFire_ = true;
            for (int k = 0; k < bal::MAX_SHOTS_PER_STEP && timeNow >= nextShotDue(); k++) {
                const double was = lastShotAt;
                shootOne();
                if (lastShotAt == was) {
                    break;   // it did not fire (empty, reloading, burst done ...)
                }
            }
            inStepFire_ = false;
        };
        if (fm() == loadout::AUTO) {
            // AUTO: spray while held.
            triggerEdge = true;
            fireDue();
        } else if (fm() == loadout::BURST) {
            // BURST: keep firing until burstLeft hits 0, paced by fireDelay,
            // then stop even if the button is still held.
            fireDue();
        } else {
            // SEMI: one shot per fresh edge only.
            triggerEdge = false;
        }
    } else {
        triggerEdge = false;
        dryClicked = false;   // the trigger is let go: the next pull on an empty gun clicks again
        if (fm() == loadout::BURST) {
            player.burstLeft = 0;
        }
    }

    // ---- gun inspection (H): runs its course, and anything that needs the gun ends it ----
    if (inspectT >= 0) {
        inspectT += dt;
        if (inspectT >= bal::INSPECT_TIME || inspectSlot != player.weapon || input.fireHeld || input.aimHeld || input.sprint
            || player.reloading || player.holstered || utilEquipped || medEquipped || meleeEquipped || player.health <= 0
            || player.meleeT > 0 || throwT > 0 || timeNow - firedT < 0.25) {
            inspectT = -1;
            ammoCheckT = -1;
        }
    }
    // ---- ammo check (T): the same things end it ----
    if (ammoCheckT >= 0) {
        ammoCheckT += dt;
        if (ammoCheckT >= bal::AMMO_CHECK_TIME || ammoCheckSlot != player.weapon || input.fireHeld || input.spaceHeld
            || timeNow - firedT < 0.25 || input.aimHeld || input.sprint || player.reloading || player.loadT > 0 || inspectT >= 0 || player.holstered || utilEquipped || medEquipped || meleeEquipped
            || player.health <= 0 || player.meleeT > 0 || throwT > 0) {
            ammoCheckT = -1;
        }
    }
    // ---- ADS ----
    if (player.sprinting || player.holstered || utilEquipped || medEquipped || meleeEquipped || player.health <= 0) {
        aimLatched = false;
    }
    double adsTarget = (input.aimHeld || aimLatched) && !player.reloading && player.health > 0 && !player.holstered
            && !utilEquipped && !medEquipped && !meleeEquipped   // (aim with a grenade in hand is the underhand toss, #166)
            && sprintRecoverT <= 0 && swapT <= 0   // (out of a sprint, or just drawn, the gun has to come up first)
            && gunTuck < 0.6 ? 1 : 0;              // (tucked against a wall: no sights, #221)
    if (boltCycling() && boltT > 0) {
        adsTarget = 0;   // the eye comes off the scope to work the bolt, and goes back once it is home
    }
    // The sights come up in the gun's own time, eased in and out (smoothstep of a linear clock) rather than an
    // exponential that pops most of the way at once (#125). The clock is read back from ads01, so anything that sets
    // ads01 directly is followed from where it left it.
    {
        const double y = std::clamp(ads01, 0.0, 1.0);
        double lin = 0.5 - std::sin(std::asin(1.0 - 2.0 * y) / 3.0);   // the inverse of smoothstep
        const double step = dt * std::max(0.05, wdef().adsSpeed) / loadout::adsTime(player.slotWeapon[player.weapon]);
        lin = adsTarget > lin ? std::min(adsTarget, lin + step) : std::max(adsTarget, lin - step);
        ads01 = lin * lin * (3.0 - 2.0 * lin);
        if (std::fabs(adsTarget - ads01) < 1e-6) {
            ads01 = adsTarget;
        }
    }

    if (hudMsgT > 0) {
        hudMsgT -= dt;
        if (hudMsgT <= 0) {
            hudMsg.clear();
        }
    }

    // ---- doors + minimap pings ----
    bool doorsMoved = false;
    for (Door& door : doors) {
        if (door.opening && door.open01 < 1) {
            door.open01 = std::min(1.0, door.open01 + dt * (door.kicked ? 5.0 : 3.2));
            doorsMoved = true;
            if (door.open01 >= 1 && door.kicked) {
                door.kicked = false;
                playAt(sfx.doorSlam, door.centerX(), door.centerY(), 0.8, 2000);
            }
        }
    }
    if (doorsMoved) {
        rebuildDoorCache();
    }

    for (Ping& ping : pings) {
        ping.age += dt;
    }
    pings.erase(std::remove_if(pings.begin(), pings.end(),
                               [](const Ping& p) { return p.age > PING_LIFE; }),
                pings.end());

    crossFlashT = std::max(0.0, crossFlashT - dt);
    updateNoiseMeter(dt);
}


// One noise event per footstep, by stance. (The arguments are the distance moved this frame and the frame
// time.) The step cycle is a phase of the current stride, so a stance change keeps the rhythm; halting plays
// a quiet scuff (no AI noise) and restarts the cycle near its end so the next walk steps promptly.
void Game::updatePlayerMovement(double moved, double dt) {
    if (player.jumpV != 0 || player.jumpH > supportAt(player.x, player.y, 22) + 1e-6) {
        return;   // feet off the ground: no footsteps (the landing makes its own sound); the step cycle waits
    }
    double stride = player.crouched ? bal::STRIDE_CROUCH : player.sprinting ? bal::STRIDE_SPRINT : bal::STRIDE_WALK;
    if (stairTread > 0) {
        stride = stairTread;   // a foot on every tread
    }
    const bool slow = dt > 0 && moved / dt < bal::STEP_MOVING_SPEED;
    if (slow) {
        player.stepStopT += dt;
    } else {
        player.stepStopT = 0;
        player.stepStopped = false;
    }
    player.stepSince += moved;
    player.stepAccum += moved / stride;
    if (slow && !player.stepStopped && player.stepStopT >= bal::STEP_STOP_TIME) {
        // Halted: a soft scuff if a half stride was walked since the last step, then restart the cycle near its end.
        player.stepStopped = true;
        if (player.stepSince >= stride * bal::STEP_STOP_MIN_STRIDES) {
            playerStepSound(bal::STEP_SCUFF_VOLUME);
        }
        player.stepSince = 0;
        player.stepAccum = bal::STEP_STOP_PHASE;
        return;
    }
    if (player.stepAccum < 1) {
        return;
    }
    const int steps = static_cast<int>(std::floor(player.stepAccum));
    if (steps % 2) player.alternateStep = !player.alternateStep;
    player.stepAccum -= steps;
    player.stepSince = 0;
    camFeel_.onFootstep(player.crouched, player.sprinting, stairTread > 0);
    if (bladeSneak()) {
        playerStepSound();   // you hear your own soft steps; nobody else does
        return;
    }
    if (player.crouched) {
        playerNoise(bal::NOISE_CROUCH_STEP, sound::Category::Footstep, "CROUCH WALK");
    } else if (player.sprinting) {
        playerNoise(bal::NOISE_SPRINT_STEP, sound::Category::Footstep, "SPRINTING");
    } else {
        playerNoise(bal::NOISE_WALK_STEP, sound::Category::Footstep, "WALKING");
    }
    playerStepSound();
}

// ============================================================
// GRENADES
// ============================================================

namespace {

// Building fabric: a full-height piece of it is a wall all the way up (a throw never sails over a building).
bool structuralMat(WallMat m) {
    return m == WallMat::Concrete || m == WallMat::Brick || m == WallMat::Plaster || m == WallMat::Container;
}

constexpr double kAllTheWayUp = 1e9;

} // namespace

bool Game::grenadeSolid(size_t i) const {
    if (wallHeight[i] <= 0 || (wallTint[i] & kTintStep)) {
        return false;   // gone, or a stair tread
    }
    if (wallTint[i] & kTintVoid) {
        // The air round an upper floor: a throw out of a window falls through it. (Void inside the building, the
        // rail round a stair opening, still turns a throw back.)
        const IRect& v = walls[i];
        return !(levelKind == 1 && !levelFootprint.contains(v.x + v.width / 2, v.y + v.height / 2));
    }
    if (structuralMat(wallMat[i])) {
        return true;
    }
    const WallMat m = wallMat[i];
    if (m == WallMat::Lamp || m == WallMat::Cardboard || m == WallMat::Cooler || m == WallMat::Barrel) {
        return false;   // small props and decor: a throw goes past them
    }
    const IRect& r = walls[i];
    if (m == WallMat::Desk && (wallTint[i] & kTintCabinet)) {
        return true;   // a filing cabinet is small but solid steel: a throw bounces off it
    }
    return std::max(r.width, r.height) >= bal::GRENADE_SMALL_PROP;
}

int Game::grenadeParts(size_t i, GrenadePart out[3]) const {
    const IRect& r = walls[i];
    const double x0 = r.x, y0 = r.y, x1 = r.x + r.width, y1 = r.y + r.height;
    const double top = wallHeight[i];
    const bool alongX = r.width >= r.height;
    // Inset a box by fa of its length and fw of its width (fractions of the long and short side).
    auto inset = [&](double fa, double fw, double z0, double z1) {
        const double a = (alongX ? r.width : r.height) * fa, w = (alongX ? r.height : r.width) * fw;
        return alongX ? GrenadePart{x0 + a, y0 + w, x1 - a, y1 - w, z0, z1} : GrenadePart{x0 + w, y0 + a, x1 - w, y1 - a, z0, z1};
    };
    switch (wallMat[i]) {
        case WallMat::Rock: {
            const uint8_t tn = wallTint[i] & 7;
            if (tn >= 6 || top < 0.7f) {   // a ledge, a bank or a low rock: a slab and a slightly narrower cap
                out[0] = {x0, y0, x1, y1, 0, top * 0.8};
                const double in = std::min(r.width, r.height) * 0.08;
                out[1] = {x0 + in, y0 + in, x1 - in, y1 - in, top * 0.8, top};
                return 2;
            }
            for (int k = 0; k < 3; k++) {  // a crag: three tiers, each stepped in (see GameWorld3D, WallMat::Rock)
                const double fx = r.width * 0.13 * k, fy = r.height * 0.13 * k;
                out[k] = {x0 + fx, y0 + fy, x1 - fx, y1 - fy, top * k / 3.0, top * (k + 1) / 3.0};
            }
            return 3;
        }
        case WallMat::Car:                 // the body to the waist, the cabin above it set back from both ends
            out[0] = {x0, y0, x1, y1, 0, top * 0.52};
            out[1] = inset(0.18, 0.07, top * 0.52, top);
            if (alongX) {
                out[1].x1 = x1 - r.width * 0.22;
            } else {
                out[1].y1 = y1 - r.height * 0.22;
            }
            return 2;
        case WallMat::Desk: {              // the top: a throw rolls under it, between the legs
            // (A filing cabinet and a counter are solid all the way down: a throw, and a bullet hole, meet their
            // sides. A bed is solid from its frame up: see GameWallMesh appendBed.)
            const Furniture f = furnitureOf(wallTint[i]);
            const double z0 = (wallTint[i] & kTintCabinet) || f == Furniture::Counter ? 0.0
                    : f == Furniture::Bed ? top * 0.45
                    : std::max(0.0, top - 5.0 / cfg::WALL_WORLD_HEIGHT);
            out[0] = {x0, y0, x1, y1, z0, top};
            return 1;
        }
        case WallMat::Tree: {              // the trunk (it tapers into the crown, which a throw goes through)
            const double cx = (x0 + x1) * 0.5, cy = (y0 + y1) * 0.5, hr = r.width * 0.5 * 0.8;
            out[0] = {cx - hr, cy - hr, cx + hr, cy + hr, 0, top * 0.55};
            return 1;
        }
        default:
            out[0] = {x0, y0, x1, y1, 0, top};
            return 1;
    }
}

bool Game::grenadeBlocked(double x, double y, double h) const {
    if (x <= 0 || x >= mapW || y <= 0 || y >= mapH) {
        return true;
    }
    const int rx0 = static_cast<int>(x - 5), ry0 = static_cast<int>(y - 5);
    const int rx1 = rx0 + 10, ry1 = ry0 + 10;
    for (int cy = cellY(ry0); cy <= cellY(ry1); cy++) {
        for (int cx = cellX(rx0); cx <= cellX(rx1); cx++) {
            const size_t k = raymath::gridIndex(cx, cy, gridW);
            for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
                const int i = gridItems[j];
                if (!(rx0 < wallX1[i] && rx1 > wallX0[i] && ry0 < wallY1[i] && ry1 > wallY0[i])) {
                    continue;
                }
                if (!grenadeSolid(static_cast<size_t>(i))) {
                    continue;
                }
                const bool fullWall = (wallTint[i] & kTintVoid) || (structuralMat(wallMat[i]) && wallHeight[i] >= 0.99f);
                if (fullWall) {
                    if (h < kAllTheWayUp) {
                        return true;
                    }
                    continue;
                }
                // Against the prop's shape as drawn, not its bounding box: no bouncing off the air over a car's bonnet,
                // beside a crag's upper tiers or under a desk.
                GrenadePart parts[3];
                const int n = grenadeParts(static_cast<size_t>(i), parts);
                // A hill's rings, an earth bank or a ledge (rock tint 6, 7), or a kerb-high step: within a hand of the
                // top a throw rides up over the edge, as grenadeFloor lands it on anything up to 0.06 above. Not a
                // desk's thin top, a car's waist or a low wall: those still turn it back.
                const bool bank = wallMat[i] == WallMat::Rock && (wallTint[i] & 7) >= 6;
                for (int p = 0; p < n; p++) {
                    const GrenadePart& g = parts[p];
                    const double ride = bank ? 0.05 : g.z1 <= 0.15 ? std::min(0.05, (g.z1 - g.z0) * 0.5) : 0.0;
                    if (rx0 < g.x1 && rx1 > g.x0 && ry0 < g.y1 && ry1 > g.y0 && h >= g.z0 && h < g.z1 - ride) {
                        return true;   // the side of it
                    }
                }
            }
        }
    }
    const IRect box{rx0, ry0, 10, 10};
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && door.r.intersects(box)) {
            return true;
        }
    }
    return false;
}

double Game::grenadeFloor(double x, double y, double h) const {
    if (x <= 0 || x >= mapW || y <= 0 || y >= mapH) {
        return 0;
    }
    if (levelKind == 1 && !levelFootprint.contains(static_cast<int>(x), static_cast<int>(y))) {
        return -1.0;   // out of an upper floor's window: the street is a storey down
    }
    double top = 0;
    const int px = static_cast<int>(x), py = static_cast<int>(y);
    const size_t k = raymath::gridIndex(cellX(px), cellY(py), gridW);
    for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
        const int i = gridItems[j];
        if (!(px >= wallX0[i] && px < wallX1[i] && py >= wallY0[i] && py < wallY1[i])) {
            continue;
        }
        if (!grenadeSolid(static_cast<size_t>(i)) || (wallTint[i] & kTintVoid)) {
            continue;
        }
        GrenadePart parts[3];
        const int n = grenadeParts(static_cast<size_t>(i), parts);
        for (int p = 0; p < n; p++) {
            const GrenadePart& g = parts[p];
            if (x >= g.x0 && x < g.x1 && y >= g.y0 && y < g.y1 && g.z1 <= h + 0.06) {
                top = std::max(top, g.z1);   // it came down on top of this part (a tier, a bonnet, a desk)
            }
        }
    }
    return top;
}

// Arc: height rises then falls; on a floor (the ground or a large prop's top) it bounces low and rolls with friction;
// it bounces off walls, doors, large props and (indoors) the ceiling. Shared by the live grenades and the preview.
Game::GrenadeStep Game::stepGrenadeBody(Grenade& gr) const {
    GrenadeStep out;
    const double dt = bal::GRENADE_STEP;
    const double ground = grenadeFloor(gr.x, gr.y, gr.h) + 0.04;
    gr.vh -= bal::GRENADE_GRAVITY * dt;
    gr.h += gr.vh * dt;
    if (gr.h <= ground) {
        gr.h = ground;
        if (gr.vh < -0.4) {
            out.hard = true;
        }
        if (gr.vh < -0.3) {
            out.bounced = true;
        }
        gr.vh = std::fabs(gr.vh) * 0.35;
        gr.vx *= 0.6;
        gr.vy *= 0.6;
    }
    if (gr.vh > 0 && gr.h > bal::GRENADE_CEILING && !zoneGrid.empty() && !outdoor(zoneAt(gr.x, gr.y))) {
        gr.h = bal::GRENADE_CEILING;
        gr.vh = -gr.vh * 0.4;
        out.bounced = true;
    }
    worldsprites::spinStep(gr, ground, dt);
    double nx = gr.x + gr.vx * dt;
    double ny = gr.y + gr.vy * dt;
    if (grenadeBlocked(nx, ny, gr.h)) {
        int glass = -1;
        if (grenadeThroughGlass(gr, dt, &glass)) {
            out.glass = glass;
            return out;
        }
    }
    const bool hitX = grenadeBlocked(nx, gr.y, gr.h);
    const bool hitY = grenadeBlocked(gr.x, ny, gr.h);
    bool hit = hitX || hitY;
    if (hitX) {
        gr.vx = -gr.vx * 0.45;
        nx = gr.x;
    }
    if (hitY) {
        gr.vy = -gr.vy * 0.45;
        ny = gr.y;
    }
    if (!hit && grenadeBlocked(nx, ny, gr.h)) {   // straight into a corner
        gr.vx = -gr.vx * 0.45;
        gr.vy = -gr.vy * 0.45;
        nx = gr.x;
        ny = gr.y;
        hit = true;
    }
    if (hit && std::hypot(gr.vx, gr.vy) > 30) {
        out.bounced = true;
    }
    gr.x = nx;
    gr.y = ny;
    double friction = gr.h <= ground + 0.01 ? std::max(0.0, 1 - dt * 2.5) : 1.0;
    gr.vx *= friction;
    gr.vy *= friction;
    return out;
}

void Game::simulateThrow(Grenade g, std::vector<TrajPt>& path, std::vector<TrajPt>& bounces, TrajPt& end) const {
    path.clear();
    bounces.clear();
    const double maxT = std::min(g.fuse, bal::GRENADE_PREVIEW_MAX_T);
    const int steps = static_cast<int>(maxT / bal::GRENADE_STEP);
    path.push_back({g.x, g.y, g.h});
    double len = 0;
    for (int i = 1; i <= steps; i++) {
        const double ox = g.x, oy = g.y;
        const GrenadeStep st = stepGrenadeBody(g);
        len += std::hypot(g.x - ox, g.y - oy);
        if (st.bounced) {
            bounces.push_back({g.x, g.y, g.h});
        }
        const bool resting = std::hypot(g.vx, g.vy) < 3 && std::fabs(g.vh) < 0.2 && g.h <= grenadeFloor(g.x, g.y, g.h) + 0.05;
        if (i % 2 == 0 || st.bounced || resting || i == steps) {
            path.push_back({g.x, g.y, g.h});
        }
        if (resting || len > bal::GRENADE_PREVIEW_MAX_LEN) {
            break;   // it has come to rest (or the line is long enough): that is where it goes off
        }
    }
    end = {g.x, g.y, g.h};
}

void Game::updateGrenades(double dt) {
    for (Grenade& gr : grenades) {
        if (gr.clunkT > 0) {
            gr.clunkT -= dt;
        }
        if (gr.kind == loadout::UTIL_DECOY) {
            if (gr.fuse > 0) {
                gr.fuse -= dt;
                if (gr.fuse <= 0) {
                    gr.active = bal::DECOY_DURATION;
                    gr.beepT = 0;
                }
            } else {
                gr.active -= dt;
                gr.beepT -= dt;
                if (gr.beepT <= 0) {
                    decoyBeep(gr);
                    gr.beepT = bal::DECOY_BEEP_INTERVAL;
                }
            }
        } else {
            gr.fuse -= dt;
        }
        if (gr.kind == loadout::UTIL_BREACH) {
            continue;   // stuck on its door: no flight, no bounce
        }
        bool hard = false;
        int glass = -1;
        gr.stepAcc += dt;
        while (gr.stepAcc >= bal::GRENADE_STEP && gr.toLevel < 0) {   // fixed steps: the same flight the preview drew
            gr.stepAcc -= bal::GRENADE_STEP;
            // From the street up into a building's upper storey: through a window it goes on in that floor.
            if (levelKind == 0 && gr.h > 1.0) {
                const double nx = gr.x + gr.vx * bal::GRENADE_STEP, ny = gr.y + gr.vy * bal::GRENADE_STEP;
                for (size_t li = 1; li < levels.size() && gr.toLevel < 0; li++) {
                    // (its box meets the facade 5 units before its middle does: grown by that much)
                    const IRect& f0 = levels[li].footprint;
                    const IRect f{f0.x - 6, f0.y - 6, f0.width + 12, f0.height + 12};
                    if (levels[li].kind != 1 || f.contains(static_cast<int>(gr.x), static_cast<int>(gr.y))
                        || !f.contains(static_cast<int>(nx), static_cast<int>(ny))) {
                        continue;
                    }
                    const double sp = std::max(1e-6, std::hypot(gr.vx, gr.vy));
                    const int key = viewPaneAt(floorView(static_cast<int>(li)), nx + gr.vx / sp * 12, ny + gr.vy / sp * 12, gr.h - 1.0);
                    if (key >= 0) {
                        breakPaneOn(static_cast<int>(li), key, nx, ny, gr.h);
                        // Through: set down just inside the glass (past the wall's thickness).
                        const double in = 40;
                        gr.x = nx + gr.vx / sp * in;
                        gr.y = ny + gr.vy / sp * in;
                        gr.toLevel = static_cast<int>(li);
                    }
                }
                if (gr.toLevel >= 0) {
                    break;
                }
            }
            const GrenadeStep st = stepGrenadeBody(gr);
            hard = hard || st.hard;
            if (st.glass >= 0) {
                glass = st.glass;
            }
        }
        if (glass >= 0) {
            breakPane(glass, gr.x, gr.y);
        }
        if (hard) {
            emitSound(gr.x, gr.y, bal::NOISE_GRENADE_BOUNCE, sound::Category::Impact, -1, 0.3);
            meterNoise(bal::NOISE_GRENADE_BOUNCE, "GRENADE BOUNCE");
            if (gr.door < 0 && gr.clunkT <= 0) {   // breach charges never bounce; rolling must not machine-gun
                const ImpactMat mat = impactMatAt(-1, gr.x, gr.y);
                const double pitch = bal::GRENADE_BOUNCE_PITCH_MIN
                        + fxRand.nextDouble() * (bal::GRENADE_BOUNCE_PITCH_MAX - bal::GRENADE_BOUNCE_PITCH_MIN);
                playAt(pick(sfx.impact[static_cast<int>(mat)]), gr.x, gr.y, bal::GRENADE_BOUNCE_VOLUME,
                       bal::GRENADE_BOUNCE_RANGE, pitch);
                gr.clunkT = bal::GRENADE_BOUNCE_CLUNK_GAP;
            }
        }

        // Enemies who notice it land nearby run for it (#171): seen in their view cone, sensed right beside them, or
        // heard bouncing close by; not while blinded. Each takes his own moment to react.
        if (gr.kind == loadout::UTIL_FRAG && gr.fuse < bal::GRENADE_FUSE - 0.35) {
            for (Enemy& e : enemies) {
                if (e.dead || e.surrendered || e.tactic == Tactic::Flee || e.blindT > 0 || dormant(e)) {
                    continue;
                }
                double d = std::hypot(e.x - gr.x, e.y - gr.y);
                if (d > bal::GRENADE_FLEE_RADIUS) {
                    continue;
                }
                if (e.grenadeFleeAt < 0 || timeNow > e.grenadeFleeAt + 0.5) {   // (nothing noticed, or an old notice)
                    const double fovDeg = e.aw.state == AwareState::Unaware ? bal::FOV_UNAWARE_DEG
                            : e.aw.state == AwareState::Suspicious ? bal::FOV_SUSPICIOUS_DEG : bal::FOV_ALERT_DEG;
                    const double rel = std::fabs(normAng(std::atan2(gr.y - e.y, gr.x - e.x) - e.facing));
                    const bool seen = (rel < toRadians(fovDeg) / 2 || d < bal::NEAR_SENSE) && sightLos(e.x, e.y, gr.x, gr.y);
                    const bool heard = hard && d < bal::GRENADE_HEAR_RADIUS;
                    if (seen || heard) {
                        e.grenadeFleeAt = timeNow + bal::GRENADE_REACT_MIN + rand.nextDouble() * bal::GRENADE_REACT_SPREAD;
                        e.grenadeAt = {gr.x, gr.y};
                    }
                    continue;
                }
                if (timeNow < e.grenadeFleeAt || std::hypot(gr.x - e.grenadeAt.x, gr.y - e.grenadeAt.y) > 120) {
                    continue;   // still taking it in, or this is not the grenade he saw
                }
                e.grenadeFleeAt = -1;
                // Somewhere farther from it: straight away first, then other bearings (out of its sight preferred),
                // and in a corner whatever reachable spot nearby is farthest from it.
                const double away0 = std::atan2(e.y - gr.y, e.x - gr.x);
                Vec2 away{}, bestFar{};
                bool found = false, haveFar = false;
                double farD = d;
                // A run straight there that never closes on the grenade (a route past it is no escape).
                auto clearRun = [&](Vec2 p) {
                    const double dx = p.x - e.x, dy = p.y - e.y, l2 = dx * dx + dy * dy;
                    const double t = l2 > 0 ? std::clamp(((gr.x - e.x) * dx + (gr.y - e.y) * dy) / l2, 0.0, 1.0) : 0.0;
                    return sightLos(e.x, e.y, p.x, p.y)
                            && std::hypot(gr.x - (e.x + t * dx), gr.y - (e.y + t * dy)) >= d * 0.85;
                };
                for (int k = 0; k < 8 && !found; ++k) {
                    const double ang = away0 + (k % 2 ? 1 : -1) * ((k + 1) / 2) * (kPi / 4);
                    Vec2 p;
                    if (!randomReachableNear({e.x + std::cos(ang) * 360, e.y + std::sin(ang) * 360}, 0, 160, p, 10)
                            || !clearRun(p)) {
                        continue;
                    }
                    const double pd = std::hypot(p.x - gr.x, p.y - gr.y);
                    if (pd > d && !sightLos(p.x, p.y, gr.x, gr.y)) {
                        away = p;
                        found = true;
                    } else if (pd > farD) {
                        farD = pd;
                        bestFar = p;
                        haveFar = true;
                    }
                }
                Vec2 nearby;
                for (int k = 0; k < 6 && !found && !haveFar; ++k) {
                    if (randomReachableNear({e.x, e.y}, 40, 300, nearby, 10) && std::hypot(nearby.x - gr.x, nearby.y - gr.y) > farD
                            && clearRun(nearby)) {
                        farD = std::hypot(nearby.x - gr.x, nearby.y - gr.y);
                        bestFar = nearby;
                        haveFar = true;
                    }
                }
                if (!found && haveFar) {
                    away = bestFar;
                    found = true;
                }
                const AwareState before = e.aw.state;
                e.aw.alarm();
                moraleHit(e, bal::MORALE_GRENADE);
                e.hasHeard = true;
                e.heardPos = {gr.x - gr.vx * 0.5, gr.y - gr.vy * 0.5};
                e.heardAge = 0;
                setTactic(e, Tactic::Flee);   // (thinking pauses while he gets clear: GameActors think())
                if (found) {
                    setGoal(e, away, 4);
                } else {
                    clearGoal(e);   // cornered with it between him and the way out: he holds, rather than run past it
                }
                if (!gr.warned) {
                    gr.warned = true;
                    enemyVoice(e, Voice::GetDown, true);
                }
                if (e.aw.state > before) {
                    e.markerT = 0;
                }
            }
        }
    }
    // Through a window to another floor: out of an upper floor into the street below, or in from the street.
    for (size_t i = 0; i < grenades.size();) {
        Grenade& g = grenades[i];
        const bool out = g.kind != loadout::UTIL_BREACH && levelKind == 1 && !levelFootprint.contains(static_cast<int>(g.x), static_cast<int>(g.y))
                && !levels.empty() && curLevel != 0;
        if (!out && g.toLevel < 0) {
            i++;
            continue;
        }
        Grenade moved = g;
        const int to = out ? 0 : g.toLevel;
        moved.h += out ? 1.0 : -1.0;   // (heights are over the floor it flies in)
        moved.toLevel = -1;
        grenades.erase(grenades.begin() + static_cast<std::ptrdiff_t>(i));
        if (to >= 0 && to < static_cast<int>(levels.size()) && to != curLevel) {
            levels[static_cast<size_t>(to)].grenades.push_back(moved);
        }
    }
    for (size_t i = 0; i < grenades.size();) {
        const Grenade& g0 = grenades[i];
        const bool done = g0.kind == loadout::UTIL_DECOY ? (g0.fuse <= 0 && g0.active <= 0) : g0.fuse <= 0;
        if (!done) {
            i++;
            continue;
        }
        Grenade gr = g0;
        grenades.erase(grenades.begin() + static_cast<std::ptrdiff_t>(i));
        if (gr.kind == loadout::UTIL_FRAG && gr.enemy) {
            enemyBlast_ = true;   // (a soldier's: the men it kills are nobody's kill)
            explode(gr.x, gr.y, "KILLED BY AN ENEMY GRENADE");
            enemyBlast_ = false;
        } else if (gr.kind == loadout::UTIL_FRAG) {
            explode(gr.x, gr.y);
        } else if (gr.kind == loadout::UTIL_FLASH) {
            flashbangAt(gr.x, gr.y);
        } else if (gr.kind == loadout::UTIL_SMOKE) {
            popSmoke(gr.x, gr.y);
        } else if (gr.kind == loadout::UTIL_BREACH) {
            breachBlast(gr);
        }
    }
}

// Breach charge: stuck on the closed door in front of you, on your side of it (it must be a door that can be blown:
// not a sealed stage gate). Nothing is spent when there is no such door.
bool Game::placeBreach() {
    const int idx = doorInFront();
    if (idx < 0) {
        shootMsg("FACE A CLOSED DOOR TO PLACE THE CHARGE");
        return false;
    }
    const Door& d = doors[static_cast<size_t>(idx)];
    bool taken = false;
    for (const Grenade& o : grenades) {
        taken = taken || (o.kind == loadout::UTIL_BREACH && o.door == idx);
    }
    if (d.sealed || d.broken || taken) {
        shootMsg(taken ? "A CHARGE IS ALREADY ON THIS DOOR" : "THIS ONE WILL NOT BLOW");
        return false;
    }
    double px = d.centerX(), py = d.centerY();
    if (d.w >= d.h) {
        py += (player.y >= py ? 1 : -1) * (d.h / 2 + 3);   // the door runs along X: stuck on the face you stand at
    } else {
        px += (player.x >= px ? 1 : -1) * (d.w / 2 + 3);
    }
    Grenade gr(px, py, 0, 0, bal::BREACH_FUSE);
    gr.kind = loadout::UTIL_BREACH;
    gr.h = 0.5;
    gr.vh = 0;
    gr.door = idx;
    grenades.push_back(gr);
    return true;
}

// The charge blows: the door goes off its hinges at once, soldiers with a clear line to the doorway are hurt, blinded
// and stunned (worst right behind it), and the bang is the loudest sound the game has.
void Game::breachBlast(const Grenade& gr) {
    double cx = gr.x, cy = gr.y;
    if (gr.door >= 0 && gr.door < static_cast<int>(doors.size())) {
        Door& d = doors[static_cast<size_t>(gr.door)];
        cx = d.centerX();
        cy = d.centerY();
        if (!d.broken && !d.sealed) {
            damageDoor(gr.door, Door::kHitPoints * 4, cx, cy);
            if (d.broken) {
                d.open01 = 1.0;   // gone, not swinging
                d.opening = true;
                d.kicked = false;
                rebuildDoorCache();
            }
        }
    }
    addBlastEffect(cx, cy, 0.8);
    explosionSound(cx, cy);
    emitSound(cx, cy, bal::NOISE_BREACH, sound::Category::Explosion, -1, 1.2);
    meterNoise(bal::NOISE_BREACH, "BREACH CHARGE");
    alertNoise(cx, cy, bal::ALERT_BLAST, bal::BREACH_ALERT_RADIUS);
    for (int i = 0; i < 30; i++) {
        createWallDebris(cx, cy, 0.3 + rand.nextDouble() * 0.6);
    }
    for (Enemy& e : enemies) {
        if (e.dead) {
            continue;
        }
        const double d = std::hypot(e.x - cx, e.y - cy);
        if (d > bal::BREACH_RADIUS || !los(cx, cy, e.x, e.y, 0.0)) {
            continue;
        }
        const double k = 1.0 - d / bal::BREACH_RADIUS;
        e.blindT = std::max(e.blindT, bal::BREACH_BLIND * (0.4 + 0.6 * k));
        e.stun = std::max(e.stun, bal::BREACH_STUN * (0.4 + 0.6 * k));
        damageEnemy(e, bal::BREACH_DAMAGE * k + 5, cx, cy);
    }
    const double pd = std::hypot(player.x - cx, player.y - cy);
    if (!offFloorSim && pd < bal::BREACH_RADIUS && los(cx, cy, player.x, player.y, 0.0) && player.health > 0) {
        const double dmg = bal::BREACH_DAMAGE * (1 - pd / bal::BREACH_RADIUS) + 5;
        player.health = std::max(0.0, player.health - dmg);
        playerHurt(dmg, std::atan2(cy - player.y, cx - player.x), true);
        if (player.health <= 0) {
            deathCause = "CAUGHT IN YOUR OWN BREACH CHARGE";
        }
    }
    concussPlayer(cx, cy, bal::BREACH_RADIUS);
    const double recoilK = std::max(0.0, 1 - pd / 1500);
    recoil = std::min(14.0, recoil + 8 * recoilK);
    recoilPitch = std::min(0.05, recoilPitch + 0.02 * recoilK);
}

// Smoke grenade: a pop and a hiss, and a cloud that swells where it lies. Soldiers hear the pop; what they cannot do
// is see through the cloud (sightLos).
void Game::popSmoke(double x, double y) {
    SmokeCloud c;
    c.x = x;
    c.y = y;
    c.level = curLevel;
    c.seed = static_cast<unsigned>(rand.nextDouble() * 1e9);
    smokes.push_back(c);
    emitSound(x, y, bal::NOISE_SMOKE_POP, sound::Category::Impact, -1, 0.4);
    meterNoise(bal::NOISE_SMOKE_POP, "SMOKE");
    if (audio.valid(sfx.whoosh)) {
        playAt(sfx.whoosh, x, y, 0.9, 1600, 0.55);   // the hiss of the burning filler
    }
}

void Game::updateSmoke(double dt) {
    for (SmokeCloud& c : smokes) {
        c.age += dt;
    }
    smokes.erase(std::remove_if(smokes.begin(), smokes.end(), [](const SmokeCloud& c) { return c.done(); }), smokes.end());
}

// Decoy: a noise on the floor that enemies go and check out.
void Game::decoyBeep(const Grenade& gr) {
    emitSound(gr.x, gr.y, bal::NOISE_DECOY, sound::Category::Decoy, -2, 0.5);
    if (audio.valid(sfx.tinnitus) && !sfx.radioStatic.empty()) {
        playAt(pick(sfx.radioStatic), gr.x, gr.y, 0.8, 1800, 1.0 + fxRand.nextDouble() * 0.5);
    } else {
        audio.playTone(1100 + fxRand.nextDouble() * 300, 80, 0.12);
    }
}

// Flashbang: a 130 dB bang, plus a white-out and ringing for anyone who has
// a line of sight to it, worst for those looking right at it.
void Game::flashbangAt(double x, double y) {
    playAt(sfx.flashbang, x, y, 1.0, 6000, 1.0);
    emitSound(x, y, bal::NOISE_FLASHBANG, sound::Category::Explosion, -1, 1.0);
    meterNoise(bal::NOISE_FLASHBANG, "FLASHBANG");
    particlesFlash(x, y);

    for (Enemy& e : enemies) {
        if (e.dead || e.surrendered) {
            continue;
        }
        double d = std::hypot(e.x - x, e.y - y);
        if (d > bal::FLASH_RADIUS || !los(x, y, e.x, e.y, 0.0)) {
            continue;
        }
        double toFlash = std::atan2(y - e.y, x - e.x);
        double facing = std::fabs(normAng(toFlash - e.facing)) < kPi * 0.6 ? 1.0 : bal::FLASH_BEHIND_FACTOR;
        double t = bal::FLASH_ENEMY_MAX * (1.0 - d / bal::FLASH_RADIUS) * facing + 1.0;
        e.blindT = std::max(e.blindT, t);
        moraleHit(e, bal::MORALE_FLASHBANG);
        e.stun = std::max(e.stun, t * 0.85);
        clearGoal(e);
        e.burstLeft = 0;
        const AwareState before = e.aw.state;
        e.aw.alarm();
        if (e.aw.state > before) {
            onEnemyStateRaised(e, before);
        }
    }

    // The player (not through a floor: a flashbang on another floor is only heard).
    double d = offFloorSim ? 1e9 : std::hypot(player.x - x, player.y - y);
    if (d < bal::FLASH_RADIUS && los(x, y, player.x, player.y, 0.0)) {
        double rel = std::fabs(normAng(std::atan2(y - player.y, x - player.x) - player.angle));
        double facing = rel < kPi / 2 ? 1.0 - rel / kPi : bal::FLASH_BEHIND_FACTOR;
        double intensity = (1.0 - d / bal::FLASH_RADIUS) * facing;
        if (intensity > 0.04) {
            double t = std::max(0.9, bal::FLASH_PLAYER_MAX * intensity);
            player.blindT = std::max(player.blindT, t);
            player.blindTotal = player.blindT;
            blindMax = std::min(1.0, 0.55 + intensity);
            player.deafT = std::max(player.deafT, t * 1.6);
            playLocal(sfx.tinnitus, std::min(1.0, 0.45 + intensity * 0.6));
            shootMsg("FLASHED");
        }
    } else if (d < bal::FLASH_RADIUS * 0.6) {
        player.deafT = std::max(player.deafT, 1.2);  // the bang alone, through a wall
    }
}

// Blindness fades; deafness lowers the master volume and recovers.
void Game::updateFlashEffects(double dt) {
    player.blindT = std::max(0.0, player.blindT - dt);
    player.deafT = std::max(0.0, player.deafT - dt);
    player.concussT = std::max(0.0, player.concussT - dt);
    mixer.update(dt);
    applyAudioSettings();
}


// Bright burst of sparks for a flashbang going off.
void Game::particlesFlash(double x, double y) {
    for (int i = 0; i < 26; i++) {
        double a = rand.nextDouble() * kPi * 2;
        double sp = 150 + rand.nextDouble() * 500;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.25 + rand.nextDouble() * 0.3,
                   RGBA(255, 250, 220, 230), 3 + rand.nextInt(4));
        p.vz = 0.3 + rand.nextDouble() * 1.4;
        p.height01 = 0.2;
        particles.push_back(p);
    }
}

// A visible fireball and smoke column where something blew up, and the screen shakes in proportion to how
// close it was.
void Game::addBlastEffect(double x, double y, double size) {
    // Each blast gets its own scatter of puffs: a seed from where it is and how many have gone off.
    blastSeed_ = blastSeed_ * 1664525u + 1013904223u + static_cast<uint32_t>(x * 7 + y * 13);
    // (on this floor it stands on the ground where it went off, hill or not)
    const double rise = offFloorSim ? offFloorRise() : slopeHeightAt(x, y);
    fireballs.push_back({x, y, 0.0, size, blastSeed_, rise, outdoor(zoneAt(x, y))});
    // The camera is jolted by how close it was, less through walls, not at all from another floor (#148).
    const double pd = std::hypot(player.x - x, player.y - y);
    if (!offFloorSim) {
        const double near = (0.15 + 0.85 * std::max(0.0, 1 - pd / 1800)) * std::min(1.5, size);
        const double strength = near * (los(x, y, player.x, player.y) ? 1.0 : bal::TRAUMA_THROUGH_WALL);
        addTrauma(strength);
        camFeel_.blast(normAng(std::atan2(y - player.y, x - player.x) - player.angle), strength);
    }
    scorchGround(x, y, size);
    smokes.push_back(smoke::blastSmoke(x, y, curLevel, size));   // a thin dark cloud that hangs for a few seconds
}

// Burns an irregular, soft-edged patch into the floor paint round a blast: the inner 60% of the radius is always
// scorched, the rest thins out with a random chance down to nothing at the edge. Cells behind walls (no line of
// sight from the blast) and wall cells are skipped, and road markings and stairs stay readable. The paint grid is
// the current simulated floor's, and the floor textures rebuild themselves when its contents change.
void Game::scorchGround(double x, double y, double size) {
    if (paint.empty()) {
        return;
    }
    const int pw = mapW / PAINT_CELL, ph = mapH / PAINT_CELL;
    const double radius = PAINT_CELL * (2.2 + 1.6 * size);
    const int reach = static_cast<int>(radius / PAINT_CELL) + 1;
    const int bx = static_cast<int>(x / PAINT_CELL), by = static_cast<int>(y / PAINT_CELL);
    for (int cy = by - reach; cy <= by + reach; cy++) {
        for (int cx = bx - reach; cx <= bx + reach; cx++) {
            if (cx < 0 || cy < 0 || cx >= pw || cy >= ph) {
                continue;
            }
            const double wx = (cx + 0.5) * PAINT_CELL, wy = (cy + 0.5) * PAINT_CELL;
            const double d = std::hypot(wx - x, wy - y) / radius;
            // A ragged edge from a hash of the cell, not the gameplay dice (a blast must not shift the RNG stream).
            const uint32_t h = (static_cast<uint32_t>(cx) * 73856093u) ^ (static_cast<uint32_t>(cy) * 19349663u)
                             ^ static_cast<uint32_t>(x * 7 + y * 13);
            const double roll = ((h * 2654435761u) >> 16 & 0xffff) / 65536.0;
            // Uneven radial tongues of soot around a continuous charred core.
            const double angle = std::atan2(wy - y, wx - x);
            const double edge = 0.88 + 0.08 * std::sin(5 * angle + x) + 0.04 * std::sin(9 * angle + y);
            if (d >= edge || (d > 0.48 && roll >= (edge - d) / (edge - 0.48))) {
                continue;
            }
            if (!isFree(wx, wy, 1.0, 0, true)) {
                continue;
            }
            if (std::fabs(wx - x) > 0.5 || std::fabs(wy - y) > 0.5) {
                const double ground = std::max(slopeHeightAt(x, y), slopeHeightAt(wx, wy));
                if (!los(x, y, wx, wy, ground + 0.02)) {
                    continue;
                }
            }
            uint8_t& cell = paint[static_cast<size_t>(cy) * pw + cx];
            if (cell == kPaintNone || cell == kPaintStain || cell == kPaintScuff || cell == kPaintCrack || cell == kPaintBlood
                || cell == kPaintGrass || cell == kPaintGravel || cell == kPaintPuddle || cell == kPaintPath
                || cell == kPaintCarpetBlue || cell == kPaintCarpetSand || cell == kPaintScorch) {
                cell = kPaintScorch;
            }
        }
    }
}

// Stains the floor cell under a world point, sometimes spilling into a neighbour, so a landing droplet leaves
// an irregular mark rather than one square. `spread` is how many extra neighbour chances it gets.
void Game::stainBlood(double wx, double wy, int spread, const Vec2* from) {
    if (paint.empty()) {
        return;
    }
    const int pw = mapW / PAINT_CELL, ph = mapH / PAINT_CELL;
    const Vec2 src = from ? *from : Vec2{wx, wy};
    auto one = [&](double x, double y) {
        const int cx = static_cast<int>(x / PAINT_CELL), cy = static_cast<int>(y / PAINT_CELL);
        if (cx < 0 || cy < 0 || cx >= pw || cy >= ph || !isFree(x, y, 1.0, 0, true)) {
            return;
        }
        if (std::fabs(x - src.x) > 0.5 || std::fabs(y - src.y) > 0.5) {
            const double ground = std::max(slopeHeightAt(src.x, src.y), slopeHeightAt(x, y));
            if (!los(src.x, src.y, x, y, ground + 0.02)) return;
        }
        uint8_t& cell = paint[static_cast<size_t>(cy) * pw + cx];
        // A pool under a body (from given) spreads over carpet, road paint and stripes too; droplets keep to bare floor.
        const bool pool = from != nullptr;
        if (cell == kPaintNone || cell == kPaintStain || cell == kPaintScuff || cell == kPaintCrack || cell >= kPaintGrass
            || (pool && cell != kPaintStairUp && cell != kPaintStairDown)) {
            cell = kPaintBlood;
        }
    };
    one(wx, wy);
    for (int i = 0; i < spread; i++) {
        if (fxRand.nextDouble() < 0.45) {
            one(wx + (fxRand.nextDouble() - 0.5) * PAINT_CELL * 2.6, wy + (fxRand.nextDouble() - 0.5) * PAINT_CELL * 2.6);
        }
    }
}

// Blood (gore setting on): a hit throws a fan of droplets away from the shooter that arc under gravity and stain
// the floor where they actually land, plus a fine mist at the wound; a kill adds a heavier burst and a pool.
void Game::spillBlood(double x, double y, double fromX, double fromY, double amount, bool big) {
    if (!settings_.gore) {
        return;
    }
    if (offFloorSim) {
        // On another floor: no droplets (they fly in your floor's frame), only the pool where he fell.
        if (big) {
            const Vec2 at{x, y};
            for (int k = 0; k < 30; k++) {
                const double a = fxRand.nextDouble() * kPi * 2, r = PAINT_CELL * 2.0 * std::sqrt(fxRand.nextDouble());
                stainBlood(x + std::cos(a) * r, y + std::sin(a) * r, 0, &at);
            }
        }
        return;
    }
    if (!big) {
        splatterWallBehind(x, y, fromX, fromY, amount > 1.5);
    }
    const double ground = slopeHeightAt(x, y);
    const double base = std::atan2(y - fromY, x - fromX);
    const int drops = static_cast<int>(7 + amount * (big ? 16 : 8));
    for (int i = 0; i < drops; i++) {
        // Most droplets travel with the round, a few go wide or back; speed varies a lot, so they land at
        // all distances.
        const double a = base + (fxRand.nextDouble() - 0.5) * (big ? 2.2 : 1.2) + (fxRand.nextInt(9) == 0 ? kPi : 0.0);
        const double sp = 40 + fxRand.nextDouble() * fxRand.nextDouble() * (big ? 520 : 340);
        const int tone = fxRand.nextInt(55);
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 1.2, RGBA(120 + tone, 4 + fxRand.nextInt(14), 8 + fxRand.nextInt(12), 240),
                   2 + fxRand.nextInt(big ? 4 : 3));
        p.vz = -0.1 + fxRand.nextDouble() * 0.9;
        p.height01 = ground + 0.40 + fxRand.nextDouble() * 0.2;
        p.gravity = 3.6;
        p.blood = true;
        particles.push_back(p);
    }
    // A fine pink mist hanging at the wound for a moment.
    for (int i = 0; i < 6 + static_cast<int>(amount * 6); i++) {
        const double a = base + (fxRand.nextDouble() - 0.5) * 1.6;
        const double sp = 20 + fxRand.nextDouble() * 120;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.22 + fxRand.nextDouble() * 0.2,
                   RGBA(190 + fxRand.nextInt(40), 40 + fxRand.nextInt(30), 44 + fxRand.nextInt(30), 150), 1 + fxRand.nextInt(2));
        p.height01 = ground + 0.46 + fxRand.nextDouble() * 0.12;
        particles.push_back(p);
    }
    if (big) {
        // The body drops where it stood: a pool with an irregular edge.
        const double radius = PAINT_CELL * (1.6 + fxRand.nextDouble() * 1.2);
        for (int k = 0; k < 40; k++) {
            const double a = fxRand.nextDouble() * kPi * 2;
            const double r = radius * std::sqrt(fxRand.nextDouble()) * (0.7 + 0.5 * fxRand.nextDouble());
            const Vec2 at{x, y};
            stainBlood(x + std::cos(a) * r, y + std::sin(a) * r, 0, &at);
        }
    }
}

void Game::explode(double x, double y, const char* cause) {
    addBlastEffect(x, y, 1.0);
    explosionSound(x, y);
    emitSound(x, y, bal::NOISE_EXPLOSION, sound::Category::Explosion, -1, 1.2);
    meterNoise(bal::NOISE_EXPLOSION, "GRENADE");
    alertNoise(x, y, bal::ALERT_BLAST, bal::ALERT_BLAST_RADIUS);
    for (int i = 0; i < 40; i++) {
        double a = rand.nextDouble() * kPi * 2;
        double sp = 120 + rand.nextDouble() * 420;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.35 + rand.nextDouble() * 0.5,
                   i < 14 ? RGBA(255, 190 + rand.nextInt(50), 90) : RGBA(90, 86, 80, 200), 3 + rand.nextInt(5));
        p.vz = 0.4 + rand.nextDouble() * 1.6;
        // (gone off on another floor: drawn at its height from yours, and not landing on your ground)
        p.height01 = 0.12 + (offFloorSim ? offFloorRise() : slopeHeightAt(x, y));
        p.solid = !offFloorSim;   // sparks and grit arc down and land, not fly off upward for ever
        p.spark = i < 14;
        p.gravity = p.solid ? 2.8 : 0.0;
        particles.push_back(p);
    }
    // What the ground itself throws up: clods and grit coloured by the floor, arcing down under gravity.
    // Cosmetic only, so it draws from fxRand and leaves the gameplay stream and the loop above untouched.
    if (particles.size() <= 700) {
        const Surface surface = surfaceAt(x, y);
        RGBA debris(150, 146, 136);
        Fragment frag = Fragment::Stone;
        int count = 12 + fxRand.nextInt(7);
        switch (surface) {
            case Surface::Grass:
            case Surface::Gravel:
                debris = RGBA(104 + fxRand.nextInt(24), 92 + fxRand.nextInt(22), 58 + fxRand.nextInt(18));
                break;
            case Surface::Wood:
                debris = RGBA(158 + fxRand.nextInt(34), 116 + fxRand.nextInt(26), 70 + fxRand.nextInt(20));
                frag = Fragment::Splinter;
                break;
            case Surface::Carpet:
                debris = RGBA(120 + fxRand.nextInt(30), 116 + fxRand.nextInt(26), 108 + fxRand.nextInt(24));
                frag = Fragment::Fibre;
                break;
            case Surface::Puddle:
                debris = RGBA(205 + fxRand.nextInt(25), 222 + fxRand.nextInt(20), 238, 200);
                frag = Fragment::Water;
                count += 6;   // water sprays more and smaller
                break;
            case Surface::Metal:
                debris = RGBA(150 + fxRand.nextInt(30), 150 + fxRand.nextInt(28), 148 + fxRand.nextInt(26));
                break;
            default:   // concrete, tile: grey grit
                debris = RGBA(150 + fxRand.nextInt(30), 148 + fxRand.nextInt(28), 138 + fxRand.nextInt(26));
                break;
        }
        const double base = 0.05 + (offFloorSim ? offFloorRise() : slopeHeightAt(x, y));
        for (int i = 0; i < count; i++) {
            const double a = fxRand.nextDouble() * kPi * 2;
            const double sp = 150 + fxRand.nextDouble() * 230;
            const int size = frag == Fragment::Water ? 1 + fxRand.nextInt(2) : 2 + fxRand.nextInt(3);
            Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.8 + fxRand.nextDouble() * 0.6, debris, size);
            p.fragment = frag;
            p.gravity = 2.5;
            p.solid = !offFloorSim && frag != Fragment::Water;
            p.vz = 0.8 + fxRand.nextDouble();
            p.height01 = base;
            particles.push_back(p);
        }
        // Indoors the ceiling lets go a little: fine plaster dust sifts down round the blast for a few seconds.
        if (!outdoor(zoneAt(x, y))) {
            const int puffs = 10 + fxRand.nextInt(5);
            for (int i = 0; i < puffs; i++) {
                const double a = fxRand.nextDouble() * kPi * 2;
                const double r = 250 * std::sqrt(fxRand.nextDouble());
                Particle p(x + std::cos(a) * r, y + std::sin(a) * r, 6 - fxRand.nextDouble() * 12, 6 - fxRand.nextDouble() * 12,
                           2.5 + fxRand.nextDouble() * 1.5, RGBA(200, 195, 185, 70), 4 + fxRand.nextInt(5));
                p.vz = -0.05 - fxRand.nextDouble() * 0.07;
                p.height01 = 0.95 + offFloorRise();
                p.dust = true;
                particles.push_back(p);
            }
        }
    }
    blast(x, y, bal::GRENADE_RADIUS, bal::GRENADE_DAMAGE, cause);
    const double pd = std::hypot(player.x - x, player.y - y);
    recoil = std::min(14.0, recoil + 10 * std::max(0.0, 1 - pd / 1500));
    recoilPitch = std::min(0.05, recoilPitch + 0.03 * std::max(0.0, 1 - pd / 1500));
}

// Concussion from a blast at (x, y) of this radius: the bang rings in your ears and the world swims, closer means
// worse; less through a wall (#155).
void Game::concussPlayer(double x, double y, double radius) {
    if (offFloorSim || player.health <= 0) {
        return;
    }
    const double c = bal::concussion(std::hypot(player.x - x, player.y - y), radius, los(x, y, player.x, player.y));
    if (c > 0) {
        const double t = c * bal::CONCUSS_TIME;
        if (t > player.concussT) {
            player.concussT = player.concussLen = t;
        }
        player.deafT = std::max(player.deafT, t * 0.8);
    }
}

void Game::blast(double x, double y, double radius, double damage, const char* cause) {
    for (Enemy& e : enemies) {
        double d = std::hypot(e.x - x, e.y - y);
        if (d < radius && los(x, y, e.x, e.y)) {
            if (!e.dead) {
                // #739: hurt from the blast itself (his flinch and blood go away from it, and what he learns is
                // where it went off), not from wherever the player stands: a grenade thrown from out of sight, or a
                // blast the player had nothing to do with, used to tell him the player's position.
                damageEnemy(e, damage * (1 - d / radius) + 15, x, y);
            }
            if (e.dead && e.rag.active) {
                // Thrown away from the blast (a body already lying there too), harder the nearer it was.
                const double k = 300 * (1 - 0.6 * d / radius);
                e.rag.pushAll((e.x - x) / std::max(1.0, d) * k, (e.y - y) / std::max(1.0, d) * k, 150 * (1 - d / radius));
            }
        }
    }
    // Up on an upper floor, a man thrown at a window goes out of it (the glass with him), dead or alive, and lands in
    // the street a storey down: a body falls there, a living man is hurt by the fall, stunned, and fights on below.
    if (levelKind == 1 && !levels.empty() && curLevel != 0) {
        for (size_t i = enemies.size(); i-- > 0;) {
            Enemy& e = enemies[i];
            const double d = std::hypot(e.x - x, e.y - y);
            if (d >= radius * 0.7 || d < 1 || !los(x, y, e.x, e.y)) {
                continue;
            }
            const double ca = (e.x - x) / d, sa = (e.y - y) / d;
            const RayHit h = raycast(e.x, e.y, std::atan2(sa, ca), 110, 0.5);
            if (h.idx < 0 || !isWindowWall(h.idx)) {
                continue;
            }
            const int key = paneKey(h.idx, h.hx, h.hy);
            const double exitT = rayBoxExit(e.x, e.y, ca, sa, walls[static_cast<size_t>(h.idx)]);
            const double ox = e.x + ca * (exitT + 40), oy = e.y + sa * (exitT + 40);
            if (key < 0 || levelFootprint.contains(static_cast<int>(ox), static_cast<int>(oy)) || !floorFree(0, ox, oy, e.radius)) {
                continue;   // a wall between rooms, not out of the building, or nowhere to land below
            }
            breakPane(key, h.hx, h.hy);
            Enemy out = e;
            out.x = ox;
            out.y = oy;
            out.knockVX = out.knockVY = 0;
            out.hasGoal = false;
            out.path.clear();
            out.stairTo = -1;
            const double k = 300 * (1 - 0.6 * d / radius);
            if (!out.dead) {
                out.health -= 35;   // the fall
                out.stun = std::max(out.stun, 2.0);
                flinchEnemy(out, 35, -ca, -sa);
                out.flash = 0.12;
                if (out.health <= 0) {
                    killEnemy(e, false);   // (credited here, where the blast was)
                    out = e;
                    out.x = ox;
                    out.y = oy;
                }
            }
            if (out.dead) {
                // The body starts a storey up over the street and falls (stepped with the ground floor).
                out.rag.start(ox, oy, WALL_WORLD_HEIGHT, out.facing, 0.52 * WALL_WORLD_HEIGHT, 0);
                out.rag.pushAll(ca * k, sa * k, 60);
            }
            levels[0].enemies.push_back(out);
            enemies.erase(enemies.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    // The blast hurts you exactly like it hurts them: point blank is lethal.
    double pd = std::hypot(player.x - x, player.y - y);
    if (!offFloorSim && pd < radius && los(x, y, player.x, player.y)) {   // (a blast on another floor: not through it)
        double dmg = damage * (1 - pd / radius) + 15;
        const bool wasAlive = player.health > 0;
        player.health = std::max(0.0, player.health - dmg);
        if (wasAlive) {
            playerHurt(dmg, std::atan2(y - player.y, x - player.x), true);
        }
        if (wasAlive && player.health <= 0) {
            deathCause = cause;
        }
    }
    concussPlayer(x, y, radius);
    damageWallsNear(x, y, radius, damage * 1.5);
    heliBlast(x, y, radius, damage);   // the reinforcement helicopter, if the blast reaches up to its hull
    for (size_t ci = 0; ci < cars.size(); ci++) {
        const double cd = std::hypot(cars[ci].x - x, cars[ci].y - y);
        if (!cars[ci].wrecked && cd < radius + bal::CAR_LEN / 2) {
            damageCar(ci, damage * 3.0 * (1 - std::min(1.0, cd / (radius + bal::CAR_LEN / 2))), cars[ci].x, cars[ci].y);
        }
    }
    // Closed doors in the blast take damage like the walls round them: measured to the nearest point of the door,
    // and only with a clear line to it (not through a wall).
    for (size_t i = 0; i < doors.size(); i++) {
        const Door& d = doors[i];
        if (d.broken || d.sealed || !d.closed()) {
            continue;
        }
        const double nx = std::max<double>(d.x, std::min<double>(x, d.x + d.w));
        const double ny = std::max<double>(d.y, std::min<double>(y, d.y + d.h));
        const double dd = std::hypot(nx - x, ny - y);
        if (dd >= radius) {
            continue;
        }
        const double tx = nx + (dd > 0 ? (x - nx) / dd * 6 : 0), ty = ny + (dd > 0 ? (y - ny) / dd * 6 : 0);
        if (dd > 8 && !los(x, y, tx, ty, 0.7)) {
            continue;
        }
        damageDoor(static_cast<int>(i), damage * 1.5 * (1 - dd / radius), nx, ny);
    }
    breakLightsNear(x, y, radius * 0.9);
    breakCamerasNear(x, y, radius * 0.9);
}

// ============================================================
// DESTRUCTIBLE PROPS
// ============================================================

void Game::initWallHp() {
    wallHp.assign(walls.size(), 0.0f);
    for (size_t i = 0; i < walls.size(); i++) {
        wallHp[i] = materials::hitPoints(wallMat[i]);
    }
}

void Game::damageWall(int wallIdx, double damage, double x, double y, bool bullet) {
    float& hp = wallHp[static_cast<size_t>(wallIdx)];
    if (hp <= 0) {
        return;
    }
    const size_t i = static_cast<size_t>(wallIdx);
    if (wallMat[i] == WallMat::Car) {
        hp -= static_cast<float>(damage);
        if (hp <= 0) {
            wreckParkedCar(wallIdx);
        } else {
            createWallDebris(x, y, 0.3, wallIdx);
        }
        return;
    }
    if (bullet && !materials::explosive(wallMat[i], wallTint[i])) {
        // Rounds punch holes and knock out splinters; it takes a blast to break the thing apart.
        hp = std::max(1.0f, hp - static_cast<float>(damage));
        createWallDebris(x, y, 0.3, wallIdx);
        return;
    }
    hp -= static_cast<float>(damage);
    if (hp <= 0) {
        destroyWall(wallIdx);
    } else {
        createWallDebris(x, y, 0.3, wallIdx);
    }
}

// A hole where a round struck a wall or prop: put on the face nearest the point, at the round's height.
// A struck prop whose hole is already made by a punched-through entry or exit at that point.
bool Game::holeCovered(const BulletPath& path, double x, double y) const {
    for (const BulletPath::Hole& hole : path.holes) {
        if (std::hypot(hole.x - x, hole.y - y) < 4) {
            return true;
        }
    }
    return false;
}

// A round that hits a man carries blood on along its line: a wall within BLOOD_WALL_RANGE behind him is splattered.
void Game::splatterWallBehind(double x, double y, double fromX, double fromY, bool headshot) {
    if (!settings_.gore) {
        return;
    }
    const double d = std::hypot(x - fromX, y - fromY);
    if (d < 1e-6) {
        return;
    }
    const double dx = (x - fromX) / d, dy = (y - fromY) / d;
    for (double s = 3; s <= bal::BLOOD_WALL_RANGE; s += 3) {
        const double px = x + dx * s, py = y + dy * s;
        if (px < 0 || py < 0 || px >= mapW || py >= mapH) {
            return;
        }
        const IRect pt{static_cast<int>(px), static_cast<int>(py), 1, 1};
        for (const DoorBox& door : doorBoxes) {
            if (door.solid && door.r.intersects(pt)) {
                return;   // a closed door stops the spray
            }
        }
        const int w = wallAt(px, py);
        if (w >= 0) {
            addBulletHole(px, py, headshot ? 0.78 : 0.55, w, true);
            return;
        }
    }
}

void Game::addBulletHole(double x, double y, double height01, int wall, bool blood) {
    if (wall == -1) {
        return;   // a door, or a wall not on this floor
    }
    int best = -1;
    double bestD = 6;
    // The wall the round struck, when known: guessing the nearest one put holes on the wrong wall at corners,
    // door frames and where pieces meet.
    if (wall >= 0 && static_cast<size_t>(wall) < walls.size() && wallHeight[static_cast<size_t>(wall)] > 0) {
        const IRect& r = walls[static_cast<size_t>(wall)];
        const double dx = std::max({r.x - x, 0.0, x - (r.x + r.width)}), dy = std::max({r.y - y, 0.0, y - (r.y + r.height)});
        if (std::hypot(dx, dy) < 6 && !(wallTint[static_cast<size_t>(wall)] & (kTintStep | kTintVoid))) {
            best = wall;
        }
    }
    if (wall >= 0 && best < 0) {
        return;   // the wall it struck is gone (this round broke it) or the point is not on it: no hole elsewhere
    }
    const bool known = best >= 0;
    for (size_t i = 0; i < walls.size() && !known; i++) {
        const IRect& r = walls[i];
        if (wallHeight[i] <= 0 || (wallTint[i] & (kTintStep | kTintVoid)) || x < r.x - 6 || x > r.x + r.width + 6 || y < r.y - 6
            || y > r.y + r.height + 6) {
            continue;
        }
        const double dx = std::max({r.x - x, 0.0, x - (r.x + r.width)}), dy = std::max({r.y - y, 0.0, y - (r.y + r.height)});
        const double d = std::hypot(dx, dy);
        if (d < bestD) {
            bestD = d;
            best = static_cast<int>(i);
        }
    }
    if (best < 0) {
        return;
    }
    const size_t i = static_cast<size_t>(best);
    const double z = height01 * WALL_WORLD_HEIGHT;
    const double top = wallHeight[i] * WALL_WORLD_HEIGHT * ((wallTint[i] & kTintStorey) ? 2.0 : 1.0);
    if (z < 2 || z > top - 2) {
        return;
    }
    const WallMat mat = wallMat[i];
    if (mat == WallMat::Hedge || mat == WallMat::Tree) {
        return;   // leaves, and a round trunk: a box-face decal would hang in the air beside them
    }
    BulletHole h{};
    if (mat == WallMat::Barrel) {
        // Round: on the drum's surface, facing out from its axis.
        const IRect& r = walls[i];
        const double cx = r.x + r.width * 0.5, cy = r.y + r.height * 0.5, rad = std::min(r.width, r.height) * 0.5;
        double dx = x - cx, dy = y - cy;
        const double d = std::hypot(dx, dy);
        if (d < 1e-6) {
            return;
        }
        dx /= d;
        dy /= d;
        h.x = static_cast<float>(cx + dx * rad);
        h.y = static_cast<float>(cy + dy * rad);
        h.nx = static_cast<float>(dx);
        h.ny = static_cast<float>(dy);
    } else {
        // The part of the prop as drawn that the point is on (a car's body or cabin, a crag's tier): a point in the
        // air over a bonnet or beside a stepped-in tier gets no hole.
        GrenadePart parts[3];
        const int np = grenadeParts(i, parts);
        const GrenadePart* part = nullptr;
        for (int p = 0; p < np && !part; p++) {
            const GrenadePart& g = parts[p];
            const bool fullHeight = p == np - 1 && g.z1 >= wallHeight[i] - 1e-6;   // the top part runs to the drawn top
            const double zLo = g.z0 * WALL_WORLD_HEIGHT - 1, zHi = fullHeight ? top : g.z1 * WALL_WORLD_HEIGHT + 1;
            const double ox = std::max({g.x0 - x, 0.0, x - g.x1}), oy = std::max({g.y0 - y, 0.0, y - g.y1});
            if (z >= zLo && z <= zHi && std::hypot(ox, oy) < 6) {
                part = &g;
            }
        }
        if (!part) {
            return;
        }
        const double x0 = part->x0, y0 = part->y0, x1 = part->x1, y1 = part->y1;
        // The face the point is nearest to.
        const double toL = std::fabs(x - x0), toR = std::fabs(x - x1);
        const double toT = std::fabs(y - y0), toB = std::fabs(y - y1);
        const double m = std::min({toL, toR, toT, toB});
        h.x = static_cast<float>(std::max(x0, std::min(x, x1)));
        h.y = static_cast<float>(std::max(y0, std::min(y, y1)));
        if (m == toL) {
            h.x = static_cast<float>(x0);
            h.nx = -1;
        } else if (m == toR) {
            h.x = static_cast<float>(x1);
            h.nx = 1;
        } else if (m == toT) {
            h.y = static_cast<float>(y0);
            h.ny = -1;
        } else {
            h.y = static_cast<float>(y1);
            h.ny = 1;
        }
    }
    h.z = static_cast<float>(z);
    h.wall = best;
    h.blood = blood;
    h.born = static_cast<float>(timeNow);
    h.mat = mat;
    storeBulletHole(h);
}

void Game::addGroundDivot(double x, double y, double height) {
    BulletHole h{};
    h.wall = -1;
    h.x = static_cast<float>(x);
    h.y = static_cast<float>(y);
    h.z = static_cast<float>(height * WALL_WORLD_HEIGHT + 0.35);
    storeBulletHole(h);
}

void Game::storeBulletHole(const BulletHole& h) {
    if (bulletHoles.size() >= 400) {
        // Full: drop the oldest hole well away from you (enemy fire fills the list fast; the cover you hide behind
        // keeps its marks, and a group of shots on a far wall keeps its newest); if all are near, the oldest.
        auto drop = std::find_if(bulletHoles.begin(), bulletHoles.end(), [&](const BulletHole& h) {
            return std::hypot(h.x - player.x, h.y - player.y) > bal::HOLE_KEEP_NEAR;
        });
        bulletHoles.erase(drop != bulletHoles.end() ? drop : bulletHoles.begin());
    }
    bulletHoles.push_back(h);
}

// Props within the blast's reach (and not hidden behind a real wall) take damage.
void Game::damageWallsNear(double x, double y, double radius, double damage) {
    for (size_t i = 0; i < walls.size(); i++) {
        if (wallHp[i] <= 0) {
            continue;
        }
        const IRect& r = walls[i];
        const double nx = std::max<double>(r.x, std::min<double>(x, r.x + r.width));
        const double ny = std::max<double>(r.y, std::min<double>(y, r.y + r.height));
        const double d = std::hypot(nx - x, ny - y);
        if (d >= radius) {
            continue;
        }
        // Aim at a point just outside the prop so the prop itself does not block the view.
        const double tx = nx + (d > 0 ? (x - nx) / d * 6 : 0);
        const double ty = ny + (d > 0 ? (y - ny) / d * 6 : 0);
        if (d > 8 && !los(x, y, tx, ty, 0.7)) {
            continue;
        }
        damageWall(static_cast<int>(i), damage * (1 - 0.7 * d / radius), nx, ny);
    }
}

// Splinters, a crash, and the prop is gone: it no longer blocks movement, sight or bullets.
void Game::destroyWall(int wallIdx) {
    const size_t i = static_cast<size_t>(wallIdx);
    const IRect r = walls[i];
    const WallMat mat = wallMat[i];
    const uint8_t tint = wallTint[i];
    const double cx = r.x + r.width / 2.0;
    const double cy = r.y + r.height / 2.0;
    wallHp[i] = -1;
    bulletHoles.erase(std::remove_if(bulletHoles.begin(), bulletHoles.end(), [&](const BulletHole& h) { return h.wall == wallIdx; }),
                      bulletHoles.end());

    RGBA chip(170, 120, 70);
    int db = 80;
    switch (mat) {
        case WallMat::Cardboard: chip = RGBA(190, 150, 98); db = 60; break;
        case WallMat::Cooler: chip = RGBA(150, 200, 235, 220); db = 75; break;
        case WallMat::Barrel: chip = RGBA(120, 120, 124); db = 85; break;
        case WallMat::Desk:
            chip = (wallTint[i] & kTintCabinet) ? RGBA(128, 132, 138) : RGBA(138, 104, 70);   // a steel cabinet: grey
            db = 80;
            break;
        default: break;
    }
    // Pieces fly, fall and land (they last a second or two), and the wreck stays on the floor (#170).
    for (int k = 0; k < 22; k++) {
        const double a = fxRand.nextDouble() * kPi * 2;
        const double sp = 60 + fxRand.nextDouble() * 220;
        Particle p(cx, cy, std::cos(a) * sp, std::sin(a) * sp, 1.0 + fxRand.nextDouble() * 1.0,
                   RGBA(chip.r + fxRand.nextInt(30) - 15, chip.g + fxRand.nextInt(30) - 15, chip.b, chip.a),
                   3 + fxRand.nextInt(5));
        p.vz = 0.4 + fxRand.nextDouble() * 1.4;
        p.gravity = 3.5;
        p.height01 = 0.1 + fxRand.nextDouble() * 0.3;
        particles.push_back(p);
    }
    if (mat == WallMat::Crate || mat == WallMat::Cardboard || mat == WallMat::Cooler || mat == WallMat::Barrel
            || mat == WallMat::Desk) {
        wrecks.push_back({r, mat, mat == WallMat::Desk && (tint & kTintCabinet) != 0,
                          static_cast<float>(slopeHeightAt(cx, cy) * WALL_WORLD_HEIGHT),
                          static_cast<uint32_t>(r.x * 73856093u ^ r.y * 19349663u)});
    }
    emitSound(cx, cy, db, sound::Category::Impact, -1, 0.7);

    // Remove it from every query: no collision, no ray hit, no height.
    walls[i] = IRect{-100000, -100000, 1, 1};
    wallX0[i] = wallY0[i] = 100000000;
    wallX1[i] = wallY1[i] = -100000000;
    wallHeight[i] = 0.0f;
    // A body lying on (or against) the prop that just went loses its support: it falls again.
    for (Enemy& e : enemies) {
        if (!e.dead || !e.rag.active) {
            continue;
        }
        for (const rag::P3& q : e.rag.p) {
            if (q.x > r.x - 12 && q.x < r.x + r.width + 12 && q.y > r.y - 12 && q.y < r.y + r.height + 12) {
                e.rag.push(rag::PELVIS, 0, 0, 0);   // wakes it
                break;
            }
        }
    }
    invalidateWindowRows();
    navDirty = true;

    if (materials::explosive(mat, tint)) {
        addBlastEffect(cx, cy, 0.8);
        explosionSound(cx, cy);
        emitSound(cx, cy, bal::NOISE_EXPLOSION - 6, sound::Category::Explosion, -1, 1.0);
        for (int k = 0; k < 30; k++) {
            const double a = rand.nextDouble() * kPi * 2;
            const double sp = 100 + rand.nextDouble() * 360;
            Particle p(cx, cy, std::cos(a) * sp, std::sin(a) * sp, 0.3 + rand.nextDouble() * 0.5,
                       k < 12 ? RGBA(255, 170 + rand.nextInt(60), 70) : RGBA(70, 66, 62, 200), 3 + rand.nextInt(5));
            p.vz = 0.4 + rand.nextDouble() * 1.5;
            p.height01 = 0.2;
            particles.push_back(p);
        }
        blast(cx, cy, 290, 85, "BLOWN UP BY AN EXPLODING BARREL");
        const double pd = std::hypot(player.x - cx, player.y - cy);
        recoil = std::min(14.0, recoil + 8 * std::max(0.0, 1 - pd / 1200));
    }
}

void Game::updateProjectiles(double dt) {
    // ---- player bullets ----
    size_t keep = 0;
    for (size_t bi = 0; bi < bullets.size(); bi++) {
        Bullet bullet = bullets[bi];
        // A round that ends this frame (struck something, or ran out) leaves the last of its streak behind.
        struct StreakOnExit {
            Game& game;
            const Bullet& round;
            bool kept = false;
            ~StreakOnExit() {
                if (!kept) {
                    game.leaveStreak(round);
                }
            }
        } streakOnExit{*this, bullet};
        if (!bullet.update(dt)) {
            continue;
        }

        // Bullet climbs toward the crosshair line as it flies (matches the
        // vVel set at spawn). Spread only decides the final height.
        const double flown = bullet.age * bullet.speed;   // age was advanced by update() above
        const double h0 = bullet.height01;                // height at the start of this step
        const double sky0 = bullet.skyH > -1e8 ? bullet.skyH : h0;
        bullet.vVel -= cfg::BULLET_DROP * dt;             // gravity
        const double climb = (bullet.vVel + (flown < bullet.convDist ? bullet.vConv : 0.0)) * dt;
        bullet.height01 += climb;
        bullet.skyH = sky0 + climb;
        // Up at the reinforcement helicopter: out of doors a round climbs freely (the clamp below is only the
        // floor and ceiling of this storey), so its hull is tested against the unclamped flight.
        if (bullet.storey == 0 && curLevel == 0 && outdoor(zoneAt(bullet.px, bullet.py))) {
            const double along = heliHitAlong(bullet.px, bullet.py, sky0 * cfg::WALL_WORLD_HEIGHT, bullet.x, bullet.y,
                                              bullet.skyH * cfg::WALL_WORLD_HEIGHT);
            // A soldier still sliding down a fast rope is a target too (he is not in enemies until he lands).
            double rAlong = 0, rZ = 0;
            const int roper = heli_.ropers.empty() ? -1
                    : roperHitAlong(bullet.px, bullet.py, sky0 * cfg::WALL_WORLD_HEIGHT, bullet.x, bullet.y,
                                    bullet.skyH * cfg::WALL_WORLD_HEIGHT, rAlong, rZ);
            if (roper >= 0 && (along < 0 || rAlong <= along)) {
                const double rx = bullet.px + (bullet.x - bullet.px) * rAlong;
                const double ry = bullet.py + (bullet.y - bullet.py) * rAlong;
                const double rh = sky0 + (bullet.skyH - sky0) * rAlong;
                if (rh > 1.05 || los(bullet.px, bullet.py, rx, ry, std::max(0.05, std::min(0.95, rh)))) {
                    const bool head = rZ > 0.85;
                    createHitParticles(rx, ry, rh);   // (no wall flash or ring on a body, #123)
                    const bool killed = damageRoper(static_cast<size_t>(roper), bullet.damage * (head ? bal::HEADSHOT_MULT * (heli_.ropers[static_cast<size_t>(roper)].type == EnemyType::Heavy ? bal::HEAVY_HEAD_MULT : 1.0) : 1.0), head);
                    confirmHit(bullet, head, killed);
                    continue;
                }
            }
            const double hx = bullet.px + (bullet.x - bullet.px) * std::max(0.0, along);
            const double hy = bullet.py + (bullet.y - bullet.py) * std::max(0.0, along);
            const double hz = sky0 + (bullet.skyH - sky0) * std::max(0.0, along);
            if (along >= 0 && (hz > 1.05 || los(bullet.px, bullet.py, hx, hy, std::max(0.05, std::min(0.95, hz))))) {
                damageHeli(bullet.damage);
                confirmHit(bullet, false, !heli_.flying());
                Particle spark(hx, hy, (rand.nextDouble() - 0.5) * 120, (rand.nextDouble() - 0.5) * 120, 0.25,
                               RGBA(255, 220, 150), 3);
                spark.height01 = hz;
                particles.push_back(spark);
                continue;
            }
        }
        // #31: a round that rises past the storey line on its way into an upper floor's footprint ends this step
        // where it crosses the line. The stretch below the line (the street, a ground-floor wall or a soldier) is
        // then swept here on the ground floor as any other, and it goes in at the window on the next step. It used
        // to be handed over at once, so nothing on the ground floor before the window could stop it.
        if (bullet.storey == 0 && curLevel == 0 && sky0 < 1.0 && bullet.skyH > 1.0) {
            bool intoUpper = false;
            for (size_t li = 1; li < levels.size() && !intoUpper; li++) {
                const IRect& f = levels[li].footprint;
                intoUpper = levels[li].kind == 1 && !f.contains(static_cast<int>(bullet.px), static_cast<int>(bullet.py))
                            && f.contains(static_cast<int>(bullet.x), static_cast<int>(bullet.y));
            }
            if (intoUpper) {
                const double tc = std::clamp((1.0 - sky0) / (bullet.skyH - sky0), 0.0, 1.0);
                bullet.x = bullet.px + (bullet.x - bullet.px) * tc;
                bullet.y = bullet.py + (bullet.y - bullet.py) * tc;
                bullet.height01 = h0 + (bullet.height01 - h0) * tc;
                bullet.skyH = 1.0;
            }
        }
        // Up into a building's upper storey from the street: through a window into that floor, or into its wall.
        if (bullet.storey == 0 && curLevel == 0 && bullet.skyH > 1.0 && !roundIntoUpperFloor(bullet, sky0)) {
            continue;
        }
        // Gone up or down a stairwell: it flies in the floor there.
        if (bullet.storey != 0) {
            if (flyWellRound(bullet)) {
                bullets[keep++] = bullet;
            }
            continue;
        }
        // Out of an upper floor's window the ground is a storey below: a round can drop to it. Over a flight going
        // up there is no ceiling, and round a flight coming up from below no floor: a round goes on up or down the
        // well into the floor there.
        const bool overGround = groundBelow() && outsideBuilding(bullet.x, bullet.y);
        // Where along this step the round passes this floor's ceiling (or floor) inside a well: it is cut there, the
        // part before is flown here as usual, and from that point on it flies in the floor up (or down) the well.
        int enterWell = 0, enterLevel = -1;
        {
            const double h1 = bullet.height01;
            for (const Stair& st : stairs) {
                const double plane = st.up ? 1.0 : 0.0;
                if ((st.up && !(h0 <= plane && h1 > plane)) || (!st.up && !(h0 >= plane && h1 < plane))) {
                    continue;
                }
                const double f = (plane - h0) / (h1 - h0);
                const double cx = bullet.px + (bullet.x - bullet.px) * f, cy = bullet.py + (bullet.y - bullet.py) * f;
                if (st.rect.contains(cx, cy)) {
                    enterWell = st.up ? 1 : -1;
                    enterLevel = st.toLevel;
                    bullet.x = cx;
                    bullet.y = cy;
                    bullet.height01 = st.up ? 0.999 : 0.001;
                    break;
                }
            }
        }
        const int well = wellAt(bullet.x, bullet.y);
        const double ground = slopeHeightAt(bullet.x, bullet.y);
        // (0.05: the skim height a round is otherwise held at over the floor; going down past it, it meets the floor.)
        const bool strikesFloor = enterWell == 0 && !overGround && well >= 0 && climb < 0 && bullet.height01 <= ground + 0.05;
        if (strikesFloor) {
            const double fraction = std::clamp((ground - h0) / climb, 0.0, 1.0);
            bullet.x = bullet.px + fraction * (bullet.x - bullet.px);
            bullet.y = bullet.py + fraction * (bullet.y - bullet.py);
            bullet.height01 = ground;
        } else if (enterWell == 0) {
            bullet.height01 = std::max(overGround || well < 0 ? -1.2 : 0.05, std::min(1.2, bullet.height01));
        }

        BulletPath path;
        sweepBullet(bullet, path, h0);
        clipPathAtCar(bullet, path, h0);   // a driving car takes the round: nothing beyond it (soldiers, walls, glass)
        for (const BulletPath::Glass& gl : path.glass) {
            breakPane(gl.key, gl.x, gl.y);
        }
        for (const BulletPath::Struck& st : path.struck) {
            const size_t sw = static_cast<size_t>(st.wall);
            if (wallMat[sw] == WallMat::Car && wallHp[sw] > 0 && !(wallTint[sw] & kTintCarGlassOut)
                && st.h01 >= wallHeight[sw] * 0.52 && st.h01 <= wallHeight[sw] * 1.1) {
                wallTint[sw] |= kTintCarGlassOut;   // a round through the cabin: the windows go
                shatterCarGlass(st.x, st.y);
            }
            damageWall(st.wall, st.damage, st.x, st.y, true);
            const bool restsHere = path.stopped && std::hypot(bullet.x - st.x, bullet.y - st.y) < 4;
            if (!restsHere && !holeCovered(path, st.x, st.y)) {   // the stopped round's decal is made below
                addBulletHole(st.x, st.y, st.h01, st.wall);
            }
        }
        for (const BulletPath::DoorHit& dh : path.doorHits) {
            damageDoor(dh.door, dh.units, dh.x, dh.y);
        }
        for (int lamp : path.lamps) {
            breakLight(lamp);
        }
        // Holes where it went in and out of walls. The flash is shown once, where the round first strikes: a wall
        // made of overlapping pieces, or a thin one whose far face is drawn too, gave one shot four flashes.
        for (size_t hi = 0; hi < path.holes.size(); hi++) {
            const BulletPath::Hole& hole = path.holes[hi];
            if (!bullet.flashed) {
                Impact holeImpact(hole.x, hole.y);
                holeImpact.height01 = hole.h01;
                impacts.push_back(holeImpact);
                impactSound(hole.x, hole.y, impactMatAt(hole.wall, hole.x, hole.y));
                bullet.flashed = true;
            }
            addBulletHole(hole.x, hole.y, hole.h01, hole.wall);
            if (hi == 0) {
                createWallDebris(hole.x, hole.y, hole.h01, hole.wall, bullet.angle + kPi);
            }
        }
        if (!path.holes.empty()) {
            emitSound(path.holes[0].x - std::cos(bullet.angle) * 20, path.holes[0].y - std::sin(bullet.angle) * 20, 70,
                      sound::Category::Impact, -1, 0.3);
        }

        // The soldier the round meets first (nearest along its legs), here or on a flight of stairs below.
        bool hit = false;
        {
            // Height gained per unit of ground covered (a steep round changes height a lot within one frame's leg).
            const double slope = (bullet.vVel + (bullet.age * bullet.speed < bullet.convDist ? bullet.vConv : 0.0))
                    / std::max(1.0, bullet.speed);
            const bool clamped = std::fabs(bullet.height01 - 0.05) < 1e-4 || std::fabs(bullet.height01) >= 1.1999;   // skimming the floor or ceiling
            double after = 0;   // ground the round covers after the leg being looked at (bullet.height01 is at the end)
            for (const BulletLeg& leg : path.legs) {
                after += std::hypot(leg.x1 - leg.x0, leg.y1 - leg.y0);
            }
            Enemy* first = nullptr;
            double firstAt = 1e18, firstH = 0, before = 0;
            int firstY = 0;
            for (const BulletLeg& leg : path.legs) {
                const Bullet probe = alongLeg(bullet, leg);
                const double legLen = std::hypot(probe.x - probe.px, probe.y - probe.py);
                after -= legLen;
                for (Enemy& enemy : enemies) {
                    if (enemy.dead) {
                        continue;
                    }
                    const double enemyDistance = std::hypot(enemy.x - player.x, enemy.y - player.y);
                    const double t = legLen > 1e-6 ? std::max(0.0, std::min(1.0, ((enemy.x - probe.px) * (probe.x - probe.px)
                                                                + (enemy.y - probe.py) * (probe.y - probe.py)) / (legLen * legLen))) : 0.0;
                    const double at = before + t * legLen;
                    if (at >= firstAt) {
                        continue;
                    }
                    // The round's height where it passes the soldier: less what it still climbs on the rest of this
                    // leg and on every later leg of the frame.
                    const double hAt = clamped ? bullet.height01 : bullet.height01 - slope * (legLen * (1.0 - t) + after);
                    // Screen-space Y of the round from its real 3D height, so hits line up with the rendered tracer
                    // and crosshair.
                    const int bulletScreenY = projectHeight(std::max(1.0, enemyDistance), hAt).y;
                    const double ez = standZ(enemy);   // up on a hill: his body is that much higher
                    const double tall = 1.0 - bal::DUCK_SHORTER * enemy.crouch;   // ducked: a smaller, lower target (#120)
                    if (std::fabs(hAt - ez - 0.52 * tall) < 0.30 * tall
                            && lineHits(probe, enemy)
                            && bulletHitsEnemyY(bulletScreenY, enemyDistance, -ez, tall)) {
                        first = &enemy;
                        firstAt = at;
                        firstH = hAt;
                        firstY = bulletScreenY;
                    }
                }
                before += legLen;
            }
            // A soldier on a flight of stairs (between floors: a Transit, drawn on the treads) can be shot there too,
            // when the round meets him before anyone on this floor.
            hit = shootTransits(bullet, path.legs, bullet.height01, clamped, firstAt);
            if (!hit && first) {
                Enemy& enemy = *first;
                const double enemyDistance = std::hypot(enemy.x - player.x, enemy.y - player.y);
                const double tall = 1.0 - bal::DUCK_SHORTER * enemy.crouch;
                const bool head = headshotY(firstY, enemyDistance, -standZ(enemy), tall);
                createHitParticles(enemy.x, enemy.y, firstH);   // (no wall flash or ring on a body, #123)
                const bool killed = damageEnemy(enemy, bullet.damage * enemyHitMult(enemy, head), player.x, player.y, head);
                confirmHit(bullet, head, killed);
                hit = true;
            }
        }
        // A round that goes by a soldier close but misses rattles him (suppression): the closest approach over the
        // bullet's legs, counted once, on the leg where it passes him.
        if (!hit) {
            for (const BulletLeg& leg : path.legs) {
                const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0, l2 = dx * dx + dy * dy;
                if (l2 <= 0) {
                    continue;
                }
                for (Enemy& enemy : enemies) {
                    if (enemy.dead || dormant(enemy)) {
                        continue;
                    }
                    const double t = ((enemy.x - leg.x0) * dx + (enemy.y - leg.y0) * dy) / l2;
                    if (t < 0 || t >= 1) {
                        continue;   // (the foot of the perpendicular is on another leg, or the round never got that far)
                    }
                    const double d = std::hypot(enemy.x - (leg.x0 + t * dx), enemy.y - (leg.y0 + t * dy));
                    const double amount = suppression::enemyFromMiss(d, enemy.personality);
                    if (amount <= 0) {
                        continue;
                    }
                    // Only a round that passes through his air: not one that went past on the far side of a wall, and
                    // not one fired well above or below him.
                    if (std::fabs(bullet.height01 - standZ(enemy) - 0.52) > 0.8
                            || !sightLos(leg.x0 + t * dx, leg.y0 + t * dy, enemy.x, enemy.y, 0.5)) {
                        continue;
                    }
                    enemy.underFire = suppression::add(enemy.underFire, amount);
                    enemy.reaction = std::max(enemy.reaction, std::min(enemy.reaction + bal::ENEMY_SUPPRESS_FLINCH * amount / bal::SUPPRESS_PER_ROUND,
                                                                       bal::ENEMY_SUPPRESS_FLINCH_MAX));
                }
            }
        }
        if (!hit && bulletHitsCar(bullet, path, h0)) {
            hit = true;
        }
        // Out of an upper floor's window: only the buildings and ground below stop a round. Soldiers on another floor
        // cannot be shot through a window (only down a stairwell, flyWellRound).
        if (!hit && !path.stopped && groundBelow()) {
            for (const BulletLeg& leg : path.legs) {
                if (!outsideBuilding(leg.x0, leg.y0) && !outsideBuilding(leg.x1, leg.y1)) {
                    continue;
                }
                const double hGround = bullet.height01 + 1.0;
                const double legLen = std::hypot(leg.x1 - leg.x0, leg.y1 - leg.y0);
                const double wallT = groundWallHit(leg.x0, leg.y0, leg.x1, leg.y1, hGround);
                Bullet probe = bullet;
                probe.px = leg.x0;
                probe.py = leg.y0;
                probe.x = wallT >= 0 ? leg.x0 + (leg.x1 - leg.x0) * wallT / std::max(1e-6, legLen) : leg.x1;
                probe.y = wallT >= 0 ? leg.y0 + (leg.y1 - leg.y0) * wallT / std::max(1e-6, legLen) : leg.y1;
                if (wallT >= 0 || bullet.height01 <= -0.98) {
                    // Into a building down there, or into the street.
                    bullet.x = probe.x;
                    bullet.y = probe.y;
                    path.stopped = true;
                    path.stopWall = -1;   // a wall of the floor below: no hole on this floor's walls
                    break;
                }
            }
        }
        // Into the well: from here on it flies in the floor up or down it.
        if (!hit && !path.stopped && enterWell != 0) {
            bullet.storey = enterWell;
            bullet.storeyLevel = enterLevel;
            bullet.height01 = enterWell > 0 ? 1.001 : -0.001;
            bullets[keep++] = bullet;
            continue;
        }
        // A round through a security camera puts it out.
        if (!hit) {
            for (const BulletLeg& leg : path.legs) {
                if (shootCamerasAlong(leg.x0, leg.y0, leg.x1, leg.y1, bullet.height01)) {
                    break;
                }
            }
        }
        // A round aimed at the ceiling: it puts out a light it passes under, and stops at the ceiling.
        if (!hit && !path.stopped && bullet.height01 >= 0.9) {
            for (size_t li = 0; li < lights.size(); li++) {
                if (lights[li].street || lights[li].broken) {
                    continue;
                }
                for (const BulletLeg& leg : path.legs) {
                    const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0;
                    const double l2 = dx * dx + dy * dy;
                    const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((lights[li].x - leg.x0) * dx + (lights[li].y - leg.y0) * dy) / l2)) : 0.0;
                    if (std::hypot(lights[li].x - (leg.x0 + t * dx), lights[li].y - (leg.y0 + t * dy)) < 28) {
                        breakLight(static_cast<int>(li));
                        break;
                    }
                }
            }
            if (bullet.height01 >= 1.0 && !outdoor(zoneAt(bullet.x, bullet.y))) {
                createWallDebris(bullet.x, bullet.y, 1.0, -1, bullet.angle + kPi);
                impactSound(bullet.x, bullet.y, ImpactMat::Concrete);
                continue;   // into the ceiling
            }
        }
        if (!hit && !path.stopped && strikesFloor) {
            addGroundDivot(bullet.x, bullet.y, ground);
            createGroundSpray(bullet.x, bullet.y, ground, bullet.angle + kPi);
            impactSound(bullet.x, bullet.y, impactMatAt(-1, bullet.x, bullet.y));
            continue;
        }
        if (!hit && path.stopped) {
            if (!bullet.flashed) {
                Impact wallImpact(bullet.x, bullet.y);
                wallImpact.height01 = bullet.height01;
                impacts.push_back(wallImpact);
                impactSound(bullet.x, bullet.y, impactMatAt(path.stopWall, bullet.x, bullet.y));
            }
            addBulletHole(bullet.x, bullet.y, bullet.height01, path.stopWall);
            createWallDebris(bullet.x, bullet.y, bullet.height01, path.stopWall, bullet.angle + kPi);
            // The round smacking into the wall is a noise of its own; with a
            // suppressor it can draw attention away from the shooter.
            emitSound(bullet.x - std::cos(bullet.angle) * 20, bullet.y - std::sin(bullet.angle) * 20, 70,
                      sound::Category::Impact, -1, 0.3);
            continue;
        }
        if (!hit) {
            bullets[keep++] = bullet;
            streakOnExit.kept = true;
        }
    }
    bullets.erase(bullets.begin() + static_cast<std::ptrdiff_t>(keep), bullets.end());

    // ---- enemy bullets ----
    keep = 0;
    for (size_t bi = 0; bi < enemyBullets.size(); bi++) {
        Bullet bullet = enemyBullets[bi];
        if (!bullet.update(dt)) {
            continue;
        }
        const double eh0 = bullet.height01;   // (a round from a hill comes down along its flight)
        bullet.height01 += bullet.vVel * dt;
        if (bullet.height01 <= bullet.groundH) {
            // Into the ground (a miss fired down a hill, or down from a window): it stops there.
            if (bullet.groundH == 0) {
                const double ground = slopeHeightAt(bullet.x, bullet.y);
                addGroundDivot(bullet.x, bullet.y, ground);
                createGroundSpray(bullet.x, bullet.y, ground, bullet.angle + kPi);
            }
            Impact dirt(bullet.x, bullet.y);
            dirt.height01 = 0.02;
            impacts.push_back(dirt);
            impactSound(bullet.x, bullet.y, impactMatAt(-1, bullet.x, bullet.y));
            continue;
        }
        BulletPath path;
        sweepBullet(bullet, path, eh0);
        // Up on an upper floor, a round from the street flies in your floor's frame, whose walls are only your own
        // building's: the other buildings down there (two storeys tall where they have an upper floor) stop it as
        // they stop yours (#31), unless it reaches you before it gets to one.
        if (groundBelow()) {
            double wallAlong = -1, walked = 0, hitX = 0, hitY = 0, playerAlong = 1e18;
            for (const BulletLeg& leg : path.legs) {
                const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0, l2 = dx * dx + dy * dy, ll = std::sqrt(l2);
                if (playerAlong > 1e17 && lineHitsPlayer(alongLeg(bullet, leg))) {
                    const double t = l2 > 0 ? std::clamp(((player.x - leg.x0) * dx + (player.y - leg.y0) * dy) / l2, 0.0, 1.0) : 0.0;
                    playerAlong = walked + ll * t;
                }
                if (wallAlong < 0 && (outsideBuilding(leg.x0, leg.y0) || outsideBuilding(leg.x1, leg.y1))) {
                    const double wt = groundWallHit(leg.x0, leg.y0, leg.x1, leg.y1, bullet.height01 + 1.0);
                    if (wt >= 0) {
                        wallAlong = walked + wt;
                        hitX = leg.x0 + dx * wt / std::max(1e-6, ll);
                        hitY = leg.y0 + dy * wt / std::max(1e-6, ll);
                    }
                }
                walked += ll;
            }
            if (wallAlong >= 0 && wallAlong < playerAlong) {
                Impact hit(hitX, hitY);
                hit.height01 = bullet.height01;
                impacts.push_back(hit);
                impactSound(hitX, hitY, ImpactMat::Concrete);
                continue;   // into a building down there (its wall is on the ground floor: no hole on yours)
            }
        }
        // A driving car before you on its path takes the round (you can hide behind traffic): nothing beyond it is hit.
        {
            double cx = 0, cy = 0, carAlong = 0;
            if (firstCarHit(bullet, path, cx, cy, carAlong, eh0) >= 0) {
                double playerAlong = 1e18, walked = 0;
                for (const BulletLeg& leg : path.legs) {
                    const Bullet probe = alongLeg(bullet, leg);
                    const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0, l2 = dx * dx + dy * dy;
                    if (lineHitsPlayer(probe)) {
                        const double t = l2 > 0 ? std::clamp(((player.x - leg.x0) * dx + (player.y - leg.y0) * dy) / l2, 0.0, 1.0) : 0.0;
                        playerAlong = walked + std::sqrt(l2) * t;
                        break;
                    }
                    walked += std::sqrt(l2);
                }
                if (carAlong < playerAlong) {
                    enemyRound_ = true;   // (a car their round blows up: the men its blast kills are nobody's kill)
                    bulletHitsCar(bullet, path, eh0);
                    enemyRound_ = false;
                    continue;
                }
            }
        }
        // A squad mate in the way before you takes the round (#154): reduced, never lethal, and it stops there.
        Enemy* ally = nullptr;
        {
            for (const BulletLeg& leg : path.legs) {
                const Bullet probe = alongLeg(bullet, leg);
                const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0, l2 = dx * dx + dy * dy;
                auto along = [&](double x, double y) { return l2 > 0 ? ((x - leg.x0) * dx + (y - leg.y0) * dy) / l2 : 0.0; };
                double best = 2.0;
                for (Enemy& o : enemies) {
                    if (o.dead || o.surrendered || o.id == bullet.shooter || dormant(o) || std::fabs(bullet.height01 - standZ(o) - 0.52) > 0.45
                            || !lineHits(probe, o)) {
                        continue;
                    }
                    const double t = along(o.x, o.y);
                    if (t < best) {
                        best = t;
                        ally = &o;
                    }
                }
                const bool playerHere = lineHitsPlayer(probe);
                if (ally && playerHere && along(player.x, player.y) < best) {
                    ally = nullptr;   // you are nearer along this stretch: yours as before
                }
                if (ally || playerHere) {
                    break;
                }
            }
        }
        // Glass, walls and holes along the way: only those before the squad mate when one takes the round.
        const double sx = path.legs.empty() ? bullet.px : path.legs.front().x0, sy = path.legs.empty() ? bullet.py : path.legs.front().y0;
        const double allyD = ally ? std::hypot(ally->x - sx, ally->y - sy) : 1e18;
        auto beforeAlly = [&](double x, double y) { return std::hypot(x - sx, y - sy) < allyD; };
        for (const BulletPath::Glass& gl : path.glass) {
            if (beforeAlly(gl.x, gl.y)) breakPane(gl.key, gl.x, gl.y);
        }
        for (const BulletPath::Struck& st : path.struck) {
            if (!beforeAlly(st.x, st.y)) continue;
            enemyRound_ = true;   // (a barrel or parked car their round blows up: not your kills)
            damageWall(st.wall, st.damage, st.x, st.y, true);
            enemyRound_ = false;
            const bool restsHere = !ally && path.stopped && std::hypot(bullet.x - st.x, bullet.y - st.y) < 4;
            if (!restsHere && !holeCovered(path, st.x, st.y)) {   // the stopped round's decal is made below
                addBulletHole(st.x, st.y, st.h01, st.wall);
            }
        }
        bool firstHole = true;
        for (const BulletPath::Hole& hole : path.holes) {
            if (!beforeAlly(hole.x, hole.y)) continue;
            addBulletHole(hole.x, hole.y, hole.h01, hole.wall);
            if (firstHole && !bullet.flashed) {   // one flash a round, where it first strikes
                Impact holeImpact(hole.x, hole.y);
                holeImpact.height01 = hole.h01;
                impacts.push_back(holeImpact);
                impactSound(hole.x, hole.y, impactMatAt(hole.wall, hole.x, hole.y));
                bullet.flashed = true;
            }
            firstHole = false;
        }
        if (ally) {
            const bool wasDown = ally->health <= 1.0;
            ally->health = std::max(std::min(ally->health, 1.0), ally->health - bullet.damage * bal::FRIENDLY_FIRE_MUL);
            ally->flash = 0.12;
            ally->stun = std::max(ally->stun, 0.12);
            spillBlood(ally->x, ally->y, ally->x - std::cos(bullet.angle) * 100, ally->y - std::sin(bullet.angle) * 100, 1.0, false);
            if (!wasDown && ally->voiceCd <= 0.5) {
                enemyCry(*ally, sfx.pain, false, 0.85, 1200, 0.95 + fxRand.nextDouble() * 0.1);
                ally->voiceCd = std::max(ally->voiceCd, 0.8);
            }
            createHitParticles(ally->x, ally->y, bullet.height01);   // (a body: no wall flash, #123)
            continue;
        }
        bool hitsPlayer = false;
        for (const BulletLeg& leg : path.legs) {
            const Bullet probe = alongLeg(bullet, leg);
            if (lineHitsPlayer(probe)) {
                hitsPlayer = true;
                break;
            }
        }

        // A round that goes by close but misses: the crack of it passing, and it rattles you (suppression).
        if (!hitsPlayer && !bullet.whizzed) {
            double best = bal::BULLET_WHIZ_RANGE, bx = 0, by = 0;
            for (const BulletLeg& leg : path.legs) {
                const double dx = leg.x1 - leg.x0, dy = leg.y1 - leg.y0, l2 = dx * dx + dy * dy;
                const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((player.x - leg.x0) * dx + (player.y - leg.y0) * dy) / l2)) : 0.0;
                const double cx = leg.x0 + t * dx, cy = leg.y0 + t * dy;
                const double d = std::hypot(player.x - cx, player.y - cy);
                if (d < best) {
                    best = d;
                    bx = cx;
                    by = cy;
                }
            }
            if (best < bal::BULLET_WHIZ_RANGE) {
                bullet.whizzed = true;
                if (player.health > 0) {
                    const bool isSniper = bullet.speed > 2000;
                    const double closeness = 1.0 - std::max(0.0, best / bal::BULLET_WHIZ_RANGE);
                    const double relBearing = normAng(std::atan2(by - player.y, bx - player.x) - player.angle);
                    suppressionLevel = suppression::add(suppressionLevel, suppression::fromMiss(best, isSniper ? bal::SUPPRESS_SNIPER : 1.0));
                    addTrauma(camfeel::State::nearMissTrauma(closeness, isSniper));
                    camFeel_.nearMiss(closeness, relBearing, isSniper);
                }
                if (audio.valid(sfx.bulletWhiz)) {
                    playAt(sfx.bulletWhiz, bx, by, 0.9, 600, 0.9 + fxRand.nextDouble() * 0.25);
                }
            }
        }
        if (!hitsPlayer && path.stopped) {
            // Enemy fire chews up cover the same as yours: a hole and a spray of chips where it struck (#128).
            if (!bullet.flashed) {
                Impact wallImpact(bullet.x, bullet.y);
                wallImpact.height01 = bullet.height01;
                impacts.push_back(wallImpact);
                impactSound(bullet.x, bullet.y, impactMatAt(path.stopWall, bullet.x, bullet.y));
            }
            addBulletHole(bullet.x, bullet.y, bullet.height01, path.stopWall);
            createWallDebris(bullet.x, bullet.y, bullet.height01, path.stopWall, bullet.angle + kPi);
            continue;
        }
        if (hitsPlayer) {
            bool wasAlive = player.health > 0;
            const double taken = bullet.damage * (1.0 - profile_.armor());
            player.health = std::max(0.0, player.health - taken);
            if (wasAlive) {
                playerHurt(taken, bullet.angle + kPi, true);   // (rounds into a body already down: nothing)
            }
            // (No impact flash on you: the blood on the lens says it, #123.)
            if (wasAlive && player.health <= 0) {
                deathCause = "SHOT";
                for (Enemy& e : enemies) {
                    if (!e.dead && e.canSee) {
                        enemyVoice(e, Voice::TargetDown, true);
                        break;
                    }
                }
            }
            continue;
        }
        enemyBullets[keep++] = bullet;
    }
    enemyBullets.erase(enemyBullets.begin() + static_cast<std::ptrdiff_t>(keep), enemyBullets.end());

    // ---- ragdolls ----
    if (groundBelow()) {
        // The ground floor is not run while you are upstairs, but a soldier shot down there from a window still
        // falls, and his hit flash fades.
        for (Enemy& enemy : levels[0].enemies) {
            enemy.hitT = std::max(0.0, enemy.hitT - dt);
            enemy.flash = std::max(0.0, enemy.flash - dt);
            if (enemy.dead) {
                enemy.deathT = std::min(13.0, enemy.deathT + dt);
                stepBody(enemy, dt, &levels[0]);
            }
        }
    }
    for (Enemy& enemy : enemies) {
        if (!enemy.dead) {
            continue;
        }
        enemy.deathT += dt;
        stepBody(enemy, dt);
    }
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
                                 [](const Enemy& en) { return en.dead && en.deathT > en.bodyLife; }),
                  enemies.end());
}

// The world a body falls in, read from a floor's walls: the one being played (the Game itself) or a stored one
// (Game::LevelData), which keep their walls under the same names. Mirrors supportAt (what you can stand on) and
// isFree / wallsIntersect (what you cannot pass).
template <class L>
struct BodyWorld : rag::World {
    const L& l;
    explicit BodyWorld(const L& level) : l(level) {}
    int cell(double v, int n) const {
        const int c = static_cast<int>(std::floor(v / GRID_CELL));
        return c < 0 ? 0 : (c >= n ? n - 1 : c);
    }
    template <class F>
    void wallsAt(double x, double y, double m, F&& f) const {
        if (l.gridStart.empty()) {
            return;
        }
        for (int cy = cell(y - m, l.gridH); cy <= cell(y + m, l.gridH); cy++) {
            for (int cx = cell(x - m, l.gridW); cx <= cell(x + m, l.gridW); cx++) {
                const size_t k = raymath::gridIndex(cx, cy, l.gridW);
                for (int j = l.gridStart[k]; j < l.gridStart[k + 1]; j++) {
                    const int i = l.gridItems[j];
                    if (x - m < l.wallX1[i] && x + m > l.wallX0[i] && y - m < l.wallY1[i] && y + m > l.wallY0[i]) {
                        f(i);
                    }
                }
            }
        }
    }
    double floorAt(double x, double y) const override {
        double top = 0;
        wallsAt(x, y, 2, [&](int i) {
            const double h = l.wallHeight[i];
            if (h > 0 && h <= bal::PERCH_MAX && !(l.wallTint[i] & (kTintStep | kTintVoid))) {
                top = std::max(top, h);
            }
        });
        return top * WALL_WORLD_HEIGHT;
    }
    bool solid(double x, double y, double z) const override {
        const double h = std::max(0.0, z) / WALL_WORLD_HEIGHT;
        bool hit = false;
        wallsAt(x, y, 1, [&](int i) {
            hit = hit || (l.wallHeight[i] >= h && !(l.wallTint[i] & kTintStep));
        });
        if (hit) {
            return true;
        }
        for (const Game::DoorBox& door : l.doorBoxes) {
            if (door.solid && x > door.r.x - 1 && x < door.r.x + door.r.width + 1 && y > door.r.y - 1
                && y < door.r.y + door.r.height + 1) {
                return true;
            }
        }
        return false;
    }
};

void Game::stepBody(Enemy& enemy, double dt, const LevelData* level) {
    if (!enemy.rag.active || enemy.rag.asleep) {
        return;
    }
    // Floors are run in chunks (simulateOtherFloors): step a long dt in pieces so the body does not fall slowly.
    for (double left = dt; left > 1e-9 && !enemy.rag.asleep; left -= 1.0 / 15) {
        const double d = std::min(left, 1.0 / 15);
        if (level != nullptr) {
            enemy.rag.step(d, BodyWorld<LevelData>(*level));
        } else {
            enemy.rag.step(d, BodyWorld<Game>(*this));
        }
    }
    enemy.x = enemy.rag.pelvis().x;
    enemy.y = enemy.rag.pelvis().y;
}

bool Game::paneHasPiece(int pane, double u, double v, double age) {
    // Nine pieces (3 across, 3 down); each falls out at its own moment in the first half second.
    const int col = std::max(0, std::min(2, static_cast<int>(u * 3)));
    const int row = std::max(0, std::min(2, static_cast<int>(v * 3)));
    const uint32_t h = materialNoise(pane * 31 + col, row * 17 + 5);
    const double when = 0.04 + 0.5 * ((h >> 12) & 1023) / 1023.0;
    return age < when;
}

void Game::updateEffects(double dt) {
    // Glass that is breaking: more shards come away, and a tinkle, as each stage lets go.
    for (auto it = paneAge.begin(); it != paneAge.end();) {
        const double before = it->second;
        it->second += dt;
        for (double stageT : {0.14, 0.3, 0.46}) {
            if (before < stageT && it->second >= stageT) {
                const int wall = it->first / 64, pane = it->first % 64;
                if (wall < 0 || wall >= static_cast<int>(walls.size())) {
                    continue;
                }
                const IRect& r = walls[static_cast<size_t>(wall)];
                const double along = windows::paneCentre(windowRow(wall), pane);
                const double px = r.width >= r.height ? along : r.x + r.width / 2.0;
                const double py = r.width >= r.height ? r.y + r.height / 2.0 : along;
                for (int k = 0; k < 7; k++) {
                    const double a = rand.nextDouble() * kPi * 2;
                    const double sp = 30 + rand.nextDouble() * 110;
                    Particle p(px, py, std::cos(a) * sp, std::sin(a) * sp, 0.4 + rand.nextDouble() * 0.4,
                               RGBA(190 + rand.nextInt(50), 222 + rand.nextInt(30), 240, 210), 2 + rand.nextInt(3));
                    p.vz = -0.4 - rand.nextDouble() * 0.6;
                    p.height01 = windows::kHigh - rand.nextDouble() * (windows::kHigh - windows::kLow);
                    p.solid = true;
                    p.gravity = 2.8;
                    particles.push_back(p);
                }
                if (std::hypot(px - player.x, py - player.y) < 1500) {
                    glassSound(px, py);
                }
            }
        }
        it = it->second > 0.7 ? paneAge.erase(it) : std::next(it);
    }
    for (SpentStreak& streak : spentStreaks) {
        streak.age += dt;
    }
    spentStreaks.erase(std::remove_if(spentStreaks.begin(), spentStreaks.end(),
                                      [](const SpentStreak& s) { return s.age >= s.life; }),
                       spentStreaks.end());

    for (Impact& impact : impacts) {
        impact.age += dt;
    }
    impacts.erase(std::remove_if(impacts.begin(), impacts.end(),
                                 [](const Impact& i) { return i.age > 0.25; }),
                  impacts.end());

    for (Particle& p : particles) {
        p.age += dt;
        if (p.dust) {   // a dust puff drifts to a stop in the air
            p.vx *= 1 - ease60(dt, 3);
            p.vy *= 1 - ease60(dt, 3);
        }
        const double ox = p.x, oy = p.y;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        // A droplet that meets a wall (or a prop taller than it is high) stops against it and runs down this side:
        // it used to fly on through and stain the floor of the next room.
        // (los treats a line under 1 unit as clear, and a slow droplet moves less than that in a frame: it crept
        // into the wall unchecked and on through it. So the check looks at least 2 units ahead along the step.)
        const double hNow = std::max(0.02, std::min(0.98, p.height01));
        const double step = std::hypot(p.x - ox, p.y - oy);
        const double reach = step > 1e-9 ? std::max(step, 2.0) / step : 0.0;
        if ((p.blood || p.solid) && step > 1e-9 && !los(ox, oy, ox + (p.x - ox) * reach, oy + (p.y - oy) * reach, hNow)) {
            if (p.blood) {
                p.x = ox;
                p.y = oy;
                p.vx = p.vy = 0;
            } else {
                // solid debris bounces off the wall: work out which axis ran into it and reflect that one
                const bool hitX = !los(ox, oy, ox + (p.x - ox) * reach, oy, hNow);
                const bool hitY = !los(ox, oy, ox, oy + (p.y - oy) * reach, hNow);
                p.x = ox;
                p.y = oy;
                if (hitX || !hitY) p.vx = -p.vx * 0.3;
                if (hitY || !hitX) p.vy = -p.vy * 0.3;
            }
        }
        p.vz -= p.gravity * dt;
        p.height01 += p.vz * dt;
        if (p.blood || p.solid) {
            const double ground = p.floorAt == 0 ? slopeHeightAt(p.x, p.y) : p.floorAt;
            if (p.blood && p.height01 <= ground + 0.03) {
                p.age = p.life;   // landed: gone as a droplet, left as a stain
                if (p.floorAt == 0) {
                    stainBlood(p.x, p.y, 2);
                }
            } else if (p.solid && p.height01 > ground - 0.25 && landSolid(p, ground) && particles.size() <= 600) {
                p.life = std::max(p.life, p.age + 0.7);   // rests on the floor a moment before it fades
            }
        }
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
                                   [](const Particle& p) { return p.age >= p.life; }),
                    particles.end());
    for (Fireball& f : fireballs) {
        f.t += dt;
    }
    fireballs.erase(std::remove_if(fireballs.begin(), fireballs.end(), [](const Fireball& f) { return f.t > blastfx::LIFE; }),
                    fireballs.end());
    trauma = std::max(0.0, trauma - dt * bal::TRAUMA_DECAY);
    if (trauma < 1e-3) {
        trauma = 0;
    }
}

// The bolt stroke after a shot: lift, back (the case flies out), forward, down. It runs only with the rifle up in
// hand; a swap, a reload, a sprint or a melee swing stops it, and it starts over when the gun is back.
// A spent case from the ejection port of the gun in hand, thrown the gun's own way (effects/Brass.h), in view space.
void Game::ejectCase(double r1, double r2) {
    const brass::Port port = brass::port(player.slotWeapon[player.weapon]);
    if (port.kind == brass::Kind::None || thirdPerson) {
        return;
    }
    const gunmodel::Result& gun = heldGun();
    const m3::Xform xf = viewmodelPose(gun);
    m3::V3 at = gun.eject;
    if (!std::isnan(port.portZ)) at.z = port.portZ * 0.01;
    if (!std::isnan(port.portY)) at.y = port.portY * 0.01;
    const m3::V3 from = xf.apply(at);
    const m3::V3 dir = m3::normalized(xf.r.mul({port.dx, port.dy, port.dz}));
    brassYaw_ = player.angle;
    brassPitch_ = player.pitch;
    brass_.spawn(port.kind, from.x, from.y, from.z, dir.x, dir.y, dir.z, port.speed, r1, r2, std::fmod(r1 * 7.31 + r2 * 3.7, 1.0));
}

void Game::updateBolt(double dt) {
    if (!boltCycling()) {
        boltT = 0;
        return;
    }
    if (player.reloading || player.holstered || utilEquipped || medEquipped || meleeEquipped || player.meleeT > 0
        || player.healT > 0 || player.health <= 0) {
        boltT = 0;
        boltStage = 0;
        return;
    }
    if (boltT == 0) {
        boltT = -bal::BOLT_DELAY;   // the recoil settles first (and a restarted stroke starts from the top)
        boltStage = 0;
    }
    boltT += dt;
    const double u = boltT / bal::BOLT_CYCLE;
    if (boltStage == 0 && u > 0.02) {
        boltStage = 1;
        playLocal(sfx.magClick, 0.35, 1.35);   // the handle turned up
    }
    if (boltStage == 1 && u > 0.42) {
        boltStage = 2;
        playLocal(sfx.shotgunPump, 0.5, 1.3);  // drawn back: the spent case comes out
        const double r1 = rand.nextDouble(), r2 = rand.nextDouble();
        ejectCase(r1, r2);
    }
    if (boltStage == 2 && u > 0.72) {
        boltStage = 3;
        playLocal(sfx.magClick, 0.45, 1.0);    // home and locked
    }
    if (u >= 1.0) {
        boltOwed[player.weapon] = false;
        boltT = 0;
        boltStage = 0;
    }
}

namespace {
double boltStep(double t, double a, double b, double v0, double v1) {
    if (t <= a) return v0;
    if (t >= b) return v1;
    const double f = (t - a) / (b - a);
    return v0 + (v1 - v0) * f * f * (3 - 2 * f);
}
} // namespace

// Where the bolt is in its stroke: lifted 0..1 and drawn back in cm.
double Game::boltLift() const {
    if (!boltCycling() || boltT <= 0) {
        return 0;
    }
    const double u = boltT / bal::BOLT_CYCLE;
    return boltStep(u, 0.0, 0.16, 0, 1) * (1.0 - boltStep(u, 0.74, 0.9, 0, 1));
}

double Game::boltBack() const {
    if (!boltCycling() || boltT <= 0) {
        return 0;
    }
    const double u = boltT / bal::BOLT_CYCLE;
    return bal::BOLT_TRAVEL * boltStep(u, 0.16, 0.42, 0, 1) * (1.0 - boltStep(u, 0.46, 0.72, 0, 1));
}

// Recoil, ejected shell, procedural bob and sway.
void Game::updateViewmodel(double dt) {
    muzzle = std::max(0.0, muzzle - dt * 6.0);
    equipAnim += ((utilEquipped || medEquipped || meleeEquipped ? 1.0 : 0.0) - equipAnim) * ease60(dt, 10.0);
    // Sprinting carries the gun low; out of it the gun takes the weapon's sprint-to-fire time to come up (#132).
    if (player.sprinting) {
        sprintRecoverT = loadout::sprintToFire(player.slotWeapon[player.weapon]);
    } else {
        sprintRecoverT = std::max(0.0, sprintRecoverT - dt);
    }
    swapT = std::max(0.0, swapT - dt);
    if (sprintShotQueued) {
        // The pull waits for the gun to come up, and only while it is still the same pull: let go, sprint again,
        // change guns, reload, or take something else in hand, and it is gone.
        const bool held = queuedSpace ? input.spaceHeld : input.fireHeld;
        if (!held || player.sprinting || queuedWeapon != player.weapon || utilEquipped || medEquipped || meleeEquipped
                || player.holstered || player.reloading || player.health <= 0) {
            sprintShotQueued = false;
        } else if (sprintRecoverT <= 0 && swapT <= 0) {
            sprintShotQueued = false;
            if (queuedSpace) {
                pressSpaceTrigger();
            } else {
                pressTrigger();
            }
        }
    }
    if (!sprintPoseHold) {
        const double up = loadout::sprintToFire(player.slotWeapon[player.weapon]);
        sprint01 = player.sprinting ? std::min(1.0, sprint01 + dt / 0.15)
                                    : std::min(sprint01, up > 0 ? sprintRecoverT / up : 0.0);
    }
    if (gDown) {
        gDownT += dt;
        // Held too long: the cooked frag or flashbang goes off in your hand (#166).
        if (utilEquipped && cookable(player.utilSel) && gDownT >= loadout::utilDef(player.utilSel).fuse
                && player.util[player.utilSel] > 0 && throwT <= 0) {
            const size_t before = grenades.size();
            throwUtility();   // (it leaves with the fuse at its end, so it goes off where it is)
            if (grenades.size() > before) {   // (only the one just thrown)
                Grenade& g = grenades.back();
                g.x = player.x;
                g.y = player.y;
                g.vx = g.vy = 0;
                g.vh = 0;
                g.fuse = 0;
            }
        }
    }
    updateTrajectory();
    updateBolt(dt);
    if (pumpT > 0) {
        pumpT -= dt;
        if (!pumpSoundDone && pumpT < wdef().fireDelay * 0.55) {
            pumpSoundDone = true;
            playLocal(sfx.shotgunPump, 0.7);
            ejectCase(fxRand.nextDouble(), fxRand.nextDouble());   // the spent shell comes out with the pump
        }
    }
    throwT = std::max(0.0, throwT - dt);
    loadout::recoilSpring(player.slotWeapon[player.weapon]).step(recoil, recoilV, dt);
    recoilPitch *= std::max(0.0, 1 - dt * 7);
    // Recoil kicks the view up briefly, then settles.
    player.pitch += recoilPitch * dt * 2.0;
    climbed += recoilPitch * dt * 2.0;
    player.angle += recoilYawV * dt * 2.0;
    climbedYaw += recoilYawV * dt * 2.0;
    recoilYawV *= std::max(0.0, 1 - dt * 7);
    // Let go of the trigger and the muzzle settles part of the way back down.
    sinceShot += dt;
    if (sinceShot > bal::BLOOM_HOLD) {
        bloom *= std::exp(-bal::BLOOM_DECAY * dt);   // the trigger rests: the cone closes again
    }
    if (sinceShot > 0.3 && climbed > 0) {
        const double back = std::min(climbed, climbed * dt * 1.8 + dt * 0.01);
        player.pitch -= back * 0.6;
        climbed -= back;
    }
    if (sinceShot > 0.3 && climbedYaw != 0) {   // and the sideways kick drifts back the same way
        const double m = std::fabs(climbedYaw);
        const double back = std::min(m, m * dt * 1.8 + dt * 0.01) * (climbedYaw > 0 ? 1.0 : -1.0);
        player.angle -= back * 0.6;
        climbedYaw -= back;
    }
    player.pitch = std::max(-pitchMax(), std::min(pitchMax(), player.pitch));
    slideKick = std::max(0.0, slideKick - dt * 5);
    // The cases in the air fall, and swing against the camera's turn so they stay put in the world. They bounce on
    // the floor, the eye's height in metres above it (world units are 43 to the metre).
    brass_.step(dt, player.pitch, normAng(player.angle - brassYaw_), player.pitch - brassPitch_,
                eyeFrac() * WALL_WORLD_HEIGHT / 43.0);
    brassYaw_ = player.angle;
    brassPitch_ = player.pitch;

    double currentSpeed = std::hypot(velX, velY);
    {
        // Match the foot sweep to distance travelled at the current pace.
        const double run = player.sprinting ? std::clamp((currentSpeed / std::max(1.0, player.speed) - .6) / .5, 0., 1.) : 0.;
        const double face = player.angle - orbitYaw;
        const double ahead = std::cos(face) * velX + std::sin(face) * velY;
        gait += dt * gaitRate(currentSpeed, run) * (.52 / (.52 - .2 * player.crouchAmount)) * (ahead < -0.3 * currentSpeed ? -1 : 1);
    }
    // A complete lateral sway spans two footfalls. The downward dip peaks as each step sounds.
    const double phase = (player.stepAccum + (player.alternateStep ? 1 : 0)) * kPi;
    const double amplitude = std::min(1.35, currentSpeed / bal::WALK_SPEED) * (stairTread > 0 ? bal::STAIR_BOB : 1.0);
    gunBobX.follow(std::sin(phase) * 7 * amplitude, 34, dt);
    bobX = gunBobX.x;
    const double dip = std::cos(phase);
    // Spring the envelope so the vertical peak stays on the audible footfall.
    gunBobY.follow(5 * amplitude, 32, dt);
    bobY = dip * dip * gunBobY.x;
    gunKick.follow(recoil, 38, dt);
    const double forward = std::cos(player.angle) * velX + std::sin(player.angle) * velY;
    gunDrive.follow(std::clamp(forward / bal::WALK_SPEED, -1., 1.), 18, dt);
    swayX *= 1 - ease60(dt, 6);
    swayY *= 1 - ease60(dt, 6);
    {
        // Muzzle against a wall: the gun comes back and down, quickly in, more slowly out (#221).
        const double want = std::clamp(1.0 - (gunReach() - bal::GUN_TUCK_CLEAR) / (52.0 - bal::GUN_TUCK_CLEAR), 0.0, 1.0);
        gunTuck += (want - gunTuck) * ease60(dt, want > gunTuck ? 18.0 : 7.0);
    }
    {
        // Exact underdamped return. Both axes share the same decay and phase.
        constexpr double k = bal::GUN_SWAY_SPRING;
        static_assert(bal::GUN_SWAY_DAMP < 1);
        const double decay = bal::GUN_SWAY_DAMP * std::sqrt(k);
        const double omega = std::sqrt(k - decay * decay);
        const double envelope = std::exp(-decay * dt);
        const double c = envelope * std::cos(omega * dt), s = envelope * std::sin(omega * dt) / omega;
        const auto settle = [&](double& angle, double& velocity) {
            const double start = angle;
            angle = c * start + s * (velocity + decay * start);
            velocity = c * velocity - s * (k * start + decay * velocity);
        };
        settle(swayYaw, swayYawV);
        settle(swayPitch, swayPitchV);
        // Stepping sideways tilts the gun toward the step.
        const double side = -std::sin(player.angle) * velX + std::cos(player.angle) * velY;
        const double want = std::clamp(side / bal::WALK_SPEED, -1.0, 1.0) * bal::GUN_STRAFE_ROLL;
        gunRoll.follow(want, 19, dt);
        strafeRoll = gunRoll.x;
    }
}

// ============================================================
// PARTICLES
// ============================================================

// A round into a body (#123): a short grey-brown puff of torn cloth and a few fibres, never sparks or the wall's
// flash. With gore on the blood itself comes from spillBlood (damageEnemy).
void Game::createHitParticles(double x, double y, double height01) {
    for (int i = 0; i < 4; i++) {
        const double a = fxRand.nextDouble() * kPi * 2, sp = 30 + fxRand.nextDouble() * 70;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.25 + fxRand.nextDouble() * 0.2,
                   RGBA(95 + fxRand.nextInt(30), 85 + fxRand.nextInt(25), 70 + fxRand.nextInt(20)), 2);
        p.vz = 0.3 + fxRand.nextDouble() * 0.5;
        p.height01 = height01;
        particles.push_back(p);
    }
    Particle puff(x, y, 0, 0, 0.6, RGBA(120, 110, 95), 7);
    puff.dust = true;
    puff.height01 = height01;
    particles.push_back(puff);
}

// A round into the ground throws a spray by what the floor is made of: soil clods and a tall dust puff on grass or
// gravel, grey chips and a pale puff on concrete or tile, a vertical splash from a puddle, sparks from metal and a
// small puff from wood or carpet. `ground` is the floor height there and `back` is the way the round came from.
void Game::createGroundSpray(double x, double y, double ground, double back) {
    if (particles.size() > 600) {
        return;
    }
    const double h = ground + 0.01;
    auto dir = [&]() { return back + (fxRand.nextDouble() - 0.5) * 1.8; };
    auto bit = [&](Fragment fragment, double speedLo, double speedHi, double lifeLo, double lifeHi, RGBA col, int size,
                   double vzLo, double vzHi, double gravity) {
        const double a = dir(), sp = speedLo + fxRand.nextDouble() * (speedHi - speedLo);
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, lifeLo + fxRand.nextDouble() * (lifeHi - lifeLo), col, size);
        p.fragment = fragment;
        p.gravity = gravity;
        p.solid = fragment != Fragment::Water;
        p.spark = fragment == Fragment::Spark;
        p.vz = vzLo + fxRand.nextDouble() * (vzHi - vzLo);
        p.height01 = h;
        particles.push_back(p);
    };
    auto puff = [&](RGBA col, int size, double life, double vz) {
        const double a = dir();
        Particle p(x + std::cos(a) * 4, y + std::sin(a) * 4, std::cos(a) * 18, std::sin(a) * 18, life, col, size);
        p.vz = vz;
        p.height01 = h;
        p.dust = true;
        particles.push_back(p);
    };
    switch (surfaceAt(x, y)) {
        case Surface::Grass:
        case Surface::Gravel: {
            const int clods = 5 + fxRand.nextInt(3);
            for (int i = 0; i < clods; i++) {
                bit(Fragment::Stone, 30, 120, 0.5, 0.8,
                    RGBA(105 + fxRand.nextInt(40), 78 + fxRand.nextInt(30), 46 + fxRand.nextInt(22)), 2 + fxRand.nextInt(2),
                    0.6, 1.2, 2.8);
            }
            puff(RGBA(148, 130, 98), 12, 1.1, 0.32);
            break;
        }
        case Surface::Concrete:
        case Surface::Tile: {
            const int chips = 3 + fxRand.nextInt(2);
            for (int i = 0; i < chips; i++) {
                const int g = 150 + fxRand.nextInt(40);
                bit(Fragment::Stone, 50, 170, 0.3, 0.55,
                    RGBA(g, g - 4 + fxRand.nextInt(8), g - 12 + fxRand.nextInt(8)), 2, 0.4, 1.0, 3.6);
            }
            puff(RGBA(205, 200, 188), 7, 0.8, 0.15);
            break;
        }
        case Surface::Puddle: {
            const int drops = 8 + fxRand.nextInt(3);
            for (int i = 0; i < drops; i++) {
                const double a = fxRand.nextDouble() * kPi * 2;
                const double sp = 10 + fxRand.nextDouble() * 30;
                Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.55 + fxRand.nextDouble() * 0.25,
                           RGBA(200 + fxRand.nextInt(30), 222 + fxRand.nextInt(20), 240), 2);
                p.fragment = Fragment::Water;
                p.gravity = 3.6;
                p.vz = 1.0 + fxRand.nextDouble() * 0.6;
                p.height01 = h;
                particles.push_back(p);
            }
            break;
        }
        case Surface::Metal: {
            const int sparks = 2 + fxRand.nextInt(2);
            for (int i = 0; i < sparks; i++) {
                bit(Fragment::Spark, 120, 280, 0.12, 0.25,
                    RGBA(255, 220 + fxRand.nextInt(30), 140 + fxRand.nextInt(60)), 2, 0.4, 1.0, 3.6);
            }
            break;
        }
        case Surface::Wood:
            puff(RGBA(170, 140, 100), 6, 0.7, 0.2);
            break;
        case Surface::Carpet:
        default:
            puff(RGBA(160, 150, 135), 5, 0.6, 0.15);
            break;
    }
}

// What a round knocks out of a surface (#121): stone and plaster chip and leave a dust puff, wood splinters, metal
// sparks, soft cover sheds fibre, water splashes. `wall` names the surface (-1: plain concrete); `back` is the
// direction the round came from (NaN: anywhere), and the debris sprays into a cone that way, never into the wall.
void Game::createWallDebris(double x, double y, double height01, int wall, double back) {
    enum Kind { STONE, WOOD, METAL, SOFT, WATER };
    constexpr Fragment fragments[] = {Fragment::Stone, Fragment::Splinter, Fragment::Spark,
                                      Fragment::Fibre, Fragment::Water};
    WallMat mat = WallMat::Concrete;
    if (wall >= 0 && static_cast<size_t>(wall) < wallMat.size()) {
        mat = wallMat[static_cast<size_t>(wall)];
    }
    Kind kind = STONE;
    switch (mat) {
        case WallMat::Container: case WallMat::Car: case WallMat::Barrel: case WallMat::Dumpster: case WallMat::Lamp:
        case WallMat::Cooler: case WallMat::Rack: case WallMat::Desk:
            kind = METAL;
            break;
        case WallMat::Crate: case WallMat::Tree:
            kind = WOOD;
            break;
        case WallMat::Cardboard: case WallMat::Sandbag: case WallMat::Hedge:
            kind = SOFT;
            break;
        case WallMat::Water:
            kind = WATER;
            break;
        default:
            break;
    }
    auto dir = [&]() {
        return std::isnan(back) ? fxRand.nextDouble() * kPi * 2 : back + (fxRand.nextDouble() - 0.5) * 1.8;
    };
    auto chip = [&](double speedLo, double speedHi, double lifeLo, double lifeHi, RGBA col, int size, double vz) {
        const double a = dir(), sp = speedLo + fxRand.nextDouble() * (speedHi - speedLo);
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, lifeLo + fxRand.nextDouble() * (lifeHi - lifeLo), col, size);
        p.fragment = fragments[kind];
        p.solid = kind != WATER;
        p.spark = kind == METAL;
        p.gravity = kind == SOFT ? 1.8 : kind == WATER ? 3.6 : 2.8;
        p.vz = vz * (0.5 + fxRand.nextDouble());
        p.height01 = height01;
        particles.push_back(p);
    };
    auto puff = [&](RGBA col, int size, double life) {
        const double a = dir();
        Particle p(x + std::cos(a) * 4, y + std::sin(a) * 4, std::cos(a) * 18, std::sin(a) * 18, life, col, size);
        p.vz = 0.05;
        p.height01 = height01;
        p.dust = true;
        particles.push_back(p);
    };
    switch (kind) {
        case METAL:
            for (int i = 0; i < 5; i++) {
                chip(150, 320, 0.12, 0.25, RGBA(255, 220 + fxRand.nextInt(30), 140 + fxRand.nextInt(60)), 2, 0.6);
            }
            break;
        case WOOD:
            for (int i = 0; i < 6; i++) {
                chip(60, 170, 0.35, 0.6, RGBA(150 + fxRand.nextInt(40), 105 + fxRand.nextInt(30), 60 + fxRand.nextInt(20)), 2 + fxRand.nextInt(2), 0.9);
            }
            puff(RGBA(170, 140, 100), 8, 0.8);
            break;
        case SOFT:
            for (int i = 0; i < 4; i++) {
                chip(40, 110, 0.3, 0.5, RGBA(150 + fxRand.nextInt(30), 140 + fxRand.nextInt(30), 110), 2, 0.6);
            }
            puff(RGBA(160, 150, 125), 12, 1.1);
            break;
        case WATER:
            for (int i = 0; i < 6; i++) {
                chip(40, 120, 0.3, 0.5, RGBA(190, 215, 235), 2, 1.4);
            }
            break;
        case STONE: {
            const RGBA base = mat == WallMat::Brick ? RGBA(165, 95, 70) : mat == WallMat::Rock ? RGBA(130, 120, 105)
                    : mat == WallMat::Plaster ? RGBA(215, 210, 195) : RGBA(170, 165, 150);
            for (int i = 0; i < 5; i++) {
                chip(50, 170, 0.3, 0.55, RGBA(std::min(255, base.r + fxRand.nextInt(30) - 15), std::min(255, base.g + fxRand.nextInt(30) - 15),
                                             std::min(255, base.b + fxRand.nextInt(20) - 10)), 2 + fxRand.nextInt(2), 0.9);
            }
            puff(RGBA(base.r, base.g, base.b), 11, 1.2);
            break;
        }
    }
}

void Game::shatterEveryOtherPane() {
    for (size_t i = 0; i < walls.size(); i++) {
        if (!isWindowWall(static_cast<int>(i))) {
            continue;
        }
        const windows::Row row = windowRow(static_cast<int>(i));
        for (int k = 0; k < row.count; k++) {
            if (row.has(k)) {
                brokenPanes.insert(static_cast<int>(i) * 64 + k * 2);
            }
        }
    }
}

// Damage wears a door down (rounds by their damage, melee, blasts); it bursts off its hinges at Door::kHitPoints.
void Game::damageDoor(int doorIdx, double units, double x, double y) {
    if (doorIdx < 0 || doorIdx >= static_cast<int>(doors.size())) {
        return;
    }
    Door& d = doors[static_cast<size_t>(doorIdx)];
    if (d.sealed || d.broken || !d.closed()) {
        return;
    }
    d.damage += static_cast<float>(units);
    if (units >= 2) {
        createWallDebris(x, y, 0.5);
    }
    if (d.damage + 1e-4f < d.hitPoints()) {
        return;
    }
    d.broken = true;
    d.barricaded = false;
    d.locked = false;
    d.opening = true;
    d.kicked = true;
    emitSound(d.centerX(), d.centerY(), 88, sound::Category::Door, -1, 0.8);
    for (int i = 0; i < 14; i++) {
        createWallDebris(d.centerX(), d.centerY(), 0.3 + rand.nextDouble() * 0.5);
    }
}

// A window pane shatters: shards, a tinkle, and a noise that draws attention.
void Game::breakPane(int key, double x, double y) {
    if (!brokenPanes.insert(key).second) {
        return;
    }
    paneAge[key] = 0.0;
    glassShards(x, y, nullptr);
    emitSound(x, y, 90, sound::Category::Impact, -1, 0.8);
    if (std::hypot(x - player.x, y - player.y) < 1800) {
        glassSound(x, y);
    }
}

void Game::glassShards(double x, double y, const double* height) {
    for (int i = 0; i < 16; i++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 40 + rand.nextDouble() * 160;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.5 + rand.nextDouble() * 0.5,
                   RGBA(185 + rand.nextInt(50), 220 + rand.nextInt(30), 240, 215), 2 + rand.nextInt(3));
        p.vz = -0.2 + rand.nextDouble() * 1.4;
        p.height01 = height ? *height : windows::kLow + rand.nextDouble() * (windows::kHigh - windows::kLow);
        p.solid = true;
        p.gravity = 2.8;
        particles.push_back(p);
    }
}

void Game::createMuzzleSmoke(double x, double y) {
    double angle = rand.nextDouble() * kPi * 2;
    double speed = 10 + rand.nextDouble() * 18;
    Particle p(x, y, std::cos(angle) * speed, std::sin(angle) * speed,
               0.3 + rand.nextDouble() * 0.2, RGBA(150, 150, 155, 70), 2 + rand.nextInt(2));
    p.vz = 0.5 + rand.nextDouble() * 0.5;
    p.height01 = 0.5;
    particles.push_back(p);
}
