#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

// How the player's profile dresses a soldier (third person and the character screen).
SoldierLook lookFromProfile(const Profile& p) {
    const cosmetics::UniformDef& u = cosmetics::uniform(p.uniform);
    SoldierLook look{u.uniform, u.uniformDark, u.pants, u.vest, u.helmet, u.gear, pal::Skin};
    look.helmetStyle = static_cast<int>(cosmetics::helmet(p.helmet).style);
    look.nvgType = p.nvg;
    look.skin = cosmetics::skinTone(p.skin);
    look.vest = cosmetics::vestStyleColor(p.vestStyle, u.vest);
    look.face = p.face;
    look.pack = p.pack;
    return look;
}

// ============================================================
// ENEMIES
// ============================================================

// Can any part of a body standing at (x, y) be seen from `from`? Lines go to the middle and to
// either side of it, so a pole in front of the middle does not hide the whole body.
bool Game::partlyVisible(Vec2 from, double x, double y) const {
    const double dx = x - from.x;
    const double dy = y - from.y;
    const double d = std::hypot(dx, dy);
    if (d < 1) {
        return true;
    }
    for (double off : {0.0, -13.0, 13.0, -26.0, 26.0}) {
        if (los(from.x, from.y, x - dy / d * off, y + dx / d * off)) {
            return true;
        }
    }
    return false;
}

// How far past the edge of the view a soldier's middle may be and still be drawn, because the body is wide on
// screen. Capped: close up the raw 40 / distance grows without limit, which kept bodies you had walked past
// (behind you) on the screen.
double Game::enemyWallHeight(double projScale, double depth) {
    return std::max(24.0, std::min(HEIGHT * 14.0, projScale / std::max(1.0, depth)));
}

namespace {
constexpr double kCorpseCullDist = 55;
}

double Game::enemyCullAngle(double distance) {
    return 0.2 + std::min(0.35, 40.0 / std::max(1.0, distance));
}

bool Game::bodyInLens(double screenX, double feetY, double height, double lensR) {
    const double nx = std::max(screenX - height * 0.9, std::min(WIDTH / 2.0, screenX + height * 0.9));
    const double ny = std::max(feetY - height * 1.08, std::min(HEIGHT / 2.0, feetY + height * 0.08));
    return std::hypot(nx - WIDTH / 2.0, ny - HEIGHT / 2.0) <= lensR * 1.02;
}

void Game::drawEnemies(Canvas& g) {
    struct Item {
        double distance;
        int screenX;
        const Enemy* enemy;
    };
    std::vector<Item> list;

    const Vec2 e = eye();
    const double fov = viewFov();
    for (const Enemy& enemy : enemies) {
        double dx = enemy.x - e.x;
        double dy = enemy.y - e.y;
        double distance = std::hypot(dx, dy);

        // Skip an enemy only if every part of them is behind a wall. A pole or a corner that hides
        // their middle must not hide the whole body, so look along several lines across their width;
        // restoreNearer then clips away exactly the pixels the scenery covers.
        if (distance <= 5 || !partlyVisible(e, enemy.x, enemy.y)) {
            continue;
        }
        // A body underfoot would be drawn enormous across the bottom of the view; drop it once it is that close.
        if (enemy.dead && distance < kCorpseCullDist) {
            continue;
        }
        double angle = normAng(std::atan2(dy, dx) - player.angle);
        // A body is wide on screen: keep one whose middle is just outside the view (see enemyCullAngle).
        if (std::fabs(angle) < std::min(1.4, fov / 2 + enemyCullAngle(distance))) {
            int sx = static_cast<int>(std::lround(screenXOfAngle(angle)));
            list.push_back({distance * std::cos(angle), sx, &enemy});
        }
    }

    // Far enemies first.
    std::sort(list.begin(), list.end(), [](const Item& a, const Item& b) { return a.distance > b.distance; });
    for (const Item& item : list) {
        drawOneEnemy(g, item.distance, item.screenX, *item.enemy);
    }
}

void Game::drawOneEnemy(Canvas& g, double distance, int screenX, const Enemy& enemy) {
    static const SoldierLook kLooks[3] = {
        // Woodland, desert, urban.
        {RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56), RGBA(70, 78, 58),
         RGBA(30, 33, 28), pal::Skin},
        {RGBA(150, 128, 96), RGBA(110, 92, 66), RGBA(128, 110, 82), RGBA(118, 104, 76), RGBA(136, 118, 88),
         RGBA(58, 50, 40), RGBA(198, 150, 112)},
        {RGBA(76, 82, 96), RGBA(50, 54, 66), RGBA(58, 62, 74), RGBA(40, 44, 50), RGBA(46, 50, 56),
         RGBA(26, 28, 32), RGBA(170, 126, 96)},
    };
    const double wallH = enemyWallHeight(projScale(), distance);
    if (lensClipR > 0) {
        // Drawing the zoomed lens: a soldier whose body misses the round window belongs to the all-round view. The test
        // is on the body's own rectangle, not on the horizon: close up at high zoom the body hangs far below the
        // horizon, and a horizon test dropped soldiers that were right in the middle of the lens.
        if (!bodyInLens(screenX, cameraHorizon() + wallH * eyeFrac(), wallH * 0.52, lensClipR)) {
            return;
        }
    }

    // Facing relative to the camera: front / side / back view and which
    // side of the screen the weapon points to.
    const Vec2 cam = eye();
    const double rel = normAng(enemy.facing - std::atan2(cam.y - enemy.y, cam.x - enemy.x));
    const double rightX = std::cos(player.angle + kPi / 2);
    const double rightY = std::sin(player.angle + kPi / 2);

    SoldierPose pose;
    pose.x = screenX;
    pose.feetY = cameraHorizon() + wallH * eyeFrac();
    pose.height = wallH * 0.52;
    pose.dir = std::cos(enemy.facing) * rightX + std::sin(enemy.facing) * rightY >= 0 ? 1 : -1;
    pose.front = enemy.dead ? 1.0 : std::cos(rel);
    pose.walk = enemy.walk;
    pose.speed01 = std::max(0.0, std::min(1.0, std::hypot(enemy.vx, enemy.vy) / 120.0));
    pose.armed = !enemy.civilian && !enemy.surrendered;   // civilians carry nothing; a surrendering man has dropped his gun
    pose.handsUp = enemy.surrendered;
    pose.kneel = enemy.surrendered && enemy.wasCivilian && enemy.surrenderT <= 0;   // after the hands-up moment: kneeling, hands on head
    pose.headShake = enemy.headShakeT > 0 ? std::sin(enemy.headShakeT * 22.0) : 0.0;
    pose.raise = enemy.dead ? 0 : std::max(enemy.raise, enemy.aw.state == AwareState::Combat ? 1.0 : 0.0);
    pose.muzzle = enemy.muzzleT > 0;
    // Soldiers stay readable at night but are clearly dimmer (and bluer-grey in fog).
    pose.brightness = static_cast<int>(std::max(65.0, 230 * (1 - distance / 2800)) * (0.42 + 0.58 * std::min(1.0, ambientNow() * litFactor(enemy.x, enemy.y))));
    pose.flash = enemy.flash > 0;
    if (flashlightOn()) {
        const double rel = normAng(std::atan2(enemy.y - cam.y, enemy.x - cam.x) - player.angle);
        pose.brightness = std::min(255, static_cast<int>(pose.brightness * (1.0 + 0.7 * flashlightBoost(rel, distance))));
    }
    // Out in the sun the shadow lies away from it, long when the sun is low, and fades in the shade.
    if (envLook.sunStrength > 0.05 && outdoor(zoneAt(enemy.x, enemy.y))) {
        const double ca = std::cos(envLook.sunAz), sa = std::sin(envLook.sunAz);
        const double lateral = -(ca * rightX + sa * rightY);
        const double away = -(ca * std::cos(player.angle) + sa * std::sin(player.angle));
        const double len = std::min(2.4, 1.0 / std::tan(std::max(0.12, envLook.sunElev))) * pose.height * 0.9;
        pose.shadowDx = lateral * len;
        pose.shadowDy = -away * len * 0.3;
        pose.shadowA = static_cast<int>(95 * envLook.sunStrength * std::min(1.0, shadeAt(enemy.x, enemy.y) / 0.8));
    }

    if (enemy.dead) {
        // The shadow stays flat on the ground: drawn here, before the body topples, not inside the rotated figure.
        g.setColor(RGBA(0, 0, 0, 70));
        g.fillOval(pose.x - pose.height * 0.4, pose.feetY - pose.height * 0.03, pose.height * 0.8, pose.height * 0.08);
        pose.shadowA = -1;
    }

    SoldierLook look = kLooks[enemy.variant % 3];
    look.hostile = true;
    if (enemy.civvies) {
        // Ordinary clothes: a jacket and trousers, a cap or beanie, no vest, no flag, nothing in the hands.
        static const SoldierLook kCivs[6] = {
            {RGBA(150, 62, 52), RGBA(110, 44, 38), RGBA(52, 62, 92), RGBA(150, 62, 52), RGBA(40, 44, 60), RGBA(36, 30, 28), pal::Skin, 5},
            {RGBA(56, 96, 132), RGBA(40, 70, 98), RGBA(70, 66, 58), RGBA(56, 96, 132), RGBA(210, 210, 214), RGBA(30, 30, 34), RGBA(198, 150, 112), 1},
            {RGBA(196, 176, 112), RGBA(150, 132, 84), RGBA(54, 58, 80), RGBA(196, 176, 112), RGBA(120, 96, 60), RGBA(44, 36, 30), RGBA(170, 126, 96), 5},
            {RGBA(88, 90, 98), RGBA(62, 64, 72), RGBA(48, 52, 70), RGBA(88, 90, 98), RGBA(50, 52, 58), RGBA(26, 26, 30), pal::Skin, 1},
            {RGBA(70, 122, 82), RGBA(50, 90, 60), RGBA(100, 88, 66), RGBA(70, 122, 82), RGBA(34, 60, 40), RGBA(40, 34, 28), RGBA(120, 88, 66), 5},
            {RGBA(138, 112, 164), RGBA(100, 80, 124), RGBA(44, 48, 66), RGBA(138, 112, 164), RGBA(236, 230, 220), RGBA(34, 30, 34), RGBA(198, 150, 112), 1},
        };
        look = kCivs[enemy.variant % 6];
        look.hostile = false;
        look.civilian = true;
    }
    if (pose.flash) {
        look.skin = pal::White;
    }

    const Affine before = g.getTransform();
    if (enemy.dead && settings_.gore) {
        // A pool spreading under the body for the first few seconds.
        const double grow = std::min(1.0, enemy.deathT / 4.0);
        const double w = pose.height * (0.18 + 0.5 * std::sqrt(grow));
        g.setColor(RGBA(96, 8, 10, 200));
        g.fillOval(pose.x - w, pose.feetY - w * 0.14, w * 2, w * 0.3);
        g.setColor(RGBA(130, 14, 16, 120));
        g.fillOval(pose.x - w * 0.7, pose.feetY - w * 0.1, w * 1.4, w * 0.2);
    }
    if (enemy.dead) {
        // Crumple: the knees give, the body buckles, then it topples to one side about the feet with a small
        // bounce as it lands. The whole detailed soldier is drawn, so nothing is lost.
        const double t = enemy.deathT;
        const double side = enemy.ragdollAngle >= 0 ? 1.0 : -1.0;
        const double buckle = 1.0 - 0.2 * std::sin(std::min(1.0, t / 0.28) * kPi / 2);
        const double u = std::max(0.0, std::min(1.0, (t - 0.12) / 0.62));
        const double topple = 1.0 - std::pow(1.0 - u, 2.4);
        const double bounce = u >= 1.0 ? 0.05 * std::exp(-(t - 0.74) * 7.0) * std::sin((t - 0.74) * 22.0) : 0.0;
        const double theta = side * (1.47 * topple + bounce);   // ends lying flat, never past it
        g.translate(pose.x, pose.feetY);
        g.rotate(theta);
        g.scale(1.0, buckle);
        g.translate(-pose.x, -pose.feetY);
    }
    drawSoldier(g, pose, look);
    g.setTransform(before);

    restoreNearer(g, pose.x - pose.height * 0.9, pose.feetY - pose.height * 1.08, pose.x + pose.height * 0.9,
                  pose.feetY + pose.height * 0.08, distance);

    if (!enemy.dead && !occluded(screenX, distance)) {
        drawAlertMarker(g, screenX, static_cast<int>(pose.feetY - pose.height) - 8, static_cast<int>(pose.height),
                        enemy);
    }
}

// ============================================================
// SOLDIER MODEL
// ============================================================
//
// A shaded, jointed figure: two-segment legs with a walk cycle, a tapered
// torso with a plate carrier (or an assault pack from behind), shouldered
// rifle held by both arms, and a helmet with NVG mount and headset. The
// pose blends between front, profile and back views from `front`.

void Game::drawSoldier(Canvas& g, const SoldierPose& p, const SoldierLook& lk) const {
    const double H = p.height;
    if (H < 10) {
        return;
    }
    const int br = p.flash ? 255 : p.brightness;
    auto C = [&](RGBA c) { return shade(c, br); };
    auto Cd = [&](RGBA c, double k) { return shade(c, static_cast<int>(br * k)); };
    const bool detail = H > 60;

    const double front = std::max(-1.0, std::min(1.0, p.front));
    const double side = std::sqrt(std::max(0.0, 1 - front * front));  // 0 front/back, 1 profile
    const bool back = front < -0.35;
    const int dir = p.dir;
    const double widthK = 0.62 + 0.38 * std::fabs(front);
    const double X = p.x;
    const double sp = p.speed01;
    const double phase = std::sin(p.walk);

    const double F = p.feetY;
    const double B = F + (p.kneel ? 0.19 * H : 0.0) - std::fabs(std::cos(p.walk)) * H * 0.018 * sp - std::sin(timeNow * 4.4) * H * 0.004;
    const double kneeY = B - 0.27 * H;
    const double hipY = B - 0.49 * H;
    const double waistY = B - 0.565 * H;
    const double shY = B - 0.79 * H;
    const double neckY = B - 0.845 * H;
    const double headR = 0.064 * H;
    const double headCY = B - 0.905 * H;
    const double shW = 0.128 * H * widthK;
    const double waW = 0.078 * H * widthK;
    const double hiW = 0.09 * H * widthK;

    // ---- ground shadow ----
    if (p.shadowA > 4) {
        // A tapering shadow from the feet along the sun's line, over a soft blob.
        g.setColor(RGBA(0, 0, 0, p.shadowA));
        const double w = H * 0.1;
        const double xs[4] = {X - w, X + w, X + p.shadowDx * 0.9 + w * 0.3, X + p.shadowDx - w * 0.3};
        const double ys[4] = {F, F, F + p.shadowDy * 0.9 + H * 0.01, F + p.shadowDy};
        g.fillPolygon(xs, ys, 4);
        g.fillOval(X - H * 0.17, F - H * 0.022, H * 0.34, H * 0.045);
    } else if (p.shadowA == 0) {
        g.setColor(RGBA(0, 0, 0, 70));
        g.fillOval(X - H * 0.17, F - H * 0.022, H * 0.34, H * 0.045);
    }

    // ---- legs ----
    auto leg = [&](double hipX, double s, bool far) {
        double swing = s * 0.13 * H * (0.3 + 0.7 * side) * dir;
        double lift = std::max(0.0, s) * 0.05 * H;
        double footX = hipX + swing;
        double footY = F - lift;
        double kx = (hipX + footX) / 2 + dir * side * 0.03 * H * (0.4 + std::fabs(s));
        double ky = kneeY - lift * 0.5;
        if (p.kneel) {   // knee on the ground, shin laid back along it
            lift = 0;
            footX = hipX - dir * (0.05 + 0.1 * side) * H;
            footY = F - 0.01 * H;
            kx = hipX + dir * side * 0.03 * H;
            ky = F - 0.035 * H;
        }
        g.setColor(far ? Cd(lk.pants, 0.75) : C(lk.pants));
        g.setStroke(0.082 * H, Cap::Round);
        g.drawLine(hipX, hipY, kx, ky);
        g.setStroke(0.066 * H, Cap::Round);
        g.drawLine(kx, ky, footX, footY - 0.035 * H);
        if (detail) {
            // Cargo pocket and knee pad.
            g.setColor(far ? Cd(lk.pants, 0.6) : Cd(lk.pants, 0.82));
            g.fillRoundRect((hipX + kx) / 2 - 0.028 * H, (hipY + ky) / 2 - 0.02 * H, 0.056 * H, 0.06 * H,
                            0.015 * H, 0.015 * H);
        }
        g.setColor(far ? Cd(lk.gear, 0.75) : C(lk.gear));
        g.fillOval(kx - 0.034 * H, ky - 0.03 * H, 0.068 * H, 0.064 * H);
        // Boot: longer in profile, toe pointing the way they face.
        double bootL = 0.07 * H + 0.06 * H * side;
        double bx = dir > 0 ? footX - 0.035 * H : footX + 0.035 * H - bootL;
        g.setColor(far ? Cd(lk.gear, 0.65) : Cd(lk.gear, 0.85));
        g.fillRoundRect(bx, footY - 0.05 * H, bootL, 0.055 * H, 0.025 * H, 0.025 * H);
        if (detail) {
            // Laces up the front of the boot, and a lighter sole.
            g.setStroke(std::max(1.0, 0.006 * H));
            g.setColor(Cd(lk.gear, 1.7));
            for (int k = 0; k < 3; k++) {
                const double lx = bx + bootL * (0.25 + 0.2 * k);
                g.drawLine(lx, footY - 0.047 * H, lx + dir * 0.012 * H, footY - 0.03 * H);
            }
            g.setStroke(1);
            g.setColor(far ? Cd(lk.gear, 0.4) : Cd(lk.gear, 0.5));
            g.fillRect(bx, footY - 0.008 * H, bootL, 0.012 * H);
        }
    };
    const double legOff = 0.046 * H * widthK;
    leg(X - legOff * dir, -phase * sp, true);
    leg(X + legOff * dir, phase * sp, false);

    // ---- weapon geometry ----
    const double gl = 0.47 * H * (0.32 + 0.68 * side);
    const double theta = (1 - p.raise) * 0.62;
    const double gdx = dir * std::cos(theta);
    const double gdy = std::sin(theta);
    const double pdx = -gdy * dir;  // perpendicular, pointing "down" from the gun
    const double pdy = gdx * dir;
    const double sX = X + dir * shW * 0.3;
    const double sY = shY + 0.075 * H + (1 - p.raise) * 0.03 * H;
    auto at = [&](double t, double n) { return Vec2{sX + gdx * gl * t + pdx * n * H, sY + gdy * gl * t + pdy * n * H}; };

    auto line = [&](Vec2 a, Vec2 b, double w, RGBA c) {
        g.setColor(c);
        g.setStroke(std::max(1.0, w * H), Cap::Round);
        g.drawLine(a.x, a.y, b.x, b.y);
    };

    auto drawArmsAndGun = [&]() {
        const RGBA gun = C(RGBA(30, 31, 35));
        const RGBA gunLight = C(RGBA(64, 66, 72));
        const Vec2 rearShoulder{X - dir * shW * 0.78, shY + 0.025 * H};
        const Vec2 frontShoulder{X + dir * shW * 0.78, shY + 0.025 * H};
        const Vec2 grip = at(0.22, 0.04);
        const Vec2 support = at(0.62, 0.025);
        const Vec2 rearElbow{(rearShoulder.x + grip.x) / 2 - dir * 0.025 * H, std::max(rearShoulder.y, grip.y) + 0.06 * H};
        const Vec2 frontElbow{(frontShoulder.x + support.x) / 2, std::max(frontShoulder.y, support.y) + 0.055 * H};

        // Rear (trigger) arm behind the rifle.
        line(rearShoulder, rearElbow, 0.06, Cd(lk.uniform, 0.72));
        line(rearElbow, grip, 0.052, Cd(lk.uniform, 0.72));

        // Rifle: stock, receiver, magazine, optic, handguard, barrel.
        line(at(-0.2, 0.01), at(0.02, 0.0), 0.04, gun);
        line(at(0.0, 0.0), at(0.45, 0.0), 0.05, gun);
        line(at(0.02, -0.018), at(0.44, -0.018), 0.012, gunLight);
        line(at(0.3, 0.02), at(0.34, 0.1), 0.032, gun);
        if (detail) {
            Vec2 optic = at(0.2, -0.035);
            g.setColor(C(RGBA(18, 20, 22)));
            g.fillRoundRect(optic.x - 0.03 * H, optic.y - 0.018 * H, 0.06 * H, 0.032 * H, 0.012 * H, 0.012 * H);
        }
        line(at(0.45, 0.0), at(0.8, -0.002), 0.042, C(RGBA(54, 52, 46)));
        line(at(0.8, -0.002), at(1.0, -0.004), 0.02, gun);
        Vec2 tip = at(1.0, -0.004);
        if (p.front > 0.55 && side < 0.6) {
            // Pointed at the camera: you look down the bore.
            g.setColor(RGBA(0, 0, 0, 230));
            g.fillOval(tip.x - 0.018 * H, tip.y - 0.018 * H, 0.036 * H, 0.036 * H);
        }

        // Front (support) arm over the handguard.
        line(frontShoulder, frontElbow, 0.062, C(lk.uniform));
        line(frontElbow, support, 0.054, C(lk.uniform));
        g.setColor(C(lk.gear));
        g.fillOval(grip.x - 0.028 * H, grip.y - 0.024 * H, 0.056 * H, 0.05 * H);
        g.fillOval(support.x - 0.03 * H, support.y - 0.026 * H, 0.06 * H, 0.052 * H);

        if (p.muzzle) {
            double fs = std::max(5.0, 0.11 * H);
            g.setColor(pal::TracerGlow.withAlpha(200));
            g.fillOval(tip.x - fs / 2 + gdx * fs * 0.3, tip.y - fs / 2, fs, fs);
            g.setColor(pal::TracerCore);
            g.fillOval(tip.x - fs / 4 + gdx * fs * 0.3, tip.y - fs / 4, fs / 2, fs / 2);
        }
    };

    // ---- pack seen from the front or side: just the edge behind the shoulders ----
    if (!back && lk.pack != 3) {
        const double pw = shW * (lk.pack == 1 ? 1.62 : lk.pack == 2 ? 1.1 : 1.5);
        const double py0 = shY + 0.008 * H, py1 = waistY + (lk.pack == 2 ? -0.07 : 0.03) * H;
        g.setColor(Cd(lk.pack == 1 ? lk.uniformDark : lk.gear, 0.85));
        if (side > 0.45) {
            g.fillRoundRect(X - dir * (shW * 0.95 + 0.07 * H), py0, 0.1 * H, py1 - py0, 0.04 * H, 0.04 * H);   // seen edge-on
        } else {
            g.fillRoundRect(X - pw / 2 - 0.012 * H, py0 - 0.03 * H, pw + 0.024 * H, py1 - py0, 0.05 * H, 0.05 * H);   // peeks out round the torso
        }
        if (lk.pack == 1) {
            g.setStroke(std::max(1.0, 0.008 * H), Cap::Round);
            g.drawLine(X + dir * pw * 0.34, py0 - 0.02 * H, X + dir * pw * 0.4, py0 - 0.19 * H);
            g.setStroke(1);
        }
    }

    // ---- torso ----
    {
        const double xs[6] = {X - shW, X + shW, X + waW, X + hiW, X - hiW, X - waW};
        const double ys[6] = {shY, shY, waistY, hipY + 0.02 * H, hipY + 0.02 * H, waistY};
        g.setColor(C(lk.uniform));
        g.fillPolygon(xs, ys, 6);
        // Light from above-left: shade the right half.
        const double xs2[5] = {X, X + shW, X + waW, X + hiW, X};
        const double ys2[5] = {shY, shY, waistY, hipY + 0.02 * H, hipY + 0.02 * H};
        g.setColor(C(lk.uniformDark).withAlpha(120));
        g.fillPolygon(xs2, ys2, 5);
        // Rounded shoulders.
        g.setColor(C(lk.uniform));
        g.fillOval(X - shW - 0.03 * H, shY - 0.008 * H, 0.062 * H, 0.06 * H);
        g.setColor(Cd(lk.uniform, 0.85));
        g.fillOval(X + shW - 0.032 * H, shY - 0.008 * H, 0.062 * H, 0.06 * H);
    }

    // Thigh holster and dump pouch on the hips.
    if (detail && !back) {
        const double hs = dir * (side > 0.6 ? 0.0 : 1.0);
        g.setColor(Cd(lk.gear, 0.9));
        g.fillRoundRect(X + hs * hiW * 1.05 - 0.026 * H, hipY + 0.045 * H, 0.052 * H, 0.1 * H, 0.014 * H, 0.014 * H);
        g.setColor(Cd(lk.gear, 0.6));
        g.fillRect(X + hs * hiW * 1.05 - 0.026 * H, hipY + 0.07 * H, 0.052 * H, std::max(1.0, 0.008 * H));
        g.setColor(Cd(lk.gear, 1.15));
        g.fillRoundRect(X - hs * hiW * 1.0 - 0.03 * H, hipY - 0.01 * H, 0.06 * H, 0.06 * H, 0.012 * H, 0.012 * H);
    }

    // Belt with buckle.
    g.setColor(C(lk.gear));
    g.fillRect(X - waW - 0.006 * H, waistY + 0.004 * H, 2 * waW + 0.012 * H, 0.032 * H);
    if (!back && detail) {
        g.setColor(C(RGBA(120, 116, 100)));
        g.fillRect(X - 0.012 * H + dir * side * waW * 0.6, waistY + 0.009 * H, 0.024 * H, 0.022 * H);
    }

    const double vw = shW * 1.56;
    const double vy0 = shY + 0.014 * H;
    const double vy1 = waistY - 0.004 * H;
    if (!back) {
        // Plate carrier with MOLLE rows and magazine pouches.
        g.setColor(C(lk.vest));
        g.fillRoundRect(X - vw / 2, vy0, vw, vy1 - vy0, 0.035 * H, 0.035 * H);
        g.setColor(Cd(lk.vest, 0.74));
        g.fillRoundRect(X + vw * 0.1, vy0, vw * 0.4, vy1 - vy0, 0.03 * H, 0.03 * H);
        if (detail) {
            g.setColor(Cd(lk.vest, 0.6));
            for (int row = 0; row < 3; row++) {
                g.fillRect(X - vw * 0.42, vy0 + 0.03 * H + row * 0.028 * H, vw * 0.84, std::max(1.0, 0.007 * H));
            }
            int pouches = front > 0.3 ? 3 : 1;
            for (int k = 0; k < pouches; k++) {
                double cx = pouches == 3 ? X + (k - 1) * vw * 0.3 : X + dir * vw * 0.18;
                g.setColor(C(lk.gear));
                g.fillRoundRect(cx - vw * 0.12, vy1 - 0.085 * H, vw * 0.24, 0.08 * H, 0.012 * H, 0.012 * H);
                g.setColor(Cd(lk.gear, 1.4));
                g.fillRect(cx - vw * 0.1, vy1 - 0.08 * H, vw * 0.2, std::max(1.0, 0.008 * H));
            }
        }
    } else {
        // Assault pack and hydration bladder seen from behind.
        double bw = shW * (lk.pack == 1 ? 1.62 : lk.pack == 2 ? 1.1 : 1.5);
        double by0 = shY + 0.008 * H;
        double by1 = waistY + (lk.pack == 2 ? -0.07 : 0.03) * H;
        if (lk.pack == 3) {
            bw = 0;   // no pack at all
        }
        if (bw > 0) {
            g.setColor(C(lk.pack == 1 ? lk.uniformDark : lk.gear));
            g.fillRoundRect(X - bw / 2, by0, bw, by1 - by0, 0.05 * H, 0.05 * H);
            g.setColor(Cd(lk.pack == 1 ? lk.uniformDark : lk.gear, 1.35));
            g.fillRoundRect(X - bw * 0.42, by0 + 0.01 * H, bw * 0.84, 0.05 * H, 0.03 * H, 0.03 * H);
        }
        if (lk.pack == 1 && detail) {
            g.setColor(Cd(lk.gear, 0.7));
            g.fillRoundRect(X - bw * 0.3, by0 + 0.09 * H, bw * 0.6, 0.07 * H, 0.012 * H, 0.012 * H);      // radio set
            g.setStroke(std::max(1.0, 0.008 * H), Cap::Round);
            g.drawLine(X + bw * 0.34, by0 + 0.02 * H, X + bw * 0.4, by0 - 0.17 * H);                         // antenna
            g.setStroke(1);
        }
        if (bw > 0 && detail) {
            g.setColor(Cd(lk.gear, 0.6));
            g.fillRect(X - bw * 0.3, by0 + 0.08 * H, std::max(1.0, 0.012 * H), by1 - by0 - 0.1 * H);
            g.fillRect(X + bw * 0.3, by0 + 0.08 * H, std::max(1.0, 0.012 * H), by1 - by0 - 0.1 * H);
        }
    }
    if (detail) {
        // Radio on the off-hand shoulder with a whip antenna.
        double rx = X - dir * vw * 0.4;
        g.setColor(Cd(lk.gear, 0.9));
        g.fillRoundRect(rx - 0.022 * H, vy0 + 0.006 * H, 0.044 * H, 0.085 * H, 0.012 * H, 0.012 * H);
        g.setStroke(std::max(1.0, 0.008 * H), Cap::Round);
        g.drawLine(rx, vy0 + 0.006 * H, rx - dir * 0.035 * H, vy0 - 0.14 * H);
    }

    // ---- back view: rifle shouldered and pointing away, both arms on it ----
    auto drawBackArms = [&]() {
        const Vec2 stock{X + shW * 0.7, shY + 0.1 * H};
        double ux = p.aimX >= 0 ? p.aimX - stock.x : dir * 0.25;
        double uy = p.aimY >= 0 ? p.aimY - stock.y : -0.35;
        double ul = std::max(1e-6, std::hypot(ux, uy));
        ux /= ul;
        uy /= ul;
        const double vx = -uy;  // across the gun
        const double vy = ux;
        const double L = 0.34 * H;
        auto pt = [&](double t, double n) { return Vec2{stock.x + ux * L * t + vx * n * H,
                                                         stock.y + uy * L * t + vy * n * H}; };
        // Quad along the gun with half-widths w0/w1 (fractions of H), shifted by n.
        auto part = [&](double t0, double w0, double t1, double w1, double n, RGBA c) {
            Vec2 a = pt(t0, n - w0), b = pt(t1, n - w1), d = pt(t1, n + w1), e = pt(t0, n + w0);
            const double xs[4] = {a.x, b.x, d.x, e.x};
            const double ys[4] = {a.y, b.y, d.y, e.y};
            g.setColor(c);
            g.fillPolygon(xs, ys, 4);
        };
        const RGBA gun = C(RGBA(30, 31, 35));
        const RGBA gunLit = C(RGBA(70, 72, 80));
        const RGBA sleeveC = C(lk.uniform);
        const RGBA sleeveD = Cd(lk.uniform, 0.72);

        // Support arm: left shoulder out to the handguard.
        Vec2 lSh{X - shW * 0.82, shY + 0.035 * H};
        Vec2 lHand = pt(0.62, 0.014);
        Vec2 lElbow{X - shW * 0.55 + (lHand.x - X) * 0.3, shY + 0.19 * H};
        line(lSh, lElbow, 0.064, sleeveD);
        line(lElbow, lHand, 0.056, sleeveD);

        // Rifle: butt pad, stock, receiver, magazine, optic, handguard, barrel.
        part(-0.02, 0.026, 0.1, 0.024, 0.0, C(RGBA(14, 15, 17)));
        part(0.08, 0.024, 0.34, 0.021, 0.0, gun);
        part(0.3, 0.026, 0.56, 0.02, 0.0, C(RGBA(38, 40, 46)));
        part(0.3, 0.008, 0.42, 0.007, 0.052, gun);  // magazine below the receiver
        part(0.08, 0.026, 0.58, 0.02, -0.022, gunLit);  // lit top surface
        part(0.2, 0.016, 0.34, 0.014, -0.04, C(RGBA(16, 18, 20)));  // optic housing
        part(0.56, 0.02, 0.86, 0.016, 0.0, C(RGBA(26, 28, 32)));
        part(0.56, 0.012, 0.86, 0.01, -0.02, gunLit);
        part(0.86, 0.008, 1.0, 0.007, 0.0, gun);
        Vec2 tip = pt(1.0, 0.0);
        if (p.muzzle) {
            double fs = std::max(5.0, 0.09 * H);
            g.setColor(pal::TracerGlow.withAlpha(210));
            g.fillOval(tip.x - fs / 2, tip.y - fs / 2, fs, fs);
            g.setColor(pal::TracerCore);
            g.fillOval(tip.x - fs / 4, tip.y - fs / 4, fs / 2, fs / 2);
        }
        // Gloved support hand over the handguard.
        g.setColor(C(lk.gear));
        g.fillOval(lHand.x - 0.032 * H, lHand.y - 0.03 * H, 0.064 * H, 0.06 * H);

        // Firing arm: right shoulder, elbow out and down, hand on the grip.
        Vec2 rSh{X + shW * 0.86, shY + 0.035 * H};
        Vec2 rHand = pt(0.2, 0.045);
        Vec2 rElbow{X + shW * 1.12, shY + 0.2 * H};
        line(rSh, rElbow, 0.066, sleeveC);
        line(rElbow, rHand, 0.058, sleeveC);
        g.setColor(C(lk.gear));
        g.fillOval(rHand.x - 0.032 * H, rHand.y - 0.03 * H, 0.064 * H, 0.06 * H);
    };

    if (!p.armed) {
        // Empty hands: arms hang at the sides, swinging a little with the stride.
        const double swing = std::sin(p.walk) * p.speed01 * 0.05 * H;
        for (int s = -1; s <= 1; s += 2) {
            const Vec2 sh{X + s * shW * 0.86, shY + 0.035 * H};
            Vec2 el{X + s * shW * 1.12, shY + 0.2 * H + s * swing * 0.4};
            Vec2 hand{X + s * shW * 1.08, shY + 0.34 * H - s * swing};
            if (p.kneel) {   // both hands laced on top of the head
                el = {X + s * shW * 1.5, shY - 0.04 * H};
                hand = {X + s * 0.03 * H, headCY - headR * 0.9};
            } else if (p.handsUp) {   // hands in the air
                el = {X + s * shW * 1.45, shY - 0.07 * H};
                hand = {X + s * shW * 1.22, shY - 0.28 * H};
            }
            line(sh, el, 0.066, s > 0 ? C(lk.uniform) : Cd(lk.uniform, 0.85));
            line(el, hand, 0.058, s > 0 ? C(lk.uniform) : Cd(lk.uniform, 0.85));
            g.setColor(C(lk.gear));
            g.fillOval(hand.x - 0.032 * H, hand.y - 0.03 * H, 0.064 * H, 0.06 * H);
        }
    } else if (!back) {
        drawArmsAndGun();
    } else {
        drawBackArms();
    }

    // Radio and its antenna, shoulder patch, name tape and hydration tube.
    if (detail && !back && !lk.civilian) {
        const double rx = X - dir * vw * 0.38;
        g.setColor(Cd(lk.gear, 0.75));
        g.fillRoundRect(rx - 0.022 * H, vy0 + 0.02 * H, 0.044 * H, 0.074 * H, 0.008 * H, 0.008 * H);
        g.setStroke(std::max(1.0, 0.007 * H));
        g.setColor(Cd(lk.gear, 0.55));
        g.drawLine(rx, vy0 + 0.02 * H, rx - dir * 0.012 * H, shY - 0.1 * H);       // antenna
        g.setColor(Cd(lk.vest, 0.5));
        g.drawLine(X + dir * vw * 0.2, shY, X + dir * vw * 0.2, vy0 + 0.08 * H);   // hydration tube
        g.setStroke(1);
        // Shoulder flag patch, three bands: yours is red, white and blue; the opposing force wears a black,
        // crimson and black flag of its own.
        const RGBA bands[2][3] = {{RGBA(190, 40, 48), RGBA(240, 240, 236), RGBA(40, 70, 160)},
                                  {RGBA(22, 22, 24), RGBA(176, 30, 34), RGBA(22, 22, 24)}};
        for (int k = 0; k < 3; k++) {
            g.setColor(bands[lk.hostile ? 1 : 0][k]);
            g.fillRect(X + dir * shW * 0.95 - 0.016 * H, shY + (0.045 + 0.0085 * k) * H, 0.032 * H, 0.0095 * H);
        }
        g.setColor(Cd(lk.vest, 0.55));                                             // name tape
        g.fillRect(X - vw * 0.16, vy0 + 0.015 * H, vw * 0.32, std::max(1.0, 0.012 * H));
    }

    // ---- head ----
    const double hx = X + dir * side * 0.012 * H + p.headShake * headR * 0.5;
    const double gcx = hx + dir * side * headR * 0.45;     // goggles / eyes centre
    const double gw = headR * (1.75 - 0.9 * side);
    const double eyeY = headCY - headR * 0.14;
    const bool nvgOn = lk.nvgType > 0 && lk.nvgDown && !back;
    g.setColor(Cd(lk.skin, 0.75));
    g.fillRect(X - 0.026 * H, neckY, 0.052 * H, shY - neckY + 0.012 * H);
    g.setColor(back ? C(lk.gear) : C(lk.skin));
    g.fillOval(hx - headR * 0.9, headCY - headR, headR * 1.8, headR * 2.05);
    if (!back) {
        // Face wrap, then goggles shifted toward where they look.
        double faceShift = dir * side * headR * 0.25;
        g.setColor(C(lk.gear));
        g.fillRoundRect(hx - headR * 0.86 + faceShift, headCY + headR * 0.18, headR * 1.72 * (1 - 0.25 * side),
                        headR * 0.84, headR * 0.4, headR * 0.4);
        if (lk.face == 1) {
            // Balaclava: the whole head in fabric with a slit for the eyes.
            g.setColor(C(lk.gear));
            g.fillOval(hx - headR * 0.93, headCY - headR * 1.02, headR * 1.86, headR * 2.1);
            g.setColor(C(lk.skin));
            g.fillRoundRect(gcx - gw / 2, headCY - headR * 0.38, gw, headR * 0.34, headR * 0.17, headR * 0.17);
        } else if (lk.face == 2) {
            // Scarf: pulled up over the nose, with a fold and a tail hanging at the neck.
            g.setColor(Cd(lk.vest, 0.95));
            g.fillRoundRect(hx - headR * 0.92 + faceShift, headCY + headR * 0.04, headR * 1.84 * (1 - 0.25 * side), headR * 1.04,
                            headR * 0.36, headR * 0.36);
            g.setColor(Cd(lk.vest, 0.7));
            g.fillRect(hx - headR * 0.9 + faceShift, headCY + headR * 0.42, headR * 1.8 * (1 - 0.25 * side), std::max(1.0, headR * 0.07));
            g.fillRoundRect(hx + dir * headR * 0.1, headCY + headR * 0.9, headR * 0.5, headR * 0.9, headR * 0.1, headR * 0.1);
        } else if (lk.face == 4) {
            // Face paint: dark stripes across the cheeks and a streak down the nose.
            g.setColor(RGBA(24, 30, 20, 220));
            g.setStroke(std::max(1.0, headR * 0.16), Cap::Round);
            g.drawLine(gcx - gw * 0.45, headCY + headR * 0.28, gcx - gw * 0.05, headCY + headR * 0.52);
            g.drawLine(gcx + gw * 0.45, headCY + headR * 0.28, gcx + gw * 0.05, headCY + headR * 0.52);
            g.setColor(RGBA(62, 80, 40, 200));
            g.drawLine(gcx - gw * 0.4, headCY + headR * 0.55, gcx - gw * 0.02, headCY + headR * 0.74);
            g.drawLine(gcx + gw * 0.4, headCY + headR * 0.55, gcx + gw * 0.02, headCY + headR * 0.74);
            g.setStroke(1);
        }
        if (!nvgOn) {
            g.setColor(lk.face == 3 ? C(RGBA(4, 4, 7)) : C(RGBA(12, 20, 23)));
            g.fillRoundRect(gcx - gw / 2, headCY - headR * 0.4, gw, headR * (lk.face == 3 ? 0.36 : 0.52), headR * 0.25, headR * 0.25);
            if (detail) {
                g.setColor(C(RGBA(86, 128, 134)));
                g.fillRoundRect(gcx - gw / 2 + headR * 0.12, headCY - headR * 0.32, gw * 0.45, headR * 0.16,
                                headR * 0.08, headR * 0.08);
            }
        }
    }

    // Chin strap and the headset's boom microphone.
    if (detail && !back) {
        g.setStroke(std::max(1.0, 0.006 * H));
        g.setColor(Cd(lk.gear, 0.8));
        g.drawLine(hx - headR * 0.9, headCY - headR * 0.1, hx - headR * 0.4, headCY + headR * 1.0);
        g.drawLine(hx + headR * 0.9, headCY - headR * 0.1, hx + headR * 0.4, headCY + headR * 1.0);
        g.drawLine(hx - headR * 0.4, headCY + headR * 1.0, hx + headR * 0.4, headCY + headR * 1.0);
        g.setColor(RGBA(24, 24, 28));
        g.drawLine(hx - headR * 0.98, headCY + headR * 0.1, hx - headR * 0.5, headCY + headR * 0.62);   // boom mic
        g.setStroke(1);
        g.fillOval(hx - headR * 0.6, headCY + headR * 0.55, headR * 0.2, headR * 0.16);
    }

    // ---- headgear ----
    const RGBA hcol = C(lk.helmet);
    const RGBA hdark = Cd(lk.helmet, 0.7);
    auto cup = [&](double cx, double w = 0.6, double hgt = 0.82) {
        g.fillOval(cx - headR * w / 2, headCY - headR * 0.38, headR * w, headR * hgt);
    };
    auto cups = [&](double w = 0.6, double hgt = 0.82) {
        if (side > 0.75) {
            cup(hx - dir * headR * 0.2, w, hgt);
        } else {
            cup(hx - headR * 0.98, w, hgt);
            cup(hx + headR * 0.98, w, hgt);
        }
    };
    switch (lk.helmetStyle) {
        case 1:  // boonie hat: floppy crown and a wide brim
            g.setColor(Cd(lk.helmet, 0.8));
            g.fillOval(hx - headR * 1.95, headCY - headR * 0.72, headR * 3.9, headR * 0.78);
            g.setColor(hcol);
            g.fillOval(hx - headR * 1.08, headCY - headR * 1.7, headR * 2.16, headR * 1.3);
            g.setColor(hdark);
            g.fillRect(hx - headR * 1.05, headCY - headR * 0.98, headR * 2.1, headR * 0.2);
            break;
        case 5:  // wool beanie with a folded cuff
            g.setColor(Cd(lk.uniformDark, 0.9));
            g.fillOval(hx - headR * 1.04, headCY - headR * 1.34, headR * 2.08, headR * 1.52);
            g.setColor(Cd(lk.uniformDark, 1.25));
            g.fillRoundRect(hx - headR * 1.06, headCY - headR * 0.62, headR * 2.12, headR * 0.34, headR * 0.15, headR * 0.15);
            g.setColor(Cd(lk.uniformDark, 0.7));
            for (int k = -3; k <= 3; k++) {
                g.drawLine(hx + k * headR * 0.28, headCY - headR * 1.28, hx + k * headR * 0.3, headCY - headR * 0.66);
            }
            break;
        case 2:  // FAST: high-cut shell with side rails, exposed headset
            g.setColor(hcol);
            g.fillOval(hx - headR * 1.08, headCY - headR * 1.46, headR * 2.16, headR * 1.5);
            g.setColor(hdark);
            g.fillRoundRect(hx - headR * 1.1, headCY - headR * 0.66, headR * 2.2, headR * 0.16, headR * 0.08, headR * 0.08);
            g.setColor(C(lk.gear));
            if (side < 0.75) {
                g.fillRect(hx - headR * 1.12, headCY - headR * 0.98, headR * 0.1, headR * 0.5);
                g.fillRect(hx + headR * 1.02, headCY - headR * 0.98, headR * 0.1, headR * 0.5);
            }
            cups(0.72, 0.92);
            break;
        case 3:  // ballistic: deep shell, covers the ears, rail and shroud
        case 4:  // heavy: same shell plus a face shield and mandible guard
            g.setColor(hcol);
            g.fillOval(hx - headR * 1.2, headCY - headR * 1.44, headR * 2.4, headR * 1.98);
            g.setColor(hdark);
            g.fillRoundRect(hx - headR * 1.22, headCY - headR * 0.6, headR * 2.44, headR * 0.2, headR * 0.1, headR * 0.1);
            g.setColor(C(lk.gear));
            g.fillRect(hx - headR * 1.22, headCY - headR * 1.0, headR * 0.12, headR * 0.6);
            g.fillRect(hx + headR * 1.1, headCY - headR * 1.0, headR * 0.12, headR * 0.6);
            if (lk.helmetStyle == 4 && !back) {
                g.setColor(RGBA(30, 60, 80, 120));
                g.fillRoundRect(hx - headR * 1.0 + dir * side * headR * 0.2, headCY - headR * 0.58, headR * 2.0 * (1 - 0.4 * side),
                                headR * 1.3, headR * 0.35, headR * 0.35);
                g.setColor(RGBA(190, 220, 240, 90));
                g.drawLine(hx - headR * 0.6, headCY - headR * 0.5, hx - headR * 0.2, headCY + headR * 0.5);
                g.setColor(C(lk.gear));
                g.fillRoundRect(hx - headR * 0.9, headCY + headR * 0.62, headR * 1.8, headR * 0.5, headR * 0.2, headR * 0.2);
            }
            break;
        default:  // standard issue helmet
            g.setColor(hcol);
            g.fillOval(hx - headR * 1.14, headCY - headR * 1.36, headR * 2.28, headR * 1.7);
            g.setColor(hdark);
            g.fillRoundRect(hx - headR * 1.16, headCY - headR * 0.52, headR * 2.32, headR * 0.26, headR * 0.12, headR * 0.12);
            g.setColor(C(lk.gear));
            if (!back) {
                double mx = hx + dir * side * headR * 0.8;
                g.fillRoundRect(mx - headR * 0.24, headCY - headR * 1.2, headR * 0.48, headR * 0.38, headR * 0.1, headR * 0.1);
            } else {
                g.fillRoundRect(hx - headR * 0.45, headCY - headR * 0.92, headR * 0.9, headR * 0.5, headR * 0.15, headR * 0.15);
            }
            cups();
            break;
    }

    // ---- night-vision goggles: mount on the front, tubes flipped up or down ----
    if (lk.nvgType > 0 && lk.helmetStyle != 1 && lk.helmetStyle != 5) {
        const RGBA tube = C(RGBA(24, 26, 28));
        const RGBA tint = cosmetics::nvg(lk.nvgType).tint;
        if (back) {
            // Battery counterweight on the back of the shell.
            g.setColor(C(RGBA(30, 32, 34)));
            g.fillRoundRect(hx - headR * 0.4, headCY - headR * 1.0, headR * 0.8, headR * 0.5, headR * 0.12, headR * 0.12);
        } else {
            double mx = hx + dir * side * headR * 0.8;
            g.setColor(C(RGBA(40, 42, 46)));
            g.fillRoundRect(mx - headR * 0.3, headCY - headR * 1.22, headR * 0.6, headR * 0.32, headR * 0.1, headR * 0.1);
            if (nvgOn) {
                const double tx[2] = {gcx - gw * 0.25, gcx + gw * 0.25};
                for (int k = 0; k < (side > 0.75 ? 1 : 2); k++) {
                    double x = side > 0.75 ? gcx + dir * headR * 0.15 : tx[k];
                    g.setColor(tube);
                    g.fillOval(x - headR * 0.36, eyeY - headR * 0.36, headR * 0.72, headR * 0.72);
                    g.setColor(RGBA(tint.r, tint.g, tint.b, 200));
                    g.fillOval(x - headR * 0.24, eyeY - headR * 0.24, headR * 0.48, headR * 0.48);
                    g.setColor(RGBA(255, 255, 255, 140));
                    g.fillOval(x - headR * 0.12, eyeY - headR * 0.2, headR * 0.14, headR * 0.12);
                }
                g.setColor(tube);
                g.fillRoundRect(gcx - gw * 0.6, eyeY - headR * 0.52, gw * 1.2, headR * 0.16, headR * 0.06, headR * 0.06);
            } else {
                // Tubes flipped up against the helmet front.
                const double tx[2] = {mx - headR * 0.28, mx + headR * 0.28};
                for (int k = 0; k < 2; k++) {
                    g.setColor(tube);
                    g.fillRoundRect(tx[k] - headR * 0.18, headCY - headR * 1.62, headR * 0.36, headR * 0.46, headR * 0.1,
                                    headR * 0.1);
                    g.setColor(RGBA(tint.r, tint.g, tint.b, 150));
                    g.fillOval(tx[k] - headR * 0.1, headCY - headR * 1.22, headR * 0.2, headR * 0.12);
                }
            }
        }
    }
    g.setStroke(1);
}

// A soldier wearing what the profile says, for the character screen.
void Game::drawCharacterPreview(Canvas& g, double cx, double feetY, double height, const Profile& p, double time) const {
    SoldierPose pose;
    pose.x = cx;
    pose.feetY = feetY;
    pose.height = height;
    pose.dir = 1;
    pose.front = 0.78;
    pose.raise = 0.55;
    pose.brightness = 255;
    SoldierLook look = lookFromProfile(p);
    look.nvgDown = p.nvg > 0 && std::sin(time * 0.9) > 0.2;  // flips the tubes down every few seconds
    drawSoldier(g, pose, look);
}

// "?" / "!" over the head of a visible enemy: faint while they are
// noticing something, yellow when suspicious, orange alert, red in combat.
void Game::drawAlertMarker(Canvas& g, int screenX, int topY, int bodyH, const Enemy& enemy) const {
    const AwareState st = enemy.aw.state;
    RGBA col;
    std::string mark;
    switch (st) {
        case AwareState::Unaware: {
            double hint = std::max(enemy.aw.suspicion / bal::SUSPICIOUS_AT, enemy.aw.sight / bal::GLIMPSE_AT);
            if (hint < 0.3) {
                return;
            }
            col = RGBA(255, 255, 255, static_cast<int>(std::min(1.0, hint) * 150));
            mark = "?";
            break;
        }
        case AwareState::Suspicious: col = RGBA(255, 214, 60); mark = "?"; break;
        case AwareState::Alert: col = RGBA(255, 140, 40); mark = "!"; break;
        case AwareState::Combat: col = RGBA(255, 62, 50); mark = "!"; break;
    }
    int size = bodyH < 70 ? 14 : bodyH < 150 ? 20 : 28;
    if (enemy.markerT < 0.25 && st != AwareState::Unaware) {
        size = size == 14 ? 20 : 28;  // pop when the state just changed
    }
    g.setFont(size, true);
    int w = g.stringWidth(mark);
    g.setColor(RGBA(0, 0, 0, col.a / 2));
    g.drawString(mark, screenX - w / 2 + 1, topY + 1);
    g.setColor(col);
    g.drawString(mark, screenX - w / 2, topY);
}
