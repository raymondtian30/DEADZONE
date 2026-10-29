#include <algorithm>
#include <cmath>
#include <string>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

namespace {

// Font roles used by the HUD (size, bold) - Java's SansSerif equivalents.
void hudFont(Canvas& g) { g.setFont(17, true); }
void smallFont(Canvas& g) { g.setFont(13, false); }
void bigFont(Canvas& g) { g.setFont(44, true); }

RGBA noiseColor(double db) {
    if (db < 40) {
        return RGBA(40, 220, 110);
    }
    if (db < 70) {
        return RGBA(255, 214, 60);
    }
    if (db < 100) {
        return RGBA(255, 140, 40);
    }
    return RGBA(255, 62, 50);
}

RGBA zoneColor(ZoneType z, int alpha) {
    switch (z) {
        case ZoneType::Interior: return RGBA(70, 72, 84, alpha);
        case ZoneType::Warehouse: return RGBA(82, 70, 48, alpha);
        case ZoneType::Street: return RGBA(38, 40, 44, alpha);
        case ZoneType::Courtyard: return RGBA(44, 66, 44, alpha);
        case ZoneType::Yard: return RGBA(66, 58, 44, alpha);
    }
    return RGBA(0, 0, 0, alpha);
}

} // namespace

// ============================================================
// HUD
// ============================================================

void Game::drawHUD(Canvas& g) {
    hudFont(g);

    // ---------- top-center compass strip
    static const char* const dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    double heading = -player.angle;
    while (heading < 0) {
        heading += kPi * 2;
    }
    while (heading >= kPi * 2) {
        heading -= kPi * 2;
    }
    const int compassW = 300;
    const int compassX = WIDTH / 2 - compassW / 2;
    const int compassY = 10;

    g.setColor(RGBA(0, 0, 0, 120));
    g.fillRoundRect(compassX - 10, compassY, compassW + 20, 34, 12, 12);
    g.setColor(RGBA(255, 255, 255, 90));
    g.drawRoundRect(compassX - 10, compassY, compassW + 20, 34, 12, 12);

    // Tick every 15 deg, label cardinals, show a +/- 60 deg window.
    for (int deg = 0; deg < 360; deg += 15) {
        double rel = normAng(toRadians(deg) - heading);
        if (std::fabs(rel) > kPi / 3) {
            continue;
        }
        int tx = WIDTH / 2 + static_cast<int>(rel / (kPi / 3) * (compassW / 2));
        bool cardinal = deg % 90 == 0;
        g.setColor(cardinal ? pal::White : RGBA(255, 255, 255, 120));
        g.fillRect(tx, compassY + (cardinal ? 6 : 12), 2, cardinal ? 10 : 6);
        if (cardinal) {
            std::string label = dirs[deg / 45];
            int lw = g.stringWidth(label);
            g.drawString(label, tx - lw / 2, compassY + 28);
        }
    }

    // Center caret.
    {
        const double xs[3] = {WIDTH / 2.0 - 5, WIDTH / 2.0 + 5, WIDTH / 2.0};
        const double ys[3] = {compassY + 2.0, compassY + 2.0, compassY + 9.0};
        g.setColor(pal::Yellow);
        g.fillPolygon(xs, ys, 3);
    }

    // ---------- crosshair (clean dot + ticks)
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    double gap = (8 + muzzle * 30 + recoil * 0.8) * (1 - ads01 * 0.6);
    int spread = static_cast<int>(std::min(26.0, gap));
    const bool shotFlash = crossFlashT > 0;

    if (ads01 > 0.6) {
        // Aiming: draw a scope ring instead of the hip crosshair.
        int scopeR = static_cast<int>(std::min(WIDTH, HEIGHT) * 0.42);
        g.setColor(pal::ScopeBlack);
        g.fillRect(0, 0, WIDTH, cy - scopeR);
        g.fillRect(0, cy + scopeR, WIDTH, HEIGHT - (cy + scopeR));
        g.fillRect(0, cy - scopeR, cx - scopeR, scopeR * 2);
        g.fillRect(cx + scopeR, cy - scopeR, WIDTH - (cx + scopeR), scopeR * 2);
        // Mask the corners between the ring and the bands above.
        int cornerW = static_cast<int>(scopeR * 0.45) + 4;
        int maskR = scopeR + cornerW / 2;
        g.setStroke(cornerW);
        g.drawOval(cx - maskR, cy - maskR, maskR * 2, maskR * 2);

        g.setColor(RGBA(0, 0, 0, 220));
        g.setStroke(10);
        g.drawOval(cx - scopeR, cy - scopeR, scopeR * 2, scopeR * 2);
        g.setColor(RGBA(20, 20, 24));
        g.setStroke(3);
        g.drawOval(cx - scopeR, cy - scopeR, scopeR * 2, scopeR * 2);

        g.setColor(RGBA(230, 230, 230, 230));
        g.setStroke(2);
        g.drawLine(cx - scopeR, cy, cx + scopeR, cy);
        g.drawLine(cx, cy - scopeR, cx, cy + scopeR);
        g.fillOval(cx - 2, cy - 2, 4, 4);
        g.setColor(RGBA(230, 230, 230, 120));
        g.drawOval(cx - scopeR / 2, cy - scopeR / 2, scopeR, scopeR);
        g.setStroke(1);
    } else {
        auto ticks = [&] {
            g.drawLine(cx - spread - 9, cy, cx - spread, cy);
            g.drawLine(cx + spread, cy, cx + spread + 9, cy);
            g.drawLine(cx, cy - spread - 9, cx, cy - spread);
            g.drawLine(cx, cy + spread, cx, cy + spread + 9);
        };
        g.setColor(RGBA(0, 0, 0, 140));
        g.setStroke(4, Cap::Round);
        ticks();
        g.setColor(shotFlash ? pal::Yellow : pal::White);
        g.setStroke(2, Cap::Round);
        ticks();
        g.fillOval(cx - 2, cy - 2, 4, 4);
        g.setStroke(1);
    }

    if (!hudMsg.empty()) {
        hudFont(g);
        int mw = g.stringWidth(hudMsg);
        g.setColor(RGBA(0, 0, 0, 130));
        g.fillRoundRect(cx - mw / 2 - 10, cy + 26, mw + 20, 26, 13, 13);
        g.setColor(pal::White);
        g.drawString(hudMsg, cx - mw / 2, cy + 44);
    }

    // Diagonal flash marks while a shot is fired.
    if (shotFlash) {
        g.setColor(pal::Yellow);
        g.setStroke(3);
        int h = spread + 12;
        g.drawLine(cx - h, cy - h, cx - h + 7, cy - h + 7);
        g.drawLine(cx + h, cy - h, cx + h - 7, cy - h + 7);
        g.drawLine(cx - h, cy + h, cx - h + 7, cy + h - 7);
        g.drawLine(cx + h, cy + h, cx + h - 7, cy + h - 7);
        g.setStroke(1);
    }

    // Hide the hip-fire viewmodel while scoped: the gun is "at your eye",
    // so only the scope ring + crosshair remain.
    if (ads01 < 0.6 && !thirdPerson) {
        drawGun(g);
    }

    drawStatusCard(g);
    drawNoiseMeter(g);
    drawMinimap(g);

    // Death screen.
    if (player.health <= 0) {
        g.setColor(RGBA(0, 0, 0, 120));
        g.fillRect(0, 0, WIDTH, HEIGHT);

        g.setFont(48, true);
        g.setColor(pal::Red);
        const std::string text = "YOU DIED";
        g.drawString(text, WIDTH / 2 - g.stringWidth(text) / 2, HEIGHT / 2);

        g.setFont(22, false);
        g.setColor(pal::White);
        const std::string hint = "Press N for a new map or ESC to quit";
        g.drawString(hint, WIDTH / 2 - g.stringWidth(hint) / 2, HEIGHT / 2 + 45);
    }

    // Damage vignette.
    if (player.health < 55 && player.health > 0) {
        double a = std::min(0.40, (55 - player.health) / 55.0 * 0.40);
        g.setColor(RGBA(200, 20, 20, static_cast<int>(a * 255)));
        g.setStroke(46);
        g.drawRect(23, 23, WIDTH - 46, HEIGHT - 46);
        g.setStroke(1);
    }

    // Controls hint (single dim line).
    smallFont(g);
    g.setColor(RGBA(255, 255, 255, 110));
    g.drawString("1/2 Weapon  3 Camera  V Fire  T Suppressor  G Grenade  F Kick  R Reload  Q/E Lean  "
                 "M Map  N New Map", 14, HEIGHT - 14);
}

void Game::drawStatusCard(Canvas& g) {
    int magNow = player.weapon == 0 ? player.mag : player.secondaryMag;
    int magSizeNow = player.weapon == 0 ? player.magSize : player.secondaryMagSize;
    int reserveNow = player.weapon == 0 ? player.reserve : player.secondaryReserve;

    const int cardX = 14;
    const int cardW = 250;
    const int cardH = player.reloading ? 134 : 120;
    const int cardY = HEIGHT - cardH - 40;

    g.setColor(RGBA(0, 0, 0, 120));
    g.fillRoundRect(cardX, cardY, cardW, cardH, 12, 12);
    g.setColor(RGBA(255, 255, 255, 60));
    g.drawRoundRect(cardX, cardY, cardW, cardH, 12, 12);

    smallFont(g);
    g.setColor(RGBA(255, 255, 255, 200));
    std::string weaponName = player.weapon == 0 ? "RIFLE" : "PISTOL";
    std::string modeName = player.weapon == 0 ? FIRE_MODE_NAMES[player.fireMode] : "SEMI";
    g.drawString(weaponName + "  -  " + modeName, cardX + 14, cardY + 20);
    if (suppressedNow() || (player.weapon == 0 && player.suppressorT > 0)) {
        int tx = cardX + 14 + g.stringWidth(weaponName + "  -  " + modeName) + 10;
        int chipA = player.suppressorT > 0 ? 30 + static_cast<int>(110 * std::fabs(std::sin(timeNow * 9))) : 60;
        g.setColor(RGBA(120, 200, 255, chipA));
        g.fillRoundRect(tx - 4, cardY + 7, 38, 17, 8, 8);
        g.setColor(RGBA(150, 215, 255));
        g.drawString("SUP", tx + 4, cardY + 20);
    }

    bigFont(g);
    g.setColor(pal::White);
    g.drawString(std::to_string(magNow) + " / " + std::to_string(reserveNow), cardX + 12, cardY + 62);

    int pips = std::min(magSizeNow, 30);
    int pipW = std::max(3, (cardW - 28) / std::max(1, pips));
    for (int i = 0; i < pips; i++) {
        g.setColor(i < magNow ? pal::Yellow : RGBA(255, 255, 255, 40));
        g.fillRect(cardX + 14 + i * pipW, cardY + 72, pipW - 2, 6);
    }

    // Health: label sits clearly above its own bar.
    int hpBarY = cardY + 102;
    g.setColor(RGBA(255, 255, 255, 40));
    g.fillRoundRect(cardX + 14, hpBarY, cardW - 28, 9, 5, 5);
    RGBA hpCol = player.health >= 60 ? pal::Green : player.health >= 30 ? pal::Yellow : pal::Red;
    int hpW = static_cast<int>((cardW - 28) * std::max(0.0, player.health) / 100.0);
    g.setColor(hpCol);
    g.fillRoundRect(cardX + 14, hpBarY, hpW, 9, 5, 5);

    smallFont(g);
    g.setColor(pal::White);
    g.drawString("HP " + std::to_string(static_cast<int>(player.health)), cardX + 14, hpBarY - 5);
    const std::string frags = "FRAG x" + std::to_string(player.grenades);
    g.setColor(player.grenades > 0 ? RGBA(255, 255, 255, 200) : RGBA(255, 255, 255, 80));
    g.drawString(frags, cardX + cardW - 14 - g.stringWidth(frags), hpBarY - 5);

    if (player.reloading) {
        int barW = cardW - 28;
        int filled = static_cast<int>(barW * std::min(1.0, player.reloadT / RELOAD_TIME));
        g.setColor(pal::DarkGray);
        g.fillRect(cardX + 14, cardY + cardH - 12, barW, 5);
        g.setColor(pal::Yellow);
        g.fillRect(cardX + 14, cardY + cardH - 12, filled, 5);
    } else if (magNow == 0) {
        hudFont(g);
        g.setColor(pal::Yellow);
        g.drawString("PRESS R", cardX + 130, cardY + 22);
    }

    // Score chip bottom-right (quiet, out of the way).
    const std::string scoreText = "SCORE " + std::to_string(player.score);
    smallFont(g);
    int sw = 13 + g.stringWidth(scoreText);
    int chipX = WIDTH - sw - 34;
    int chipY = HEIGHT - 74;
    g.setColor(RGBA(0, 0, 0, 120));
    g.fillRoundRect(chipX, chipY, sw + 20, 26, 13, 13);
    g.setColor(pal::White);
    g.drawString(scoreText, chipX + 10, chipY + 18);
}

// ============================================================
// MINIMAP
// ============================================================

void Game::drawMinimap(Canvas& g) const {
    const int mapWidth = 148;
    const int mapHeight = 118;
    const int mapX = WIDTH - mapWidth - 16;
    const int mapY = 54;
    const double scaleX = mapWidth / static_cast<double>(MAP_W);
    const double scaleY = mapHeight / static_cast<double>(MAP_H);

    if (showBigMap) {
        drawBigMap(g);
    }

    g.setColor(RGBA(10, 12, 14, 165));
    g.fillRoundRect(mapX, mapY, mapWidth, mapHeight, 12, 12);
    g.setColor(RGBA(255, 255, 255, 70));
    g.drawRoundRect(mapX, mapY, mapWidth, mapHeight, 12, 12);

    for (const Zone& z : zones) {
        g.setColor(zoneColor(z.type, 150));
        g.fillRect(mapX + z.r.x * scaleX, mapY + z.r.y * scaleY, z.r.width * scaleX, z.r.height * scaleY);
    }
    g.setColor(RGBA(120, 120, 120, 200));
    for (const IRect& wall : walls) {
        g.fillRect(mapX + static_cast<int>(wall.x * scaleX), mapY + static_cast<int>(wall.y * scaleY),
                   std::max(1, static_cast<int>(wall.width * scaleX)),
                   std::max(1, static_cast<int>(wall.height * scaleY)));
    }

    // Doors (brown ticks).
    g.setColor(pal::DoorLight);
    for (const Door& door : doors) {
        IRect r = door.rect();
        g.fillRect(mapX + static_cast<int>(r.x * scaleX), mapY + static_cast<int>(r.y * scaleY),
                   std::max(2, static_cast<int>(r.width * scaleX)),
                   std::max(2, static_cast<int>(r.height * scaleY)));
    }

    // Gunfire pings only (no constant enemy dots) + "M" hint.
    for (const Ping& ping : pings) {
        double a = std::max(0.0, 1 - ping.age / PING_LIFE);
        g.setColor(RGBA(255, 80, 60, static_cast<int>(a * 230)));
        g.fillOval(mapX + static_cast<int>(ping.x * scaleX) - 3, mapY + static_cast<int>(ping.y * scaleY) - 3, 6, 6);
    }

    g.setColor(RGBA(255, 255, 255, 120));
    g.setFont(11, false);
    g.drawString("M", mapX + mapWidth - 13, mapY + 14);

    // Player.
    int px = mapX + static_cast<int>(player.x * scaleX);
    int py = mapY + static_cast<int>(player.y * scaleY);
    g.setColor(pal::Green);
    g.fillOval(px - 4, py - 4, 8, 8);
    g.setColor(pal::Blue);
    g.drawLine(px, py, px + static_cast<int>(std::cos(player.angle) * 20),
               py + static_cast<int>(std::sin(player.angle) * 20));
}

// Full map overlay (M toggles). Same dots as minimap, bigger.
void Game::drawBigMap(Canvas& g) const {
    const int w = 560;
    const int h = 420;
    const int x = WIDTH / 2 - w / 2;
    const int y = HEIGHT / 2 - h / 2;
    const double sx = w / static_cast<double>(MAP_W);
    const double sy = h / static_cast<double>(MAP_H);

    g.setColor(RGBA(5, 6, 8, 200));
    g.fillRoundRect(x, y, w, h, 16, 16);
    g.setColor(RGBA(255, 255, 255, 90));
    g.drawRoundRect(x, y, w, h, 16, 16);

    for (const Zone& z : zones) {
        g.setColor(zoneColor(z.type, 170));
        g.fillRect(x + z.r.x * sx, y + z.r.y * sy, z.r.width * sx, z.r.height * sy);
    }
    g.setColor(RGBA(150, 150, 150, 220));
    for (const IRect& wall : walls) {
        g.fillRect(x + static_cast<int>(wall.x * sx), y + static_cast<int>(wall.y * sy),
                   std::max(1, static_cast<int>(wall.width * sx)),
                   std::max(1, static_cast<int>(wall.height * sy)));
    }

    g.setColor(pal::DoorLight);
    for (const Door& door : doors) {
        IRect r = door.rect();
        g.fillRect(x + static_cast<int>(r.x * sx), y + static_cast<int>(r.y * sy),
                   std::max(2, static_cast<int>(r.width * sx)),
                   std::max(2, static_cast<int>(r.height * sy)));
    }

    for (const Ping& ping : pings) {
        double a = std::max(0.0, 1 - ping.age / PING_LIFE);
        g.setColor(RGBA(255, 80, 60, static_cast<int>(a * 230)));
        g.fillOval(x + static_cast<int>(ping.x * sx) - 4, y + static_cast<int>(ping.y * sy) - 4, 8, 8);
    }

    int px = x + static_cast<int>(player.x * sx);
    int py = y + static_cast<int>(player.y * sy);
    g.setColor(pal::Green);
    g.fillOval(px - 5, py - 5, 10, 10);
    g.setColor(pal::White);
    g.drawLine(px, py, px + static_cast<int>(std::cos(player.angle) * 26),
               py + static_cast<int>(std::sin(player.angle) * 26));

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 160));
    g.drawString("M to close", x + 14, y + h - 12);
    const std::string name = "MAP: " + mapName;
    g.drawString(name, x + w - 14 - g.stringWidth(name), y + h - 12);
}

// ============================================================
// NOISE METER
// ============================================================

// How loud the player is right now: smoothed dB readout, a bar coloured
// by danger band, the current noise source, a pulse on loud events, and a
// warning when an enemy heard it (no direction, count or position).
void Game::drawNoiseMeter(Canvas& g) {
    const int w = 250;
    const int h = 50;
    const int x = 14;
    const int cardH = player.reloading ? 134 : 120;
    const int y = HEIGHT - cardH - 40 - h - 10;
    const RGBA col = noiseColor(meterDb);

    if (meterPulse > 0) {
        int grow = static_cast<int>((1 - meterPulse) * 12);
        g.setColor(noiseColor(meterPeak).withAlpha(static_cast<int>(meterPulse * 190)));
        g.setStroke(3);
        g.drawRoundRect(x - grow, y - grow, w + 2 * grow, h + 2 * grow, 14 + grow, 14 + grow);
        g.setStroke(1);
    }
    g.setColor(RGBA(0, 0, 0, 120));
    g.fillRoundRect(x, y, w, h, 12, 12);
    g.setColor(RGBA(255, 255, 255, 60));
    g.drawRoundRect(x, y, w, h, 12, 12);

    smallFont(g);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("NOISE", x + 12, y + 18);
    g.setColor(col);
    g.drawString(meterLabel, x + 12 + g.stringWidth("NOISE") + 10, y + 18);
    hudFont(g);
    const std::string dbText = std::to_string(static_cast<int>(std::round(meterDb))) + " dB";
    g.setColor(pal::White);
    g.drawString(dbText, x + w - 12 - g.stringWidth(dbText), y + 19);

    // Bar: dim danger bands behind, live level in front.
    const int bx = x + 12;
    const int by = y + 28;
    const int bw = w - 24;
    const int bh = 10;
    const double maxDb = 140;
    const double bands[5] = {0, 40, 70, 100, maxDb};
    for (int i = 0; i < 4; i++) {
        int x0 = bx + static_cast<int>(bw * bands[i] / maxDb);
        int x1 = bx + static_cast<int>(bw * bands[i + 1] / maxDb);
        g.setColor(noiseColor(bands[i] + 1).withAlpha(45));
        g.fillRect(x0, by, x1 - x0, bh);
    }
    int fill = static_cast<int>(bw * std::min(1.0, std::max(0.0, meterDb / maxDb)));
    g.fillVerticalGradient(bx, by, fill, bh, col, col.withAlpha(170));
    // Peak tick.
    int peakX = bx + static_cast<int>(bw * std::min(1.0, meterPeak / maxDb));
    g.setColor(RGBA(255, 255, 255, 180));
    g.fillRect(peakX - 1, by - 2, 2, bh + 4);
    g.setColor(RGBA(255, 255, 255, 70));
    for (int i = 1; i < 4; i++) {
        g.fillRect(bx + static_cast<int>(bw * bands[i] / maxDb), by + bh + 2, 1, 4);
    }

    // Heard warning chip above the meter.
    if (alertedT > 0 || heardT > 0) {
        const bool alerted = alertedT > 0;
        const std::string text = alerted ? "ALERTED" : "HEARD";
        double blink = 0.6 + 0.4 * std::sin(timeNow * (alerted ? 14 : 8));
        smallFont(g);
        int tw = g.stringWidth(text) + 30;
        int cx = x + w - tw;
        int cy = y - 26;
        RGBA chip = alerted ? RGBA(255, 62, 50) : RGBA(255, 190, 60);
        g.setColor(RGBA(0, 0, 0, 140));
        g.fillRoundRect(cx, cy, tw, 20, 10, 10);
        g.setColor(chip.withAlpha(static_cast<int>(255 * blink)));
        g.fillOval(cx + 8, cy + 6, 8, 8);
        g.drawString(text, cx + 22, cy + 15);
    }
}
