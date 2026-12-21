#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/Game.h"
#include "core/TextFit.h"
#include "core/Pack.h"
#include "core/StatusPalette.h"
#include "core/PerfStats.h"
#include "gfx/Canvas.h"
#include "ui/Menus.h"

using namespace cfg;

namespace {

constexpr int kStatusCardHeight = 134;

// Font roles used by the HUD (size, bold) - Java's SansSerif equivalents.
void hudFont(Canvas& g) { g.setFont(17, true); }
void smallFont(Canvas& g) { g.setFont(13, false); }
void bigFont(Canvas& g) { g.setFont(44, true); }

// Shared HUD panel: dark translucent body, a faint top sheen, thin rim. Dark enough that white text on it holds up
// over a white ceiling (#1163).
void panel(Canvas& g, double x, double y, double w, double h, double r = 12) {
    g.setColor(RGBA(6, 8, 10, 185));
    g.fillRoundRect(x, y, w, h, r, r);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRect(x + r, y + 2, w - 2 * r, 1);
    g.setColor(RGBA(255, 255, 255, 52));
    g.setStroke(1);
    g.drawRoundRect(x, y, w, h, r, r);
}

void centered(Canvas& g, const std::string& s, int cx, int y) { g.drawString(s, cx - g.stringWidth(s) / 2, y); }

// The same quad as Canvas::fillRect, for callers that put many rects in one beginTriangles/endTriangles batch:
// each fillRect is its own draw call, and the maps have thousands of walls.
void batchRect(Canvas& g, double x, double y, double w, double h, RGBA c) {
    if (w <= 0 || h <= 0) {
        return;
    }
    g.vertex(x, y, c);
    g.vertex(x + w, y, c);
    g.vertex(x + w, y + h, c);
    g.vertex(x, y, c);
    g.vertex(x + w, y + h, c);
    g.vertex(x, y + h, c);
}

RGBA noiseColor(int mode, double db) { return statuspal::noise(mode, db); }

RGBA zoneColor(ZoneType z, int alpha) {
    switch (z) {
        case ZoneType::Interior: return RGBA(70, 72, 84, alpha);
        case ZoneType::Warehouse: return RGBA(82, 70, 48, alpha);
        case ZoneType::Street: return RGBA(38, 40, 44, alpha);
        case ZoneType::Courtyard: return RGBA(44, 66, 44, alpha);
        case ZoneType::Yard: return RGBA(66, 58, 44, alpha);
        case ZoneType::Basement: return RGBA(54, 56, 60, alpha);
        case ZoneType::Field: return RGBA(52, 66, 40, alpha);
    }
    return RGBA(0, 0, 0, alpha);
}

} // namespace

// ============================================================
// HUD
// ============================================================

// What is in your hands: the gun, the blade or the medkit. Part of the view (seen through the lens), not the HUD.
void Game::drawHeldItems(Canvas& g) {
    drawGearCheck(g);   // the rig at the bottom of the view, glanced at during the ammo check (T)
    // The gun stays in view while aiming (sights lined up on the crosshair; behind a scope you look through its ocular).
    if (!thirdPerson && !(player.holstered && player.meleeT <= 0)) {
        if (player.meleeT > 0 || meleeEquipped) {
            drawMelee(g);   // the blade replaces the gun for the length of the swing, and while it is out
        } else {
            PERF_SCOPE("hud viewmodel");
            drawViewmodel(g);
            drawThrowHand(g);
        }
    }
    if (player.healT > 0 || medEquipped) {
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
    }
    drawWristCompass(g);   // K (GameNavigationRender.cpp): in front of the gun, which is lowered for it
    drawGps(g);   // M with the REALISTIC HUD: held up in front of the lowered gun
}

std::string Game::keyHintText() const {
    // Follows the player's keybinds (Settings > KEYBINDS). Key, then what it does in capitals, as every HUD prompt (#1152).
    using namespace settings;
    const Settings& s = settings_;
    auto k = [&](Action a) { return promptName(s, a); };
    return k(ACT_PRIMARY) + "/" + k(ACT_SECONDARY) + " WEAPON  " + k(ACT_MELEE) + " MELEE  " + k(ACT_UTIL1) + " UTILITY  "
            + k(ACT_MEDKIT) + " MEDKIT  " + k(ACT_INVENTORY) + " BACKPACK  " + k(ACT_FIRE_MODE) + " FIRE MODE  " + k(ACT_RELOAD)
            + " RELOAD  " + k(ACT_INTERACT) + " DOOR  " + k(ACT_LASER) + " LASER  " + k(ACT_FLASHLIGHT) + " LIGHT  " + k(ACT_JUMP)
            + " JUMP  " + k(ACT_AIM_TOGGLE) + " AIM  " + k(ACT_LEAN_LEFT) + "/" + k(ACT_LEAN_RIGHT) + " LEAN  " + k(ACT_BIG_MAP)
            + " MAP";
}

void Game::drawHUD(Canvas& g, bool sharedDepth) {
    // (On the OGRE path the smoke veil is drawn by the first-person pass, under the gun as in legacy: setVeil.)
    if (sharedDepth) {
        // C06a: the OGRE path has no renderWorld, so what is in your hands comes here. The gun or blade itself is
        // drawn by the GPU's first-person pass (heldItem); the canvas adds the rest (flash from the hip, laser, shell,
        // throw hand, medkit, compass, GPS) over it.
        heldOnGpu_ = true;
        drawHeldItems(g);
        heldOnGpu_ = false;
        // F02c lightning: the lens pass draws it (lens::Params::flash through the night vision tube, F05c;
        // flashOver over the picture in display values otherwise, F07c), not the canvas (which blended in linear light
        // until V04a; on the GL harness it still does).
    }
    hudFont(g);

    if (settings_.classicHud()) {
    // ---------- top-center compass strip (north is up the map, as on the wrist compass and the GPS)
    static const char* const dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    double heading = player.angle + kPi / 2;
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

    // Time of day and weather: a small tag beside the compass (what they do to the enemy is on the pause screen).
    {
        std::string label = std::string(env::timeName(envResolved.time)) + " / " + env::weatherName(envResolved.weather);
        if (*ambientEventName() != '\0') {
            label += std::string(" - ") + ambientEventName();   // what is covering the sound right now
        }
        g.setFont(11, true);
        const int w = g.stringWidth(label) + 20;
        panel(g, compassX + compassW + 18, compassY + 5, w, 24, 10);
        g.setColor(RGBA(255, 214, 90));
        g.drawString(label, compassX + compassW + 28, compassY + 21);
    }

    // How the compound stands: a slim alert meter under the compass, or RAIDING once it has filled. (No percentage:
    // the bar is the information. The objective line sits under it.)
    {
        const CompoundState st = compoundState();
        const int bw = 220, bx = WIDTH / 2 - bw / 2, by = compassY + 40;
        panel(g, bx, by, bw, 22, 10);
        g.setFont(11, true);
        if (st.raiding) {
            const double pulse = 0.5 + 0.5 * std::sin(timeNow * 6.0);
            g.setColor(RGBA(255, static_cast<int>(70 + 40 * pulse), 60));
            centered(g, "RAIDING THE COMPOUND", WIDTH / 2, by + 16);
        } else {
            g.setColor(RGBA(150, 235, 160));
            g.drawString("ALERT", bx + 10, by + 16);
            const int tx = bx + 54, tw = bw - 66, ty = by + 8;
            g.setColor(RGBA(255, 255, 255, 40));
            g.fillRoundRect(tx, ty, tw, 7, 4, 4);
            const int fill = static_cast<int>(tw * st.suspicion);
            if (fill > 0) {
                g.setColor(st.suspicion < 0.5 ? RGBA(150, 235, 160) : RGBA(255, static_cast<int>(210 - 150 * (st.suspicion - 0.5) * 2), 60));
                g.fillRoundRect(tx, ty, std::max(fill, 6), 7, 4, 4);
            }
        }
    }

    }   // (classic: compass strip, time and weather, compound state)

    // REALISTIC (Settings > HUD): only what you could see in real life. No crosshair (the gun's own sights, the
    // laser), no hit markers (you hear the hit), no ammo card or slots (T checks the magazine), no noise meter,
    // kill feed, score or key hints.
    const bool classic = settings_.classicHud();

    // ---------- crosshair (clean dot + ticks)
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    double gap = (8 + muzzle * 30 + recoil * 0.8 + bloom * wdef().spread * focal()) * (1 - ads01 * 0.6);   // the crosshair opens with bloom
    int spread = static_cast<int>(std::min(26.0, gap));
    const bool shotFlash = crossFlashT > 0;

    const bool scoped = wdef().scoped;
    if (scoped && ads01 > 0.7) {
        drawScopeReadouts(g);   // the reticle is in the 3D scope; no screen crosshair (the readouts stay in REALISTIC:
                                // the breath-hold cue has no physical form yet)
    } else if (!classic) {
        // nothing: the sight picture is the reticle, and from the hip you point the gun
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
        g.setColor(shotFlash ? pal::Yellow : pal::White);
        g.setStroke(2, Cap::Round);
        ticks();
        g.fillOval(cx - 2, cy - 2, 4, 4);
        g.setStroke(1);
    }

    if (!hudMsg.empty()) {
        hudFont(g);
        int mw = g.stringWidth(hudMsg);
        hudPill(g, cx - mw / 2 - 10, cy + 26, mw + 20, 26, 13);
        g.setColor(pal::White);
        g.drawString(hudMsg, cx - mw / 2, cy + 44);
    }

    // Night-vision battery: a short word when it runs low (classic adds the percentage).
    if (nvgOn && profile_.nvg > 0 && nvgbat::isLow(nvgCharge)) {
        hudFont(g);
        const std::string w = classic ? "NVG LOW " + std::to_string(static_cast<int>(nvgCharge * 100)) + "%" : "NVG LOW";
        hudText(g, w, cx - g.stringWidth(w) / 2, cy + 74, RGBA(255, 200, 90, 230));
    }

    // Hit marker: white X on a hit, red on a kill; a head hit is gold with a pip above (red when it kills).
    // Pop-and-tighten animation driven by camFeel_.hitPulse for snappier confirmation.
    if (hitMarkerT > 0 && classic) {
        const double a = std::min(1.0, hitMarkerT / 0.12);
        const double pop = camFeel_.hitPulse.active() ? camFeel_.hitPulse.pop() : std::min(1.0, hitMarkerT / 0.22);
        const double expand = (hitMarkerKill ? 5.0 : hitMarkerHead ? 3.5 : 2.5) * pop;
        const int r0 = static_cast<int>(std::lround(8.0 + expand * 0.5));
        const int r1 = static_cast<int>(std::lround((hitMarkerKill || hitMarkerHead ? 20.0 : 16.0) + expand));
        const RGBA col = (hitMarkerKill ? RGBA(255, 70, 60) : hitMarkerHead ? RGBA(255, 205, 70) : pal::White)
                             .withAlpha(static_cast<int>(240 * a));
        const double w = hitMarkerKill || hitMarkerHead ? 3.0 : 2.2;
        auto drawCross = [&](int inR, int outR) {
            g.drawLine(cx - outR, cy - outR, cx - inR, cy - inR);
            g.drawLine(cx + outR, cy - outR, cx + inR, cy - inR);
            g.drawLine(cx - outR, cy + outR, cx - inR, cy + inR);
            g.drawLine(cx + outR, cy + outR, cx + inR, cy + inR);
        };
        g.setColor(RGBA(0, 0, 0, static_cast<int>(125 * a)));
        g.setStroke(w + 2.0, Cap::Round);
        drawCross(r0, r1);
        g.setColor(col);
        g.setStroke(w, Cap::Round);
        drawCross(r0, r1);
        if (hitMarkerKill) {
            const int ko0 = r1 + 4, ko1 = r1 + 8;
            g.setColor(col.withAlpha(static_cast<int>(185 * a)));
            g.setStroke(1.8, Cap::Round);
            drawCross(ko0, ko1);
        }
        if (hitMarkerHead) {
            g.setColor(col);
            g.setStroke(w, Cap::Round);
            g.drawLine(cx, cy - r1 - 5, cx, cy - r1 - 15);
            const double py = cy - r1 - 20.0;
            const double dxs[4] = {static_cast<double>(cx), cx + 4.0, static_cast<double>(cx), cx - 4.0};
            const double dys[4] = {py - 4.0, py, py + 4.0, py};
            g.fillPolygon(dxs, dys, 4);
        }
        g.setStroke(1);
    }

    drawDamageIndicators(g, classic);
    drawSuppressionEdge(g);

    // (Incoming fire shows as blood on the lens on the side it came from: lensDrops, core/Injury.h.)

    if (sharedDepth) {
        drawWorldActorMarks(g);   // C09a/C09e: no drawEnemies on this path
        drawWorldInteractionHints(g);
    } else {
        // The door prompt is HUD (not seen through the lens), drawn at the door with the view's lean roll.
        const Affine hudTransform = g.getTransform();
        applyLeanRoll(g);
        drawDoorHints(g);
        g.setTransform(hudTransform);
    }
    drawMirror(g);
    if (classic) {
        drawStatusCard(g);
    }
    drawBanner(g);
    drawHint(g);   // a first-run tip (#94)
    if (classic) {
        drawObjective(g);   // realistic: on the GPS (M)
        drawLastEnemies(g);
        drawOffscreenDetection(g);   // #860
        drawExtractionMarker(g);   // realistic: a waypoint on the GPS
    }
    if (player.healT > 0 || medEquipped) {
        // The progress bar once the medkit in hand (drawHeldItems) is in use.
        const double k = player.healT > 0 ? 1.0 - player.healT / bal::MEDKIT_TIME : 0.0;
        const int cxp = WIDTH / 2;
        g.setFont(13, true);
        if (!classic) {
            // Realistic: no bar or instructions; with the kit in hand (not yet in use) you look yourself over.
            if (player.healT <= 0) {
                const char* w = injury::woundWord(player.health);
                hudText(g, w, cxp - g.stringWidth(w) / 2, HEIGHT / 2 + 84, RGBA(255, 255, 255, 210));
            }
        } else if (player.healT > 0) {
            hudPill(g, cxp - 100, HEIGHT / 2 + 52, 200, 34, 17);
            g.setColor(RGBA(255, 255, 255, 60));
            g.fillRoundRect(cxp - 90, HEIGHT / 2 + 70, 180, 10, 5, 5);
            g.setColor(RGBA(120, 230, 140));
            g.fillRoundRect(cxp - 90, HEIGHT / 2 + 70, 180 * k, 10, 5, 5);
            hudText(g, "HEALING", cxp - g.stringWidth("HEALING") / 2, HEIGHT / 2 + 64, RGBA(120, 230, 140));
        } else {
            hudPill(g, cxp - 100, HEIGHT / 2 + 52, 200, 44, 17);
            const std::string use = padPrompts() ? promptName(settings_, settings::ACT_FIRE) + "  TO USE" : std::string("CLICK TO USE");
            hudText(g, use, cxp - g.stringWidth(use) / 2, HEIGHT / 2 + 64, RGBA(120, 230, 140));
            // With the kit in hand you look yourself over: a rough word, not a number.
            const char* w = injury::woundWord(player.health);
            hudText(g, w, cxp - g.stringWidth(w) / 2, HEIGHT / 2 + 84, RGBA(255, 255, 255, 220));
        }
    }
    if (classic) {
        drawNoiseMeter(g);
    }
    {
        PERF_SCOPE("hud minimap");
        if (classic) {
            drawMinimap(g);   // realistic: the GPS (M) and the wrist compass (K)
        }
    }

    // Death: the screen goes red and K.I.A. comes up; the debrief (ui/Menus.h DebriefMenu) follows a moment later.
    if (player.health <= 0) {
        g.fillVerticalGradient(0, 0, WIDTH, HEIGHT, RGBA(40, 0, 0, 120), RGBA(0, 0, 0, 200));
        // The words go first, out over the last moments before the report opens over them (#1158).
        const double gone = std::clamp((endT_ - (bal::DEBRIEF_DELAY_DEAD - 0.6)) / 0.6, 0.0, 1.0);
        if (gone < 1.0) {
            const int a = static_cast<int>(255 * (1.0 - gone));
            g.setFont(44, true);
            g.setColor(RGBA(255, 70, 60, a));
            const std::string text = "K.I.A.";
            g.drawString(text, WIDTH / 2 - g.stringWidth(text) / 2, HEIGHT / 2 - 10);
            if (!deathCause.empty()) {
                g.setFont(14, true);
                g.setColor(RGBA(255, 214, 90, a));
                g.drawString(deathCause, WIDTH / 2 - g.stringWidth(deathCause) / 2, HEIGHT / 2 + 24);
            }
        }
    }

    // (No permanent key-hint line: the bindings are on the pause screen and under Settings > KEYBINDS.)

    // Kill feed under the minimap.
    if (classic) {
        g.setFont(13, true);
        int fy = 192;
        for (const FeedItem& f : killFeed) {
            double a = std::min(1.0, f.t / 0.5);
            int tw = g.stringWidth(f.text);
            g.setColor(RGBA(4, 5, 7, static_cast<int>(215 * a)));
            g.fillRoundRect(WIDTH - 16 - tw - 20, fy, tw + 20, 22, 11, 11);
            g.setColor(RGBA(255, 120, 100, static_cast<int>(255 * a)));
            g.drawString(f.text, WIDTH - 16 - tw - 10, fy + 16);
            fy += 26;
        }
    }

    // A failed profile write: what was earned is still only in memory (the save is retried every frame), so say so.
    if (profileSaveFailed_) {
        const std::string text = "PROGRESS NOT SAVED";
        g.setFont(13, true);
        const int w = g.stringWidth(text) + 30;
        const int y = classic ? 110 : 80;   // under the classic objective line
        g.setColor(RGBA(6, 8, 10, 200));
        g.fillRoundRect(WIDTH / 2.0 - w / 2.0, y, w, 26, 13, 13);
        g.setColor(RGBA(255, 90, 70));
        g.drawString(text, WIDTH / 2.0 - g.stringWidth(text) / 2.0, y + 18);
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
    const int cardH = kStatusCardHeight;
    const int cardY = HEIGHT - cardH - 40;

    panel(g, cardX, cardY, cardW, cardH);

    smallFont(g);
    g.setColor(RGBA(255, 255, 255, 200));
    const double kg = carryKg();
    char wbuf[32];
    std::snprintf(wbuf, sizeof wbuf, "%.1f KG", kg);
    const bool suppressed = suppressedNow();
    const std::string mode = std::string("  -  ") + FIRE_MODE_NAMES[fm()];
    const int nameWidth = cardW - 28 - g.stringWidth(wbuf) - 8 - (suppressed ? 44 : 0) - g.stringWidth(mode);
    const auto header = textfit::fit(wd.name, nameWidth, [&](const std::string& s) { return g.stringWidth(s); }) + mode;
    g.drawString(header, cardX + 14, cardY + 20);
    if (suppressed) {
        int tx = cardX + 14 + g.stringWidth(header) + 10;
        g.setColor(RGBA(120, 200, 255, 60));
        g.fillRoundRect(tx - 4, cardY + 7, 38, 17, 8, 8);
        g.setColor(RGBA(150, 215, 255));
        g.drawString("SUP", tx + 4, cardY + 20);
    }

    bigFont(g);
    g.setColor(pal::White);
    const std::string magTxt = magNow > magSizeNow ? std::to_string(magSizeNow) + "+" + std::to_string(magNow - magSizeNow)
                                                    : std::to_string(magNow);   // 30+1: a round chambered
    g.drawString(magTxt + " / " + std::to_string(reserveNow), cardX + 12, cardY + 62);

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
        const bool slowed = pack::speedFactor(kg) < 0.995;
        g.setColor(slowed ? RGBA(255, 190, 80, 230) : RGBA(255, 255, 255, 120));
        g.drawString(wbuf, cardX + cardW - 14 - g.stringWidth(wbuf), cardY + 20);
    }

    const int pips = std::clamp(magSizeNow, 0, 30);
    // Keep the last round visible and cap the chambered extra at a full strip.
    const int litPips = magNow <= 0 || pips == 0 ? 0
        : std::max(1, std::min(magNow, magSizeNow) * pips / magSizeNow);
    int pipW = std::max(3, (cardW - 28) / std::max(1, pips));
    for (int i = 0; i < pips; i++) {
        g.setColor(i < litPips ? pal::Yellow : RGBA(255, 255, 255, 40));
        g.fillRect(cardX + 14 + i * pipW, cardY + 72, pipW - 2, 6);
    }

    // No health bar: how hurt you are shows in the view and what you hear (core/Injury.h).
    int hpBarY = cardY + 102;
    if (player.medkits > 0 || player.healT > 0) {
        smallFont(g);
        g.setColor(RGBA(120, 230, 140));
        g.drawString("+" + std::to_string(player.medkits) + " MEDKIT", cardX + 14, hpBarY - 5);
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
        const std::string prompt = "PRESS " + promptName(settings_, settings::ACT_RELOAD);
        if (g.stringWidth(prompt) > cardW - 28) smallFont(g);
        g.drawString(prompt, cardX + (cardW - g.stringWidth(prompt)) / 2, cardY + cardH - 11);
    }

    // Slot bar along the bottom: the keys for both guns, the melee weapon, the utility belt and the medkit, what is in
    // each, and which one is in hand.
    {
        using namespace settings;
        static const Action kKeys[5] = {ACT_PRIMARY, ACT_SECONDARY, ACT_MELEE, ACT_UTIL1, ACT_MEDKIT};
        const int boxW = 104, boxH = 46, gap = 6;
        const int x0 = WIDTH / 2 - (5 * boxW + 4 * gap) / 2, y0 = HEIGHT - boxH - 14;
        // Dims after a few seconds with nothing changed in it; a switch, a throw or a medkit used brings it back.
        int belt = 0;
        for (int sl : player.utilSlot) {
            belt = belt * 8 + (sl + 1);
        }
        const int inHand = player.holstered ? 9 : utilEquipped ? 5 + player.utilSel : medEquipped ? 4 : meleeEquipped ? 3 : player.weapon;
        const double fa = slotFade_.alpha(((static_cast<long long>(belt) * 64 + player.medkits) * 32 + inHand) * 32 + player.utilSel,
                                          timeNow);
        auto fade = [&](RGBA c) { return c.withAlpha(static_cast<int>(c.a * fa)); };
        for (int i = 0; i < 5; i++) {
            std::string name, count;
            bool active = false, empty = false;
            if (i < 2) {
                name = slotDef[i].name;   // (its rounds are on the status card, once)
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
            // Dark boxes and bright key names: the bindings must read over a pale wall too (#1163).
            g.setColor(fade(active ? RGBA(255, 214, 90, 120) : RGBA(10, 12, 16, 190)));
            g.fillRoundRect(x, y0, boxW, boxH, 8, 8);
            g.setColor(fade(active ? RGBA(255, 214, 90, 230) : RGBA(255, 255, 255, 90)));
            g.setStroke(active ? 2.0 : 1.0);
            g.drawRoundRect(x, y0, boxW, boxH, 8, 8);
            g.setFont(12, true);
            g.setColor(fade(active ? RGBA(255, 220, 110) : RGBA(255, 255, 255, 245)));
            g.drawString(promptName(settings_, kKeys[i]), x + 7, y0 + 15);
            g.setFont(11, false);
            g.setColor(fade(RGBA(255, 255, 255, empty ? 110 : 240)));
            name = textfit::fit(name, boxW - 14, [&](const std::string& s) { return g.stringWidth(s); });
            g.drawString(name, x + 7, y0 + 38);
            g.setFont(12, true);
            g.drawString(count, x + boxW - 7 - g.stringWidth(count), y0 + 15);
            if (i == 3) {
                // The three belt slots as little pips: filled for an item, bright for the one in hand.
                for (int k = 0; k < bal::UTIL_EQUIP_SLOTS; k++) {
                    const bool full = player.utilSlot[k] >= 0;
                    const bool held = utilEquipped && player.utilHeld == k;
                    g.setColor(fade(held ? RGBA(255, 220, 110) : full ? RGBA(255, 255, 255, 190) : RGBA(255, 255, 255, 50)));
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
    const double sa = scoreFade_.alpha(player.score, timeNow);   // dims until the score moves again
    g.setColor(RGBA(6, 8, 10, static_cast<int>(150 * sa)));
    g.fillRoundRect(chipX, chipY, sw + 20, 26, 13, 13);
    g.setColor(RGBA(255, 255, 255, static_cast<int>(255 * sa)));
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

    // The level's geometry is static, but it is a lot of rects: one batch keeps it to one draw call (not one each).
    g.beginTriangles();
    for (const Zone& z : zones) {
        batchRect(g, mapX + z.r.x * scaleX, mapY + z.r.y * scaleY, z.r.width * scaleX, z.r.height * scaleY,
                  zoneColor(z.type, 150));
    }
    for (const IRect& wall : walls) {
        batchRect(g, mapX + static_cast<int>(wall.x * scaleX), mapY + static_cast<int>(wall.y * scaleY),
                  std::max(1, static_cast<int>(wall.width * scaleX)), std::max(1, static_cast<int>(wall.height * scaleY)),
                  RGBA(120, 120, 120, 200));
    }

    // Doors (brown ticks).
    for (const Door& door : doors) {
        IRect r = door.rect();
        batchRect(g, mapX + static_cast<int>(r.x * scaleX), mapY + static_cast<int>(r.y * scaleY),
                  std::max(2, static_cast<int>(r.width * scaleX)), std::max(2, static_cast<int>(r.height * scaleY)),
                  pal::DoorLight);
    }

    // Stairs: gold for up, blue for down.
    for (const Stair& st : stairs) {
        batchRect(g, mapX + static_cast<int>(st.rect.x * scaleX) - 1, mapY + static_cast<int>(st.rect.y * scaleY) - 1,
                  std::max(4, static_cast<int>(st.rect.width * scaleX) + 2),
                  std::max(4, static_cast<int>(st.rect.height * scaleY) + 2),
                  st.up ? RGBA(255, 196, 60) : RGBA(90, 170, 255));
    }
    g.endTriangles();
    if (!stages.empty() && curLevel == 0 && currentStage() >= static_cast<int>(stages.size())) {
        const double ex = mapX + extraction.x * scaleX, ey = mapY + extraction.y * scaleY;
        g.setColor(RGBA(90, 230, 255));
        g.fillRect(ex - 3, ey - 3, 7, 7);
    }
    if (curLevel == 0) {
        for (const Objective& o : objectives_) {
            if (!o.done && !o.carried) {
                g.setColor(RGBA(255, 214, 90));
                g.fillRect(mapX + o.x * scaleX - 3, mapY + o.y * scaleY - 3, 6, 6);
            }
        }
    }
    if (levelKind != 0) {
        g.setColor(RGBA(255, 255, 255, 170));
        g.setFont(10, true);
        g.drawString(levelName, mapX + 6, mapY + mapHeight - 6);
    }

    // Security cameras you have seen: a red dot with the way it looks.
    for (const SecurityCam& c : cams) {
        if (c.known && !c.dead) {
            const int cx = mapX + static_cast<int>(c.x * scaleX), cy = mapY + static_cast<int>(c.y * scaleY);
            g.setColor(RGBA(255, 60, 50, 220));
            g.drawLine(cx, cy, cx + static_cast<int>(std::cos(c.aim) * 12), cy + static_cast<int>(std::sin(c.aim) * 12));
            g.fillOval(cx - 2, cy - 2, 5, 5);
        }
    }

    // Gunfire pings only (no constant enemy dots) + "M" hint.
    for (const Ping& ping : pings) {
        double a = std::max(0.0, 1 - ping.age / PING_LIFE);
        g.setColor(statuspal::ping(settings_.colorblind).withAlpha(static_cast<int>(a * 230)));
        const int pxm = mapX + static_cast<int>(ping.x * scaleX);
        const int pym = mapY + static_cast<int>(ping.y * scaleY);
        if (settings_.colorblind == settings::CB_OFF) {
            g.fillOval(pxm - 3, pym - 3, 6, 6);
        } else {
            // A cross instead of a dot, so a ping never looks like the player's own dot.
            g.setStroke(2);
            g.drawLine(pxm - 3, pym - 3, pxm + 3, pym + 3);
            g.drawLine(pxm - 3, pym + 3, pxm + 3, pym - 3);
            g.setStroke(1);
        }
    }

    g.setColor(RGBA(255, 255, 255, 120));
    g.setFont(11, false);
    const std::string mapKey = promptName(settings_, settings::ACT_BIG_MAP, true);
    g.drawString(mapKey, mapX + mapWidth - 6 - g.stringWidth(mapKey), mapY + 14);

    // Player.
    int px = mapX + static_cast<int>(player.x * scaleX);
    int py = mapY + static_cast<int>(player.y * scaleY);
    g.setColor(statuspal::playerDot(settings_.colorblind));
    g.fillOval(px - 4, py - 4, 8, 8);
    g.setColor(settings_.colorblind == settings::CB_OFF ? pal::Blue : pal::White);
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

    // The level's geometry is static, but it is a lot of rects: one batch keeps it to one draw call (not one each).
    g.beginTriangles();
    for (const Zone& z : zones) {
        batchRect(g, x + z.r.x * sx, y + z.r.y * sy, z.r.width * sx, z.r.height * sy, zoneColor(z.type, 170));
    }
    for (const IRect& wall : walls) {
        batchRect(g, x + static_cast<int>(wall.x * sx), y + static_cast<int>(wall.y * sy),
                  std::max(1, static_cast<int>(wall.width * sx)), std::max(1, static_cast<int>(wall.height * sy)),
                  RGBA(150, 150, 150, 220));
    }

    for (const Door& door : doors) {
        IRect r = door.rect();
        batchRect(g, x + static_cast<int>(r.x * sx), y + static_cast<int>(r.y * sy),
                  std::max(2, static_cast<int>(r.width * sx)), std::max(2, static_cast<int>(r.height * sy)),
                  pal::DoorLight);
    }
    for (const Door& door : doors) {
        if (door.barricaded && !door.broken && !door.sealed) {
            const IRect r = door.rect();
            batchRect(g, x + static_cast<int>(r.x * sx) - 1, y + static_cast<int>(r.y * sy) - 1,
                      std::max(4, static_cast<int>(r.width * sx) + 2), std::max(4, static_cast<int>(r.height * sy) + 2),
                      RGBA(230, 130, 30));   // barricaded doors
        }
    }
    g.endTriangles();

    if (!stages.empty() && curLevel == 0) {
        // Sealed gates in red, and the extraction point once the last section is clear.
        for (const Stage& s : stages) {
            if (s.gate >= 0 && doors[static_cast<size_t>(s.gate)].sealed) {
                const IRect r = doors[static_cast<size_t>(s.gate)].rect();
                g.setColor(RGBA(255, 70, 60));
                g.fillRect(x + r.x * sx - 2, y + r.y * sy - 2, std::max(5.0, r.width * sx + 4), std::max(5.0, r.height * sy + 4));
            }
        }
        for (const Objective& o : objectives_) {
            if (!o.done && !o.carried) {
                g.setColor(RGBA(255, 214, 90));
                g.fillOval(x + o.x * sx - 5, y + o.y * sy - 5, 10, 10);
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
        g.setColor(statuspal::ping(settings_.colorblind).withAlpha(static_cast<int>(a * 230)));
        const int pxm = x + static_cast<int>(ping.x * sx);
        const int pym = y + static_cast<int>(ping.y * sy);
        if (settings_.colorblind == settings::CB_OFF) {
            g.fillOval(pxm - 4, pym - 4, 8, 8);
        } else {
            g.setStroke(2);
            g.drawLine(pxm - 4, pym - 4, pxm + 4, pym + 4);
            g.drawLine(pxm - 4, pym + 4, pxm + 4, pym - 4);
            g.setStroke(1);
        }
    }

    for (const SecurityCam& c : cams) {
        if (c.known && !c.dead) {
            const int cx = x + static_cast<int>(c.x * sx), cy = y + static_cast<int>(c.y * sy);
            g.setColor(RGBA(255, 60, 50, 230));
            g.drawLine(cx, cy, cx + static_cast<int>(std::cos(c.aim) * 18), cy + static_cast<int>(std::sin(c.aim) * 18));
            g.fillOval(cx - 3, cy - 3, 7, 7);
        }
    }

    int px = x + static_cast<int>(player.x * sx);
    int py = y + static_cast<int>(player.y * sy);
    g.setColor(statuspal::playerDot(settings_.colorblind));
    g.fillOval(px - 5, py - 5, 10, 10);
    g.setColor(pal::White);
    g.drawLine(px, py, px + static_cast<int>(std::cos(player.angle) * 26),
               py + static_cast<int>(std::sin(player.angle) * 26));

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    g.drawString(promptName(settings_, settings::ACT_BIG_MAP) + "  CLOSE MAP", x + 14, y + h - 12);
    const std::string name = "MAP: " + mapName + (levelKind != 0 ? "  -  " + levelName : std::string());
    g.drawString(name, x + w - 14 - g.stringWidth(name), y + h - 12);
}

// ============================================================
// NOISE METER
// ============================================================

// How loud the player is right now: a word for the level (QUIET to VERY LOUD), a bar coloured
// by danger band, the current noise source, a pulse on loud events, and a
// warning when an enemy heard it (no direction, count or position).
void Game::drawNoiseMeter(Canvas& g) {
    const int w = 250;
    const int h = 50;
    const int x = 14;
    const int cardH = kStatusCardHeight;
    const int y = HEIGHT - cardH - 40 - h - 10;
    const int cb = settings_.colorblind;
    const RGBA col = noiseColor(cb, meterDb);

    if (meterPulse > 0) {
        int grow = static_cast<int>((1 - meterPulse) * 12);
        g.setColor(noiseColor(cb, meterPeak).withAlpha(static_cast<int>(meterPulse * 190)));
        g.setStroke(3);
        g.drawRoundRect(x - grow, y - grow, w + 2 * grow, h + 2 * grow, 14 + grow, 14 + grow);
        g.setStroke(1);
    }
    panel(g, x, y, w, h);

    // The words (what is making the noise, and how loud in a word, not a dB number) dim while the level stays in one
    // band; the bar stays bright.
    static const char* const kLoud[statuspal::kNoiseBands] = {"QUIET", "NORMAL", "LOUD", "VERY LOUD"};
    const int band = statuspal::noiseBand(meterDb);
    const double na = noiseFade_.alpha(band, timeNow, alertedT > 0 || heardT > 0 || meterPulse > 0);
    smallFont(g);
    g.setColor(RGBA(255, 255, 255, static_cast<int>(150 * na)));
    g.drawString("NOISE", x + 12, y + 18);
    g.setColor(col.withAlpha(static_cast<int>(255 * na)));
    g.drawString(meterLabel, x + 12 + g.stringWidth("NOISE") + 10, y + 18);
    hudFont(g);
    const std::string loudText = kLoud[std::max(0, std::min(statuspal::kNoiseBands - 1, band))];
    g.setColor(RGBA(255, 255, 255, static_cast<int>(255 * na)));
    g.drawString(loudText, x + w - 12 - g.stringWidth(loudText), y + 19);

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
        g.setColor(noiseColor(cb, bands[i] + 1).withAlpha(45));
        g.fillRect(x0, by, x1 - x0, bh);
    }
    int fill = static_cast<int>(bw * std::min(1.0, std::max(0.0, (meterDb - minDb) / (maxDb - minDb))));
    g.fillVerticalGradient(bx, by, fill, bh, col, col.withAlpha(170));
    if (cb != settings::CB_OFF) {
        // Pattern as well as colour: the louder the band, the denser the dark stripes cut into the fill.
        const int band = statuspal::noiseBand(meterDb);
        const int step = band == 2 ? 8 : band == 3 ? 4 : 0;
        if (step > 0) {
            g.setColor(RGBA(0, 0, 0, 150));
            for (int sx = bx + step / 2; sx < bx + fill; sx += step) {
                g.fillRect(sx, by, 2, bh);
            }
        }
    }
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
        RGBA chip = statuspal::chip(cb, alerted);
        g.setColor(RGBA(0, 0, 0, 140));
        g.fillRoundRect(cx, cy, tw, 20, 10, 10);
        g.setColor(chip.withAlpha(static_cast<int>(255 * blink)));
        if (alerted) {
            // Shape as well as colour: a triangle for ALERTED, a dot for HEARD.
            const double txs[3] = {static_cast<double>(cx + 7), static_cast<double>(cx + 17), static_cast<double>(cx + 12)};
            const double tys[3] = {static_cast<double>(cy + 15), static_cast<double>(cy + 15), static_cast<double>(cy + 4)};
            g.fillPolygon(txs, tys, 3);
        } else {
            g.fillOval(cx + 8, cy + 6, 8, 8);
        }
        g.drawString(text, cx + 22, cy + 15);
    }
}

// ============================================================
// SNIPER SCOPE
// ============================================================

// Behind a scope the picture is the 3D scope itself (see GunModels: the ocular, the reticle on its glass). What is left
// for the screen is a small readout under it: magnification, range to the crosshair and steadiness.
void Game::drawScopeReadouts(Canvas& g) const {
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    const double k = std::max(0.0, std::min(1.0, (ads01 - 0.7) / 0.25));
    if (k <= 0) {
        return;
    }
    const Vec2 e = eye();
    const RayHit hit = raycast(e.x, e.y, player.angle, 6000, 0.5);
    char text[48];
    std::snprintf(text, sizeof text, "x%.1f", zoomK());
    g.setFont(15, true);
    hudText(g, text, cx + 178, cy + 5, RGBA(230, 235, 240, static_cast<int>(220 * k)));   // over the view itself (#1163)
    if (hit.idx >= 0 || hit.door >= 0) {
        std::snprintf(text, sizeof text, "RNG %d m", static_cast<int>(hit.dist / 43.0));
    } else {
        std::snprintf(text, sizeof text, "RNG --");
    }
    g.setFont(13, false);
    hudText(g, text, cx - 178 - g.stringWidth(text), cy + 5, RGBA(235, 240, 245, static_cast<int>(220 * k)));
    if (wdef().scopeStyle == 0) {
        // Breath bar (the long scopes drift; hold Shift to steady).
        const double bw = 110;
        g.setColor(RGBA(4, 5, 7, static_cast<int>(170 * k)));
        g.fillRoundRect(cx + 178, cy + 18, bw * 0.75, 5, 3, 3);
        g.setColor((breathHeld ? RGBA(120, 220, 140) : RGBA(255, 255, 255)).withAlpha(static_cast<int>(180 * k)));
        g.fillRoundRect(cx + 178, cy + 18, bw * 0.75 * std::max(0.0, breathLeft / 3.0), 5, 3, 3);
        g.setFont(11, false);
        hudText(g, promptName(settings_, settings::ACT_SPRINT) + "  STEADY", cx + 178, cy + 38,
                RGBA(255, 255, 255, static_cast<int>(190 * k)));
    }
}

// ============================================================
// DAMAGE DIRECTION & SUPPRESSION CUES
// ============================================================

void Game::drawDamageIndicators(Canvas& g, bool classic) const {
    const double cx = WIDTH * 0.5;
    const double cy = HEIGHT * 0.5;
    const RGBA base = settings_.gore ? RGBA(225, 38, 32) : RGBA(230, 145, 40);
    for (const camfeel::DamageDir& d : camFeel_.damageDirs) {
        const double alpha = d.alpha();
        if (alpha <= 0.01) {
            continue;
        }
        const double rel = normAng(d.worldBearing - player.angle);
        // In screen coords (+x right, +y down), rel=0 (ahead) is straight up (sin(0), -cos(0)).
        const double dx = std::sin(rel);
        const double dy = -std::cos(rel);
        const double px = -dy;
        const double py = dx;
        if (classic) {
            // Crisp tapered directional chevron/arc around the crosshair ring.
            const double r = 98.0;
            const double halfSpan = 0.24 + 0.14 * d.intensity;
            const int segs = 10;
            const double thick = 5.0 + 4.0 * d.intensity;
            auto drawArc = [&](RGBA col, double extraW) {
                g.setColor(col);
                for (int i = 0; i < segs; ++i) {
                    const double t0 = -1.0 + 2.0 * i / segs;
                    const double t1 = -1.0 + 2.0 * (i + 1) / segs;
                    const double a0 = rel + t0 * halfSpan;
                    const double a1 = rel + t1 * halfSpan;
                    const double w = (thick + extraW) * (1.0 - 0.55 * std::fabs((t0 + t1) * 0.5));
                    g.setStroke(w, Cap::Round);
                    g.drawLine(cx + std::sin(a0) * r, cy - std::cos(a0) * r,
                               cx + std::sin(a1) * r, cy - std::cos(a1) * r);
                }
            };
            drawArc(RGBA(0, 0, 0, static_cast<int>(110 * alpha)), 2.5);
            drawArc(base.withAlpha(static_cast<int>(215 * alpha)), 0.0);
            // Small outward pointer tip at the centre of the arc.
            const double tipR = r + thick + 7.0;
            const double baseR = r + 2.0;
            const double tx[3] = {cx + dx * tipR, cx + dx * baseR + px * 5.0, cx + dx * baseR - px * 5.0};
            const double ty[3] = {cy + dy * tipR, cy + dy * baseR + py * 5.0, cy + dy * baseR - py * 5.0};
            g.setColor(base.withAlpha(static_cast<int>(225 * alpha)));
            g.fillPolygon(tx, ty, 3);
            g.setStroke(1);
        } else {
            // Realistic HUD: a soft glow on the edge of the picture toward the shooter (no ring, arrow or chrome),
            // feathered inward and at both ends, so it has no hard rim and no beads (#852).
            const double halfSpan = 0.42 + 0.22 * d.intensity;
            const double depth = HEIGHT * (0.13 + 0.09 * d.intensity);
            const double peak = std::min(205.0, 235.0 * alpha);
            constexpr int kSteps = 24;
            const double insets[3] = {0.0, depth * 0.4, depth};
            const double strength[3] = {1.0, 0.45, 0.0};
            g.beginTriangles();
            for (int i = 0; i < kSteps; ++i) {
                const double t0 = -1.0 + 2.0 * i / kSteps, t1 = -1.0 + 2.0 * (i + 1) / kSteps;
                for (int band = 0; band < 2; ++band) {
                    auto corner = [&](double t, int ring) {
                        double x, y;
                        hurtcue::edgePoint(rel + t * halfSpan, WIDTH, HEIGHT, insets[ring], x, y);
                        g.vertex(x, y, base.withAlpha(static_cast<int>(peak * strength[ring] * hurtcue::fade(t))));
                    };
                    corner(t0, band + 1);
                    corner(t0, band);
                    corner(t1, band);
                    corner(t0, band + 1);
                    corner(t1, band);
                    corner(t1, band + 1);
                }
            }
            g.endTriangles();
        }
    }
}

void Game::drawSuppressionEdge(Canvas& g) const {
    const double crack = camFeel_.nearMissFlash;
    const bool lensOff = !lensParams().on;
    const double sup = lensOff ? suppressionLevel : 0.0;
    const double strength = std::max(crack * 0.45, sup * 0.35);
    if (strength <= 0.01) {
        return;
    }
    const int peakA = static_cast<int>(std::min(105.0, strength * 150.0));
    const double depth = 48.0 + strength * 56.0;
    // Soft feathered edge darkening (zero hard rectangular seam), clear even with lens effects OFF.
    const RGBA dark(8, 10, 14, peakA);
    const RGBA clear(8, 10, 14, 0);
    g.fillVerticalGradient(0, 0, WIDTH, depth, dark, clear);
    g.fillVerticalGradient(0, HEIGHT - depth, WIDTH, depth, clear, dark);
    constexpr int kSideSlices = 8;
    const double sliceW = depth / kSideSlices;
    for (int i = 0; i < kSideSlices; ++i) {
        const double t = 1.0 - (i + 0.5) / kSideSlices;
        g.setColor(RGBA(8, 10, 14, static_cast<int>(peakA * t * t * 0.85)));
        g.fillRect(i * sliceW, 0, sliceW + 0.5, HEIGHT);
        g.fillRect(WIDTH - (i + 1) * sliceW, 0, sliceW + 0.5, HEIGHT);
    }
    // Directional soft streak on the side a round just cracked past.
    if (crack > 0.05) {
        const double sx = WIDTH * 0.5 + camFeel_.nearMissSide * WIDTH * 0.46;
        g.setColor(RGBA(225, 232, 242, static_cast<int>(42 * crack)));
        g.setStroke(5.0 + 5.0 * crack, Cap::Round);
        g.drawLine(sx, HEIGHT * 0.25, sx, HEIGHT * 0.75);
        g.setStroke(1);
    }
}
