#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

// ============================================================
// ENEMIES
// ============================================================

void Game::drawEnemies(Canvas& g) const {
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

        // Never draw an enemy whose body is behind a wall.
        if (!los(e.x, e.y, enemy.x, enemy.y) || distance <= 5) {
            continue;
        }

        double angle = normAng(std::atan2(dy, dx) - player.angle);
        if (std::fabs(angle) < fov / 2 + 0.2) {
            int sx = WIDTH / 2 + static_cast<int>(angle / (fov / 2) * (WIDTH / 2));
            list.push_back({distance * std::cos(angle), sx, &enemy});
        }
    }

    // Far enemies first.
    std::sort(list.begin(), list.end(), [](const Item& a, const Item& b) { return a.distance > b.distance; });

    for (const Item& item : list) {
        drawOneEnemy(g, item.distance, item.screenX, *item.enemy);
    }
}

void Game::drawOneEnemy(Canvas& g, double distance, int screenX, const Enemy& enemy) const {
    int brightness = std::max(65, static_cast<int>(230 * (1 - distance / 2600)));
    if (enemy.flash > 0) {
        brightness = 255;
    }

    RGBA shirt = pal::Shirt;
    RGBA shirtDark = pal::ShirtDark;
    RGBA pants = pal::Pants;
    if (enemy.variant == 1) {
        shirt = RGBA(90, 70, 55);
        shirtDark = RGBA(60, 45, 35);
        pants = RGBA(50, 55, 45);
    } else if (enemy.variant == 2) {
        shirt = RGBA(70, 75, 95);
        shirtDark = RGBA(48, 52, 68);
        pants = RGBA(35, 38, 50);
    }

    const RGBA cSkin = shade(enemy.flash <= 0 ? pal::Skin : pal::White, brightness);
    const RGBA cSkinShadow = shade(pal::SkinShadow, brightness);
    const RGBA cShirt = shade(shirt, brightness);
    const RGBA cShirtDark = shade(shirtDark, brightness);
    const RGBA cPants = shade(pants, brightness);
    const RGBA cBoots = shade(pal::Boots, brightness);
    const RGBA cVest = shade(pal::Vest, brightness);
    const RGBA cHelmet = shade(pal::Helmet, brightness);
    const RGBA cHelmetDark = shade(pal::HelmetDark, brightness);
    const RGBA cWebbing = shade(RGBA(38, 43, 34), brightness);
    const RGBA cPlate = shade(RGBA(49, 55, 43), brightness);
    const RGBA cGearDark = shade(RGBA(22, 25, 23), brightness);
    const RGBA cKnee = shade(RGBA(31, 34, 35), brightness);

    // ========================================================
    // PROJECTION
    // ========================================================

    // Same calibrated projection as walls: enemies stand on the floor (feet
    // at wall bottom) and are ~52% of wall height - roughly a 6ft person vs.
    // a 10-11ft wall. Doors use 0.68, so people read smaller than doorways.
    int horizon = static_cast<int>(cameraHorizon());
    double wallH = HEIGHT * WALL_SCALE / std::max(1.0, distance);
    wallH = std::max(24.0, std::min(HEIGHT * 2.0, wallH));
    double projectedHeight = wallH * 0.52;
    int feetY = horizon + static_cast<int>(wallH / 2.0);

    const Affine enemyTransform = g.getTransform();
    if (enemy.dead) {
        double fall = std::min(1.0, enemy.deathT * 2.2);
        g.rotate(enemy.ragdollAngle * fall, screenX, feetY);
    }

    // Which way is the enemy facing relative to the camera? Mirrors the
    // weapon side and hides the face when they look away.
    const Vec2 cam = eye();
    const double toCam = std::atan2(cam.y - enemy.y, cam.x - enemy.x);
    const double rel = normAng(enemy.facing - toCam);
    const bool away = !enemy.dead && std::fabs(rel) > 2.2;
    const double rightX = std::cos(player.angle + kPi / 2);
    const double rightY = std::sin(player.angle + kPi / 2);
    const int dir = std::cos(enemy.facing) * rightX + std::sin(enemy.facing) * rightY >= 0 ? 1 : -1;
    auto mx = [&](int x) { return dir > 0 ? x : 2 * screenX - x; };

    int bodyH = std::max(24, static_cast<int>(projectedHeight));
    int bodyW = std::max(16, bodyH / 2);
    int legH = static_cast<int>(bodyH * 0.45);
    int torsoH = bodyH - legH;
    int bodyY = feetY - bodyH;
    int hipY = bodyY + torsoH;

    double speed01 = std::max(0.0, std::min(1.0, std::hypot(enemy.vx, enemy.vy) / 120.0));
    // Idle breathing when still, bigger leg swings when moving.
    double breathe = std::sin(timeNow * 4.4) * bodyH * 0.008;
    double walk = std::sin(enemy.walk) * (bodyH * (0.008 + 0.035 * speed01));
    int stepL = static_cast<int>(walk * 0.9);
    int stepR = static_cast<int>(-walk * 0.9);
    // Vertical bob: rises on each step, settles when idle.
    int enemyBobY = static_cast<int>(std::fabs(std::cos(enemy.walk)) * bodyH * 0.02 * speed01 + breathe);
    bodyY -= enemyBobY;
    hipY -= enemyBobY;
    feetY -= enemyBobY / 2;

    int slices = std::max(8, bodyW / 3);
    int stripW = std::max(2, bodyW / slices + 1);
    int legW = std::max(3, stripW * 2);
    int legLX = screenX - bodyW / 4;
    int legRX = screenX + bodyW / 4;
    const bool legLVisible = !occluded(legLX, distance);
    const bool legRVisible = !occluded(legRX, distance);

    // ========================================================
    // LEGS
    // ========================================================

    g.setColor(cPants);
    g.setStroke(legW, Cap::Butt);
    if (legLVisible) {
        g.drawLine(legLX, hipY, legLX + stepL / 2, feetY - 6);
    }
    if (legRVisible) {
        g.drawLine(legRX, hipY, legRX + stepR / 2, feetY - 6);
    }

    // Boots.
    g.setColor(cBoots);
    if (legLVisible) {
        g.fillRect(legLX - bodyW / 6 + stepL / 2, feetY - 8, bodyW / 3, 7);
    }
    if (legRVisible) {
        g.fillRect(legRX - bodyW / 6 + stepR / 2, feetY - 8, bodyW / 3, 7);
    }

    // Knee pads and boot toe caps break up the pipe-cleaner leg silhouette.
    int kneeY = hipY + (feetY - hipY) * 2 / 3;
    if (legLVisible) {
        g.setColor(cKnee);
        g.fillOval(legLX - legW / 2, kneeY - legW / 2, legW + 2, legW + 2);
        g.setColor(cBoots);
        g.fillRoundRect(legLX - bodyW / 6 + stepL / 2, feetY - 8, bodyW / 3 + 3, 8, 3, 3);
    }
    if (legRVisible) {
        g.setColor(cKnee);
        g.fillOval(legRX - legW / 2, kneeY - legW / 2, legW + 2, legW + 2);
        g.setColor(cBoots);
        g.fillRoundRect(legRX - bodyW / 6 + stepR / 2, feetY - 8, bodyW / 3 + 3, 8, 3, 3);
    }

    // Ground shadow.
    if (!enemy.dead && !occluded(screenX, distance)) {
        g.setColor(RGBA(0, 0, 0, 70));
        int shadowW = static_cast<int>(bodyW * 1.1);
        g.fillOval(screenX - shadowW / 2, feetY - 7, shadowW, 9);
    }

    // ========================================================
    // TORSO (vertical slices, each z-tested against the walls)
    // ========================================================

    g.setStroke(stripW, Cap::Butt);
    g.setColor(cShirt);
    for (int s = 0; s < slices; s++) {
        int sx = static_cast<int>(screenX - bodyW / 2.0 + (s + 0.5) * bodyW / slices);
        if (sx < 0 || sx >= WIDTH || occluded(sx, distance)) {
            continue;
        }
        g.drawLine(sx, bodyY + 6, sx, hipY);
    }
    g.setStroke(1);

    // Vest.
    int vestW = static_cast<int>(bodyW * 0.55);
    if (!occluded(screenX, distance)) {
        int vestY = bodyY + 10;
        int vestH = static_cast<int>(torsoH * 0.55);
        g.setColor(cVest);
        g.fillRect(screenX - vestW / 2, vestY, vestW, vestH);

        // Plate carrier: webbing rows, magazine pouches and a small radio
        // make the torso read as tactical kit rather than a flat shirt.
        g.setColor(cPlate);
        g.fillRoundRect(screenX - vestW / 2 + 2, vestY + 4, vestW - 4, std::max(8, vestH - 8), 5, 5);
        g.setColor(cWebbing);
        for (int row = 0; row < 3; row++) {
            int wy = vestY + 8 + row * std::max(4, vestH / 5);
            g.fillRect(screenX - vestW / 2 + 4, wy, vestW - 8, std::max(2, bodyH / 45));
        }
        int pouchW = std::max(4, vestW / 4);
        int pouchH = std::max(6, vestH / 3);
        for (int pouch = -1; pouch <= 1; pouch++) {
            int px = screenX + pouch * (pouchW + 2) - pouchW / 2;
            g.setColor(cGearDark);
            g.fillRoundRect(px, vestY + vestH / 2, pouchW, pouchH, 3, 3);
            g.setColor(cWebbing);
            g.fillRect(px + 1, vestY + vestH / 2 + 2, pouchW - 2, std::max(1, bodyH / 55));
        }
        // Radio on the shoulder with an antenna that moves with the body.
        g.setColor(cGearDark);
        g.fillRoundRect(screenX + vestW / 2 - 4, vestY + 4, std::max(4, bodyW / 8), std::max(8, bodyH / 9), 3, 3);
        g.setStroke(std::max(1, bodyW / 32));
        g.drawLine(screenX + vestW / 2, vestY + 4, screenX + vestW / 2 + bodyW / 10, vestY - bodyH / 12);
        g.setStroke(1);
    }

    // ========================================================
    // ARMS / GUN
    // ========================================================

    int armY = bodyY + 18;
    double raise = std::max(0.0, std::min(1.0, enemy.raise));
    int gunBackX = screenX + 2;
    int gunBackY = static_cast<int>(armY + 12 - raise * 13);
    int gunLen = std::max(26, static_cast<int>(bodyW * 1.15));
    int gunTipX = gunBackX + gunLen;
    int gunTipY = gunBackY - 3;
    int gunW = std::max(4, bodyW / 5);
    int gunMid = gunBackX + static_cast<int>(gunLen * 0.55);
    int gunFore = gunBackX + static_cast<int>(gunLen * 0.8);
    int gunGrip = gunBackX + static_cast<int>(gunLen * 0.3);

    const RGBA cGun = shade(pal::Gunmetal, brightness);
    const RGBA cGunLight = shade(pal::GunmetalLight, brightness);
    const RGBA cWood = shade(pal::Wood, brightness);

    // Stock.
    g.setStroke(std::max(3, gunW - 1));
    g.setColor(shade(pal::WoodDark, brightness));
    segLine(g, mx(gunBackX - bodyW / 3), gunBackY + 3, mx(gunBackX + 2), gunBackY + 1, distance);
    // Receiver + highlight.
    g.setStroke(gunW + 1);
    g.setColor(cGun);
    segLine(g, mx(gunBackX), gunBackY, mx(gunMid), gunBackY - 2, distance);
    g.setStroke(std::max(2, gunW / 2));
    g.setColor(cGunLight);
    segLine(g, mx(gunBackX), gunBackY - gunW / 2 - 1, mx(gunMid), gunBackY - 2 - gunW / 2 - 1, distance);
    // Handguard + barrel.
    g.setStroke(gunW);
    g.setColor(cWood);
    segLine(g, mx(gunMid), gunBackY - 2, mx(gunFore), gunBackY - 3, distance);
    g.setStroke(std::max(2, gunW - 1));
    g.setColor(cGun);
    segLine(g, mx(gunFore), gunBackY - 3, mx(gunTipX), gunTipY, distance);

    // Arms.
    g.setStroke(std::max(3, bodyW / 6));
    g.setColor(cShirtDark);
    segLine(g, mx(screenX - bodyW / 2), armY + static_cast<int>((1 - raise) * 8), mx(gunGrip), gunBackY + 2, distance);
    segLine(g, mx(screenX + bodyW / 2), armY + static_cast<int>((1 - raise) * 6), mx(gunMid), gunBackY + 1, distance);

    // Hands.
    g.setColor(cSkin);
    if (!occluded(mx(gunGrip), distance)) {
        g.fillOval(mx(gunGrip) - 3, gunBackY - 2, 7, 7);
    }
    if (!occluded(mx(gunMid), distance)) {
        g.fillOval(mx(gunMid) - 3, gunBackY - 3, 7, 7);
    }

    // Muzzle flash.
    const int tipX = mx(gunTipX);
    if (enemy.muzzleT > 0 && tipX >= 0 && tipX < WIDTH && !occluded(tipX, distance)) {
        int flashSize = std::max(5, gunW + 5);
        int fx = dir > 0 ? tipX - 2 : tipX - flashSize - 4;
        g.setColor(pal::TracerGlow);
        g.fillOval(fx, gunTipY - flashSize / 2, flashSize + 6, flashSize);
        g.setColor(pal::TracerCore);
        g.fillOval(dir > 0 ? tipX + 1 : tipX - flashSize - 1, gunTipY - flashSize / 4, flashSize, flashSize / 2 + 2);
    }

    // ========================================================
    // HEAD (2px columns, each z-tested)
    // ========================================================

    g.setStroke(2);
    int headR = std::max(9, bodyH / 7);
    int headY = bodyY - headR + 4;
    for (int hx = screenX - headR; hx <= screenX + headR; hx += 2) {
        if (hx < 0 || hx >= WIDTH || occluded(hx, distance)) {
            continue;
        }
        double hd = std::abs(hx - screenX) / static_cast<double>(std::max(1, headR));
        if (hd > 1) {
            continue;
        }
        int half = static_cast<int>(headR * std::sqrt(1 - hd * hd));
        g.setColor(away ? cHelmetDark : cSkin);
        g.drawLine(hx, headY - half, hx, headY + half);
        g.setColor(cHelmet);
        g.drawLine(hx, headY - headR - 1, hx, headY - 2);
    }
    g.setStroke(1);

    if (!occluded(screenX, distance)) {
        // Neck.
        g.setColor(cSkinShadow);
        g.fillRect(screenX - headR / 3, headY + headR - 4, headR * 2 / 3, 6);

        // Helmet brim and mounting plate.
        g.setColor(cHelmetDark);
        g.drawLine(screenX - headR, headY - 2, screenX + headR, headY - 2);
        g.fillRoundRect(screenX - headR / 5, headY - headR - 2,
                        std::max(3, headR * 2 / 5), std::max(3, headR / 3), 3, 3);

        // Dark ballistic goggles and a lower face wrap give the character a
        // readable focal point without cartoon eyes. Seen from behind:
        // just the helmet's back and the goggle strap.
        int goggleW = std::max(8, headR * 2 - 2);
        if (away) {
            g.setColor(cHelmetDark);
            g.fillRect(screenX - headR, headY - 2, headR * 2, std::max(2, headR / 5));
        } else {
        int goggleH = std::max(4, headR / 2);
        g.setColor(shade(RGBA(12, 20, 23), brightness));
        g.fillRoundRect(screenX - goggleW / 2, headY - goggleH / 2, goggleW, goggleH, goggleH / 2, goggleH / 2);
        g.setColor(shade(RGBA(82, 124, 130), brightness));
        g.fillRoundRect(screenX - goggleW / 2 + 2, headY - goggleH / 2 + 1,
                        std::max(3, goggleW - 4), std::max(2, goggleH / 2), 3, 3);
        g.setColor(cHelmetDark);
        g.fillRoundRect(screenX - headR, headY + headR / 3, headR * 2, std::max(4, headR / 2), 3, 3);
        }
        // Ear protection cups at the edge of the helmet.
        g.fillOval(screenX - headR - 3, headY - 2, std::max(4, headR / 2), std::max(6, headR));
        g.fillOval(screenX + headR - 1, headY - 2, std::max(4, headR / 2), std::max(6, headR));
    }

    g.setTransform(enemyTransform);

    if (!enemy.dead && !occluded(screenX, distance)) {
        drawAlertMarker(g, screenX, headY - headR - 8, bodyH, enemy);
    }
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
    // Pop when the state just changed.
    if (enemy.markerT < 0.25 && st != AwareState::Unaware) {
        size = size == 14 ? 20 : 28;
    }
    g.setFont(size, true);
    int w = g.stringWidth(mark);
    g.setColor(RGBA(0, 0, 0, col.a / 2));
    g.drawString(mark, screenX - w / 2 + 1, topY + 1);
    g.setColor(col);
    g.drawString(mark, screenX - w / 2, topY);
}

// Draws a line in ~4px pieces, skipping the pieces whose screen column is
// behind a wall (sprites have no per-pixel depth test).
void Game::segLine(Canvas& g, int x0, int y0, int x1, int y1, double distance) const {
    int steps = std::max(1, std::abs(x1 - x0) / 4);
    int px = x0;
    int py = y0;
    for (int i = 1; i <= steps; i++) {
        int nx = x0 + (x1 - x0) * i / steps;
        int ny = y0 + (y1 - y0) * i / steps;
        int mid = (px + nx) / 2;
        if (mid >= 0 && mid < WIDTH && !occluded(mid, distance)) {
            g.drawLine(px, py, nx, ny);
        }
        px = nx;
        py = ny;
    }
}
