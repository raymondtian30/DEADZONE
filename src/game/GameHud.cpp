#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/Game.h"
#include "core/Pack.h"
#include "gfx/Canvas.h"
#include "ui/Menus.h"

using namespace cfg;

namespace {

// Font roles used by the HUD (size, bold) - Java's SansSerif equivalents.
void hudFont(Canvas& g) { g.setFont(17, true); }
void smallFont(Canvas& g) { g.setFont(13, false); }
void bigFont(Canvas& g) { g.setFont(44, true); }

// Shared HUD panel: dark translucent body, a faint top sheen, thin rim.
void panel(Canvas& g, double x, double y, double w, double h, double r = 12) {
    g.setColor(RGBA(6, 8, 10, 150));
    g.fillRoundRect(x, y, w, h, r, r);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRoundRect(x + 2, y + 2, w - 4, h * 0.42, r - 2, r - 2);
    g.setColor(RGBA(255, 255, 255, 52));
    g.setStroke(1);
    g.drawRoundRect(x, y, w, h, r, r);
}

std::string mmss(double seconds) {
    int s = static_cast<int>(seconds);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

void centered(Canvas& g, const std::string& s, int cx, int y) { g.drawString(s, cx - g.stringWidth(s) / 2, y); }

RGBA noiseColor(double db) {
    if (db < 42) {
        return RGBA(40, 220, 110);
    }
    if (db < 65) {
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
        case ZoneType::Basement: return RGBA(54, 56, 60, alpha);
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

    panel(g, compassX - 10, compassY, compassW + 20, 34);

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

    // Time of day and weather, with what they do to the enemy.
    {
        std::string label = std::string(env::timeName(envResolved.time)) + "  /  " + env::weatherName(envResolved.weather);
        if (*ambientEventName() != '\0') {
            label += std::string("  -  ") + ambientEventName();   // what is covering the sound right now
        }
        const int sight = static_cast<int>(std::round(envLook.sight * 100));
        const int hear = static_cast<int>(std::round(env::hearingRadiusFactor(noiseFloorRise()) * 100));
        const std::string effect = "ENEMY SIGHT " + std::to_string(sight) + "%   HEARING " + std::to_string(hear) + "%";
        g.setFont(12, true);
        const int w = std::max(g.stringWidth(label), g.stringWidth(effect)) + 28;
        panel(g, WIDTH / 2 - w / 2, compassY + 40, w, 38, 10);
        g.setColor(RGBA(255, 214, 90));
        centered(g, label, WIDTH / 2, compassY + 56);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 170));
        centered(g, effect, WIDTH / 2, compassY + 72);
    }

    // How the compound stands: STEALTH with a suspicion bar, or RAIDING once anyone is alert.
    {
        const CompoundState st = compoundState();
        const int bw = 300, bx = WIDTH / 2 - bw / 2, by = compassY + 84;
        panel(g, bx, by, bw, 40, 10);
        g.setFont(13, true);
        if (st.raiding) {
            const double pulse = 0.5 + 0.5 * std::sin(timeNow * 6.0);
            g.setColor(RGBA(255, static_cast<int>(70 + 40 * pulse), 60));
            centered(g, "YOU ARE RAIDING THE COMPOUND", WIDTH / 2, by + 25);
        } else {
            g.setColor(RGBA(150, 235, 160));
            centered(g, "STEALTH", WIDTH / 2, by + 17);
            const int tx = bx + 16, tw = bw - 32, ty = by + 26;
            g.setColor(RGBA(255, 255, 255, 40));
            g.fillRoundRect(tx, ty, tw, 7, 4, 4);
            const int fill = static_cast<int>(tw * st.suspicion);
            if (fill > 0) {
                g.setColor(st.suspicion < 0.5 ? RGBA(150, 235, 160) : RGBA(255, static_cast<int>(210 - 150 * (st.suspicion - 0.5) * 2), 60));
                g.fillRoundRect(tx, ty, std::max(fill, 6), 7, 4, 4);
            }
        }
    }

    // ---------- crosshair (clean dot + ticks)
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    double gap = (8 + muzzle * 30 + recoil * 0.8) * (1 - ads01 * 0.6);
    int spread = static_cast<int>(std::min(26.0, gap));
    const bool shotFlash = crossFlashT > 0;
    // A shoutable target under the crosshair tints it green; the first few times, the key is named.
    const bool canShout = !player.holstered && intimidateCd <= 0 && intimidateTarget() != nullptr;

    const bool scoped = wdef().scoped;
    if (scoped && lensRadius() > 4) {
        drawScopeOverlay(g);
    } else if (ads01 > 0.35) {
        // Aiming through the gun's own sights: just a tiny dot, the sight picture is the reticle.
        g.setColor(RGBA(255, 255, 255, static_cast<int>(180 * std::min(1.0, (ads01 - 0.35) / 0.3))));
        g.fillOval(cx - 1.5, cy - 1.5, 3, 3);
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
        g.setColor(shotFlash ? pal::Yellow : canShout ? RGBA(120, 255, 150) : pal::White);
        g.setStroke(2, Cap::Round);
        ticks();
        g.fillOval(cx - 2, cy - 2, 4, 4);
        g.setStroke(1);
    }

    if (canShout && intimidateHints < 400 && !scoped) {   // about 7 s of showing in total, then the player knows
        intimidateHints++;
        smallFont(g);
        const std::string line = "[" + keyName(settings_.keys[settings::ACT_INTERACT]) + "] ORDER HANDS UP";
        g.setColor(RGBA(0, 0, 0, 170));
        centered(g, line, cx + 1, cy + 47);
        g.setColor(RGBA(120, 255, 150, 220));
        centered(g, line, cx, cy + 46);
    }

    if (!hudMsg.empty()) {
        hudFont(g);
        int mw = g.stringWidth(hudMsg);
        g.setColor(RGBA(0, 0, 0, 130));
        g.fillRoundRect(cx - mw / 2 - 10, cy + 26, mw + 20, 26, 13, 13);
        g.setColor(pal::White);
        g.drawString(hudMsg, cx - mw / 2, cy + 44);
    }

    // Hit marker: white X on a hit, red on a kill.
    if (hitMarkerT > 0) {
        double a = std::min(1.0, hitMarkerT / 0.12);
        g.setColor((hitMarkerKill ? RGBA(255, 70, 60) : pal::White).withAlpha(static_cast<int>(230 * a)));
        g.setStroke(hitMarkerKill ? 3 : 2, Cap::Round);
        int r0 = 9;
        int r1 = hitMarkerKill ? 20 : 16;
        g.drawLine(cx - r1, cy - r1, cx - r0, cy - r0);
        g.drawLine(cx + r1, cy - r1, cx + r0, cy - r0);
        g.drawLine(cx - r1, cy + r1, cx - r0, cy + r0);
        g.drawLine(cx + r1, cy + r1, cx + r0, cy + r0);
        g.setStroke(1);
    }

    // Incoming fire: a red arc on the side the shot came from.
    for (const DamageDir& dd : damageDirs) {
        double rel = normAng(dd.angle - player.angle);
        double a = std::min(1.0, dd.t / 0.6);
        g.setColor(RGBA(255, 50, 40, static_cast<int>(200 * a)));
        g.setStroke(7, Cap::Round);
        const double radius = 150;
        double prevX = 0, prevY = 0;
        for (int k = 0; k <= 10; k++) {
            double t = rel - 0.3 + 0.6 * k / 10.0 - kPi / 2;
            double x = cx + std::cos(t) * radius;
            double y = cy + std::sin(t) * radius;
            if (k > 0) {
                g.drawLine(prevX, prevY, x, y);
            }
            prevX = x;
            prevY = y;
        }
        g.setStroke(1);
    }

    // The gun stays in view while aiming (sights lined up on the crosshair; behind a scope lens it sits below it).
    if (!thirdPerson && !(player.holstered && player.meleeT <= 0)) {
        if (player.meleeT > 0 || meleeEquipped) {
            drawMelee(g);   // the blade replaces the gun for the length of the swing, and while it is out
        } else {
            // Behind a scope lens the gun sits as it does behind a red dot (eye on the sight line), but the lens is
            // the glass in front of your eye: only the part of the gun below its rim, the back of the gun, shows.
            const double lensR = wdef().scoped ? lensRadius() : 0.0;
            if (lensR > 4) {
                g.setClip(0, HEIGHT / 2.0 + lensR - 3, WIDTH, HEIGHT);
            }
            drawViewmodel(g);
            if (lensR > 4) {
                g.clearClip();
            }
            drawThrowHand(g);
        }
    }

    drawStatusCard(g);
    drawObjective(g);
    drawLastEnemies(g);
    drawExtractionMarker(g);
    if (player.healT > 0 || medEquipped) {
        // The medkit in hand (and a progress bar once it is in use).
        const double k = player.healT > 0 ? 1.0 - player.healT / bal::MEDKIT_TIME : 0.0;
        const double bx = WIDTH - 330 + 40 * (1 - std::min(1.0, k * 6));
        g.setColor(RGBA(0, 0, 0, 70));
        g.fillOval(bx - 10, HEIGHT - 70, 140, 16);
        g.setColor(RGBA(236, 238, 240));
        g.fillRoundRect(bx, HEIGHT - 190, 120, 90, 12, 12);
        g.setColor(RGBA(196, 200, 206));
        g.fillRect(bx, HEIGHT - 150, 120, 4);
        g.setColor(RGBA(210, 40, 36));
        g.fillRect(bx + 48, HEIGHT - 176, 24, 62);
        g.fillRect(bx + 29, HEIGHT - 157, 62, 24);
        const int cxp = WIDTH / 2;
        g.setFont(13, true);
        if (player.healT > 0) {
            g.setColor(RGBA(255, 255, 255, 60));
            g.fillRoundRect(cxp - 90, HEIGHT / 2 + 70, 180, 10, 5, 5);
            g.setColor(RGBA(120, 230, 140));
            g.fillRoundRect(cxp - 90, HEIGHT / 2 + 70, 180 * k, 10, 5, 5);
            g.drawString("HEALING", cxp - g.stringWidth("HEALING") / 2, HEIGHT / 2 + 64);
        } else {
            g.setColor(RGBA(120, 230, 140));
            g.drawString("CLICK TO USE", cxp - g.stringWidth("CLICK TO USE") / 2, HEIGHT / 2 + 64);
        }
    }
    drawNoiseMeter(g);
    drawMinimap(g);

    // Death screen.
    if (player.health <= 0) {
        g.fillVerticalGradient(0, 0, WIDTH, HEIGHT, RGBA(40, 0, 0, 120), RGBA(0, 0, 0, 200));
        const int w = 420;
        const int h = 250;
        const int x = WIDTH / 2 - w / 2;
        const int y = HEIGHT / 2 - h / 2;
        panel(g, x, y, w, h, 16);
        g.setFont(44, true);
        g.setColor(RGBA(255, 70, 60));
        const std::string text = "K.I.A.";
        g.drawString(text, WIDTH / 2 - g.stringWidth(text) / 2, y + 62);
        g.setFont(15, false);
        g.setColor(RGBA(255, 255, 255, 150));
        if (!deathCause.empty()) {
            g.setFont(14, true);
            g.setColor(RGBA(255, 214, 90));
            g.drawString(deathCause, WIDTH / 2 - g.stringWidth(deathCause) / 2, y + 108);
        }
        g.setFont(15, false);
        g.setColor(RGBA(255, 255, 255, 150));
        const std::string where = "MAP: " + mapName;
        g.drawString(where, WIDTH / 2 - g.stringWidth(where) / 2, y + 88);

        int acc = shotsFired > 0 ? shotsHit * 100 / shotsFired : 0;
        const std::string labels[4] = {"KILLS", "SURVIVED", "ACCURACY", "SCORE"};
        const std::string values[4] = {std::to_string(kills), mmss(aliveTime), std::to_string(acc) + "%",
                                       std::to_string(player.score)};
        for (int i = 0; i < 4; i++) {
            int colX = x + 30 + i * (w - 60) / 4 + (w - 60) / 8;
            g.setFont(12, false);
            g.setColor(RGBA(255, 255, 255, 130));
            g.drawString(labels[i], colX - g.stringWidth(labels[i]) / 2, y + 130);
            g.setFont(24, true);
            g.setColor(pal::White);
            g.drawString(values[i], colX - g.stringWidth(values[i]) / 2, y + 160);
        }
        g.setFont(15, true);
        g.setColor(RGBA(255, 214, 60));
        const std::string hint = "ESC  MENU  (RESTART MAP)";
        g.drawString(hint, WIDTH / 2 - g.stringWidth(hint) / 2, y + h - 30);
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
    {
        // Follows the player's keybinds (Settings > KEYBINDS).
        using namespace settings;
        const Settings& s = settings_;
        auto k = [&](Action a) { return keyName(s.keys[a]); };
        const std::string hint = k(ACT_PRIMARY) + "/" + k(ACT_SECONDARY) + " Weapon  " + k(ACT_MELEE) + " Melee  " + k(ACT_UTIL1) +
                                 " Utility  " + k(ACT_MEDKIT) + " Medkit  " + k(ACT_INVENTORY) + " Backpack  " +
                                 k(ACT_FIRE_MODE) + " Fire mode  " + k(ACT_RELOAD) + " Reload  " +
                                 k(ACT_INTERACT) + " Door/Shout  " + k(ACT_LASER) + " Laser  " + k(ACT_FLASHLIGHT) +
                                 " Light  " + k(ACT_JUMP) + " Jump  " + k(ACT_AIM_TOGGLE) + " Aim  " + k(ACT_LEAN_LEFT) + "/" + k(ACT_LEAN_RIGHT) +
                                 " Lean  " + k(ACT_BIG_MAP) + " Map  Esc Menu";
        g.drawString(hint, 14, HEIGHT - 14);
    }

    // A civilian was shot: the one note about it, in the bottom-right corner.
    if (civilianNoticeT > 0) {
        const std::string head = "YOU KILLED A NON-HOSTILE";
        const std::string tail = "-" + std::to_string(bal::PENALTY_CIVILIAN_SCORE) + " POINTS";
        const double fade = std::min(1.0, civilianNoticeT / 1.0);
        g.setFont(15, true);
        const int w = std::max(g.stringWidth(head), g.stringWidth(tail)) + 28;
        const int x = WIDTH - 16 - w, y = HEIGHT - 112;
        g.setColor(RGBA(0, 0, 0, static_cast<int>(150 * fade)));
        g.fillRoundRect(x, y, w, 46, 10, 10);
        g.setColor(RGBA(255, 70, 60, static_cast<int>(255 * fade)));
        g.drawString(head, x + 14, y + 20);
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, static_cast<int>(210 * fade)));
        g.drawString(tail, x + 14, y + 38);
    }

    // Kill feed under the minimap.
    {
        g.setFont(13, true);
        int fy = 192;
        for (const FeedItem& f : killFeed) {
            double a = std::min(1.0, f.t / 0.5);
            int tw = g.stringWidth(f.text);
            g.setColor(RGBA(0, 0, 0, static_cast<int>(130 * a)));
            g.fillRoundRect(WIDTH - 16 - tw - 20, fy, tw + 20, 22, 11, 11);
            g.setColor(RGBA(255, 120, 100, static_cast<int>(255 * a)));
            g.drawString(f.text, WIDTH - 16 - tw - 10, fy + 16);
            fy += 26;
        }
    }

    drawFlashOverlay(g);

    if (fadeIn > 0) {
        g.setColor(RGBA(0, 0, 0, static_cast<int>(255 * fadeIn)));
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
}

void Game::drawStatusCard(Canvas& g) {
    const loadout::WeaponDef& wd = wdef();
    int magNow = player.mag[player.weapon];
    int magSizeNow = wd.magSize;
    int reserveNow = player.reserve[player.weapon];

    const int cardX = 14;
    const int cardW = 250;
    const int cardH = (player.reloading || player.loadT > 0) ? 134 : 120;
    const int cardY = HEIGHT - cardH - 40;

    panel(g, cardX, cardY, cardW, cardH);

    smallFont(g);
    g.setColor(RGBA(255, 255, 255, 200));
    std::string weaponName = wd.name;
    std::string modeName = FIRE_MODE_NAMES[fm()];
    g.drawString(weaponName + "  -  " + modeName, cardX + 14, cardY + 20);
    if (suppressedNow()) {
        int tx = cardX + 14 + g.stringWidth(weaponName + "  -  " + modeName) + 10;
        g.setColor(RGBA(120, 200, 255, 60));
        g.fillRoundRect(tx - 4, cardY + 7, 38, 17, 8, 8);
        g.setColor(RGBA(150, 215, 255));
        g.drawString("SUP", tx + 4, cardY + 20);
    }

    bigFont(g);
    g.setColor(pal::White);
    g.drawString(std::to_string(magNow) + " / " + std::to_string(reserveNow), cardX + 12, cardY + 62);

    // Spare magazines, loose rounds from ammo boxes, and how heavy the load is.
    {
        const int ms = std::max(1, wd.magSize);
        const int ready = (reserveNow + ms - 1) / ms;
        std::string sp = "MAGS " + std::to_string(ready) + "/" + std::to_string(player.magsHeld[player.weapon]);
        if (player.loose[player.weapon] > 0) {
            sp += "  LOOSE " + std::to_string(player.loose[player.weapon]);
        }
        smallFont(g);
        g.setColor(RGBA(255, 255, 255, 150));
        g.drawString(sp, cardX + cardW - 14 - g.stringWidth(sp), cardY + 56);
        const double kg = carryKg();
        char wbuf[32];
        std::snprintf(wbuf, sizeof wbuf, "%.1f KG", kg);
        const bool slowed = pack::speedFactor(kg) < 0.995;
        g.setColor(slowed ? RGBA(255, 190, 80, 230) : RGBA(255, 255, 255, 120));
        g.drawString(wbuf, cardX + cardW - 14 - g.stringWidth(wbuf), cardY + 20);
    }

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
    static const char* const kShort[loadout::UTIL_COUNT] = {"FRAG", "FLASH", "DECOY"};
    if (player.medkits > 0 || player.healT > 0) {
        smallFont(g);
        g.setColor(RGBA(120, 230, 140));
        g.drawString("+" + std::to_string(player.medkits) + " MEDKIT", cardX + 92, hpBarY - 5);
    }
    {
        // How many utilities are on the belt.
        int onBelt = 0;
        for (int sl : player.utilSlot) {
            onBelt += sl >= 0 ? 1 : 0;
        }
        const std::string util = onBelt > 0 ? "UTIL x" + std::to_string(onBelt) : "NO UTIL";
        g.setColor(onBelt > 0 ? RGBA(255, 255, 255, 210) : RGBA(255, 255, 255, 80));
        g.drawString(util, cardX + cardW - 14 - g.stringWidth(util), hpBarY - 5);
    }

    if (player.reloading || player.loadT > 0) {
        int barW = cardW - 28;
        const double frac = player.reloading ? player.reloadT / player.reloadTotal : 1.0 - player.loadT / player.loadTotal;
        int filled = static_cast<int>(barW * std::min(1.0, frac));
        g.setColor(pal::DarkGray);
        g.fillRect(cardX + 14, cardY + cardH - 12, barW, 5);
        g.setColor(pal::Yellow);
        g.fillRect(cardX + 14, cardY + cardH - 12, filled, 5);
    } else if (magNow == 0) {
        hudFont(g);
        g.setColor(pal::Yellow);
        g.drawString("PRESS R", cardX + 130, cardY + 22);
    }

    // Slot bar along the bottom: the keys for both guns, the melee weapon, the utility belt and the medkit, what is in
    // each, and which one is in hand.
    {
        using namespace settings;
        static const Action kKeys[5] = {ACT_PRIMARY, ACT_SECONDARY, ACT_MELEE, ACT_UTIL1, ACT_MEDKIT};
        const int boxW = 104, boxH = 46, gap = 6;
        const int x0 = WIDTH / 2 - (5 * boxW + 4 * gap) / 2, y0 = HEIGHT - boxH - 26;
        for (int i = 0; i < 5; i++) {
            std::string name, count;
            bool active = false, empty = false;
            if (i < 2) {
                name = slotDef[i].name;
                count = std::to_string(player.mag[i]) + " / " + std::to_string(player.reserve[i]);
                active = !player.holstered && !utilEquipped && !medEquipped && !meleeEquipped && player.weapon == i;
                empty = player.mag[i] + player.reserve[i] == 0;
            } else if (i == 2) {
                name = loadout::melee(player.melee).name;
                active = meleeEquipped;
            } else if (i == 3) {
                int onBelt = 0;
                for (int sl : player.utilSlot) {
                    onBelt += sl >= 0 ? 1 : 0;
                }
                if (utilEquipped) {
                    name = loadout::utilDef(player.utilSel).name;
                } else {
                    name = onBelt > 0 ? "UTILITY" : "NO UTILITY";
                }
                count = std::to_string(onBelt) + "/" + std::to_string(bal::UTIL_EQUIP_SLOTS);
                active = utilEquipped;
                empty = onBelt == 0;
            } else {
                name = "MEDKIT";
                count = "x" + std::to_string(player.medkits);
                active = medEquipped;
                empty = player.medkits <= 0;
            }
            const int x = x0 + i * (boxW + gap);
            g.setColor(active ? RGBA(255, 214, 90, 70) : RGBA(10, 12, 16, 120));
            g.fillRoundRect(x, y0, boxW, boxH, 8, 8);
            g.setColor(active ? RGBA(255, 214, 90, 230) : RGBA(255, 255, 255, 50));
            g.setStroke(active ? 2.0 : 1.0);
            g.drawRoundRect(x, y0, boxW, boxH, 8, 8);
            g.setFont(12, true);
            g.setColor(active ? RGBA(255, 220, 110) : RGBA(255, 255, 255, 170));
            g.drawString(keyName(settings_.keys[kKeys[i]]), x + 7, y0 + 15);
            g.setFont(11, false);
            g.setColor(RGBA(255, 255, 255, empty ? 70 : 210));
            while (name.size() > 3 && g.stringWidth(name) > boxW - 14) {
                name.pop_back();
            }
            g.drawString(name, x + 7, y0 + 38);
            g.setFont(12, true);
            g.drawString(count, x + boxW - 7 - g.stringWidth(count), y0 + 15);
            if (i == 3) {
                // The three belt slots as little pips: filled for an item, bright for the one in hand.
                for (int k = 0; k < bal::UTIL_EQUIP_SLOTS; k++) {
                    const bool full = player.utilSlot[k] >= 0;
                    const bool held = utilEquipped && player.utilHeld == k;
                    g.setColor(held ? RGBA(255, 220, 110) : full ? RGBA(255, 255, 255, 190) : RGBA(255, 255, 255, 50));
                    g.fillRoundRect(x + boxW - 41 + k * 11, y0 + 24, 8, 8, 3, 3);
                }
            }
        }
    }

    // Score chip bottom-right (quiet, out of the way).
    const std::string scoreText = "SCORE " + std::to_string(player.score);
    smallFont(g);
    int sw = 13 + g.stringWidth(scoreText);
    int chipX = WIDTH - sw - 34;
    int chipY = HEIGHT - 74;
    panel(g, chipX, chipY, sw + 20, 26, 13);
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
    const double scaleX = mapWidth / static_cast<double>(mapW);
    const double scaleY = mapHeight / static_cast<double>(mapH);

    // The big map replaces the corner map while it is open.
    if (showBigMap) {
        drawBigMap(g);
        return;
    }

    panel(g, mapX, mapY, mapWidth, mapHeight);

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

    // Stairs: gold for up, blue for down.
    for (const Stair& st : stairs) {
        g.setColor(st.up ? RGBA(255, 196, 60) : RGBA(90, 170, 255));
        g.fillRect(mapX + static_cast<int>(st.rect.x * scaleX) - 1, mapY + static_cast<int>(st.rect.y * scaleY) - 1,
                   std::max(4, static_cast<int>(st.rect.width * scaleX) + 2),
                   std::max(4, static_cast<int>(st.rect.height * scaleY) + 2));
    }
    if (!stages.empty() && curLevel == 0 && currentStage() >= static_cast<int>(stages.size())) {
        const double ex = mapX + extraction.x * scaleX, ey = mapY + extraction.y * scaleY;
        g.setColor(RGBA(90, 230, 255));
        g.fillRect(ex - 3, ey - 3, 7, 7);
    }
    if (levelKind != 0) {
        g.setColor(RGBA(255, 255, 255, 170));
        g.setFont(10, true);
        g.drawString(levelName, mapX + 6, mapY + mapHeight - 6);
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
    const double sx = w / static_cast<double>(mapW);
    const double sy = h / static_cast<double>(mapH);

    g.setColor(RGBA(0, 0, 0, 110));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, x - 8, y - 8, w + 16, h + 16, 18);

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

    if (!stages.empty() && curLevel == 0) {
        // Sealed gates in red, and the extraction point once the last section is clear.
        for (const Stage& s : stages) {
            if (s.gate >= 0 && doors[static_cast<size_t>(s.gate)].sealed) {
                const IRect r = doors[static_cast<size_t>(s.gate)].rect();
                g.setColor(RGBA(255, 70, 60));
                g.fillRect(x + r.x * sx - 2, y + r.y * sy - 2, std::max(5.0, r.width * sx + 4), std::max(5.0, r.height * sy + 4));
            }
        }
        if (currentStage() >= static_cast<int>(stages.size())) {
            g.setColor(RGBA(90, 230, 255));
            g.fillOval(x + extraction.x * sx - 6, y + extraction.y * sy - 6, 12, 12);
        }
    }
    for (const Stair& st : stairs) {
        g.setColor(st.up ? RGBA(255, 196, 60) : RGBA(90, 170, 255));
        g.fillRect(x + static_cast<int>(st.rect.x * sx) - 1, y + static_cast<int>(st.rect.y * sy) - 1,
                   std::max(5, static_cast<int>(st.rect.width * sx) + 2),
                   std::max(5, static_cast<int>(st.rect.height * sy) + 2));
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
    const std::string name = "MAP: " + mapName + (levelKind != 0 ? "  -  " + levelName : std::string());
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
    panel(g, x, y, w, h);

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
    // The bar runs from a quiet room (20 dB) to a grenade (180 dB).
    const double minDb = 20;
    const double maxDb = 180;
    const double bands[5] = {minDb, 42, 65, 100, maxDb};
    for (int i = 0; i < 4; i++) {
        int x0 = bx + static_cast<int>(bw * (bands[i] - minDb) / (maxDb - minDb));
        int x1 = bx + static_cast<int>(bw * (bands[i + 1] - minDb) / (maxDb - minDb));
        g.setColor(noiseColor(bands[i] + 1).withAlpha(45));
        g.fillRect(x0, by, x1 - x0, bh);
    }
    int fill = static_cast<int>(bw * std::min(1.0, std::max(0.0, (meterDb - minDb) / (maxDb - minDb))));
    g.fillVerticalGradient(bx, by, fill, bh, col, col.withAlpha(170));
    // Peak tick.
    int peakX = bx + static_cast<int>(bw * std::min(1.0, std::max(0.0, (meterPeak - minDb) / (maxDb - minDb))));
    g.setColor(RGBA(255, 255, 255, 180));
    g.fillRect(peakX - 1, by - 2, 2, bh + 4);
    g.setColor(RGBA(255, 255, 255, 70));
    for (int i = 1; i < 4; i++) {
        g.fillRect(bx + static_cast<int>(bw * (bands[i] - minDb) / (maxDb - minDb)), by + bh + 2, 1, 4);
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

// ============================================================
// SNIPER SCOPE
// ============================================================

// A real scope picture: the zoomed world seen through a round lens with dark
// edges, a mil-dot reticle, the magnification and a rangefinder. (The zoom
// itself is the field of view shrinking on both axes; see zoomK.)
void Game::drawScopeOverlay(Canvas& g) const {
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    const bool combat = wdef().scopeStyle == 1;   // a short combat scope: smaller lens, chevron reticle
    const int R = static_cast<int>(lensRadius());
    const double k = std::max(0.0, std::min(1.0, R / (combat ? 185.0 : 290.0)));
    const int a255 = static_cast<int>(255 * k);

    // The whole screen is magnified; outside the lens it fades, very softly, toward the dark of the scope tube. The
    // fade runs from just inside the rim out past the screen corners, so there is no edge to see.
    {
        constexpr int rings = 28, segments = 96;
        const double r0 = R * 0.95, span = R * 2.2, rMax = 740.0;
        const double maxA = 205.0 * k;
        auto alphaAt = [&](double r) {
            double t = std::max(0.0, std::min(1.0, (r - r0) / span));
            t = t * t * (3 - 2 * t);
            return RGBA(0, 0, 0, static_cast<int>(t * maxA));
        };
        g.beginTriangles();
        for (int i = 0; i < rings; i++) {
            const double fa = static_cast<double>(i) / rings, fb = static_cast<double>(i + 1) / rings;
            const double ra = r0 + (rMax - r0) * fa * fa, rb = r0 + (rMax - r0) * fb * fb;   // finer near the rim
            const RGBA ca = alphaAt(ra), cb = alphaAt(rb);
            for (int sgm = 0; sgm < segments; sgm++) {
                const double t0 = kPi * 2 * sgm / segments, t1 = kPi * 2 * (sgm + 1) / segments;
                const double ax0 = cx + std::cos(t0) * ra, ay0 = cy + std::sin(t0) * ra;
                const double ax1 = cx + std::cos(t1) * ra, ay1 = cy + std::sin(t1) * ra;
                const double bx0 = cx + std::cos(t0) * rb, by0 = cy + std::sin(t0) * rb;
                const double bx1 = cx + std::cos(t1) * rb, by1 = cy + std::sin(t1) * rb;
                g.vertex(ax0, ay0, ca);
                g.vertex(bx0, by0, cb);
                g.vertex(bx1, by1, cb);
                g.vertex(ax0, ay0, ca);
                g.vertex(bx1, by1, cb);
                g.vertex(ax1, ay1, ca);
            }
        }
        g.endTriangles();
    }

    // Everything outside the window is the normal view, so you still see what is around you.

    // Lens falloff: the picture darkens toward the rim (stacked translucent rings).
    for (int i = 0; i < 16; i++) {
        double t = i / 15.0;
        g.setColor(RGBA(0, 0, 0, static_cast<int>(12 + 70 * t * t) * k));
        g.setStroke(6);
        g.drawOval(cx - (R - 3 - i * 6), cy - (R - 3 - i * 6), (R - 3 - i * 6) * 2, (R - 3 - i * 6) * 2);
    }
    // Scope tube rim and a soft glint on the glass.
    g.setColor(RGBA(18, 18, 22, a255));
    g.setStroke(8);
    g.drawOval(cx - R, cy - R, R * 2, R * 2);
    g.setColor(RGBA(90, 120, 150, static_cast<int>(40 * k)));
    g.setStroke(3);
    g.drawOval(cx - R + 12, cy - R + 12, (R - 12) * 2, (R - 12) * 2);
    g.setColor(RGBA(150, 190, 230, static_cast<int>(26 * k)));
    g.fillOval(cx - R * 0.62, cy - R * 0.74, R * 0.5, R * 0.22);
    g.setStroke(1);

    // Duplex / mil-dot reticle: heavy posts at the edge, a fine centre, dots every 0.5 mil.
    const RGBA ink(8, 8, 10, a255);
    if (combat) {
        // Illuminated chevron with a fine cross: aim with the tip.
        g.setColor(ink);
        g.setStroke(3);
        g.drawLine(cx - R * 0.97, cy, cx - R * 0.45, cy);
        g.drawLine(cx + R * 0.45, cy, cx + R * 0.97, cy);
        g.drawLine(cx, cy + R * 0.97, cx, cy + R * 0.45);
        g.setStroke(1.2);
        g.drawLine(cx - R * 0.45, cy, cx + R * 0.45, cy);
        g.drawLine(cx, cy - R * 0.45, cx, cy + R * 0.45);
        g.setColor(RGBA(255, 60, 50, static_cast<int>(235 * k)));
        g.setStroke(3);
        g.drawLine(cx - 22, cy + 24, cx, cy + 4);
        g.drawLine(cx + 22, cy + 24, cx, cy + 4);
        g.setStroke(1);
        char txt[16];
        std::snprintf(txt, sizeof txt, "x%.1f", zoomK());
        g.setFont(15, true);
        g.setColor(RGBA(230, 235, 240, static_cast<int>(200 * k)));
        g.drawString(txt, cx + R * 0.52, cy + R * 0.62);
        return;
    }
    const double gap = 22;
    const double fine = R * 0.60;
    g.setColor(ink);
    g.setStroke(4);
    g.drawLine(cx - R * 0.97, cy, cx - fine, cy);
    g.drawLine(cx + fine, cy, cx + R * 0.97, cy);
    g.drawLine(cx, cy - R * 0.97, cx, cy - fine);
    g.drawLine(cx, cy + fine, cx, cy + R * 0.97);
    g.setStroke(1.5);
    g.drawLine(cx - fine, cy, cx - gap, cy);
    g.drawLine(cx + gap, cy, cx + fine, cy);
    g.drawLine(cx, cy - fine, cx, cy - gap);
    g.drawLine(cx, cy + gap, cx, cy + fine);
    // First-focal-plane reticle: it grows with the magnification, so the dots always subtend the same angle.
    const double dotStep = 36.0 * std::max(0.55, zoomK() / 2.6);
    for (int i = 1; i <= 7; i++) {
        double d = gap + i * dotStep;
        if (d > fine - 6) {
            break;
        }
        g.fillOval(cx - d - 2.5, cy - 2.5, 5, 5);
        g.fillOval(cx + d - 2.5, cy - 2.5, 5, 5);
        g.fillOval(cx - 2.5, cy - d - 2.5, 5, 5);
        g.fillOval(cx - 2.5, cy + d - 2.5, 5, 5);
    }
    g.setColor(RGBA(255, 60, 50, static_cast<int>(210 * k)));   // illuminated centre dot
    g.fillOval(cx - 1.6, cy - 1.6, 3.2, 3.2);
    g.setStroke(1);

    // Readouts inside the lens: magnification, range to the crosshair, steadiness.
    const Vec2 e = eye();
    const RayHit hit = raycast(e.x, e.y, player.angle, 6000, 0.5);
    char text[48];
    std::snprintf(text, sizeof text, "x%.1f", zoomK());
    g.setFont(15, true);
    g.setColor(RGBA(230, 235, 240, static_cast<int>(200 * k)));
    g.drawString(text, cx + R * 0.52, cy + R * 0.62);
    if (hit.idx >= 0 || hit.door >= 0) {
        std::snprintf(text, sizeof text, "RNG %d m", static_cast<int>(hit.dist / 43.0));
    } else {
        std::snprintf(text, sizeof text, "RNG --");
    }
    g.setFont(13, false);
    g.drawString(text, cx - R * 0.78, cy + R * 0.62);
    // Breath bar.
    const double bw = 110;
    g.setColor(RGBA(255, 255, 255, static_cast<int>(40 * k)));
    g.fillRoundRect(cx - bw / 2, cy + R * 0.82, bw, 6, 3, 3);
    g.setColor((breathHeld ? RGBA(120, 220, 140) : RGBA(255, 255, 255)).withAlpha(static_cast<int>(180 * k)));
    g.fillRoundRect(cx - bw / 2, cy + R * 0.82, bw * std::max(0.0, breathLeft / 3.0), 6, 3, 3);
    g.setFont(11, false);
    g.setColor(RGBA(255, 255, 255, static_cast<int>(150 * k)));
    g.drawString("HOLD SHIFT TO STEADY", cx - 62, cy + R * 0.82 + 20);
}
