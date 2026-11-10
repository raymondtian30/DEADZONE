// Being hurt without a health bar (realistic UI system 2, core/Injury.h): blood on the lens on the side the hit
// came from, the picture draining of colour and going soft, tunnel vision on the heartbeat, and heavy breathing
// and a heartbeat you can hear.
#include <algorithm>
#include <cmath>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

void Game::playerHurt(double dmg, double bearing, bool directional) {
    if (dmg <= 0) {
        return;
    }
    hurtPulse = std::min(1.0, hurtPulse + 0.35 + dmg / 45.0);
    sinceHurt = 0;
    strain = std::min(1.0, strain + dmg / 50.0);
    if (directional) {
        lensDrops.splash(normAng(bearing - player.angle), dmg / 30.0, settings_.gore ? injury::BLOOD : injury::GRIME);
    }
}

void Game::updateInjury(double dt) {
    hurtPulse = std::max(0.0, hurtPulse - dt * 1.8);
    sinceHurt += dt;
    // Breathing and the heart are loud in a fight; after twenty quiet seconds they settle back so you can hear
    // footsteps again (never below a third).
    const double settle = std::max(0.35, std::min(1.0, 1 - (sinceHurt - 20) / 20));
    strain = std::max(0.0, strain - dt / 9.0);
    const bool alive = player.health > 0;
    exertion = alive && player.sprinting ? std::min(1.0, exertion + dt / 14.0) : std::max(0.0, exertion - dt / 8.0);
    lensDrops.update(dt);
    if (!alive) {
        return;
    }
    // Rain on the visor out of doors: more looking up into it, none looking down or under cover.
    if (envLook.rain && rainIndoor < 0.5) {
        const double up = std::max(0.0, std::min(1.0, 0.45 + player.pitch * 1.6));
        const double rate = envLook.rainDensity * (1.5 + 14.0 * up) * (1.0 - 0.5 * ads01);   // drops a second
        rainAcc += rate * dt;
        while (rainAcc >= 1.0) {
            rainAcc -= 1.0;
            lensDrops.rainDrop();
        }
    }
    // Sweat runs down from the brow after a long sprint.
    if (exertion > 0.6) {
        sweatT -= dt;
        if (sweatT <= 0) {
            lensDrops.sweatBead();
            sweatT = 1.2 + 2.5 * (1 - exertion) + std::fmod(timeNow * 7.31, 1.0);
        }
    } else {
        sweatT = std::max(sweatT, 0.5);
    }

    // The heart: heard once it races (from about 95 beats a minute), louder the faster.
    const double bpm = injury::heartRate(player.health, strain);
    heartPhase += dt * bpm / 60.0;
    if (heartPhase >= 1.0) {
        heartPhase -= std::floor(heartPhase);
        const double loud = std::max(0.0, std::min(1.0, (bpm - 95) / 45.0));
        if (loud > 0) {
            playLocal(sfx.heartbeat, (0.12 + 0.28 * loud) * settle);
        }
    }

    // Breathing: an inhale and an exhale, quicker and louder the worse it is.
    const double b = injury::breathing(player.health, strain, exertion * 0.7);
    if (b < 0.15) {
        breathT = 0;
        breathOut = false;
        return;
    }
    const double half = (3.6 - 2.0 * b) / 2;   // a full breath 3.6 s calm-ish .. 1.6 s gasping
    breathT += dt;
    if (breathT >= half) {
        breathT -= half;
        const SampleId id = breathOut ? sfx.breathOut[breathPick & 1] : sfx.breathIn[breathPick & 1];
        const double vol = (0.10 + 0.35 * b) * (exertion > b * 0.9 ? 1.0 : settle);
        playLocal(id, breathOut ? vol : vol * 0.8, 0.96 + 0.1 * b + 0.03 * ((breathPick * 7) % 3 - 1));
        if (breathOut) {
            breathPick++;
        }
        breathOut = !breathOut;
    }
}

// Without the lens shader (it failed to build): grey wash for the colour loss, darker edges for the tunnel and
// the moment after a hit, and the drops as dark round spots, so being hurt still shows.
void Game::drawInjuryFallback(Canvas& g, const lens::Params& p) const {
    if (p.desat > 0.01f) {
        g.setColor(RGBA(120, 120, 120, static_cast<int>(70 * p.desat)));
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
    const float edge = std::min(1.0f, p.tunnel + p.dim + p.blur * 0.3f);
    if (edge > 0.01f) {
        for (int i = 0; i < 6; i++) {
            const int inset = i * 28;
            g.setColor(RGBA(0, 0, 0, static_cast<int>(40 * edge)));
            g.setStroke(28);
            g.drawRect(inset + 14, inset + 14, WIDTH - 2 * inset - 28, HEIGHT - 2 * inset - 28);
        }
        g.setStroke(1);
    }
    for (const injury::Drop& d : lensDrops.drops()) {
        const double x = (d.x + 1) * 0.5 * WIDTH, y = (d.y + 1) * 0.5 * HEIGHT, r = d.r * HEIGHT * 0.5;
        const int a = static_cast<int>(200 * d.alpha());
        const RGBA c = d.kind == injury::BLOOD ? RGBA(110, 8, 6, a) : d.kind == injury::GRIME ? RGBA(60, 50, 40, a)
                                                                                         : RGBA(200, 210, 220, a / 3);
        g.setColor(c);
        g.fillOval(x - r, y - r, r * 2, r * 2);
        if (d.trail > 0.005f) {
            g.fillRect(x - r * 0.3, y - d.trail * HEIGHT * 0.5, r * 0.6, d.trail * HEIGHT * 0.5);
        }
    }
}
