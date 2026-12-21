#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

// ============================================================
// SECURITY CAMERAS
// ============================================================
//
// A few cameras hang high on interior walls, each panning back and forth. Standing in a camera's cone with a clear
// line, you fill its detection (faster close up, in the light, and moving about; slower crouched, in shadow or at
// night). Full, it beeps and calls the nearest soldiers with a rough position, like a radio call. A round or a blast
// puts a camera out for good.

void Game::buildCameras() {
    cams.clear();
    if (gridW < 3 || gridH < 3) {
        return;
    }
    struct Cand {
        double x, y, mount;
    };
    std::vector<Cand> cand;
    int cells = 0;
    for (int cy = 1; cy < gridH - 1; cy++) {
        for (int cx = 1; cx < gridW - 1; cx++) {
            const double x = cx * GRID_CELL + GRID_CELL / 2.0;
            const double y = cy * GRID_CELL + GRID_CELL / 2.0;
            const ZoneType z = zoneAt(x, y);
            if ((z != ZoneType::Interior && z != ZoneType::Warehouse && z != ZoneType::Basement) || !isFree(x, y, 20)) {
                continue;
            }
            cells++;
            bool nearDoor = false;
            for (const Door& d : doors) {
                nearDoor = nearDoor || std::hypot(d.centerX() - x, d.centerY() - y) < 90;
            }
            for (const Stair& st : stairs) {
                nearDoor = nearDoor || (x > st.rect.x - 70 && x < st.rect.x + st.rect.width + 70
                                        && y > st.rect.y - 70 && y < st.rect.y + st.rect.height + 70);
            }
            if (nearDoor) {
                continue;
            }
            for (int dir = 0; dir < 4; dir++) {
                const double mount = dir * kPi / 2;
                const double ux = std::cos(mount), uy = std::sin(mount);
                // Step back toward the wall behind it: the camera sits just off the surface.
                int k = 0;
                while (k < 12 && isFree(x - ux * (k + 1) * 4, y - uy * (k + 1) * 4, 6)) {
                    k++;
                }
                if (k >= 12 || k < 2) {
                    continue;   // no wall within reach behind it
                }
                const double px = x - ux * k * 4, py = y - uy * k * 4;
                if (!los(px, py, px + ux * 240, py + uy * 240, 0.7)) {
                    continue;   // it would stare at a wall
                }
                cand.push_back({px, py, mount});
            }
        }
    }
    if (cand.empty()) {
        return;
    }
    // The map as built is the seed: the same map always gets the same cameras (and no draw from the game's own
    // random stream is spent).
    uint64_t h = 1469598103934665603ull;
    for (const IRect& w : walls) {
        h = (h ^ static_cast<uint64_t>(static_cast<uint32_t>(w.x * 31 + w.y))) * 1099511628211ull;
    }
    Rng r(h ^ static_cast<uint64_t>(levelKind + 1) * 7919u);
    int want = 2 + cells / 110;
    if (compound.width > 0 && levelKind == 0) {
        want += 2;   // the walled compound is watched
    }
    if (levelKind != 0) {
        want = std::min(want, 3);
    }
    want = std::min(want, bal::CAM_MAX);
    for (int tries = 0; tries < 400 && static_cast<int>(cams.size()) < want; tries++) {
        const Cand& c = cand[static_cast<size_t>(r.nextInt(static_cast<int>(cand.size())))];
        bool ok = true;
        for (const SecurityCam& o : cams) {
            ok = ok && std::hypot(o.x - c.x, o.y - c.y) >= bal::CAM_SPACING;
        }
        if (!ok) {
            continue;
        }
        SecurityCam cam;
        cam.x = c.x;
        cam.y = c.y;
        cam.mount = c.mount;
        cam.phase = r.nextDouble() * kPi * 2;
        cam.aim = c.mount;
        cams.push_back(cam);
    }
}

// Whether the player is in this camera's view right now (in its cone, in range, a clear line), and if `rate` is
// given, how fast that fills its detection per second. The same things that help or hinder a soldier's sight
// count: shadow and weather shorten the range, crouching, shadow and the dark slow it, sprinting, a torch and
// firing speed it.
bool Game::camSees(const SecurityCam& c, double* rate) const {
    if (c.dead || player.health <= 0) {
        return false;
    }
    const double dx = player.x - c.x, dy = player.y - c.y;
    const double d = std::hypot(dx, dy);
    const bool lit = flashLevel > 0.3;
    const double shadow = darkness(player.x, player.y);
    const double range = bal::CAM_RANGE * envLook.sight * (lit ? bal::LIGHTNING_SIGHT_BOOST : 1.0)
            * (1.0 - bal::SHADOW_RANGE * shadow);
    if (d >= range) {
        return false;
    }
    const double rel = std::fabs(normAng(std::atan2(dy, dx) - c.aim));
    if (rel >= bal::CAM_FOV_HALF && d >= bal::CAM_NEAR_SENSE) {
        return false;
    }
    if (!sightLos(c.x, c.y, player.x, player.y, playerHeadHeight())) {
        return false;
    }
    if (rate != nullptr) {
        double vis = (1.0 - 0.6 * d / range) * envLook.detect * (lit ? 1.3 : 1.0) * (1.0 - bal::SHADOW_DETECT * shadow)
                * (1.0 - (player.jumpH > bal::MIST_TOP ? 0.0 : mistCover(c.x, c.y, player.x, player.y)));
        if (flashlightOn()) {
            vis *= 1.4;
        }
        if (bladeSneak()) {
            vis *= bal::VIS_CROUCH_BLADE;
        } else if (player.crouched) {
            vis *= bal::VIS_CROUCH;
        }
        if (player.sprinting) {
            vis *= bal::VIS_SPRINT;
        }
        if (timeNow - firedT < 0.3) {
            vis *= suppressedNow() ? bal::VIS_FIRING_SUPPRESSED : 1.0 + (bal::VIS_FIRING - 1.0) * wdef().firingVis;
        }
        *rate = vis / bal::CAM_DETECT_TIME;
    }
    return true;
}

void Game::updateCameras(double dt) {
    for (SecurityCam& c : cams) {
        if (c.dead) {
            continue;
        }
        c.cooldown = std::max(0.0, c.cooldown - dt);
        c.aim = c.fixed ? c.mount : c.mount + bal::CAM_SWEEP_HALF * std::sin(timeNow * bal::CAM_SWEEP_SPEED + c.phase);
        // The minimap marks a camera once you have had it in view, close enough to make out.
        if (!c.known && spawnGraceT <= 0) {
            const double dx = c.x - player.x, dy = c.y - player.y;
            if (std::hypot(dx, dy) < bal::CAM_MAP_SEEN_RANGE
                    && std::fabs(normAng(std::atan2(dy, dx) - player.angle)) < 0.9 && los(c.x, c.y, player.x, player.y, 0.7)) {
                c.known = true;
            }
        }
        double rate = 0;
        c.sees = spawnGraceT <= 0 && camSees(c, &rate);
        if (c.sees) {
            if (c.cooldown <= 0) {
                c.seen += rate * dt;
                if (c.seen >= 1.0) {
                    camAlarm(c);
                }
            }
        } else {
            c.seen = std::max(0.0, c.seen - bal::CAM_DECAY * dt);
        }
    }
}

// The camera has seen you: it beeps and the nearest soldiers get a rough idea where you are.
void Game::camAlarm(SecurityCam& c) {
    c.seen = 0;
    c.cooldown = bal::CAM_COOLDOWN;
    c.known = true;
    mission_.detections++;
    emitSound(c.x, c.y, bal::NOISE_CAMERA_BEEP, sound::Category::Impact, SOURCE_CAMERA, 0.4);   // (#863)
    if (!sfx.radioStatic.empty()) {
        playAt(pick(sfx.radioStatic), c.x, c.y, 0.7, 1800, 2.2);
    } else if (std::hypot(c.x - player.x, c.y - player.y) < 1800) {
        audio.playTone(1900, 140, 0.12);
    }
    radioCall({c.x, c.y}, {player.x, player.y}, -1, nullptr);
    addAlert(bal::CAM_ALERT_BAR);
}

// A round passing through (x0, y0)-(x1, y1) at `height01` hits a camera it passes close to. True if one was shot out.
bool Game::shootCamerasAlong(double x0, double y0, double x1, double y1, double height01) {
    if (height01 < bal::CAM_HIT_MIN_H || height01 > bal::CAM_HIT_MAX_H) {
        return false;
    }
    bool any = false;
    const double dx = x1 - x0, dy = y1 - y0;
    const double l2 = dx * dx + dy * dy;
    for (SecurityCam& c : cams) {
        if (c.dead) {
            continue;
        }
        const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((c.x - x0) * dx + (c.y - y0) * dy) / l2)) : 0.0;
        if (std::hypot(c.x - (x0 + t * dx), c.y - (y0 + t * dy)) < bal::CAM_HIT_RADIUS) {
            breakCamera(c);
            any = true;
        }
    }
    return any;
}

void Game::breakCamera(SecurityCam& c) {
    if (c.dead) {
        return;
    }
    c.dead = true;
    c.seen = 0;
    c.sees = false;
    for (int k = 0; k < 14; k++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 30 + rand.nextDouble() * 140;
        const bool spark = k < 8;
        Particle p(c.x, c.y, std::cos(a) * sp, std::sin(a) * sp, 0.3 + rand.nextDouble() * 0.5,
                   spark ? RGBA(255, 220 + rand.nextInt(35), 120) : RGBA(70, 74, 80, 220), 2 + rand.nextInt(3));
        p.vz = spark ? 0.1 + rand.nextDouble() * 0.6 : -0.6 - rand.nextDouble() * 0.5;
        p.height01 = bal::CAM_MOUNT_H;
        particles.push_back(p);
    }
    emitSound(c.x, c.y, 78, sound::Category::Impact, -1, 0.5);
    if (std::hypot(c.x - player.x, c.y - player.y) < 1800) {
        glassSound(c.x, c.y);
    }
}

void Game::breakCamerasNear(double x, double y, double radius) {
    for (SecurityCam& c : cams) {
        if (!c.dead && std::hypot(c.x - x, c.y - y) < radius && los(x, y, c.x, c.y, 0.7)) {
            breakCamera(c);
        }
    }
}
